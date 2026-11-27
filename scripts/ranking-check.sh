#!/bin/bash
# The end screen's ranking of p3vita (game_end.hpp) against the game's (0x4220D0 and 0x4220B0 in the emulator,
# tools/oracle/ranking_oracle.py), for each case of tools/oracle/ranking_cases.txt on each save's world.
#
# usage: scripts/ranking-check.sh [SAVES...]   (by default the 12 of missav/)
# Needs P3_EXE, P3_CPR, P3_SHIPS (as scripts/letters-check.sh); BUILD.
cd "$(dirname "$0")/.."
: "${P3_EXE:?missing P3_EXE (path of Patrician3.exe)}"
: "${P3_CPR:?missing P3_CPR (path of p2arch0_eng.cpr)}"
: "${P3_SHIPS:?missing P3_SHIPS (folder with navdata/ and scripts/)}"
tmp=${P3_TMP:-/tmp}
build=${BUILD:-build}
cases=${P3_RANKING_CASES:-tools/oracle/ranking_cases.txt}
saves=("$@")
[ ${#saves[@]} -eq 0 ] && saves=(1 2 3 4 5 6 7 tut0 tut1 tut2 tut3 tut4)
for s in "${saves[@]}"; do
	(
		raw=$tmp/$s.raw
		[ -f "$raw" ] || "$build/tools/p3save/p3save" "$P3_CPR" "missav/$s.pat" raw "$raw" >/dev/null
		python3 tools/oracle/ranking_oracle.py "$P3_EXE" "$raw" "$cases" "$tmp/$s-ranking-game.txt" --cpr "$P3_CPR" \
			--barcos "$P3_SHIPS" >/dev/null 2>"$tmp/$s-ranking.err"
		"$build/tools/p3save/p3save" "$P3_CPR" "missav/$s.pat" ranking "$cases" >"$tmp/$s-ranking-p3vita.txt" \
			2>>"$tmp/$s-ranking.err"
	) &
done
wait
status=0
for s in "${saves[@]}"; do
	game=$tmp/$s-ranking-game.txt
	ours=$tmp/$s-ranking-p3vita.txt
	head -n 3 "$tmp/$s-ranking.err" | cut -c1-150
	if [ -s "$game" ] && cmp -s "$game" "$ours"; then
		echo "== $s: $(wc -l <"$game") lines, equal"
	else
		echo "== $s: different"
		diff "$game" "$ours" | head -n 12
		status=1
	fi
done
exit $status
