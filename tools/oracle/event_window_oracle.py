"""The event videos' window's texts with the videos on (docs/formats/mail.md, «The event videos' window»): runs its
drawing 0x4674E0 in the emulator on a window object of 0x480 bytes made here (its code [+0x3C0], a [+0x3DE], b
[+0x3E0], its two strings [+0x374] and [+0x378] as 0x469AF0 leaves them; 0x1AD × 0x1B0 at (0, 0); no video, [+0x380]
0, so its picture after the video, whose size the drawing reads as 400 × 300) for every case of
event_news_oracle.cases, the graphics' calls answered without drawing, and takes each text box it writes (0x420A10:
its text, x, y and width; the box answers y + 1000, so that the next box's y tells the gap). It stops where the
texts end (0x468E5F). The merchant a's name mark ([+0x1C], which 0x4F6420 sets while the wedding's and the
treasure's texts are composed) is put back after each case, so the cases don't depend on each other.

usage: python3 event_window_oracle.py <Patrician3.exe> <save.raw> <out.txt> --cpr p2arch0_eng.cpr [--barcos DATA]
       [--spanish SPANISH_EXE]
Each line, by tabs: code, a, b, f when the merchant a was made a woman for the case ([+0x1A] 0; otherwise -), the
first string in hex (- for none), then the boxes «x,y,width,text in hex» separated by | (the first box's y from the
window's top, each next one's from the previous box's end; - for no box, ! when the game's code failed). p3save ...
event-window EXE OUT.txt prints p3vita's for the same cases (compose_event_window; scripts/event-window-check.sh).
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import event_news_oracle as en  # noqa: E402
import town_oracle as to  # noqa: E402

DRAW = 0x4674E0  # thiscall on the window, 4 arguments (the drawing's offset and its surface), ret 0x10
TEXTS_END = 0x468E5F  # where every code's texts are written (0x420A10 at 0x468E5A or before)
BOX = 0x420A10  # thiscall on the window's text [+0xA0]: a CString by value, x, y, width, 0x14, a colour; ret 0x18
SPANISH = 0xD0  # the Spanish drawing is 0x4675B0, the same code 0xD0 further (checked at each address used)
PICTURE = (400, 300)
NEXT = 1000  # what the box adds to its y
# The graphics' functions the drawing calls before and among its texts (cdecl): what each answers.
GRAPHICS = {
    0x4BB7C0: 1,  # the clip test: the window is on the screen
    0x4BB9B0: 0,  # the surface
    0x4BB870: 0,  # the colour
    0x4BB9C0: 0,  # the texture chosen
    0x4BB330: 0,  # a blit
    0x4BB430: 0,  # a filled rectangle
}
SIZE = 0x4BBB20  # (handle, &size): the picture's size written there
TEXTURE = 0x4B3DD0  # thiscall (id) on the textures: a texture object, ret 4


def call_target(run, site):
    """The target of the call at `site` (E8 rel32)."""
    assert run.u8(site) == 0xE8, hex(site)
    return (site + 5 + struct.unpack('<i', bytes(run.uc.mem_read(site + 1, 4)))[0]) & 0xFFFFFFFF


def sites(o, target):
    """The English drawing's calls of `target`."""
    code = bytes(o.uc.mem_read(DRAW, TEXTS_END - DRAW))
    out = []
    for k in range(len(code) - 5):
        if code[k] == 0xE8 and (DRAW + k + 5 + struct.unpack_from('<i', code, k + 1)[0]) & 0xFFFFFFFF == target:
            out.append(DRAW + k)
    return out


def draw_texts(o, todo, run=None):
    from unicorn import UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP
    run = run or o
    shift = SPANISH if run is not o else 0
    uc = run.uc
    boxes = []

    def translated(target):
        return call_target(run, sites(o, target)[0] + shift)

    def stub(at, code):
        uc.mem_write(at, code)
        uc.ctl_remove_cache(at, at + len(code))

    for target, value in GRAPHICS.items():
        stub(translated(target), bytes([0xB8]) + struct.pack('<I', value) + bytes([0xC3]))
    block = run.alloc(0x400)
    run.uc.mem_write(block, bytes(0x400))
    stub(translated(TEXTURE), bytes([0xB8]) + struct.pack('<I', block) + bytes([0xC2, 0x04, 0x00]))

    def size(uc, address, size_, user_data):
        esp = uc.reg_read(UC_X86_REG_ESP)
        run.uc.mem_write(run.u32(esp + 8), struct.pack('<ii', *PICTURE))
        uc.reg_write(UC_X86_REG_EIP, run.u32(esp))
        uc.reg_write(UC_X86_REG_ESP, esp + 4)

    def box(uc, address, size_, user_data):
        esp = uc.reg_read(UC_X86_REG_ESP)
        p = run.u32(esp + 4)
        text = bytearray()
        while p and len(text) < 4000:
            c = run.u8(p + len(text))
            if c == 0:
                break
            text.append(c)
        x, y, w = (struct.unpack('<i', struct.pack('<I', run.u32(esp + k)))[0] for k in (8, 12, 16))
        boxes.append((x, y, w, bytes(text)))
        uc.reg_write(UC_X86_REG_EAX, (y + NEXT) & 0xFFFFFFFF)
        uc.reg_write(UC_X86_REG_EIP, run.u32(esp))
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + 0x18)

    def end(uc, address, size_, user_data):
        uc.emu_stop()

    uc.hook_add(UC_HOOK_CODE, size, begin=translated(SIZE), end=translated(SIZE))
    uc.hook_add(UC_HOOK_CODE, box, begin=translated(BOX), end=translated(BOX))
    assert run.u8(TEXTS_END + shift) == 0x6A  # push -1 (the colour 0x4BB870)
    uc.hook_add(UC_HOOK_CODE, end, begin=TEXTS_END + shift, end=TEXTS_END + shift)
    # The window: its methods (each answers 0, but [+0xC8], whether it is shown: 1) and the objects it reads.
    window = run.alloc(en.WINDOW_SIZE)
    methods = run.alloc(0x400)
    zero, one = run.alloc(0x10), run.alloc(0x10)
    run.uc.mem_write(zero, bytes([0x31, 0xC0, 0xC3]))
    run.uc.mem_write(one, bytes([0xB0, 0x01, 0xC3]))
    table = [zero] * 256
    table[0xC8 // 4] = one
    run.uc.mem_write(methods, struct.pack('<256I', *table))
    out = []
    for code, a, b, first, woman in todo:
        sex_at = o.merchant(a) + 0x1A
        mark_at = o.merchant(a) + 0x1C
        sex, mark = run.u8(sex_at), run.u8(mark_at)
        if woman:
            run.uc.mem_write(sex_at, bytes(1))
        run.uc.mem_write(window, bytes(en.WINDOW_SIZE))
        run.uc.mem_write(window, struct.pack('<I', methods))
        run.uc.mem_write(window + 0x2C, struct.pack('<II', 0x1AD, 0x1B0))
        for at in (0x94, 0x98, 0x9C, 0x3B8, 0x3BC):
            run.uc.mem_write(window + at, struct.pack('<I', block))
        strings = []
        for text in (first or b'', b''):
            p = run.alloc(len(text) + 20)
            run.uc.mem_write(p, struct.pack('<iii', -1, len(text), len(text)) + text + bytes(1))
            strings.append(p + 12)
        run.uc.mem_write(window + 0x374, struct.pack('<II', *strings))
        run.uc.mem_write(window + 0x3C0, struct.pack('<I', code))
        run.uc.mem_write(window + 0x3DC, struct.pack('<HHH', 0x11, a & 0xFFFF, b & 0xFFFF))
        boxes.clear()
        fs0 = run.u32(0)
        try:
            run.call(DRAW + shift, [0, 0, 0, 0], ecx=window)
            result = False  # (It can't get past the texts' end without stopping there.)
        except RuntimeError as e:
            if f'se paró en {TEXTS_END + shift:#x}' in str(e):  # save_oracle.call's early stop: the texts' end
                result = list(boxes)
            else:
                print(f'{code:#x} {a} {b}: {e}', file=sys.stderr)
                result = False
        out.append((code, a, b, first, woman, result))
        run.uc.mem_write(0, struct.pack('<I', fs0))
        run.uc.mem_write(sex_at, bytes([sex]))
        run.uc.mem_write(mark_at, bytes([mark]))
    return out


def relative(boxes):
    """Each box's y from the window's top (the first) or from the previous box's end."""
    out, last = [], None
    for x, y, w, text in boxes:
        out.append((x, y if last is None else y - last, w, text))
        last = y + NEXT
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('exe')
    p.add_argument('save')
    p.add_argument('out')
    p.add_argument('--cpr', required=True)
    p.add_argument('--barcos', metavar='DATA')
    p.add_argument('--spanish', metavar='EXE', help="the Spanish Patrician3.exe (0x4675B0)")
    a = p.parse_args()
    o = to.TownOracle(a.exe, open(a.save, 'rb').read(), 1, a.barcos, cpr=a.cpr)
    o.load()
    run = None
    if a.spanish:
        import spanish_exe
        run = spanish_exe.SpanishExe(o, a.spanish)
    lines = draw_texts(o, [c for c in en.cases(o) if c[0] != 0x25], run)
    with open(a.out, 'w') as f:
        for code, x, y, first, woman, result in lines:
            first_hex = '-' if first is None else first.hex()
            if result is False:
                shown = '!'
            elif not result:
                shown = '-'
            else:
                shown = '|'.join(f'{bx},{by},{bw},{text.hex()}' for bx, by, bw, text in relative(result))
            f.write(f'{code:#04x}\t{x}\t{y}\t{"f" if woman else "-"}\t{first_hex}\t{shown}\n')
    print(f'{len(lines)} cases, {sum(1 for *_, r in lines if r)} with texts, in {a.out}')


if __name__ == '__main__':
    main()
