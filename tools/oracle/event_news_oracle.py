"""The event videos' window's news lines (docs/formats/mail.md, «The event videos' window»): runs 0x469AF0 (on a
window object of 0x480 bytes made here) in the emulator with the videos off (the settings' [+0x26] 0) for every code
0..0x25 with arguments taken from the loaded world, and takes the text it hands to the game screen's news lines
(0x42B4C0: at 0x46A211, or at 0x46A863 the Alderman's after his video); the call stops there. The window is busy
([+0x3EA] 1: a code shown in the window is only queued, no line), but for 0x25, which then runs from 0x46A5AB: its
Bink video's files reported missing (the calls of 0x464730 at 0x46A5F6 and 0x46A60C answered 0), its window's
virtual calls answered 0.

usage: python3 event_news_oracle.py <Patrician3.exe> <save.raw> <out.txt> --cpr p2arch0_eng.cpr [--barcos DATA]
       [--spanish SPANISH_EXE]
Each line: code, a, b, f when the merchant a was made a woman for the call ([+0x1A] 0; otherwise -), the first string
in hex (- for none), and the text in hex (- for none, ! when the game's code failed). p3save ... event-news EXE
OUT.txt prints p3vita's for the same arguments (scripts/event-news-check.sh).
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import town_oracle as to  # noqa: E402

OPEN = 0x469AF0  # thiscall on the window: code, a, b, two CStrings by value; ret 0x14
SHOWN = (0x46A211, 0x46A863)  # the calls of 0x42B4C0 with the line, a CString at [esp]
FILE_CHECKS = (0x46A5F6, 0x46A60C)  # 0x464730 (thiscall, 2 arguments): binkplay.exe and sound.cp0 there?
OPENED = 0x46A5AB  # mov eax, ds:[the empty CString's pointer] (0x6C7CCC in the English exe): its address read here
SPANISH = 0xD0  # the Spanish exe's function is 0x469BC0, the same code 0xD0 further (checked at each address used)
WINDOW_SIZE = 0x480


def cases(o):
    """The (code, a, b, first string, a made a woman) to compose, by what each code reads."""
    towns, _, merchants, _ = o.counts()
    player = o.u32(to.PLAYER)
    women = [m for m in range(merchants) if o.u8(o.merchant(m) + 0x1A) == 0][:2]
    people = sorted(set([player, 0x14, 0x15, merchants - 1] + women))
    places = sorted({0, 1, towns // 2, towns - 1, towns + 3})
    names = [0x0503, 0x8510, 0x0000, 0x7F7F]
    out = []
    for code in range(0x26):
        if code <= 6 or code in (0x1D, 0x25):
            out += [(code, m, 0, None, False) for m in people]
            out += [(code, m, 0, None, True) for m in (player, 0x15)]
        elif code in (0x09, 0x11, 0x12, 0x13, 0x15, 0x17, 0x1E):
            out += [(code, t, 0, None, False) for t in places]
        elif code == 0x0E:
            out += [(code, m, b, None, False) for m in (player, 0x15) for b in names]
            out.append((code, 0x15, names[0], None, True))
        elif code == 0x14:
            out += [(code, n, 0, None, False) for n in (0, 5, 200)]
        elif code == 0x16:
            out += [(code, 0, 0, b'Bertrand de Got, Pope', False), (code, 0, 0, b'', False)]
        elif code in (0x1F, 0x23):
            out += [(code, 3, (t << 8) | 1, None, False) for t in places[:3]]
        elif code == 0x20:
            out += [(code, 1, (a << 8) | b, None, False) for a, b in ((0, 1), (towns - 1, 2))]
        elif code == 0x21:
            out += [(code, 2, b, None, False) for b in names]
        elif code == 0x24:
            out += [(code, player, b, None, False) for b in (0, 1)]
        else:
            out.append((code, player, 0, None, False))
    return out


def compose(o, todo, run=None):
    from unicorn import UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP
    run = run or o
    shift = SPANISH if run is not o else 0
    uc = run.uc
    captured = {}

    def shown(uc, address, size, user_data):
        p = run.u32(uc.reg_read(UC_X86_REG_ESP))
        text = bytearray()
        while p and len(text) < 2000:
            c = run.u8(p + len(text))
            if c == 0:
                break
            text.append(c)
        captured['text'] = bytes(text)
        uc.emu_stop()

    def no_file(uc, address, size, user_data):
        uc.reg_write(UC_X86_REG_EAX, 0)
        uc.reg_write(UC_X86_REG_ESP, uc.reg_read(UC_X86_REG_ESP) + 8)
        uc.reg_write(UC_X86_REG_EIP, address + 5)

    for h in getattr(o, 'event_news_hooks', []):
        o.uc.hook_del(h)  # town_oracle.py's skip of those calls: here they are taken
    for at in SHOWN:
        assert run.u8(at + shift) == 0xE8
        uc.hook_add(UC_HOOK_CODE, shown, begin=at + shift, end=at + shift)
        uc.ctl_remove_cache(at + shift, at + shift + 1)
    for at in FILE_CHECKS:
        assert run.u8(at + shift) == 0xE8
        uc.hook_add(UC_HOOK_CODE, no_file, begin=at + shift, end=at + shift)
        uc.ctl_remove_cache(at + shift, at + shift + 1)
    settings = run.u32(to.SETTINGS_POINTER + (-0x10C8 if run is not o else 0))
    run.uc.mem_write(settings + 0x26, bytes(1))  # the videos off
    # A window object, and a table of methods whose every slot answers 0 (xor eax, eax; ret).
    window = run.alloc(WINDOW_SIZE)
    methods = run.alloc(0x400)
    stub = run.alloc(0x10)
    run.uc.mem_write(stub, bytes([0x31, 0xC0, 0xC3]))
    run.uc.mem_write(methods, struct.pack('<256I', *([stub] * 256)))
    assert run.u8(OPENED + shift) == 0xA1
    empty = run.u32(run.u32(OPENED + shift + 1))  # [+0x374] and [+0x378], CStrings: the 0x25 assigns them
    out = []
    for code, a, b, first, woman in todo:
        sex_at = o.merchant(a) + 0x1A
        sex = run.u8(sex_at) if woman else None
        if woman:
            run.uc.mem_write(sex_at, bytes(1))
        run.uc.mem_write(window, bytes(WINDOW_SIZE))
        run.uc.mem_write(window, struct.pack('<I', methods))
        run.uc.mem_write(window + 0x3EA, bytes([0 if code == 0x25 else 1]))
        run.uc.mem_write(window + 0x374, struct.pack('<II', empty, empty))
        strings = []
        for text in (first or b'', b''):
            p = run.alloc(len(text) + 20)
            run.uc.mem_write(p, struct.pack('<iii', -1, len(text), len(text)) + text + bytes(1))
            strings.append(p + 12)
        captured.clear()
        fs0 = run.u32(0)
        try:
            run.call(OPEN + shift, [code, a, b] + strings, ecx=window)
            result = captured.get('text')
        except RuntimeError as e:
            if 'text' in captured:  # stopped at the line (save_oracle.call reports the early stop)
                result = captured['text']
            else:
                print(f'{code:#x} {a} {b}: {e}', file=sys.stderr)
                result = False
        out.append((code, a, b, first, woman, result))
        run.uc.mem_write(0, struct.pack('<I', fs0))
        if woman:
            run.uc.mem_write(sex_at, bytes([sex]))
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('exe')
    p.add_argument('save')
    p.add_argument('out')
    p.add_argument('--cpr', required=True)
    p.add_argument('--barcos', metavar='DATA')
    p.add_argument('--spanish', metavar='EXE', help="the Spanish Patrician3.exe (0x469BC0)")
    a = p.parse_args()
    o = to.TownOracle(a.exe, open(a.save, 'rb').read(), 1, a.barcos, cpr=a.cpr)
    o.load()
    run = None
    if a.spanish:
        import spanish_exe
        run = spanish_exe.SpanishExe(o, a.spanish)
    lines = compose(o, cases(o), run)
    with open(a.out, 'w') as f:
        for code, x, y, first, woman, text in lines:
            shown = '-' if text is None else '!' if text is False else text.hex()
            first_hex = '-' if first is None else first.hex()
            f.write(f'{code:#04x}\t{x}\t{y}\t{"f" if woman else "-"}\t{first_hex}\t{shown}\n')
    print(f'{len(lines)} lines, {sum(1 for *_, t in lines if t)} shown, in {a.out}')


if __name__ == '__main__':
    main()
