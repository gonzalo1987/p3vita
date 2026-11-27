"""The end screen's ranking (the roadmap's section 1): runs 0x4220D0 and 0x4220B0
(on an end screen object of 0x350 bytes made here, as *0x6CBB30) in the
emulator on the loaded world, for each case of ranking_cases.txt (writes to
the merchants, undone after the case), with the byte [+0x34C] at 0 and 1 and
0x4220D0's argument at 0 and 1, and prints the records it leaves in [+0x348].

usage: python3 ranking_oracle.py <Patrician3.exe> <save.raw> <cases.txt> <out.txt> --cpr p2arch0_eng.cpr
       [--barcos DATA]
Each line: case, [+0x34C], argument, place, merchant, points, reputation,
wealth, ships, offices, buildings, employees, AI, shown; and after each
[+0x34C], case, [+0x34C], «winner» and what 0x4220B0 returns.
p3save ... ranking <cases.txt> prints p3vita's (scripts/ranking-check.sh
compares them).
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import town_oracle as to  # noqa: E402

RANKING = 0x4220D0  # thiscall on the end screen, (sort_all), ret 4
WINNER = 0x4220B0  # thiscall on the end screen, returns ax
SCREEN_SIZE = 0x350
RECORD = 0x24


def read_cases(path):
    cases = []
    for line in open(path):
        words = line.split()
        if len(words) == 2 and words[0] == 'case':
            cases.append((words[1], []))
        elif len(words) == 5 and words[0] == 'set' and cases:
            cases[-1][1].append((int(words[1], 0), int(words[2], 0), int(words[3]), int(words[4], 0)))
    return cases


def rows(o, screen):
    n = o.u8(screen + 0x346)
    array = o.u32(screen + 0x348)
    out = []
    for k in range(n):
        r = array + RECORD * k
        merchant = o.u8(r)
        assert o.u32(r + 0x20) == o.merchant(merchant), f'record {k}: pointer {o.u32(r + 0x20):#x}'
        s32 = lambda a: struct.unpack('<i', struct.pack('<I', o.u32(a)))[0]  # noqa: E731
        out.append((merchant, s32(r + 4), s32(r + 8), s32(r + 0xC), o.u16(r + 0x10), o.u8(r + 0x12),
                    s32(r + 0x14), s32(r + 0x18), o.u8(r + 0x1C), o.u8(r + 0x1D)))
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('exe')
    p.add_argument('save')
    p.add_argument('cases')
    p.add_argument('out')
    p.add_argument('--cpr', required=True)
    p.add_argument('--barcos', metavar='DATA')
    a = p.parse_args()
    o = to.TownOracle(a.exe, open(a.save, 'rb').read(), 1, a.barcos, cpr=a.cpr)
    o.load()
    screen = o.alloc(SCREEN_SIZE)
    o.uc.mem_write(screen, bytes(SCREEN_SIZE))
    lines = []
    for name, writes in read_cases(a.cases):
        old = []
        for merchant, offset, size, value in writes:
            at = o.merchant(merchant) + offset
            old.append((at, bytes(o.uc.mem_read(at, size))))
            o.uc.mem_write(at, (value & ((1 << (8 * size)) - 1)).to_bytes(size, 'little'))
        for reputation in (0, 1):
            for sort_all in (0, 1):
                o.uc.mem_write(screen + 0x348, struct.pack('<I', 0))  # Nothing to free.
                o.uc.mem_write(screen + 0x34C, bytes([reputation]))
                o.call(RANKING, [sort_all], ecx=screen)
                for k, r in enumerate(rows(o, screen)):
                    lines.append('\t'.join(str(v) for v in (name, reputation, sort_all, k) + r))
            o.uc.mem_write(screen + 0x348, struct.pack('<I', 0))
            o.uc.mem_write(screen + 0x34C, bytes([reputation]))
            winner = o.call(WINNER, [], ecx=screen) & 0xFFFF
            lines.append(f'{name}\t{reputation}\twinner\t{winner}')
        for at, data in reversed(old):
            o.uc.mem_write(at, data)
    with open(a.out, 'w') as f:
        f.write(''.join(line + '\n' for line in lines))
    print(f'{len(lines)} lines in {a.out}')


if __name__ == '__main__':
    main()
