# The mailbox: letters and notices (0x6DD730)

The game keeps every letter and notice it sends to the merchants in one
object, the mailbox at 0x6DD730. Each human merchant has a chain of letters
in it, and there is a second list, the **chronicle**, with the news sent to
everybody (merchant −2). The interface lists a merchant's letters, composes
the text of each one from its type and its 16 bytes, and shows the chronicle.
The simulation also reads the mailbox: event 0x16 doesn't repeat a notice
that is still there, the mission interpreter looks for its letters, and
several operations (from the interface) answer, mark or delete letters.

This document is the inventory of that subsystem (2026-11-03), taken from
the executable: the object and its methods, the 154 calls that send a
letter, the interface's texts, and the other channel of messages to the
player (0x548CA0). The tables at the end were generated with the scripts in
`re/emu/sesion5/mail/` (outside the repository; Windows Python with
capstone over `Patrician3.exe`, English GOG 1.1): `mail_calls.py 4d6530`
(each call's function, arguments and stores to the letter, with the stack
depth from a walk of the function's flow; `STARTS=41ade0,41ae60,5fe7e0`),
`gen_table.py`, `cases.py` (a switch's cases and the texts they use),
`gen_types.py`, `ticker_calls.py`, `who.py`, `cdis.py` and `e8scan.py`.

## 1. The object

| Address | Field | What |
|---|---|---|
| 0x6DD730 | [+0x0] u32 | the array of 16-byte entries (heap, with the MSVC count in front) |
| 0x6DD734 | [+0x4] u16 | head of the free list |
| 0x6DD736 | [+0x6] u16 | number of entries (the array's size) |
| 0x6DD738 | [+0x8] u16 | head of the chronicle (the letters sent to −2) |
| 0x6DD73A | [+0xA] u16 | read from the file from version 2 on, set to 0 by the reset; no other use found |

Each merchant's chain starts at the merchant's u16 [+0xA] and follows the
entries' [+0x6]; a link not below [+0x6] of the object ends it. New letters
go at the head (newest first). The free list follows [+0x6] too. When it is
empty, 0x4D6B40 grows the array by 200 entries: a new array of count + 200,
each old entry deep-copied (0x51AC00), the old array freed, and the 200 new
entries given type 0xFF and linked in order as the free list.

An entry:

| Offset | Size | What |
|---|---|---|
| +0x0 | u8 | day (from [0x6DE4A0], the date) |
| +0x1 | u8 | month ([0x6DE4A1]) \| 0x80 «unread» \| 0x40 (set by 0x4D7B10 only in network games) |
| +0x2 | u16 | year ([0x6DE4A2]) |
| +0x4 | u8 | type (0x00..0x85; 0xFF free; 0x86 and above are never stored) |
| +0x5 | u8 | by type: usually a town or a merchant |
| +0x6 | u16 | next entry |
| +0x8 | 8 bytes | the payload, by type |

The payload (0x51A890 size, 0x51AB20 copy, 0x51AAB0 release, 0x51A8D0 write,
0x51A9B0 read; the constructor 0x51A850 leaves day 0, month 0x80, year
0xFFFF, type and [+0x5] 0xFF and the payload 0):

- **Types 0x29, 0x47, 0x63 and 0x83**: [+0x8] a heap buffer, [+0xC] its
  size. The battle report (0x29), the election (0x47), the expedition (0x63)
  and the impounding (0x83) carry their text or table there.
- **Types 0x3C..0x40 and 0x71**: [+0x8] a 16-byte heap record whose u32
  [+0x0] is the size of the heap buffer at the letter's [+0xC]. For 0x71 the
  record's u32 [+0x4] is the tick until which the letter is kept, its u16
  [+0x8] and u8 [+0xA] identify it (0x4D7870), and the letter's [+0x5] is a
  town (0x4D7900). The mission interpreter writes these.
- **The others**: 8 bytes in the entry.

The copy (0x51AB20) copies the date, type and [+0x5] (not the link) and
allocates new buffers, so the sender keeps its own and frees them after
0x4D6530 (the battle report's six buffers, for example).

**In the savegame** (0x4D62B0 writes, 0x4D6350 reads; p3vita: `load_mail`
in `savegame.cpp`, `write_mail` in `savegame_write.cpp`): u32 0xAFFE0005
(the version in the low half), u16 count, u16 free head, u16 chronicle head,
u16 [+0xA] (version ≥ 2), then each entry: its first 8 bytes and the payload
(8 bytes and [+0xC] bytes of buffer; the 16-byte record and record[+0x0]
bytes of buffer; or 8 bytes). The reader allocates exactly `count` entries.
p3vita writes and reads the new letters as the game, buffers included
(checked: `scripts/write-after-days.sh` in the 12 saves and
`scripts/write-scenario.sh` with the expedition's report; docs/oracle.md).

## 2. Sending a letter: 0x4D6530

`0x4D6530(merchant, letter)` (thiscall on 0x6DD730, ret 8):

1. A type of 0x86 or more: nothing. A merchant not below the number of
   merchants ([0x6DE4AA], signed compare, so the negative codes pass):
   nothing.
2. The letter gets today's date: day, month | 0x80, year.
3. By `merchant`:
   - **−2**: the chronicle. Takes an entry from the free list (growing it if
     needed), copies the letter (0x51AB20) and puts it at the head of
     [+0x8]. No filter: it is always stored.
   - **−1**: 0x4D6680 for each merchant.
   - **−3**: 0x4D6680 for the owner ([+0x2C4]) of each office of the town in
     the letter's [+0x5] (the town's [+0x784] and the offices' [+0x2CA]).
     None of the 154 calls uses it.
   - **a merchant**: 0x4D6680.

`0x4D6680(merchant, letter)` stores it only if the merchant is **human**
([+0x8] == 0: in single player, only the player) and the player's settings
let it through. Each type has a class in the byte table 0x6C0198:

| Class | Window title (0x6A4570..0x6A4578) | Stored if | Kept (0x4D6780) |
|---|---|---|---|
| 0 | — | never | — |
| 1 | «Official writing: %s» | days[[+0x38]] > 0 | days[[+0x38]] |
| 2 | «Personal letter: %s» | type 0x46, or days[[+0x39]] > 0 | 0x46 forever; days[[+0x39]] |
| 3 | «Trading information: %s» | type 0x11, or days[[+0x3A]] > 0 | 0x11 seven days; days[[+0x3A]] |
| 4 | — | always | 0x0F and 0x10 seven days, 0x72 28 days, 0x71 until its record's tick, the others forever |

`days` is the table 0x6C0220: forever (0xFFFFFFFF), 40, 20, 10 and 5 days
(0x2800, 0x1400, 0xA00, 0x500 ticks), and 0 («don't receive»). The merchant's
bytes [+0x38], [+0x39] and [+0x3A] are the indices, set with operation 0x70.
Then 0x4D7B10 tells the interface (below), and the letter is copied into an
entry from the free list at the head of the merchant's chain.

0x4D7B10 does nothing without the town view (*0x6E51AC, so nothing in the
oracle). In a network game, for a human merchant who isn't the local
player, it only sets the bit 0x40 of the letter's month (the copy keeps it).
For the local player, when no battle window is open: the sound 0x1770
(0x443150 on 0x6CBDB8) if the merchant's [+0x26] has the bit of the class
(1, 2, 4 for the classes 1, 2, 3), and a line «Official writing: Naval
battle» (class format and title, the title of 0x3C..0x40 being the letter's
own buffer) to the interface (*0x6CBB40) if it has 8, 0x10 or 0x20.

**Only the human merchants' chains and the chronicle change.** A letter to a
merchant of the computer is dropped in 0x4D6680, so in the saves (one human
player) the simulation's letters only reach the player and the chronicle.
None of this changes the simulation by itself, apart from the mailbox and
the RNG of the senders (rand() calls that build the letters).

## 3. The other methods

| Address | What | Callers | p3vita |
|---|---|---|---|
| 0x4D61D0, 0x4D61F0 | static initializer and destructor of 0x6DD730 | CRT | — |
| 0x4D6230, 0x4D6240 | constructor, destructor | none | — |
| 0x4D6270 | size for the savegame | 0x549C81 | — |
| 0x4D62B0 | write | 0x549E9E | `write_mail` |
| 0x4D6350 | read | 0x54A135 | `load_mail` |
| 0x4D64B0 | reset: frees everything, no entries, chronicle 0xFFFF, every merchant's [+0xA] = 0xFFFF | 0x430981 (UI), 0x542494, 0x5434E8, 0x54A39C (new game, load) | — |
| 0x4D6530 | send | 154 calls (§5) | skipped |
| 0x4D6680 | filter and store for one merchant | 0x4D6530 | — |
| 0x4D6780 | remove a merchant's old letters (kept time by class, above) | 0x47C54D (UI), 0x4DDA6E (event 0x03), 0x4F5EAE (operation 0x65), 0x536B36 (operation 0x71), 0x54737B (real-time loop) | `events_towns.cpp` (with a game bug fixed behind `fix_game_bugs`) |
| 0x4D6930 | copy an entry into a 0x14-byte view | none | — |
| 0x4D69D0 | mark a letter read (clear 0x80 of [+0x1]) if it is in the merchant's chain (at most `count` steps; nothing for a negative merchant) | operation 0x6E (0x536AD4) | `mark_letter_read` |
| 0x4D6A50 | delete a letter (merchant ≥ 0: from its chain; negative: from the chronicle): unlinked, put at the head of the free list, released (0x51AAB0) | event 0x13 (0x4E7A14: 0x4E7B6C, 0x4E7B80), operation 0x6F (0x536AEE), operation 0x75 (0x53ECB0: 0x53ED5E, 0x53EDDA) | `delete_letter` |
| 0x4D6AF0 | a merchant's letter settings: 8 bytes to [+0x38..+0x3F] and [+0x26] | operation 0x70 (0x536B0F) | — |
| 0x4D6B40 | grow by 200 | 0x4D6530, 0x4D6680, 0x4D7140, 0x4D73F0 | — |
| 0x4D6C50 → 0x4D6C90 | the player answers a letter (a button of the letter window, pushed at 0x486550): by type, queues operation 0x75, 0x72, 0x60, 0x74, 0x8C or 0x77 (§4, «The buttons») | interface | `letter_answer` (`letter_window.hpp`) |
| 0x4D6FD0 | clear the marks of a merchant's letters 0x21 ([+0xE]) and 0x22 ([+0xF]) | operation 0x60 (0x53DA90) | `fn_4d6fd0` |
| 0x4D7030 | remove the 0x45 letters and mark the 0x46 ones that match two u16 | mission interpreter (0x4EE252) | — |
| 0x4D7140, 0x4D7200, 0x4D73F0 | add a 0x44 letter, find one, add a 0x45/0x46 letter | none (dead code) | — |
| 0x4D7340 | remove the 0x44 letter matching [+0x5] and [+0x8] and return its [+0xC] | operation 0x54 (0x53CA30) | `remove_letter_44` |
| 0x4D74C0 | pay for a 0x45/0x46 letter: the merchant's money [+0x0] − amount, the letter becomes 0x46, gets the bits in [+0xA], today's date and unread, and moves to the head | operation 0x55 (0x536141) | `pay_map_letter` |
| 0x4D75D0 | pick a merchant's 0x45/0x46 letter (with rand) | 0x526B40, from the interface (0x5CC942, 0x5CF2EF, 0x5D5C3B) | — |
| 0x4D7720 | whether a chain has a 0x45/0x46 letter | mission interpreter (0x4EF769) | — |
| 0x4D7770 | whether a convoy is still the object of a 0x54 letter | mission interpreter (0x4F06AC) | — |
| 0x4D7870 | remove the 0x71 letter matching its record's [+0x8] and [+0xA] (no limit of steps) | operation 0x76 (0x53EDF0) | `remove_letter_71` |
| 0x4D7900 | the 0x71 letter for a town still valid (its record's [+0x4] after today) | mission interpreter (0x4F19E0), operation 0x52 (0x53C2C0), the interface (0x5A7xxx, 17 calls) | — |
| 0x4D7960 | repair the chains: a letter reached twice is cut off (0xFFFF), the chronicle and the free list too | operation 0x71 (0x536B28) | — |
| 0x4D7AC0 | whether a chain has a 0x5F letter with [+0xA] equal to a rank | 0x4F7559 (0x4F7510) | named in `merchants.cpp` |
| 0x4D7B10 | the new-letter notification (above) | 0x4D6680 | `SaveGame::new_player_letters`, `take_new_letters`; the line in the viewer (`letter_notice`) |
| 0x4D7D50 | the player's unread letters with bit 0x40 (network) to the interface | 0x548C6E | — (interface) |

The simulation also reads the entries directly: event 0x16 (0x4E849D, the
0x21/0x22 notices of the player: `events_big.cpp`, without the mailbox it
fires early), event 0x13 (0x4E7A48, 0x4E7ABF), the mission interpreter
(0x4F19E5..0x4F20C1), operations 0x8C (0x5369FD), 0x52 (0x53C708), 0x72
(0x53EBD1..0x53EC7E), 0x75 and 0x76 (0x53ED0C..0x53EEF1), 0x8F (0x54017F)
and 0xB8 (0x543115: the free list's head goes into the network checksum,
operation 0xBC), and 0x526BB9. The interface: 0x4135C0,
0x47C57E..0x47FC24, 0x4869BB, 0x5A7110..0x5A7C99, 0x5CED8D, 0x5D8120.

## 4. The interface's texts

- **The list** (0x47C520 fills it, 0x47D570 draws it): the window has four
  tabs ([+0xD4], their names the table 0x6B2DD8: 0 «Public news», the
  chronicle; 1..3 «Official letters», «Personal letters», «Trade
  information»; the Spanish exe repeats tab 1's name for tab 0). 0x47C520
  first removes the local player's old letters (0x4D6780), then makes a
  0x14-byte row for each letter of his chain whose class (0x6C0198) is the
  tab's, in the chain's order: u16 entry, type, [+0x5], unread (the month's
  bit 0x80), and the date «DD.MM.YYYY». Each row shows the town name (table
  0x6DDA00 by [+0x5], the index-as-number bug), the date and the title
  (pointer table 0x6A52D0 by type, 0x86 entries; for 0x3C..0x40, the first
  string of the letter's buffer [+0xC]); unread rows in another colour
  (black, the read ones brown); a type from 0x86 on is not drawn.
- **The text box** (0x462540, the codes of every text the game lays out):
  `\l`, `\r`, `\c` set the alignment (1 left, 2 right, 3 centre) from there
  on, kept across lines; `\fN_` a font (atoi); `\d` followed by a capital
  letter draws that letter as a drop cap (from the pictures 0x6CC3D4) and
  indents the first lines; `\t`, `\C`, `\L`, `\B`, `\h` are pictures in the
  line (`\tN_` by its TEX number of textures.ini, `\hN_` a texture made for
  the letter; `\C` the coin, `\B` a barrel, `\L` a load: the pictures
  *0x6CC37C, *0x6CC380, *0x6CC384, which 0x42ED9E loads from TEX16014,
  TEX16030 and TEX16031); `_` marks where a word may be split (a '-' at the
  end of the line, otherwise taken out). p3vita: `letter_paragraphs`
  (`letters.hpp`) and `clean_game_text` (`game_texts.hpp`: the signs and the
  pictures by number as bytes, 2026-11-12), the viewer's `wrap_letter` and
  its `TextRenderer`, which draws them with the game's pictures; the drop
  caps are still plain letters.
- **A letter** (0x47F3B0, called from 0x47CD46, 0x47DD29, 0x486AD0): a
  switch on the type at 0x47F5EA (table 0x48664C, types 0..0x85; 0x4865E5
  is the default, no text) composes the body from text pointers of the exe
  (templates with printf slots and the game's own codes: `\c` centre, `\l`
  rule, `\d` paragraph, `\f1_` font, `\C` the currency sign, `\B` a bale...)
  and the letter's fields. About 28 KB of code. Classes 0 and 3 start with
  another font byte. Its per-type case and longest text are in appendix B.
- **The buttons** (2026-11-12; p3vita: `letter_window.hpp`): as it writes a letter, the composer fills the
  struct it hands the text window (0x41D9B0 on *0x6CBB10): +0x0 the text, +0x4 «official» (class 1), u16 +0x6
  the buttons' count, +0x8 a new[]ed array of their labels, +0xC a merchant, +0x18 the callback 0x4D6C50 and
  +0x1C the entry; the letter window's [+0xB0] gets the buttons' deadline. Pressing a button calls 0x4D6C50
  with the entry, which passes 0x4D6C90 the button's index ([*0x6CBB10 + 0x5A4] − [0x66BDC0]). The letters
  with buttons: 0x1E «Memo» («Take back», 0x6B503C) and 0x1F «Offer» («Accept offer», «Reject offer») always;
  0x21 «Suitor» («Accept offer», 0x6B52A0) while the tick is before the day [+0xE] of the letter's year;
  0x22 «Proposal» (the same label) while the tick is before the letter's day (0x672D78 by the month, + its
  day 1..31, so a day later than its date) + [+0xF] days; 0x3D..0x3F (the missions') the record's [+0xB]
  labels, the strings after the title and the text in the buffer, while the tick is before the record's
  [+0x4]; 0x64 «Prince» («Accept», 0x6A9A04) unless its [+0xF] is 0xFE, while the tick's day isn't past the
  letter's day + 13; 0x79 («impound», «release», 0x6AEBFC, 0x6AEC00) while its event [+0xA] is the loan to
  decide (an event 0x01 without [+0x12], the debtor a townsman, the creditor a merchant); with any other event
  of the queue there, the composer queues 0x77 {0xFFFF, the entry, 1} itself (0x485D7F). 0x4D6C90 queues, by
  the type: 0x75 {[+0x8], u16 [+0xC], u16 [+0xE], the answer} (0x1E only with the first button, its answer
  −1), 0x72 {u16 [+0xC], u16 the entry, three u16 rand(), u8 rand() % towns, the player, [+0x5], [+0x8],
  [+0xA], in time} (0x21), 0x60 (0x22: four rand()), 0x74 {u16 the record's [+0x8], its [+0xA], the answer,
  the entry} (0x3C..0x3F), 0x8C {[+0x5], the player, [+0xF], the entry} (0x64), 0x77 {u16 [+0xA], the entry,
  the answer} (0x79). Checked: the scenario `letter_answers` runs the game's 0x4D6C90 in the emulator and
  compares its operation and its rand() with p3vita's ([../oracle.md](../oracle.md)); the buttons' rules, ctest
  `letter_window`.
- **The chronicle** (0x47DD40 on the letter window 0x6CC960, called from
  the main panel's button 0x424504): one buffer of 0x100 + 0x100 bytes per
  news, «\c\f2_» and the title with today's date (0x6C11D0 with the month
  names 0x6C0D04) and «\n\l»; then the −2 list from [+0x8]: when a news's
  date (day, month & 0x1F, year) is not the last header's, «\n\n» (not
  before the first) and «\c\f3_» with the date «%u. %u. %u» (0x6B9C90);
  then «\n\n\l\f0_», the news's line and the ornament
  «\n\n\c\t16063_» (a picture); a space and a 0 at the end, and the text
  window (0x41D9B0 on *0x6CBB10) shows it. The line: a switch at 0x47DFF1
  (index 0x47F320, table 0x47F2C8, types 6..0x7B; the others and 0x47E4C0, an
  empty line). 21 cases (0x06, 0x0B, 0x0C, 0x0D, 0x0E, 0x1C, 0x23, 0x2A, 0x35,
  0x36, 0x38, 0x39, 0x3A, 0x53, 0x55..0x59, 0x6F, 0x7B) sprintf into one local
  buffer and the common end (0x47E4C5) appends it; some append text directly
  first (0x35, 0x39, 0x3A, 0x6F, 0x7B), and some leave the buffer as it was
  when the merchant is past the merchants (0x06, 0x0E, 0x1C: the previous
  sprintf, the date's or the last news's, comes again). The merchants' names
  come from 0x4F6420 (which sets the bit 0x80 of [+0x1C] by [+0x1A]) and
  0x4F6450, except 0x1C's, from the pointers they leave in [+0xE8] and
  [+0xE4]. The titles are 0x6A0608 by rank + [+0x1A]·8 (men in the second
  half), the adjectives 0x69EE48 and 0x69EF2C, the articles 0x6C0EF8 (and
  0x6C0ED8, lowercase, for 0x56). The Spanish exe (0x47DDE0) has the same
  code but three cases: 0x06 passes the town before the title, 0x38 the days
  before the town, 0x56 the capitalized articles. p3vita: `compose_chronicle`,
  `chronicle_viewed`; checked with `chronicle_oracle.py` (docs/oracle.md,
  «The mailbox window»). The types that only go to −2 (class 4 news) have no
  letter text and are only read here.
- **The letters with a picture**, 0x46 (a map's pieces, from the mission
  interpreter) and 0x6E (a pirate nest to destroy, from 0x4EBF54): the
  composer's cases (0x4826C3, 0x484D7A; Spanish 0x4827AE, 0x484E65) free the
  window's last picture ([+0xB8], 0x4BB490), keep the new one there and write
  only «\n\n\c\h%u_» (0x6B9D1C, 0x6B9D84) with its number: the handle of a
  texture of the graphics library (sgl, `ddraw_Dll.dll`; the exe calls it
  through the table at 0x6DA820 + 0x88.., each slot named by the record
  before its name, «sgl_SetRenderDest»...). 0x51AC60 (Spanish 0x51B110),
  thiscall on the letter, makes it:
  - the parchment TEX21004 (`images/Expedition/gefärbte_Karte.tga`, 100 ×
    100, 32 bits with alpha 115..225) gives the piece's size W × H; a new
    memory texture of 3W × 3H (`sgl_CreateMemoryTexture(w, h, 3)`: 32 bits,
    flags 3 | 0x40, so blend mode 1);
  - the sea map's texture (the sea map window *0x6CBDD8 + 0xBC: TEX16036,
    `images/Vollansichtskarte.bmp`, 8 bits) copied into it through a sepia
    palette: for each entry (B, G, R, A) s = (B + G + R) / 3, c = s >> 1, B =
    t(c), G = t(s), R = t(c + s), A kept, with t(x) = x + ((x >> 1) & 0x3F)
    from 0x80 on, x − ((0x80 − x) >> 1) below, kept in 0..255; the window
    centred on u16 [+0xC], [+0xE] (the place, in the map's pixels), moved
    inside x 0x44..0x91C, y 0x42..0x6C7 (signed: x0 below 0x44 goes to 0x44,
    else x0 + 3W past 0x91C goes to 0x91C − 3W; y the same), the place kept;
  - with the clipping off (`sgl_Set2dClippingMode(0)`) and the constant
    colour 0xFFFFFFFF (`sgl_SetConstantColor`), the parchment drawn
    (`sgl_DrawBitmapRect(sx, sy, dx, dy, w, h)`) over each piece of 3 × 3
    whose bit (3·row + column) is in u16 [+0xA];
  - the cross, TEX30033's frame 7 (`images/Animationen_Seekarte/KreuzTP.bmp`,
    18 × 18 at (126, 0), colour key 0xff000000: black not drawn), centred on
    the place (falls back to odd locals if the texture has no frame 7);
  - the pieces not in [+0xA] cleared to 0 (transparent; a cross there goes
    with them), the state restored and the texture returned.
  The pirate nest's letter has [+0xA] = 0xFFFF (all nine) and the place of
  a town's arrival point. How the library draws (read in `ddraw_Dll.dll`):
  `sgl_DrawBitmapRect` calls the destination texture's method +0x3C
  (0x5014740 → 0x5014050), which picks a blitter in the ASSEG section by the
  source's blend mode [+0x37], its flags [+0x34] and the constant colour; a
  texture with flags & 3 = 3 (or 0x8000) and the colour 0xFFFFFFFF takes mode
  4, an alpha blend; flags & 7 = 7 (a colour key) mode 1, a copy of the
  pixels other than the key (the load sets the alpha of the others to 0xFF,
  0x5013250). At start the library patches its blitters for MMX (0x508D1E1:
  bit 0x800000 of the CPU's features) and SSE (0x2000000): the alpha blend
  is then 0x508DDC9 / 0x508DEBA, per channel s' = s · c >> 8 (c the constant
  colour's channel), d + (s' − d) · a' >> 8 (arithmetic) with a' the
  source's s' alpha, the alpha blended too (the plain code, 0x508D890, gives
  d·(255 − a') >> 8 + a'·s >> 8 and alpha 0xFF). The picture's own flags
  (3 | 0x40) give mode 4 too when the window draws it under the colour
  0xFFFFFFFF, so the cleared pieces don't show (the text box's drawing of
  `\h` wasn't followed to the call). Not read either: what the library
  leaves in a BMP palette's fourth byte (the file's is 0); p3vita takes 0xFF.
- **New letter**: 0x4D7B10, above: «Official writing: %s», «Personal letter:
  %s», «Trading information: %s» (0x6A4570..0x6A4578) with the title, as the
  list's (0x3C..0x40: the letter's buffer).
- **What showing a letter changes**: the composer's cases that write into
  the save (the loan dates of 0x12 and 0x26; 0x4F6420's bit in 0x21/0x22:
  `letter_viewed`), and the chronicle's 0x4F6420 (`chronicle_viewed`); the
  window queues 0x6E for the letter shown. The composer's common end: the
  sprintf case appends its local buffer (0x48651F), the cases that wrote
  into the text directly end at 0x486513, and the length is ready at
  0x486518..0x48654B (the oracle's DONE).

For p3vita's viewer, these templates have to be read from the exe of the
installation (`GameTexts`), each with its slot in the English and Spanish
exes, as was done for the boarding messages (`docs/oracle.md`, «A battle of
the player's ship»).

## 5. The calls to 0x4D6530

154 calls in 84 functions (all of them `call` rel32 in `.text`; checked
against the raw bytes). 152 are reached from the simulation (advance_time,
the operations' executor, the battles' methods); 2 are in the developers' debug
window CDebugWnd, which the game never opens (its menu's «Schatzkarte», 0x41B0E0, and
«Werberbrief», 0x41B420: letters 0x45 and 0x21 to the local player, built with rand(); roadmap,
section 3).

- **97** are in functions p3vita has rewritten (`fn_XXXXXX`), which skipped
  the letter when this inventory was made (comments «A letter (0x4D6530): not
  rewritten» or «no se traduce»). All are connected now (the 0x6A of
  0x633DB0, sent only from the battle in a town, since 2026-11-07).
- **10** were in functions p3vita named but skipped whole: the mission
  interpreter 0x4ECF64 (5, three with a letter built by the script), the
  alderman's notification 0x5299F0 (2), the convoy's automatic route
  0x503230, the sinking message 0x519D90 and 0x4F3AF0. 0x5299F0 and
  0x519D90 are rewritten and connected now (2026-11-03, 2026-11-04).
- On 2026-11-04, **99** of the 154 are connected (appendix A, «Connected»); on 2026-11-11, **112**: since
  then the town battle's four (three in 0x5FE7E0 and the 0x6A of 0x633DB0), the player's actions' 0x02, 0x04 and 0x14, the dividends
  of event 0x18 (three), the new game's 0x0E and the trade routes' reports 0x5035CD and 0x4D55F9. On
  2026-11-12, **117**: the letters' buttons' 0x2B (operation 0x72), 0x22 (event 0x17), 0x64 and 0x65 (0x8B,
  0x8C) and 0x83 (0x77); then **119**: the offers' 0x1E and 0x1F (operation 0x5F, `town_tick/offers.cpp`); then
  **132**: the traveller's 0x17 (operation 0x53) and 0x18 (event 0x10), the burglar's 0x74, 0x16, 0x20, 0x15 (event
  0x0F; `town_tick/tavern.cpp`), the cart convoys' 0x67 (twice), 0x68, 0x69, 0x66 (event 0x0C,
  `town_tick/land_transport.cpp`) and the Hanse day's 0x78 of the operation 0x4A (`events_rare.cpp`). On
  2026-11-13, **139**: the town hall's order 0x1A (operation 0x3D) with the event 0x11's 0x5B and 0x5A
  (`town_tick/town_hall.cpp`), the home town's move 0x0E (0x3E), the siege's 0x38 and 0x37 of 0x8F (which nobody was
  found to queue) and 0x38 of 0x90 (`town_tick/sieges.cpp`). The 15 left: the mission interpreter and the event 0x09
  it creates (9), the diet's 0x4F3AF0 (1), the event 0x28 that nobody creates (3) and the debug window CDebugWnd
  (2). On 2026-11-20, **148** (the mission interpreter's and the event 0x09's); on 2026-11-21, **149**: the pirate
  hunt's final letter 0x3D (0x4F3AF0, `town_tick/diet.cpp`); on 2026-11-28, **151**: the debug window CDebugWnd's
  two (`debug_cheats.cpp`, the viewer's hidden debug window). The 3 left: the event 0x28 that nobody creates.
- **47** are in events and operations p3vita doesn't have yet. Events 0x09,
  0x0C, 0x0F, 0x10, 0x11, 0x17, 0x18 and 0x28 are created only by player
  actions (operations from the interface) or by the mission interpreter;
  operations 0x03, 0x06, 0x2F, 0x3D, 0x3E, 0x4A, 0x53, 0x5F, 0x72, 0x77,
  0x8B, 0x8C, 0x8F and 0x90 are player actions; plus the town battle
  (0x5FE7E0, 3: connected on 2026-11-07, `battle/town_end.cpp`), a new game
  (0x530470) and a trade route that ends (0x4D5200).

Appendix A lists them. «To» is the first argument: one merchant (a register), −1
(each merchant: in practice the human ones) or −2 (the chronicle). The type
was taken from the store to the letter's [+0x4] on the stack; the ones the
script could not resolve were read by hand (Note).

## 6. Messages to the player: 0x548CA0

The other channel. `0x548CA0(merchant, a, b, c, kind, e)` (thiscall on the
real-time object 0x6DF2F0, ret 0x18) only acts for the local player
([+0x924], the merchant's low 16 bits compared). While [+0x928] is set (the
game isn't running yet: a load, a start; 0 during a game) it keeps up to 8
calls in [+0x948] (10 bytes each, one per merchant: a second call for the
same merchant is dropped; nothing with a = 1) and 0x549094 sends them again
later. Otherwise it composes the **ticker** line with 0x5483D0(kind, e) and,
with a ≠ 0xFF and [+0x92C] = 1, moves the town view to the ship or the town
(0x548860 with a, b, c). Only `kind` and `e` make the text. It changes
nothing of the simulation: only the real-time object's fields and the
interface.

**0x5483D0** (index 0x548834, table 0x5487E8, 19 cases; Spanish 0x5488A0,
the same code 0x4D0 further on) formats a CString (0x64DF80) and hands it to
the interface (0x42B4C0 on *0x6CBB40, at 0x5487BA):

| Kinds | Line |
|---|---|
| 0x00 | «The %s's captain interrupts his trade journey.» with ship e's name; past the ships the text «%s interrupts trade journey.» as it is |
| 0x01, 0x0D, 0x15, 0x1B, 0x1C, 0x20, 0x21 | 0x6B28A8[kind] with town e (0x6DDA00 by e: the index-as-number bug) |
| 0x03 | ship e docked ([+0x39] a town): «%s %s has docked in %s.» with «the convoy», its name, the town; at sea «Convoy %s reaches its destination.» |
| 0x04 | «Convoy %s returns from an expedition.» (past the ships, a buffer of the real-time object, 0x6DFC8A) |
| 0x05 | ship e with a town in [+0x38]: «%s %s has docked in %s.» with «The snaikka»... by its type, its name, that town |
| 0x06, 0x07, 0x0A | 0x6B28A8[kind] with the town of ship e ([+0x39]): launch, repairs, improvements |
| 0x08, 0x0B, 0x0E | ship e's name: «The %s has reached its destination.», «... is being attacked.», «... is attacking.» |
| 0x16 | «Your ship %s has sunk.» with name e of the ship names' lists (0x512B20) |
| 0x1D | «On an expedition one of your ships has sunk.» (e < 2), or «%u of your ships have been sunk whilst on expedition.» |
| 0x22..0x25, 0x28 | a trade route's (0x6B04F4 by 6, 7, 8, 10, 11) with ship e's name |
| 0x29 | «Your land transport from %s has reached %s.» with the towns e & 0xFF and e >> 8 (each % the towns) |
| 0x2A | «The Hanseatic League is blockading %s» only while [+0x928] is set: during a game, **never** (a game bug: the test is the wrong way round) |
| 0x09, 0x0C, 0x10, 0x12, 0x19 | 0x6B28A8[kind] as it is: «It's your Birthday today!...», «The predetermined playing time has elapsed.», «Increase in social standing», «A message has been received.», «Starvation in your hometown» |
| 0x02, 0x0F, 0x11, 0x13, 0x14, 0x17, 0x18, 0x1A, 0x1E, 0x1F, 0x26, 0x27 | nothing (the plague, the fire, a wedding, a feast...: their windows tell them) |

The 60 calls (the kind is the fifth argument; `re/emu/sesion5/mail/s5/ticker_calls.txt`):
47 in functions p3vita has. The ones with a line are connected (2026-11-04):
docking 0x519D72 (5), the end of a voyage at sea 0x5170D1 (8), a ship sunk
0x506D78 (0x16), a convoy docked 0x50777C and the three of 0x502110 (3), a
trade route interrupted 0x507283 (0x22), the expedition's return 0x502D20
(0x1D) and 0x502E63 (4), the shipyard's launch 0x508514 (6) and repairs
0x508BC5 (7 or 0xA by the ship's state), the battle's setup 0x6056F7 (0xE)
and 0x60572E (0xB), the Hanse days 0x4DBD14 and 0x4DC2E8 (0xD), the auction
0x4E2F5C (1), the diet's blockade 0x4E0DB4 and 0x4E0D86 (0x2A; in a network
game the latter always to merchant 0: a game bug), the end of the game (0xC,
9 calls of 0x4E4A44), a merchant's task 0x4E5D6A (0x1B) and 0x4E62A3 (0x1C),
the town council 0x4E9B90 (0x20), the Hanse leader 0x4EA7A5 (0x21), the
impounding 0x4F6833 (0x15, two paths), the famine 0x527F9E (0x19) and the
promotion 0x4F831A (0x10: only while the event videos' window *0x6CC7E8
exists, which in a game is always; the oracle makes it since 2026-11-28). The auction's announcement
has two ways: with [0x6DFC1C] = 1 the line of 0x548CA0; otherwise the game
writes «An auction begins in %s tomorrow.» (0x6C34CC) to its interface
itself. Without a line, not connected: 0x4DC03C, 0x4E25A0, 0x4E811C,
0x4E93DC, 0x4E99E2, 0x4EB34B/7EC/8C6, 0x4EC53C, 0x5291C4, 0x531A43, 0x52D256.
Left with their functions: 0x518860 (3, the automatic routes), 0x503230 and
0x4D5200 (routes), 0x508E69 (the convoys' repairs), 0x5FBFE0 (2, the battle
in a town), 0x4E3EC2 (the land transport), 0x4E7C3D, and the mission
interpreter's 0x4ED0C6, 0x4EDEDA.

### The event videos' window: 0x469AF0

Beside its letters and ticker lines, an event opens for the local player the
window of the event videos (*0x6CC7E8, made by the interface at the start:
0x469380 says whether it can open now, 0x469AF0 shows or queues it): u32 the
code (0..0x25, the video `Name%i` and the closing picture `Schluss%i` of
`scripts/animation.ini` [Video]), u16 a, u16 b and two strings (the world's
calls pass empty ones: bytes of the .bss). With the videos off (the settings'
[+0x26]) the codes but 0x0F, 0x10, 0x19, 0x1A and 0x25 become a news line
with the game's text (the jump table 0x46AB50, then 0x42B4C0). The 25 calls:

| Call | Code, a, b | When |
|-|-|-|
| 0x4F839B | the new rank − 1, the merchant, his home town | a human merchant promoted (to rank < 6), to the local player (or anybody with the settings' [+0xD] at 0) |
| 0x529232 | 5, the mayor, the town | the local player elected mayor |
| 0x4DC097, 0x4DC0ED | 0x25 (the local player) or 6, the Alderman, his town | a human elected Alderman; with 0x25 also 0x5499F0 (LastWon.eld) |
| 0x4DC372 | 0x1E, the Hanse's town, 0 | the Hanse day with a human voting |
| 0x4EC5A7 | 0x1F + the type, the type, the letter 0x6F's [+0xE] << 8 \| [+0xF] | the local player's Hanse task done |
| 0x4EB3A8, 0x4EB853, 0x4EB92F | 0x24, the player, 0 (expired) or 1 (the pirate ship's, the lair's) | the local player's Hanse task failed |
| 0x4E4EDD, 0x4E55DD | 0x0F (the winner is the local player: b 0) or 0x10 (b the goal), the winner (the merchants' count for nobody) | the game's end (event 0x0E) |
| 0x4EE301 | 0x19 (the player) or 0x1A (the merchants' count) | the campaign's end (the interpreter's 0xEF) |
| 0x4F0EF0, 0x4ED11B | 0x16 (a history event: title and text), 0x1D (treasure: the merchant) | the mission interpreter's 0x37 and 0xE8 |
| 0x4E2605 | 9, the town, the merchant | a human's feast with two wares or more and [+0x10], to the local player (anybody in a network game) |
| 0x4E819D | 0xE, the groom, the event's [+0x10] << 8 \| [+0x11] | a wedding of the local player, or in a town where he has an office |
| 0x4E9432 | 0x12, the town, 0 | the plague in the local player's home town (its first turn) |
| 0x4E9A38 | 0x13, the town, 0 | a fire in the local player's home town (its first turn) |
| 0x527FFC | 0x11, the town, 0 | the famine in the local player's home town |
| 0x50860C | 0xA + the ship's type, the town, the ship | a ship of the local player launched |
| 0x52D2C8 | 0x18 (the object's [+0x5] is 2) or 8, the owner, 0 | a world object found by a human (to the local player; anybody in a network game) |
| 0x531A96 | 7, the owner, 0 | the first expedition at the new world (to the local player, whoever it is) |
| 0x4E0E0E | 0x17, the town, 0 | the diet's blockade (event 0x24 in phase 1) |
| 0x60EBA7 | 0x14, the battle's [+0x1E91], 0 | a pirate beat a merchant who isn't the local player (the news 0x2A) |
| 0x629D36 | 0x15, the town, 0 | a siege of the local player's home town, or of the town he is the mayor of |

In p3vita `open_event_window` (mail.hpp) keeps them in
`SaveGame::event_windows` (the last 32) for the viewer; the oracle records
the game's (region EW) and tick_probe compares them. The news line of a code
(the videos off): `compose_event_news` (letters.hpp), checked by
`scripts/event-news-check.sh`. With the videos off the line is written during
the event, which touches the world: the wedding's and the treasure's 0x4F6420
marks another merchant's first name (bit 0x80 of [+0x1C]), and in a game of
one player the operation 0xC8 is queued; `open_event_window` does both.

## 7. In p3vita

- `src/p3data/mail.hpp`, `mail.cpp`: `send_letter` (0x4D6530 with 0x4D6680),
  the growth (0x4D6B40), the copy (0x51AB20) and `release_letter` (0x51AAB0),
  `letter_class` (0x6C0198) and `letter_keep` (0x6C0220). A sender builds a
  `Letter` (the 16 bytes as 0x51A850 leaves them, plus its buffer or
  record) and calls `send_letter`. p3vita keeps 0 where the game keeps
  pointers ([+0x8]; [+0xC] of a record) and the buffers and records apart:
  `SaveGame::mail_buffers` and `SaveGame::mail_records`, as long as
  `SaveGame::mail`. 0x4D6780 (`events_towns.cpp`) releases with
  `release_letter`. 0x4D7B10 (the interface's notice) leaves the entries of
  the local player's new letters in `SaveGame::new_player_letters` (not
  saved; `take_new_letters`). Reading and deleting: `mark_letter_read`
  (0x4D69D0) and `delete_letter` (0x4D6A50), operations 0x6E and 0x6F of
  `run_operation`; `expire_letters` (0x4D6780) for the window.
- The ticker lines (§6): `send_ticker` (0x548CA0 for the local player: the
  kind and its argument, 0 for a fixed text; nothing for the kinds without a
  line) into `SaveGame::player_ticker`, `send_ticker_text` (the game's own
  line of the auction) and `send_ticker_interface` (the promotion's, which
  needs the interface) for the lines the oracle can't see; `take_ticker` for
  the viewer, and `compose_ticker` (letters.hpp, 0x5483D0) for the text.
  tick_probe compares the queue with the oracle's region `TK`.
- The viewer's mailbox (`src/app/main.cpp`, `MailUi`): the window's four
  tabs, the list of `letter_rows`/`letter_row`, the letter of
  `compose_letter` (with `letter_viewed`) or the chronicle of
  `compose_chronicle` (with `chronicle_viewed`) laid out from
  `letter_paragraphs`; picking a letter queues 0x6E, Square 0x6F, as the
  game's window. The new letter's line, `letter_notice`.
- The letters with a picture (§4): `compose_letter` writes the number
  `kLetterMapPicture` (letters.hpp) where the game writes its texture's
  handle; `letter_map_picture` (`letter_picture.hpp`) is 0x51AC60 on RGBA
  images (the game's sepia, window, MMX alpha blend, cross and cleared
  pieces), and the viewer draws it at the line of `\h` (`made_picture`).
  From the archive it reads only the window's rows of the sea map (an 8-bit
  BMP: `parse_bmp8`, `decode_bmp8`, `CprArchive::read_range`), not the whole
  4.3 MB. `p3save CPR SAVE letter-picture ENTRY OUT.png` writes it.
- The oracle runs 0x4D6530 only from the connected calls (`MAIL_CALLS` in
  `tools/oracle/town_oracle.py`) and records the buffers as region `LB`
  ([oracle.md](../oracle.md), «The mailbox: sending letters»); scenarios in
  `tools/oracle/retouch_mail.py`; `tests/mail_test.cpp`.
- Connected so far: the merchant's tick 0x4F7BB0 (`merchants.cpp`): 0x0F,
  0x10, 0x11 (the week's accounts, to a human merchant: the home town in
  [+0x5], two u32 amounts in [+0x8] and [+0xC]) and 0x06 (a promotion in the
  home town, to the chronicle: [+0x5] the town, u16 [+0x8] the old rank,
  [+0xA] the new one, [+0xC] the merchant, [+0xE] his title, 0x4F9430).
- The merchant's rank (`merchants.cpp`): 0x5E and 0x5F (0x4F7510; not if
  his chain has a 0x5F of that rank, `has_rank_letter`), 0x6D (the
  candidacy) and 0x82 (rights in another town) of 0x4F75F0; a merchant's
  task, event 0x05 (`events_big.cpp`, 0x4E5B84: 0x19 or 0x0A at the start
  by the kind, 0x4A failed, 0x4B the result: the pay / 500, the ware and
  loads, or the punishment's town and days), and 0x21 of event 0x16.
- The towns and convoys: 0x00 (a ship launched: [+0x5] the town, u16
  [+0x8] the ship, [+0xA] its type), 0x03 (works done: the town's [+0x2C0],
  u16 the record's type and the record, to its owner; nobody when the
  record was freed or given to the town), 0x60 (an office ready), 0x35 (a
  famine, to the chronicle), 0x81 (the hulk, to each merchant), 0x0C (the
  guild, to the chronicle: the merchant, his title and rank), 0x2F (a
  town wall's bill: the payer's and the mayor's names, the sum), 0x32 and
  0x31 (a convoy's fees at its destination: the fee or the total, the
  guide's [+0x15E], the leader's rank and names).
- The sea battles (`battle/`):
  - 0x60D299 (`battle_end.cpp`): the report, a letter 0x29 to each side of
    the computer: [+0x5] the merchant's home town, the buffer the text of
    its team (the result, «Own ships:» and the team's lines, «Captured
    ships:» and the other team's ships it took, «Enemy ships:» and the
    other team's lines; each line «type name: hull%» with «, captured»,
    «, fled», «, plundered» or «sunk»), without the final 0. A pirate's win
    (its guide with a captain) makes the news 0x2A in the chronicle with the
    loser: [+0x5] home town, [+0x8] [+0x1A], [+0x9] title, [+0xA] rank at
    home, [+0xB] [+0x1C], [+0xC] [+0x1D], [+0xD] and [+0xE] the battle's
    [+0x1E90] and [+0x1E91], [+0xF] the ships lost (0xFF: none, but some
    boarded). Then 0x72 to each side's merchant (not a pirate) about the
    other side: u16 [+0x8] its merchant, [+0xA] sunk, [+0xC] taken, [+0xE]
    plundered.
  - 0x50BFD0 (`battle_end.cpp`, `Sailing::pirate_letters`), 0x60C1C9 and
    operation 0x91 (`capture.cpp`), 0x514D40 (`pirate_objects.cpp`) and
    0x61F96F (`ship_step.cpp`, `Sailing::sunk_pirate_news`): 0x54 to the
    merchant who sank or took a pirate's captain (u16 [+0x8] the captain's
    names, [+0xA] the captain, [+0xC] the ship), the news 0x2A of the same
    layout as above with the captain's names in [+0xD], [+0xE], and the
    share of a plunder 0x30 (the captain's names, the plundered ship's
    owner's [+0x1C], [+0x1D] or the two ships & 0x3F, u16 [+0xC] the share,
    [+0xE] the guide's [+0x15E] << 2 + the ship's type).
- The rare events (`events_rare.cpp`):
  - event 0x1E, the pirates before a town (0x4DFD44): 0x41 (state 3: [+0x5]
    the merchant's home town; u16 [+0x8] the town, [+0xA] the ship's name
    [+0x15E], [+0xC], [+0xE] his names), 0x42 (the same with [+0xA] the
    reward 4000) and 0x43 (state 4, to each human owner of an office there:
    [+0x5] his home town, u16 [+0x8] the town);
  - the plague 0x58 (0x4E9094, chronicle: [+0x5] and u16 [+0x8] the town);
    the council's vote 0x6B (0x4E9A94, to the mayor and to [+0x16]: [+0x5]
    the town; u32 [+0x8] the event's [+0x8], or for the proposal 3 u16
    [+0x8] the head tax << 8 + the proposed one; u16 [+0xC] votes for << 8 +
    against, [+0xE] the proposal); the extra tax 0x6C (0x4EAB94, to each
    office's owner: [+0x5] the town, u32 [+0x8] his share | 0x80000000 with
    debts, u32 [+0xC] the tax); the theft 0x73 (0x4EC934: [+0x5] the town,
    u16 [+0x8], [+0xA], [+0xC] ware << 8 + loads, 0xFFFF unused, [+0xE] his
    names); the monument 0x7B (0x4ECB14, chronicle and each merchant: [+0x5]
    the town, u16 [+0x8] the mayor's title, [+0xA], [+0xC] his names);
  - the Hanse leader's task, event 0x30 (0x4EA594): 0x77 ([+0x5] the
    meeting's town; [+0x8] [+0x12], [+0x9] the kind, [+0xA]/[+0xB] by kind,
    [+0xC], [+0xD] the leader's names for the kinds 5..7, [+0xE] 0 the task, 1
    the reminder, 2 the failure) to each merchant or to the leader, and the
    meeting 0x78 to each merchant ([+0x8], [+0x9] its day and month, [+0xA],
    [+0xB], [+0xC] from the new event 0x21, [+0xD] the leader's title,
    [+0xE], [+0xF] his names; without a leader, a councillor's);
  - the expedition (event 0x12): 0x34 for each ship lost (0x502B20: [+0x5]
    the owner's home town, u16 [+0x8] the ship's name, [+0xA] its [+0xE],
    u32 [+0xC] when it sank), 0x1C for each place found (0x52D0B0, each
    merchant and the chronicle: [+0x5] the guide's [+0x13A] % towns, [+0x8]
    the owner, [+0x9] the place, [+0xA], [+0xB] the captain's names,
    [+0xC..+0xF] the object's [+0x0..+0x3]), 0x56 the first in the new
    world (0x5319D0, chronicle: [+0x5] home town, u16 [+0x8] the owner,
    [+0xA] his title, [+0xC] his rank at home) and **the report 0x63**
    (0x4E6A54, to the convoy's owner if human: [+0x5] his home town, the
    buffer the text): the header (the guide's name and the town it heads
    for), the places found or none, the Indian villages, the trades of
    0x52BFE0 («\nIn <place> the following transaction was made:» and a line
    per ware sold or bought), the contracts of 0x52C6C0 («\nContracts:», a
    contract traded, a new one, or «No new contracts have been signed.»),
    the storm or the pirates, and the money the captain took and brought
    back. Three game bugs show in it (the roadmap): the «, » between the
    places isn't counted (the copy loses the last 2 or 4 bytes, the final 0
    with them), the town's name comes from the table by number with the
    index, and the bought lines count barrels or loads by the last ware.
- The towns' events (`events_towns.cpp`):
  - a debt, event 0x01 (0x4DB4E0), in its notice mode ([+0x12]): 0x12 to a
    human debtor and 0x26 to a human creditor repaid ([+0x5] the town, u16
    [+0x8] the amount's low half, the date of the tick [+0xC]: day [+0xE],
    month [+0xC], u16 year [+0xA]), or 0x79 to the creditor (u8 [+0xC] the
    amount's bits 16 and 17 << 6 | [+0x15], [+0xD] [+0x17], u16 [+0xA] the
    event's index, [+0xE], [+0xF] his names);
  - the impounding 0x13 (0x4F6570, the letter is its state: [+0x5] the town,
    [+0xA] 0 money, 1 the office's wares, 2 a ship's cargo, [+0xB] all paid,
    u32 [+0xC] what was taken, only the money's low 16 bits when it paid a
    part, u16 [+0x8] the ship's name);
  - the feast 0x24 (0x4E23A4: [+0x5] the town; u16 [+0x8] the event's
    [+0x10], [+0xA] the guests paid for, [+0xC] the reputation gained); the
    wedding 0x23 to the chronicle (0x4E7C74: [+0x5] the home town; u16 [+0x8]
    the merchant, [+0xA], [+0xC] from the event, [+0xE] an age) and the dowry
    0x25 (the same letter with [+0x5] the town, u16 [+0x8], [+0xA] the ships'
    types, [+0xC], [+0xE] their cargo in barrels);
  - the town's fire 0x59 (0x4E9564, chronicle, the first time) and a burnt
    store 0x75 (0x500C30: u16 [+0x8], [+0xA], [+0xC] ware << 8 + units lost
    or 0xFF00, [+0xE] the owner's names); a new office 0x0D (0x5308A0,
    chronicle: u16 [+0x8] the merchant, [+0xA] his offices, [+0xC] the
    town's, [+0xE] rank << 4 + title; only when the office's index is not
    below the number of merchants, a game bug); a captain's progress 0x4D
    (0x538A80, to a human owner: [+0x5] the ship's town, u16 [+0x8], [+0xA]
    the captain's names, [+0xC] the ship's name, [+0xE] his new [+0xC]).
- The elections, the Hanse and the auctions (`events_mayor.cpp`; with
  [0x6DE52A] the elections' letters are not written):
  - the mayor's election (0x528E60): 0x47 to each human merchant of the
    town ([+0x5] the town; the buffer «\cLord Mayor's election in <town>»,
    a line «\l%s %s:\n\c%u votes\n» per candidate, «Therefore, <mayor> has
    been elected as Lord Mayor.» and its 0) and the news 0x55 (u16 [+0x8],
    [+0xA] the mayor's names, [+0xC] his votes, [+0xE] all the votes);
  - the Alderman's (0x5299F0, from 0x4DBBD0): 0x47 to each merchant
    («\cHanseatic conference in <town>», «\l%s %s from %s:\n\c%u votes\n»
    per candidate, «Therefore <Alderman> has been elected.» and two 0
    bytes) and the news 0x57 ([+0x8] his home town, [+0x9] his [+0x1A],
    [+0xA] his title, [+0xB], [+0xC] his names, [+0xD] his rank; a
    citizen's from his town's council slots);
  - the Hanse vote's result 0x0B (0x4DC1F0, to each merchant: [+0x5] the
    event's [+0x8]; u16 [+0x8] [+0x9], [+0xA] [+0xE] << 8 + [+0xA], [+0xC],
    [+0xE] the votes [+0x12], [+0x13]);
  - the auctions' end (0x4E2CD4): of a ship, 0x2C to a human owner (0x2D if
    he bought it himself: [+0x8], [+0x9] the winner's names, u16 [+0xA] the
    ship's name, [+0xC] the price · 9 / 10, [+0xE] the price / 10), 0x5D to
    the winner (u16 [+0x8] the seller's names, [+0xA] the ship's name,
    [+0xC] its type, [+0xE] the price / 10) or 0x2E to the owner when
    unsold; of a building, 0x76 to its merchant owner (0x7D if he bought
    it: [+0x8], [+0x9] his names, [+0xA], [+0xB] the winner's, [+0xD] the
    building's type, u16 [+0xE] the price / 100), 0x7F to the winner (his
    and the owner's names, the type, the price / 100) or 0x7E to the owner
    when unsold (appendix A had 0x7D only for 0x4E3598: it is 0x76 or 0x7D).
- The Hanse tasks of a merchant (`alderman.cpp`): started (0x4EBF54), the
  road 0x80 ([+0x5] the Hanse town; [+0x8], [+0x9] the Alderman's names,
  0x5333C0; [+0xA], [+0xB] the towns, [+0xC] the merchant, [+0xD] the
  deadline's day, u16 [+0xE] its year · 12 + month − 1) or the pirate nest
  0x6E (u16 [+0xA] 0xFFFF, [+0xC], [+0xE] the nest's x, y) and 0x84 (u16
  [+0x8] his rank << 8 + title, [+0xA] his names, [+0xC] day, [+0xD] month
  − 1, u16 [+0xE] year of the deadline); expired 0x70 (0x4EB0EB) and done
  0x6F (0x4EC354, to the chronicle and to a human merchant; [+0x8] the
  kind, | 0x80 when his [+0x37] reaches 4), both with [+0x5] the Hanse
  town, [+0x9] his title + rank << 5, [+0xA], [+0xB] his names, [+0xC],
  [+0xD] the Alderman's, [+0xE], [+0xF] the task's places by kind.
- The sieges (`sieges.cpp`): the news 0x38 to the chronicle when the town
  pays the ransom (0x6281F0, 0x628A52, whether it paid anything or not:
  [+0x5] the town, u16 [+0x8] the siege's days + 1 (today − the army's
  [+0x584] + 1), u32 [+0xA] the money paid, as two u16, u16 [+0xE] the
  groups [+0x6E]) or when the army leaves (0x629A2B: the same with [+0xA]
  0xFFFFFFFF); 0x53 a new army (0x629C60: [+0x5] the town, u16 [+0x8] five
  times its troops of the types 0..3); the prince's payment 0x85 (0x636230,
  to the merchant of the due node of the siege's list [+0x1020]: [+0x5] his
  home town, u16 [+0x8] 1 if the town didn't pay its ransom, u16 [+0xA] the
  payment's low 16 bits, all that the letter's text reads: a game bug, in
  the roadmap). The 0x6A of 0x633DB0 (0x6345D3) is in its convoy branch,
  reached only from the battle in a town (0x5FEAC9): connected with it on
  2026-11-07 (to the guide's [+0x15D] merchant, with a captain: [+0x5] his
  home, [+0x8], [+0x9] the captain's names, [+0xA] the town, [+0xB] the
  guide's [+0x15E] << 2, u32 [+0xC] 65 % of the loot).
- The operations (`operations.cpp`): a captain retires (0x13, 0x538C40:
  0x52 to the ship's human owner: [+0x5] the ship's town [+0x39], or his
  home town if it is no town; u16 [+0x8], [+0xA] the captain's first name
  and surname, [+0xC] the ship's name [+0x15E], [+0xE] the owner's names
  [+0x1C] << 8 + [+0x1D]), a wedding arranged (0x60, 0x53DA90: 0x33 to the
  merchant: [+0x5] the operation's [+0xE], u16 [+0x8] his home town, [+0xA]
  the operation's [+0xC] << 8 + [+0xD], [+0xC] the wedding's day << 8 +
  month − 1, [+0xE] its year), a manager's progress (0x67, 0x53DDF0: 0x7C:
  [+0x5] the town, u16 [+0x8] the office's wages (0x500F10: the
  administrator's [+0xC] + the office's u16 [+0x2D2]), [+0xA], [+0xC] the
  administrator's names) and a child (0x87, 0x53FEA0: 0x7A to a human
  father: [+0x5] his home town, u16 [+0x8] the child's first name).
- The Hanse's missions (`diet.cpp`, 0x4E09D4), all with [+0x5] the Hanse
  town ([0x6DE52E]): 0x48 in phase 0 to each human merchant ([+0xB] the
  mission: 0 for 0x23, 1 for 0x24, 2 for 0x34; [+0xC] the town; for the
  0x34 [+0xE], [+0xF] the names of the first pirates' ship's captain; per
  merchant [+0x8] his rank at home, [+0x9], [+0xA] his names, [+0xD] how
  many times he is in the list), 0x4C in phase 2 to each merchant of the
  list (the same fields), 0x5C when the fleet disbands, to each human
  merchant (u16 [+0xC] the town + 0x100 if it was protected, u16 [+0x8],
  [+0xA] his names, [+0xE] his ships in the fleet's convoy). Phase 1 of the
  0x24 also writes a ticker line (0x548CA0, kind 0x2A) and opens a window
  for the player; the 0x34's final letter 0x3D (0x4F3AF0, 2026-11-21) is of
  the mission interpreter's kind (a 16-byte record and a buffer: the title
  by the hunt's result with its NUL, the text, 4 NULs), to each human
  merchant when the fleet is back, with the hunt's list of notices
  (0x4F3CE0; `town_tick/diet.cpp`).

## Appendix A. The 154 calls

«p3vita file»: where p3vita has the function (`fn_XXXXXX`), or only names it
(«named»); «—» with what it is when p3vita doesn't have it. «Class» is the
type's class (§2). «Connected»: p3vita sends that letter (`send_letter`) and
the oracle lets the call run (`MAIL_CALLS` in `tools/oracle/town_oracle.py`,
99 of the 154 on 2026-11-04, 112 on 2026-11-11, 119 and then 132 on 2026-11-12, 139 on 2026-11-13, 151 on 2026-11-28).

| p3vita file | Function | Call | Type | Title (English exe) | Class | To | Note | Connected |
|---|---|---|---|---|---|---|---|---|
| p3data/battle/battle_end.cpp | 0x50BFD0 | 0x50C274 | 0x54 | Pirates | 4 | one merchant |  | yes |
| p3data/battle/battle_end.cpp | 0x50BFD0 | 0x50C326 | 0x2A | Pirates | 2 | -2 (chronicle) |  | yes |
| p3data/battle/battle_end.cpp | 0x50BFD0 | 0x50C853 | 0x54 | Pirates | 4 | one merchant |  | yes |
| p3data/battle/battle_end.cpp | 0x60D299 | 0x60DD93 | 0x29 | Naval battle | 2 | one merchant |  | yes |
| p3data/battle/battle_end.cpp | 0x60D299 | 0x60EB42 | 0x2A | Pirates | 2 | -2 (chronicle) |  | yes |
| p3data/battle/battle_end.cpp | 0x60D299 | 0x60EC1B | 0x72 | — | 4 | side 0 ([+0x35A]) | after the report | yes |
| p3data/battle/battle_end.cpp | 0x60D299 | 0x60EC83 | 0x72 | — | 4 | side 1 ([+0x35C]) | after the report | yes |
| p3data/battle/capture.cpp | 0x540520 | 0x540A8C | 0x54 | Pirates | 4 | one merchant |  | yes |
| p3data/battle/capture.cpp | 0x540520 | 0x540DDF | 0x30 | Captured | 2 | one merchant |  | yes |
| p3data/battle/capture.cpp | 0x60C1C9 | 0x60C31B | 0x2A | Pirates | 2 | -2 (chronicle) |  | yes |
| p3data/battle/capture.cpp | 0x60C1C9 | 0x60C383 | 0x54 | Pirates | 4 | one merchant |  | yes |
| p3data/battle/capture.cpp | 0x60C1C9 | 0x60D189 | 0x30 | Captured | 2 | one merchant |  | yes |
| p3data/battle/pirate_objects.cpp | 0x514D40 | 0x514F79 | 0x2A | Pirates | 2 | -2 (chronicle) |  | yes |
| p3data/battle/ship_step.cpp | 0x61F96F | 0x61FC80 | 0x2A | Pirates | 2 | -2 (chronicle) | letter at [ebp-0x24] | yes |
| p3data/trade_routes.cpp | 0x503230 | 0x5035CD | 0x07 | Ship trade | 3 | one merchant | a convoy's report | yes |
| p3data/convoys_members.cpp | 0x50A580 | 0x50A966 | 0x32 | Convoy | 1 | one merchant |  | yes |
| p3data/convoys_members.cpp | 0x50A580 | 0x50AA02 | 0x31 | Convoy | 1 | one merchant |  | yes |
| p3data/sailing.cpp | 0x519D90 | 0x519E87 | 0x1B | Sank | 2 | one merchant | rewritten in Sailing::sink (2026-11-04) | yes |
| p3data/town_tick/alderman.cpp | 0x4EB0EB | 0x4EB32B | 0x70 | Unsuccessful | 1 | one merchant |  | yes |
| p3data/town_tick/alderman.cpp | 0x4EBF54 | 0x4EC18F | 0x80 | Overland trade | 1 | one merchant |  | yes |
| p3data/town_tick/alderman.cpp | 0x4EBF54 | 0x4EC230 | 0x6E | Pirate hideaway | 1 | one merchant |  | yes |
| p3data/town_tick/alderman.cpp | 0x4EBF54 | 0x4EC2B2 | 0x84 | Order | 1 | one merchant |  | yes |
| p3data/town_tick/alderman.cpp | 0x4EC354 | 0x4EC4FC | 0x6F | Reputation | 1 | -2 (chronicle) |  | yes |
| p3data/town_tick/alderman.cpp | 0x4EC354 | 0x4EC51C | 0x6F | Reputation | 1 | one merchant |  | yes |
| p3data/town_tick/construction.cpp | 0x4F8560 | 0x4F8639 | 0x0C | Guild entry | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/construction.cpp | 0x522C70 | 0x523702 | 0x2F | City wall | 1 | one merchant |  | yes |
| p3data/town_tick/core.cpp | 0x527D40 | 0x527F53 | 0x35 | Famine | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/diet.cpp | 0x4E09D4 | 0x4E0CEE | 0x48 | Boycott | 1 | one merchant |  | yes |
| p3data/town_tick/diet.cpp | 0x4E09D4 | 0x4E0F4C | 0x4C | Boycott | 1 | one merchant |  | yes |
| p3data/town_tick/diet.cpp | 0x4E09D4 | 0x4E1371 | 0x5C | Boycott ended | 1 | one merchant |  | yes |
| p3data/town_tick/diet.cpp (named) | 0x4F3AF0 | 0x4F3C99 | 0x3D | Writing | 1 | one merchant |  | yes |
| p3data/town_tick/events.cpp | 0x4E2144 | 0x4E22A8 | 0x81 | Hulk | 2 | -1 (each merchant) |  | yes |
| p3data/town_tick/events.cpp (named) | 0x4ECF64 | 0x4EDDEB | script |  |  | one merchant | mission interpreter: letter built by the script (ebx) | |
| p3data/town_tick/events.cpp (named) | 0x4ECF64 | 0x4EDE69 | script |  |  | one merchant | mission interpreter: letter built by the script (ebx) | |
| p3data/town_tick/events.cpp (named) | 0x4ECF64 | 0x4EDEAA | script |  |  | one merchant | mission interpreter: letter built by the script (ebx) | |
| p3data/town_tick/events.cpp (named) | 0x4ECF64 | 0x4EDFED | 0x45/0x46 |  |  | one merchant | mission interpreter: 0x45 + (flag & 1) | |
| p3data/town_tick/events.cpp (named) | 0x4ECF64 | 0x4F2A67 | 0x22 | Proposal | 2 | one merchant |  | |
| p3data/town_tick/events_big.cpp | 0x4E5B84 | 0x4E5D4D | 0x19 | Indictment | 1 | one merchant |  | yes |
| p3data/town_tick/events_big.cpp | 0x4E5B84 | 0x4E5F2A | 0x4A | Acquitted | 1 | one merchant |  | yes |
| p3data/town_tick/events_big.cpp | 0x4E5B84 | 0x4E6286 | 0x4B | Verdict | 1 | one merchant |  | yes |
| p3data/town_tick/events_big.cpp | 0x4E8234 | 0x4E8613 | 0x21 | Suitor | 2 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x4DC1F0 | 0x4DC53D | 0x0B | Hanse Day | 1 | -1 (each merchant) | corrected 2026-11-04: it was «one merchant» | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E32E9 | 0x2C/0x2D |  |  | one merchant | auction: 0x2C + (buyer is the owner) | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E3378 | 0x5D | Auctioned | 2 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E33FC | 0x2E | Keep | 1 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E3598 | 0x76 or 0x7D | Auctioned off / Bought | 1 | one merchant | 0x7D when he bought it himself (corrected 2026-11-04) | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E363A | 0x7F | Bought | 2 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x4E2CD4 | 0x4E36B3 | 0x7E | Kept | 1 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x528E60 | 0x5294F7 | 0x47 | Elections | 1 | one merchant |  | yes |
| p3data/town_tick/events_mayor.cpp | 0x528E60 | 0x5295BD | 0x55 | Lord Mayor | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_mayor.cpp (named) | 0x5299F0 | 0x529CA0 | 0x47 | Elections | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_mayor.cpp (named) | 0x5299F0 | 0x529D8A | 0x57 | Hanse Day | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4DFD44 | 0x4E0065 | 0x41 | Pirate Hunt | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4DFD44 | 0x4E00CF | 0x42 | Hunt ended | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4DFD44 | 0x4E02B6 | 0x43 | Plunder | 2 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4E6A54 | 0x4E79A3 | 0x63 | Expedition | 3 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4E9094 | 0x4E9389 | 0x58 | Plague | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4E9A94 | 0x4E9F8F | 0x6B | Council Meeting | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4E9A94 | 0x4E9FBD | 0x6B | Council Meeting | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EA72B | 0x77 | Hanse Day | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EA77F | 0x77 | Hanse Day | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EA825 | 0x77 | Hanse Day | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EA8B0 | 0x77 | Hanse Day | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EA979 | 0x77 | Hanse Day | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EA594 | 0x4EAB45 | 0x78 | Hanse Day | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EAB94 | 0x4EAE01 | 0x6C | Extra Tax | 1 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4EC934 | 0x4ECAEC | 0x73 | Theft | 2 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4ECB14 | 0x4ECDAE | 0x7B | Monument | 1 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x4ECB14 | 0x4ECDBF | 0x7B | Monument | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x502B20 | 0x502CDF | 0x34 | Loss | 2 | one merchant |  | yes |
| p3data/town_tick/events_rare.cpp | 0x52D0B0 | 0x52D1E7 | 0x1C | Discovery | 4 | -1 (each merchant) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x52D0B0 | 0x52D1F8 | 0x1C | Discovery | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x5319D0 | 0x531B46 | 0x56 | Discovery | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4DB4E0 | 0x4DB5BE | 0x26 | Repayment | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4DB4E0 | 0x4DB652 | 0x79 | Repayment | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4DB4E0 | 0x4DB6C7 | 0x12 | Maturity | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4E23A4 | 0x4E2570 | 0x24 | Festival | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4E7C74 | 0x4E7DA1 | 0x23 | Marriage | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4E7C74 | 0x4E80E5 | 0x25 | Dowry | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4E9564 | 0x4E998A | 0x59 | Fire | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4F6570 | 0x4F6618 | 0x13 | Impound | 1 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4F6570 | 0x4F66FA | 0x13 | Impound | 1 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4F6570 | 0x4F6818 | 0x13 | Impound | 1 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x4F6570 | 0x4F68A3 | 0x13 | Impound | 1 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x500C30 | 0x500E8F | 0x75 | Fire | 2 | one merchant |  | yes |
| p3data/town_tick/events_towns.cpp | 0x5308A0 | 0x530C53 | 0x0D | Opening | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_towns.cpp | 0x538A80 | 0x538C16 | 0x4D | Captain | 2 | one merchant |  | yes |
| p3data/town_tick/facilities.cpp | 0x5083B0 | 0x5084A5 | 0x00 | Launching | 2 | one merchant |  | yes |
| p3data/town_tick/facilities.cpp | 0x51FF30 | 0x5202EF | 0x03 | Completion | 2 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7510 | 0x4F75AD | 0x5E | Reputation | 1 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7510 | 0x4F75C2 | 0x5F | ? | 4 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F75F0 | 0x4F7827 | 0x6D | Alderman | 1 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F75F0 | 0x4F793D | 0x82 | Permission | 1 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7BB0 | 0x4F7CB0 | 0x0F | Dump | 4 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7BB0 | 0x4F7CF6 | 0x10 | Dump | 4 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7BB0 | 0x4F7D33 | 0x11 | Tax Bill | 3 | one merchant |  | yes |
| p3data/town_tick/merchants.cpp | 0x4F7BB0 | 0x4F82D9 | 0x06 | Promotion | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/offices.cpp | 0x4FFF20 | 0x500280 | 0x60 | Office ready | 2 | one merchant |  | yes |
| p3data/town_tick/operations.cpp | 0x538C40 | 0x538D76 | 0x52 | Captain | 2 | one merchant |  | yes |
| p3data/town_tick/operations.cpp | 0x53DA90 | 0x53DBC7 | 0x33 | Marriage | 2 | one merchant |  | yes |
| p3data/town_tick/operations.cpp | 0x53DDF0 | 0x53DED7 | 0x7C | Manager | 2 | one merchant |  | yes |
| p3data/town_tick/operations.cpp | 0x53FEA0 | 0x53FFF4 | 0x7A | Baby boom | 2 | one merchant |  | yes |
| p3data/town_tick/sieges.cpp | 0x6281F0 | 0x628A52 | 0x38 | Siege | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/sieges.cpp | 0x6281F0 | 0x629A2B | 0x38 | Siege | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/sieges.cpp | 0x629C60 | 0x629F63 | 0x53 | Siege | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/sieges.cpp | 0x633DB0 | 0x6345D3 | 0x6A | Plundered | 2 | one merchant | only in the convoy branch, from the battle in a town (0x5FEAC9) | yes |
| p3data/town_tick/sieges.cpp | 0x636230 | 0x6364E9 | 0x85 | Prince | 1 | one merchant |  | yes |
| p3data/trade_routes.cpp | 0x4D5200 | 0x4D55F9 | 0x07 | Ship trade | 3 | one merchant | a ship's report, at its route's first stop | yes |
| p3data/battle/town_end.cpp | 0x5FE7E0 | 0x5FEA54 | 0x3B | Outrigger | 1 | one merchant | battle in a town | yes |
| p3data/battle/town_end.cpp | 0x5FE7E0 | 0x5FEEAA | 0x39/0x3A |  |  | -2 (chronicle) | battle in a town | yes |
| p3data/battle/town_end.cpp | 0x5FE7E0 | 0x5FF55F | 0x29 | Naval battle | 2 | one merchant | battle in a town: report buffer | yes |
| — event 0x09 | 0x4E2824 | 0x4E2941 | 0x08 | Good harvest | 2 | one merchant |  | |
| — event 0x09 | 0x4E2824 | 0x4E299D | 0x09 | Harvest failure | 4 | -2 (chronicle) |  | |
| — event 0x09 | 0x4E2824 | 0x4E2A9E | 0x08 | Good harvest | 2 | one merchant |  | |
| — event 0x09 | 0x4E2824 | 0x4E2B04 | 0x09 | Harvest failure | 4 | -2 (chronicle) |  | |
| p3data/town_tick/land_transport.cpp | 0x4E38B4 | 0x4E3B4B | 0x67 | Return | 3 | one merchant |  | yes |
| p3data/town_tick/land_transport.cpp | 0x4E38B4 | 0x4E3C6E | 0x68 | Ambush | 3 | one merchant |  | yes |
| p3data/town_tick/land_transport.cpp | 0x4E38B4 | 0x4E3CFC | 0x67 | Return | 3 | one merchant |  | yes |
| p3data/town_tick/land_transport.cpp | 0x4E38B4 | 0x4E3D43 | 0x69 | Fled | 3 | one merchant |  | yes |
| p3data/town_tick/land_transport.cpp | 0x4E38B4 | 0x4E3E95 | 0x66 | Arrived | 3 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E5664 | 0x4E5925 | 0x74 | Broken in | 2 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E5664 | 0x4E594D | 0x16 | Burglary | 2 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E5664 | 0x4E5AFF | 0x20 | Robbed | 2 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E5664 | 0x4E5B1E | 0x15 | Burglary | 2 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E63E4 | 0x4E65CC | 0x18 | Traveller | 2 | one merchant |  | yes |
| p3data/town_tick/tavern.cpp | 0x4E63E4 | 0x4E6691 | 0x18 | Traveller | 2 | one merchant |  | yes |
| p3data/town_tick/town_hall.cpp (event 0x11) | 0x4E6744 | 0x4E6878 | 0x5B | Dishonoured | 2 | one merchant |  | yes |
| p3data/town_tick/town_hall.cpp (event 0x11) | 0x4E6744 | 0x4E6987 | 0x5A | Fulfilled | 3 | one merchant |  | yes |
| p3data/town_tick/events_big.cpp | 0x4E8684 | 0x4E87CF | 0x22 | Proposal | 2 | one merchant | event 0x17 | yes |
| p3data/town_tick/events_towns.cpp | 0x4E8804 | 0x4E8975 | 0x62 | Dividend | 2 | one merchant | event 0x18 | yes |
| p3data/town_tick/events_towns.cpp | 0x4E8804 | 0x4E8A49 | 0x28 | Dividend | 2 | one merchant | event 0x18 | yes |
| p3data/town_tick/events_towns.cpp | 0x4E8804 | 0x4E8AD2 | 0x27 | Dividend | 3 | one merchant | event 0x18 | yes |
| p3data/town_tick/events_towns.cpp | 0x4DDF40 | 0x4DE32B | 0x51 | Captain | 2 | one merchant | event 0x28 (only dead code makes it) | yes |
| p3data/town_tick/events_towns.cpp | 0x4DDF40 | 0x4DE394 | 0x50 | Captain | 2 | one merchant | event 0x28 (only dead code makes it) | yes |
| p3data/town_tick/events_towns.cpp | 0x4DDF40 | 0x4DE485 | 0x4E | Captain | 2 | one merchant | event 0x28 (only dead code makes it); 0x4F too (the same call) | yes |
| p3data/debug_cheats.cpp | 0x41B0E0 | 0x41B16D | 0x45 | — | 4 | player (0x6DFC14) | the debug window CDebugWnd's «Schatzkarte» (rand; the game never opens it) | yes |
| p3data/debug_cheats.cpp | 0x41B420 | 0x41B4D3 | 0x21 | Suitor | 2 | player (0x6DFC14) | the debug window CDebugWnd's «Werberbrief» (rand; the game never opens it) | yes |
| p3data/new_game.cpp | 0x530470 | 0x530625 | 0x0E | Move | 4 | -2 (chronicle) | new game (0x541DC4, 0x5425D1, 0x542B9D) | yes |
| p3data/town_tick/ship_operations.cpp | 0x52ACD0 | 0x52AEDD | 0x02 | No repair | 3 | one merchant | operation 0x03 | yes |
| p3data/town_tick/ship_operations.cpp | 0x537EE0 | 0x537FC6 | 0x04 | New captain | 2 | one merchant | operation 0x06 | yes |
| p3data/town_tick/ship_operations.cpp | 0x52B110 | 0x52B288 | 0x14 | Annulment | 1 | one merchant | operation 0x2F | yes |
| p3data/town_tick/town_hall.cpp (0x3D) | 0x53A620 | 0x53A794 | 0x1A | Order | 2 | one merchant |  | yes |
| p3data/town_tick/town_hall.cpp (0x3E) | 0x53A810 | 0x53A910 | 0x0E | Move | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/events_rare.cpp | 0x53B1F0 | 0x53B40C | 0x78 | Hanse Day | 1 | -1 (each merchant) |  | yes |
| p3data/town_tick/tavern.cpp | 0x53C840 | 0x53C9B5 | 0x17 | Traveller | 2 | one merchant |  | yes |
| p3data/town_tick/offers.cpp | 0x5338A0 | 0x533C9B | 0x1E | Memo | 2 | one merchant | operation 0x5F (0x53DA30) | yes |
| p3data/town_tick/offers.cpp | 0x5338A0 | 0x533CB5 | 0x1F | Offer | 2 | one merchant | operation 0x5F (0x53DA30) | yes |
| p3data/town_tick/operations.cpp | 0x53EAC0 | 0x53EBC8 | 0x2B | It's a pity | 2 | one merchant | operation 0x72 | yes |
| p3data/town_tick/operations.cpp | 0x53EEC0 | 0x53F6D6 | 0x83 | Impounding | 2 | one merchant | operation 0x77: its text in the buffer | yes |
| p3data/town_tick/sieges.cpp | 0x635B80 | 0x635C9F | 0x64 | Prince | 1 | one merchant | operation 0x8B | yes |
| p3data/town_tick/sieges.cpp | 0x635CD0 | 0x635DA9 | 0x65 | Prince | 1 | one merchant | operation 0x8C | yes |
| p3data/town_tick/sieges.cpp (0x8F) | 0x540240 | 0x5402BF | 0x38 | Siege | 4 | -2 (chronicle) |  | yes |
| p3data/town_tick/sieges.cpp (0x8F) | 0x540240 | 0x5403DB | 0x37 | Extra tax | 1 | one merchant |  | yes |
| p3data/town_tick/sieges.cpp (0x90, 0x540490) | 0x634660 | 0x63477B | 0x38 | Siege | 4 | -2 (chronicle) |  | yes |

## Appendix B. The types

«Kept»: how long 0x4D6780 keeps it (the option is the merchant's byte, an
index into the days table). «Sent from»: the calls of appendix A (−1: to
each merchant, −2: to the chronicle, UI: from the interface). «Composer
case»: the case of 0x47F3B0 (none: the default, no letter text; the class 4
types sent to −2 are read in the chronicle, 0x47DD40). «Main text»: the
longest text the case's code range refers to, as an orientation (the ranges
are cut at the next case, so some neighbours share it).

| Type | Title | Class | Kept | Sent from | Composer case | Main text (English exe) |
|---|---|---|---|---|---|---|
| 0x00 | Launching | 2 | option [+0x39] | 0x5084A5 | 0x47F5F1 | The shipyard in %s has finished %s for you today. The ship is fully sea worthy at ancho… |
| 0x01 | Shipyard order | 3 | option [+0x3A] | — | 0x47F625 | The shipyard in %s is repairing %s for you. The actual condition amounts to %i%c. You w… |
| 0x02 | No repair | 3 | option [+0x3A] | 0x52AEDD | 0x47F666 | %s %s cannot be repaired. The shipyard management in %s has found out that you cannot  … |
| 0x03 | Completion | 2 | option [+0x39] | 0x5202EF | 0x47F70C | The construction work on a building in %s was completed on %s. %s %s is ready for use b… |
| 0x04 | New captain | 2 | option [+0x39] | 0x537FC6 | 0x47F76F | Captain %s %s has just completed formalities with the Harbour Master in %s and taken up… |
| 0x05 | Retirement | 2 | option [+0x39] | — | 0x47F7F2 | The captain %s %s has hired a crew today. He is leaving in %s the %s, on which he last … |
| 0x06 | Promotion | 4 | forever | 0x4F82D9 (−2) | none (default) |  |
| 0x07 | Ship trade | 3 | option [+0x3A] | 0x5035CD, 0x4D55F9 | 0x47F866 | Your convoy under the leadership of %s went to anchor today in the harbour of %s.  |
| 0x08 | Good harvest | 2 | option [+0x39] | 0x4E2941, 0x4E2A9E | none (default) |  |
| 0x09 | Harvest failure | 4 | forever | 0x4E299D (−2), 0x4E2B04 (−2) | none (default) |  |
| 0x0A | Charge | 1 | option [+0x38] | — | 0x47F980 |  We will thoroughly examine this charge and inform you of the outcome of investigations… |
| 0x0B | Hanse Day | 1 | option [+0x38] | 0x4DC53D | 0x47FA4C |  Hanseatic League conference day in %s. \l \dThe town of %s, which %s, was the subject … |
| 0x0C | Guild entry | 4 | forever | 0x4F8639 (−2) | none (default) |  |
| 0x0D | Opening | 4 | forever | 0x530C53 (−2) | none (default) |  |
| 0x0E | Move | 4 | forever | 0x530625 (−2), 0x53A910 (−2) | none (default) |  |
| 0x0F | Dump | 4 | 7 days | 0x4F7CB0 | none (default) |  |
| 0x10 | Dump | 4 | 7 days | 0x4F7CF6 | none (default) |  |
| 0x11 | Tax Bill | 3 | 7 days | 0x4F7D33 | 0x47FB96 | Taxes for your trading offices and workshops last week amounted to %u\C.  |
| 0x12 | Maturity | 2 | option [+0x39] | 0x4DB6C7 | 0x47FDB3 |  today. The loan has to be repaid within the next 10 days; otherwise, you run the risk … |
| 0x13 | Impound | 1 | option [+0x38] | 0x4F6618, 0x4F66FA, 0x4F6818, 0x4F68A3 | 0x47FE79 | Because you are in arrears with your payments, goods in %s to the value of %u\C will be… |
| 0x14 | Annulment | 1 | option [+0x38] | 0x52B288 | 0x47FF50 | Your order of %i. %s %i for %s in %s was cancelled. After subtraction of a small fee, %… |
| 0x15 | Burglary | 2 | option [+0x39] | 0x4E5B1E | 0x47FFF4 | The burglary at %s %s was extremely successful. Your share of the stolen gold amounts t… |
| 0x16 | Burglary | 2 | option [+0x39] | 0x4E594D | 0x480164 | Just a bit of information: The burglary at %s %s did not, unfortunately, go according t… |
| 0x17 | Traveller | 2 | option [+0x39] | 0x53C9B5 | 0x4801A1 | Traveller from %s  \dTake me with your ship %s at the latest by %i. %s to %s. I will pa… |
| 0x18 | Traveller | 2 | option [+0x39] | 0x4E65CC, 0x4E6691 | 0x480221 | Traveller from %s  \dMany thanks for the quick and safe transportation. I am most oblig… |
| 0x19 | Indictment | 1 | option [+0x38] | 0x4E5D4D | 0x480256 | \dYou stand accused of taking part in a punishable offence, undermining the good of the… |
| 0x1A | Order | 2 | option [+0x39] | 0x53A794 | 0x480581 | \dMany thanks for taking care of this small transport order for me. Meet at the latest … |
| 0x1B | Sank | 2 | option [+0x39] | 0x519E87 | 0x480694 | What a tragic lost: %s %s sank in the floods today, taking %i sailors and the captain %… |
| 0x1C | Discovery | 4 | forever | 0x52D1E7 (−1), 0x52D1F8 (−2) | none (default) |  |
| 0x1D | Expedition | 2 | option [+0x39] | — | 0x480849 |  |
| 0x1E | Memo | 2 | option [+0x39] | 0x533C9B | 0x480868 | Dear Miss %s %s,%c%cI would like to make you an offer: %cI offer  |
| 0x1F | Offer | 2 | option [+0x39] | 0x533CB5 | 0x480868 | Dear Miss %s %s,%c%cI would like to make you an offer: %cI offer  |
| 0x20 | Robbed | 2 | option [+0x39] | 0x4E5AFF | 0x4809C5 | The following goods were destroyed in the burglary %u\B. |
| 0x21 | Suitor | 2 | option [+0x39] | 0x4E8613, 0x41B4D3 (UI) | 0x480ADE | Dear Mr. %s,  are you interested in getting married? For the small sum of %i\C, I could… |
| 0x22 | Proposal | 2 | option [+0x39] | 0x4F2A67, 0x4E87CF | 0x480BF2 | Dear Miss %s %s,  the gentleman in question is the handsome %s %s from %s. In case of a… |
| 0x23 | Marriage | 4 | forever | 0x4E7DA1 (−2) | none (default) |  |
| 0x24 | Festival | 2 | option [+0x39] | 0x4E2570 | 0x480DF8 | \dThis was not really a great celebration; it was really quite pathetic! No more than %… |
| 0x25 | Dowry | 2 | option [+0x39] | 0x4E80E5 | 0x480E38 | The marriage was not only socially profitable but also financially, then as dowry you a… |
| 0x26 | Repayment | 2 | option [+0x39] | 0x4DB5BE | 0x480FA5 | A loan of %u\C that you gave on %u. %s %u in %s was repaid today. You will find a few w… |
| 0x27 | Dividend | 3 | option [+0x3A] | 0x4E8AD2 | 0x48102A |  You will receive a dividend of %u\C for your %u shares in this company. |
| 0x28 | Dividend | 2 | option [+0x39] | 0x4E8A49 | 0x48111C | Your company could not pay out a dividend of %u\C today. Repay the remaining debt of %u… |
| 0x29 | Naval battle | 2 | option [+0x39] | 0x60DD93, 0x5FF55F | 0x481167 |  |
| 0x2A | Pirates | 2 | option [+0x39] | 0x50C326 (−2), 0x60EB42 (−2), 0x60C31B (−2), 0x514F79 (−2), 0x61FC80 (−2) | 0x481780 | %s %s %s %s %s was today attacked by the pirate %s %s and lost %d ships to the buccaneer. |
| 0x2B | It's a pity | 2 | option [+0x39] | 0x53EBC8 | 0x4811CA | Unfortunately, I got your message too late, so I cannot do anything for you at the mome… |
| 0x2C | Auctioned | 1 | option [+0x38] | 0x4E32E9 | 0x48120D |  . The sum has already been paid to you. We have taken the liberty of retaining a small… |
| 0x2D | Auctioned | 1 | option [+0x38] | 0x4E32E9 | 0x481472 |   Congratulations! You have bought your own ship. We find it somewhat difficult to unde… |
| 0x2E | Keep | 1 | option [+0x38] | 0x4E33FC | 0x48162F |  today. Your ship has been returned to anchor in the harbour. |
| 0x2F | City wall | 1 | option [+0x38] | 0x523702 | 0x4819B2 | , made an effort to protect your building, we the town, take the liberty of billing you… |
| 0x30 | Captured | 2 | option [+0x39] | 0x540DDF, 0x60D189 | 0x481B02 |  and plundered it. Your share of the goods and gold amounts to  |
| 0x31 | Convoy | 1 | option [+0x38] | 0x50AA02 | 0x481CA2 |  in god shape. You have received a bonus of  |
| 0x32 | Convoy | 1 | option [+0x38] | 0x50A966 | 0x481D5D | %i\C was transferred to the convoy leader for it's participation in this convoy. |
| 0x33 | Marriage | 2 | option [+0x39] | 0x53DBC7 | 0x481E82 | . In order to appropriately cater for all guests of rank and name, please make sure tha… |
| 0x34 | Loss | 2 | option [+0x39] | 0x502CDF | 0x481F3B | %s %s sunk on the expedition to the South Seas on %u. %s %u. Unfortunately, all records… |
| 0x35 | Famine | 4 | forever | 0x527F53 (−2) | none (default) |  |
| 0x36 | Town wall | 1 | option [+0x38] | — | 0x481FBD | ,  the extension to our town wall was recently completed. Because you, as the Lord Mayo… |
| 0x37 | Extra tax | 1 | option [+0x38] | 0x5403DB | 0x48208F |   you will certainly have noticed that our town was recently plundered. In order to spe… |
| 0x38 | Siege | 4 | forever | 0x628A52 (−2), 0x629A2B (−2), 0x5402BF (−2), 0x63477B (−2) | none (default) |  |
| 0x39 | Pirates | 4 | forever | 0x5FEEAA (−2) | none (default) |  |
| 0x3A | Pirates | 4 | forever | 0x5FEEAA (−2) | none (default) |  |
| 0x3B | Outrigger | 1 | option [+0x38] | 0x5FEA54 | 0x4821E0 |  \l After you had placed one of your ships for the defence of the harbour at our dispos… |
| 0x3C | Message | 4 | forever | — | none (default) |  |
| 0x3D | Writing | 1 | option [+0x38] | 0x4F3C99 | 0x482296 |  |
| 0x3E | Letter | 2 | option [+0x39] | — | 0x482296 |  |
| 0x3F | Info | 3 | option [+0x3A] | — | 0x482296 |  |
| 0x40 | — | 4 | forever | — | none (default) |  |
| 0x41 | Pirate Hunt | 1 | option [+0x38] | 0x4E0065 | 0x48238B |  sent the pirate. It is therefore assumed that more pirates are on their way. The membe… |
| 0x42 | Hunt ended | 1 | option [+0x38] | 0x4E00CF | 0x482531 | Many thanks for your help. It seems as if the pirates have been stopped and the town  h… |
| 0x43 | Plunder | 2 | option [+0x39] | 0x4E02B6 | 0x48269B | \cPlundering in %s. \l Your trading office in %s was completely plundered by an angry m… |
| 0x44 | — | 4 | forever | — | none (default) |  |
| 0x45 | — | 4 | forever | 0x4EDFED, 0x41B16D (UI) | none (default) |  |
| 0x46 | Map | 2 | forever | 0x4EDFED | 0x4826C3 | \n\n\c\h%u_ (the picture of 0x51AC60, §4) |
| 0x47 | Elections | 1 | option [+0x38] | 0x5294F7, 0x529CA0 (−1) | 0x48116F |  |
| 0x48 | Boycott | 1 | option [+0x38] | 0x4E0CEE | 0x482705 |  Ensure your ship joins the hunt convoy by %u. %u. %u at the latest. The convoy will sh… |
| 0x49 | Town Guard | 1 | option [+0x38] | — | 0x482C57 | , your share of the costs for town guards last month came to  |
| 0x4A | Acquitted | 1 | option [+0x38] | 0x4E5F2A | 0x482D8D |   \dWe have today agreed, that due to a lack of evidence, the facts of the case of pira… |
| 0x4B | Verdict | 1 | option [+0x38] | 0x4E6286 | 0x48308F |   \dThese monsterous allegations against you have strengthend and it has now been prove… |
| 0x4C | Boycott | 1 | option [+0x38] | 0x4E0F4C | 0x4833EF | You were requested to provide one of your ships to help with the blockade of the port o… |
| 0x4D | Captain | 2 | option [+0x39] | 0x538C16 | 0x483566 | %u\C. He has gained so much experience that he sees no problem in justifying the new wa… |
| 0x4E | Captain | 2 | option [+0x39] | 0x4DE485 | 0x483656 |   \dThank you for your generous offer  , however, I am very satisfied here at the momen… |
| 0x4F | Captain | 2 | option [+0x39] | — | 0x48378A |   you should get enough money together the next time, before you try to woo a captain o… |
| 0x50 | Captain | 2 | option [+0x39] | 0x4DE394 | 0x483854 |  and will be starting shortly afterwards at one of your competitors.  \rFare thee well!… |
| 0x51 | Captain | 2 | option [+0x39] | 0x4DE32B | 0x483946 |   I accept your generous offer with profound gratitude. I await you on the  |
| 0x52 | Captain | 2 | option [+0x39] | 0x538D76 | 0x483A8C |   the weight of age lies heavily upon my shoulders. It is with deep regrets that announ… |
| 0x53 | Siege | 4 | forever | 0x629F63 (−2) | none (default) |  |
| 0x54 | Pirates | 4 | forever | 0x50C274, 0x50C853, 0x540A8C, 0x60C383 | none (default) |  |
| 0x55 | Lord Mayor | 4 | forever | 0x5295BD (−2) | none (default) |  |
| 0x56 | Discovery | 4 | forever | 0x531B46 (−2) | none (default) |  |
| 0x57 | Hanse Day | 4 | forever | 0x529D8A (−2) | none (default) |  |
| 0x58 | Plague | 4 | forever | 0x4E9389 (−2) | none (default) |  |
| 0x59 | Fire | 4 | forever | 0x4E998A (−2) | none (default) |  |
| 0x5A | Fulfilled | 3 | option [+0x3A] | 0x4E6987 | 0x483BC0 |  at the agreed time. We would like to take this opportunity to thank you once again and… |
| 0x5B | Dishonoured | 2 | option [+0x39] | 0x4E6878 | 0x483DA9 | . Unfortunately, we were very disappointed and will have to think twice about giving yo… |
| 0x5C | Boycott ended | 1 | option [+0x38] | 0x4E1371 | 0x483EED |  Thank you for placing your ship for guarding the harbour at our disposal. We return it… |
| 0x5D | Auctioned | 2 | option [+0x39] | 0x4E3378 | 0x483FFE |  you have auctioned for %u\C %s %s from %s %s. |
| 0x5E | Reputation | 1 | option [+0x38] | 0x4F75AD | 0x4840AB |  is sufficient to arise in the next rank. However, unfortunately, you are not wealthy e… |
| 0x5F | ? | 4 | forever | 0x4F75C2 | none (default) |  |
| 0x60 | Office ready | 2 | option [+0x39] | 0x500280 | 0x484117 |  This is to inform you that your trading office in %s is now ready for use.  The Board … |
| 0x61 | Trading Office upgrade | 2 | option [+0x39] | — | 0x484144 |  This is to inform you that the capacity of your trading office in %s has been extended… |
| 0x62 | Dividend | 2 | option [+0x39] | 0x4E8975 | 0x484178 |  shares of your busi_ness, thus re_ceives  |
| 0x63 | Expedition | 3 | option [+0x3A] | 0x4E79A3 | 0x48115F |  |
| 0x64 | Prince | 1 | option [+0x38] | 0x635C9F | 0x48435A | \l%s %s %s  \l\dThere are great supply shortages in our country at this time. We would … |
| 0x65 | Prince | 1 | option [+0x38] | 0x635DA9 | 0x4844E9 | \l%s %s %s  \l\dMeet my emissary by %d. %s. at the town gate in order to hand the %s ov… |
| 0x66 | Arrived | 3 | option [+0x3A] | 0x4E3E95 | 0x484683 | Your cart convoy from %s has arrived in %s. |
| 0x67 | Return | 3 | option [+0x3A] | 0x4E3B4B, 0x4E3CFC | 0x4846C0 | Your cart convoy from %s was unable to continue it's journey, as the destination of %s … |
| 0x68 | Ambush | 3 | option [+0x3A] | 0x4E3C6E | 0x4846F5 | Your cart convoy from %s has arrived in %s. |
| 0x69 | Fled | 3 | option [+0x3A] | 0x4E3D43 | 0x48473E | Everywhere is crawling with the Prince's troops! As we didn't know what on earth to do,… |
| 0x6A | Plundered | 2 | option [+0x39] | 0x6345D3 | 0x484764 |  plundered. Your share of the goods and gold amounts to  |
| 0x6B | Council Meeting | 1 | option [+0x38] | 0x4E9F8F, 0x4E9FBD | 0x484899 | an extra tax of %u\C will be levied to fill the town's coffers. A demand will shortly b… |
| 0x6C | Extra Tax | 1 | option [+0x38] | 0x4EAE01 | 0x4849C0 | As you did not have enough money you are required to pay the shortfall in the next 7 days. |
| 0x6D | Alderman | 1 | option [+0x38] | 0x4F7827 | 0x484AE8 | ,  The Hanseatic League council has long been observing your meteoric rise in establish… |
| 0x6E | Pirate hideaway | 1 | option [+0x38] | 0x4EC230 | 0x484D7A | \n\n\c\h%u_ (the picture of 0x51AC60, §4) |
| 0x6F | Reputation | 1 | option [+0x38] | 0x4EC4FC (−2), 0x4EC51C | 0x484DC9 | Your intervention has ensured completion of the overland trade route between %s and %s. |
| 0x70 | Unsuccessful | 1 | option [+0x38] | 0x4EB32B | 0x484DC9 | Your intervention has ensured completion of the overland trade route between %s and %s. |
| 0x71 | — | 4 | until record [+0x4] | — | none (default) |  |
| 0x72 | — | 4 | 28 days | 0x60EC1B, 0x60EC83 | none (default) |  |
| 0x73 | Theft | 2 | option [+0x39] | 0x4ECAEC | 0x485175 |  \lWe should employ more guards to prevent any more fiendish attacks. |
| 0x74 | Broken in | 2 | option [+0x39] | 0x4E5925 | 0x485303 |  However the ever vigilant guards were able to capture the culprit. He was immediately … |
| 0x75 | Fire | 2 | option [+0x39] | 0x500E8F | 0x4854BA |  \lOne of our warehouses has been lost in the town fire. |
| 0x76 | Auctioned off | 1 | option [+0x38] | — | 0x485604 | We have managed to sell your building (%$2$s) at the %$1$s Guild's auction. It was sold… |
| 0x77 | Hanse Day | 1 | option [+0x38] | 0x4EA72B, 0x4EA77F (−1), 0x4EA825, 0x4EA8B0, 0x4EA979 (−1) | 0x4857D8 | \cHanse Day was not called \l It is your duty as the Hanseatic League's Alderman to cal… |
| 0x78 | Hanse Day | 1 | option [+0x38] | 0x4EAB45 (−1), 0x53B40C (−1) | 0x485AE3 | \f1_On %d. %s %d the town of %s will be calling an extraordinary Hanse Day. The matter … |
| 0x79 | Repayment | 2 | option [+0x39] | 0x4DB652 | 0x485D0A | You should be lenient and release him from this debt, it would do your reputation much … |
| 0x7A | Baby boom | 2 | option [+0x39] | 0x53FFF4 | 0x485F3B | Diary Entry  Rejoice! Sing and shout from the rooftops! Today our darling daughter %s w… |
| 0x7B | Monument | 1 | option [+0x38] | 0x4ECDAE (−2), 0x4ECDBF (−1) | 0x485F91 |  It should forever remind us of one of the best Mayors the town of %s has ever had. |
| 0x7C | Manager | 2 | option [+0x39] | 0x53DED7 | 0x48635B |  \cManager gains experience  \lYour trade office manager in %s has gained much trading … |
| 0x7D | Bought | 1 | option [+0x38] | 0x4E3598 | 0x485604 | We have managed to sell your building (%$2$s) at the %$1$s Guild's auction. It was sold… |
| 0x7E | Kept | 1 | option [+0x38] | 0x4E36B3 | 0x485604 | We have managed to sell your building (%$2$s) at the %$1$s Guild's auction. It was sold… |
| 0x7F | Bought | 2 | option [+0x39] | 0x4E363A | 0x485604 | We have managed to sell your building (%$2$s) at the %$1$s Guild's auction. It was sold… |
| 0x80 | Overland trade | 1 | option [+0x38] | 0x4EC18F | 0x48604E |  Bring building materials to the town's traders in front of the town gates. Part delive… |
| 0x81 | Hulk | 2 | option [+0x39] | 0x4E22A8 (−1) | 0x4861BF | Hulk can now be built  It is with great pride that the shipyard in %s can announce to a… |
| 0x82 | Permission | 1 | option [+0x38] | 0x4F793D | 0x486222 |  Because of this you have been granted the right to create businesses in our town. Wish… |
| 0x83 | Impounding | 2 | option [+0x39] | 0x53F6D6 | 0x48116F |  |
| 0x84 | Order | 1 | option [+0x38] | 0x4EC2B2 | 0x486387 | ,  I hope you are aware of what you have let yourself in for here. You will be given a … |
| 0x85 | Prince | 1 | option [+0x38] | 0x6364E9 | 0x4845F5 | \l%s %s %s  \l\dYour delivery has helped me and my troops greatly. As agreed, here are … |
