#!/bin/bash
# The event videos' window's texts of p3vita (letters.hpp, compose_event_window) against the game's (its drawing
# 0x4674E0 in the emulator, tools/oracle/event_window_oracle.py: each text box with its place), for every code with
# arguments taken from each save's world (event_news_oracle.py's cases). With P3_EXE_SPA (the Spanish Patrician3.exe),
# the same with the Spanish exe's code and texts.
#
# usage: scripts/event-window-check.sh [SAVES...]   (by default the 12 of missav/)
# Needs P3_EXE, P3_CPR, P3_SHIPS (as scripts/letters-check.sh); BUILD.
cd "$(dirname "$0")/.."
: "${P3_EXE:?missing P3_EXE (path of Patrician3.exe)}"
: "${P3_CPR:?missing P3_CPR (path of p2arch0_eng.cpr)}"
: "${P3_SHIPS:?missing P3_SHIPS (folder with navdata/ and scripts/)}"
tmp=${P3_TMP:-/tmp}
build=${BUILD:-build}
saves=("$@")
[ ${#saves[@]} -eq 0 ] && saves=(1 2 3 4 5 6 7 tut0 tut1 tut2 tut3 tut4)
languages=(eng)
[ -n "${P3_EXE_SPA:-}" ] && languages+=(spa)
for s in "${saves[@]}"; do
	for lang in "${languages[@]}"; do
		(
			raw=$tmp/$s.raw
			[ -f "$raw" ] || "$build/tools/p3save/p3save" "$P3_CPR" "missav/$s.pat" raw "$raw" >/dev/null
			exe=$P3_EXE
			spanish=()
			if [ $lang = spa ]; then exe=$P3_EXE_SPA; spanish=(--spanish "$P3_EXE_SPA"); fi
			python3 tools/oracle/event_window_oracle.py "$P3_EXE" "$raw" "$tmp/$s-evwin-game-$lang.txt" --cpr "$P3_CPR" \
				--barcos "$P3_SHIPS" "${spanish[@]}" >/dev/null 2>"$tmp/$s-evwin-$lang.err"
			"$build/tools/p3save/p3save" "$P3_CPR" "missav/$s.pat" event-window "$exe" "$tmp/$s-evwin-game-$lang.txt" \
				>"$tmp/$s-evwin-p3vita-$lang.txt" 2>>"$tmp/$s-evwin-$lang.err"
		) &
	done
done
wait
status=0
for s in "${saves[@]}"; do
	for lang in "${languages[@]}"; do
		game=$tmp/$s-evwin-game-$lang.txt
		ours=$tmp/$s-evwin-p3vita-$lang.txt
		head -n 2 "$tmp/$s-evwin-$lang.err" | cut -c1-150
		if [ -s "$game" ] && cmp -s "$game" "$ours"; then
			echo "== $s ($lang): $(wc -l <"$game") lines, equal"
		else
			echo "== $s ($lang): different"
			python3 - "$game" "$ours" <<'PY'
import sys
game = open(sys.argv[1]).read().splitlines()
ours = open(sys.argv[2]).read().splitlines()
def show(t):
    if t in ('-', '!'):
        return t
    boxes = []
    for b in t.split('|'):
        x, y, w, text = b.split(',')
        boxes.append(f'({x},{y},{w}) {bytes.fromhex(text).decode("cp1252", "replace")!r}')
    return ' | '.join(boxes)
for g, p in list(zip(game, ours))[:400]:
    if g != p:
        f = g.split('\t')
        print(f'  {f[0]} a {f[1]} b {f[2]} {f[3]}: game {show(f[5])}, p3vita {show(p.split(chr(9))[5])}')
if len(game) != len(ours):
    print(f'  {len(game)} lines against {len(ours)}')
PY
			status=1
		fi
	done
done
exit $status
