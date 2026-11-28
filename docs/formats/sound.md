# The game's sound and music

What Patrician III plays and how it decides it, read from `Patrician3.exe` (GOG 1.1, English; addresses as in
`re/save_re/p3.asm`) and its files. The game plays everything with the Miles Sound System (`mss32.dll`); p3vita plays
it with SDL's audio (`src/app/audio.hpp`) and reads the files with `src/p3data/sound.hpp`. The roadmap's section 5 says
what is done.

## The files

- **Music and atmospheres**: MP3 files beside the game, in `Musik\` (76 MB; MPEG-1 layer III, 44,100 Hz, stereo,
  almost all at 128 kbit/s; the same in the English and the Spanish versions, whose `Musik\Tutorial\` alone has the
  tutorial's voices, 45 MB). Folders: `Atmos` (the atmospheres), `Gebaeude` (the buildings' music), `MenueMusic`
  (the main menu's and the score's), `RegionenMusic`, `Rendering` (the event videos' music), `SeekarteMusic` (the
  sea map's and the sea battles'), `StadtkarteMusic` (each town's own piece), `SeeschlachtWaves` (one WAV, unused:
  the archive has its own). On the Vita they go in `ux0:data/p3vita/Musik/`.
- **Sound effects**: 178 RIFF WAVE files in the archive (`musik\Add`, `BelagerungWaves`, `Gebaeude`, `MenueSounds`,
  `SeekarteWaves`, `SeeschlachtWaves`, `StadtkarteWaves`), Microsoft IMA ADPCM (format 0x11, 4 bits, 44,100 Hz; 172
  mono, 6 stereo), about 10 minutes in all (54 MB as 16-bit samples). An IMA ADPCM block starts with a 4-byte head
  per channel (the first sample, int16, and the step index, a byte, then a byte 0) and then 4-bit codes, the low
  nibble first; with two channels, 4 bytes (8 samples) of each in turn. The `fact` chunk gives the samples' count.
- **The event videos** (`Videos\*.sks` beside the game, «SK10», 142 MB, the same in both versions): videos of JPEG
  frames with their music from `Musik\Rendering` ([Videos] below; «The event videos» below). The introduction
  (`Intro_1.bik`, `Intro_2.bik`, `Intro_3.bik`) and the Alderman's end (`sound.cp0`) are Bink videos: [bink.md](bink.md).
- `P2.CFG` [OPTIONS]: `LSMUSIK`, `LSSOUND`, `LSVIDEO` (0..127; read at 0x45CE70, kept if 0..255), `SWAPSPEAKER`,
  `VIDEOS`. Without them: LSMUSIK 80 % of the options screen's `[Screen0] Musik=60` (options.ini), so 48; LSSOUND 80;
  LSVIDEO 80.

## scripts/sound.ini

Read with the game's own ini reader (0x4BE0B0 for a number, 0x4BE060 for a text; sections and keys in any case).

| Section | Keys | Read at | What |
|-|-|-|-|
| [SeaMap] | `Titel` = n; `TitelN`, `LoudnessN` (0..100, 100 without it) | 0x4276BD | the sea map's music (18) |
| [SeaMapAtmo] | `Titel0..1`, `Loudness0..1` | 0x427801 | the sea's atmosphere in summer and in winter |
| [TownMapAtmo] | `Titel0..2`, `Loudness0..2` (three, whatever `Titel` says) | 0x427630 | the town's atmosphere in summer, in winter and in the rain |
| [SeeschlachtAtmo] | `Titel0`, `Loudness0` | 0x42788E | a sea battle's atmosphere |
| [Region] | `Titel` = n; `Region0..6` (how many of the titles are each region's, in turn); `TitelN`, `LoudnessN` | 0x4274D8 | the regions' music (23: regions 0..4, then 5, the sea battles' three) |
| [Gebaeude] | `Titel` = n; `TitelN`; `m_BMusicVolumeInBuildings` | 0x441D02 | the buildings' music (12) |
| [Videos] | `VideoN`; `Volume` | 0x467321 | the event videos' music (37) |
| [Hauptmenu] | `Titel0`, `Titel1` | 0x42EE1E, 0x421866 | the main menu's music and the score's |
| [SoundListN] | `Count`, `Files`, `IDs` | 0x4439B0 | a list of sound effects: its variants |
| [SAMPLEn] | `SampleFile`, `Loudness` (100 without it) | 0x4439B0 | a sound effect |

The ini has 51 lists with 200 samples (`re/emu/sesion51/soundini.py` lists them); a list's samples have numbers of
their own (the list 7000: 7000, 7100, 7200). A list is loaded only when a screen asks for it («The sound effects»
below); one without `Files` or `IDs` (SoundList3100, the calm's, `Count=0`) isn't. The town's: «The town's
sounds» below. Still to read: the sea's 1000..5000 (0x4598xx..0x45A3xx: their variant by the world's rand() too), the
sea battles 60000.. and the sieges 61000.. (part 5).

iso.ini's «Sound Stuff»: `GebaeudeSoundListBase=10000`, `SoundsProGebaeude=10`, `GebaeudeTypLockTime=6000`,
`GebaeudeKanalLockTime=4000`, `GebaeudeMinDist=300`, `PanDist=500`, `VolDist=750`, `ChurchSoundList=12000`,
`ShipInOutSoundList=13000`, `BuildingCollapseList=9000`, `ShipSelSoundID=1000` (read at 0x588352). StadtDaten.ini:
each town's `NameDerStadtMusik` and `LautstaerkeDerMusik` (45 for all; read at 0x51E6BB). Rügenwald's says
`Ruegenwald.mp3`, but the file is `Rügenwald.mp3`: in the game that town has no piece of its own.

## The sound object (*0x6CBDB8)

| Offset | What |
|-|-|
| +0x0, +0x4 | the atmosphere's stream and the one fading out (at the sound's volume) |
| +0x8, +0xC | the music's stream and the one fading out (at the music's volume) |
| +0x10 | a building's music (at the sound's volume; closed when it ends, 0x442180) |
| +0x18 | 20 sample handles |
| +0x68 | Miles' digital driver: 0 without sound, and then nothing plays and 0x443690 gives 0 |
| +0x6C | Miles' «LowPass Filter» (cutoff 400 Hz, the float 0x66D640), on the atmospheres and the samples in a building |
| +0xCC | [Gebaeude]'s titles (0x441CD0) |
| +0x12C, +0x138 | the lists loaded (each its id and its variants' count) and their count |
| +0x1B8, +0x1BC | the music's and the sound's volumes (LSMUSIK, LSSOUND) |
| +0x1C4 | the level the music fading out stays at when it isn't closed (m_BMusicVolumeInBuildings, 3; 2 when 0) |
| +0x1C5 | in a building: the filter on |
| +0x1C6, +0x1C7 | a fade of the atmospheres, of the music |
| +0x1C8, +0x1CC, +0x1D0, +0x1D4 | the times those four streams' fades last moved |
| +0x1D8, +0x1D9, +0x1DA, +0x1DB | their loudness (0..100) |
| +0x1DC | the music fading out ends closed (else at [+0x1C4]) |
| +0x1DD | SWAPSPEAKER: a sample's pan is 127 − pan |
| +0x1DE | the tutorial on (its object made, 0x636A84 / 0x636B79; freed, 0x636C45): «The tutorial's speech» |
| +0x1DF | an event video's music plays (0x442460; also cleared by leaving a building, 0x443883) |
| +0x1E0 | a building's music plays: no music or atmosphere starts |

A stream's volume is `min(volume × loudness / 100, 127)` (the option's volume 0..127, its loudness 0..100); a
sample's, `min(loudness × (sound volume × its own volume / 127) / 100, 127)` (0x443542).

- **0x4426C0** (path, loudness, crossfade, loop, force): a piece of music. Nothing without the driver, nor (unless
  `force`) with `volume × loudness / 100` = 0. The streams that ended are closed first (0x442180). With `crossfade`:
  the 20 samples end, the music playing becomes the one fading out (from its volume, [+0x1DC] = 1), the new one starts
  at its volume, and the atmospheres are closed at once; if it can't be opened, on as without it. Without it: the
  atmosphere becomes the one fading out, the new music starts at 0 and fades in; the music it replaces is forgotten
  (Miles plays it on to its end). `loop`: the loop count 0 (for ever). It gives the piece's length in ms. The main
  menu (0x42F1F0) plays [Hauptmenu] Titel0 with (100, crossfade, loop, force); the score (0x421F9F) Titel1 with (100,
  crossfade, loop).
- **0x444030** (each frame with a fade): a fade moves a stream's volume by one for each `5000 / its full volume` ms
  since it last moved (5 s from 0 to its volume or back); the one coming in stops at its volume, the one going out is
  closed at 0 (or, the music without [+0x1DC], left at [+0x1C4]). The flag is cleared when the stream going out is
  done, even if the one coming in hasn't reached its volume yet.
- **0x442D10**: every stream closed at once, but a building's (the options' «OK» with the music's volume 0, 0x460135;
  quitting to the menu, 0x45FFD8; the score, 0x421F79).
- **0x442180**: the music, the atmosphere and a building's music closed once they ended. **0x442230**: whether a
  piece of music plays, after it.
- **0x442C20**: what is left of the music in ms (−1 without the driver, 0 without music). **0x442C60** (path): a
  file's length in ms.
- **0x442A10** (path, from, loudness): an atmosphere. Nothing without the driver, in a building, or with the sound's
  volume 0. The atmosphere playing becomes the one fading out; the new one starts at `from` ms, again and again
  (the loop count 0), at 0 fading in; the music playing fades out (closed). It gives its length less `from`. (An
  empty path: only the fading out.)
- **0x4436E0** (in, building): into a building's window (its [Gebaeude] title: 0 the tavern, 1 the office, 2 the
  shipyard, 3 the church, 4 the lender, 5 the market hall, 6 the guild, 7 the town hall, 8 the bath house, 9 the
  weaponsmith, 10 the town gate, 11 the barn; each window's two calls, 0x5A650A..0x5EBAD7): the filter on the
  atmospheres, the samples stopped, and 0x442280: unless a building's music plays, its title again and again at the
  sound's volume, the music playing let down to [+0x1C4] ([+0x1DC] = 0), [+0x1E0] set. Out of it: no filter, the
  music let down back as the one playing fading in, the building's music closed, [+0x1E0] cleared.
- **0x443690** (list id): its variants' count, 0 without the driver or with the list not loaded. The battles take
  `rand() % count` of the world's rand() when it isn't 0 (`Sailing::battle_sound`).

## The sound effects

The 20 channels of the sound object ([+0x18]; p3vita `GameSound::play_sample`), each with its sample's id ([+0x7C]), a
reservation ([+0x18C]) and a «world» flag ([+0x1A0]):

- **0x4439B0** (list, file): a list loaded: its samples' ids ([+0x124]), files ([+0x74]) and loudness ([+0x78]);
  a sample plays only once its list is loaded, and 0x443690 gives 0 for a list not loaded. Loaded when each screen is
  made: the main menu 8000 and 6000 (0x42ED3C); the sea map 1000..5000 (0x44AA42); the town view its buildings' lists
  (from iso.ini) and 60000..61100, the battles' and the sieges' (0x5884A6..); and the bath house's window 7000
  (0x5B1D41), alone: until it has been opened, the prayer (7100) and the spit (7200), samples of that list, don't
  sound (a bug; p3vita loads it before them with the fixes on).
- **0x443150** (sample, world, reserve, volume, pan, no start, force): nothing without the driver; without `force`,
  nothing in a building ([+0x1E0]) or with an event video ([+0x1DF]); the letters' 6000 not while one plays; nothing
  with the 20 channels playing. The sample's file read into a cache of 20 (0x4432D4..); `volume` −1 is 127, 0 nothing.
  A channel neither reserved nor playing: its pan (127 − pan with SWAPSPEAKER), unless `no start` its volume
  `min(loudness × (sound volume × volume / 127) / 100, 127)` and started (the streams serviced); `world`: [+0x1A0] set
  and, in a building, Miles' low-pass; `reserve`: [+0x18C] set. Its channel.
- **0x4430D0** (channel): its reservation and flag cleared. **0x442130**: how many channels play. **0x443110**:
  whether the prayer (7100) plays. **0x443940**: every channel stopped and freed (the town view's own first,
  0x59C010). 0x4426C0 with crossfade ends the 20 (their reservations stay); 0x4436E0 into a building stops them.

Who plays what (the interface's; the town's and the sea's are parts 4 and 5):

| Where | Sample | How |
|-|-|-|
| The main menu, an entry chosen (0x42FA82) | 8000 okbottun_menu.wav | not forced |
| A new letter (0x4D7B10 → 0x4D7C06) | 6000 Nachrichten.wav | forced, for the classes (0x6C0198) the player's [+0x26] bits 0..2 want |
| A game loaded (0x548C6E → 0x4D7D50) | 6000, for each unread letter ([+1] & 0x40) | as above (one sounds) |
| The bath taken (0x5B1EC1) | 7000 Badnehmen.wav | forced |
| The church's «Pray» (0x5A5B76) | 7100 Beten.wav | forced and reserved, if no channel plays; the four buttons off while it plays (0x5A5AF9); stopped when the window closes (0x5A5957) |
| The tavern's sailor spits (0x5CD6D9) | 7200 Rotzmitwuerg2.wav | forced, if no channel plays |
| A window can't close (0x462230, 0x4622F9, 0x462420) | 8001 alleButtons.WAV | (the viewer's Circle has no such case) |

**The interface's sounds** (*0x6DCCDC, made at 0x441FF1: 0x4C4130; 4 channels): the buttons' `HSoundID` (hover,
[+0x7C]) and `PSoundID` (pressed, [+0x78]) of the screens' ini (0x4B1EC0; −1 without, 0x670F74), indexes in the table
0x6BF118 (0 okbottun_menu.WAV, 1 alleButtons.WAV, 2..6 hawk.wav, 7..19 sound/sound02..14.wav, not in the data);
0x4C45A0 plays one on a free channel, at the sound's volume (0x4C4540 with `volume × 100 / 127` as a percentage of 127).
Only `PSoundID=1` is used: options.ini's buttons (BUTTON3, BUTTON4 the 149 × 36 ones, BUTTON6..10 the «−», «+», «←»
and «→», BUTTON14) — the options screen and the new game window, its details and its maps' window, which use them —,
mplayer.ini's and Stadtauswahl.ini's BUTTON4.

## The town's sounds

The town view (*0x6E51AC; p3vita `src/app/town_sounds.hpp`) reads iso.ini's [LIGHTNINGVIEW0] «Sound Stuff» at 0x588352
([+0xC7DC] GebaeudeSoundListBase 10000, [+0xC7E0] SoundsProGebaeude 10, [+0xC7D0] GebaeudeMinDist 300, [+0xC7D4]
PanDist 500, [+0xC7D8] VolDist 750, [+0xC7E4] GebaeudeTypLockTime 6000, [+0xC7E8] GebaeudeKanalLockTime 4000,
[+0xC994] BuildingCollapseList 9000, [+0xCBA4] ShipSelSoundID 1000, [+0xCBA0] ShipInOutSoundList 13000, [+0xCB98]
ChurchSoundList 12000) and loads the lists 13000, 12000, `10000 + 10 · type` for the 106 types, 9000 and
60000..61100. Its 17 slots ([+0xC998], 0x18 bytes: x, y, the offer's squared distance, the channel, its end, its type,
taken) are the buildings' (0..3) and the ships' (14..16); 0x59C010 forgets them and the types' waits ([+0xC7EC]).

- **0x594C00** (x, y, type: the view's pixels): a building cell's sound offered, from its class's step (0x592000 →
  +0x38): the default 0x552C10 after its «active» (+0x80; the workshops 0x54F710), and the sawmill's 0x556860, the
  foundry's 0x555190 and the fisherman's hut's 0x555B00 with their own; the type is the class's .let type
  ([[+0x74] + 0x2D], +0x50 0x54E930). The classes with a step and a list: the shipyard (01, 10010), the church (04),
  the lighthouse (15, 10210), the poorhouses (50, 10800), the sheep (55), cattle (56) and bees (59) farms, the smithy
  (5B), the mine (5F), the foundry (60), the pitch maker (61), the quarry (62, Ziegelei) and the sawmill (64)
  (`re/emu/sesion51/soundclasses.py`); the market stalls', the well's and the crane's classes (06/0A/37, 16: their
  +0x38 0x550370 does nothing) never sound, nor fire's list (type 0) but from a burning building's step (0x550A70 →
  0x5506D0 → 0x550CC9). Nothing without the list, with the type waiting ([+0xC7EC]), with the 4 taken or farther than
  GebaeudeMinDist from the view's middle; else (type ≠ 0) a slot offered and not started: the nearer of the two;
  else a free slot; else a not started farther one. ([+0x56C] with a type ≠ 0 leaves one slot: the fire's. [+0x56C] is
  set by the view's periodic 0x58B82E: the town shown's burning list [0x76A] not empty; `TownSounds::set_burning`,
  the living town's part 8.)
- **0x594770** (each frame): each offered slot not started: a variant (`rand() % count` of the world's rand() with
  more than one), at **0x594B50**'s volume (`127 − (dx² + dy²) · 127 / VolDist²`, 0 past it) and side (`dx · 64 /
  PanDist + 64`, 0..127) from the view's middle: 0x443150 (world, reserved). Its end: its length, and for a type ≠ 0
  `r % KanalLock + KanalLock / 2` more; the type's wait from its end `r % TypLock + TypLock / 2` (one rand() for
  both). Not played: the slot cleared.
- **0x5948D0** (each frame): the slots past their end with their sound done, released and cleared; with the view
  moved ([+0xC640] ≠ [+0xC648]...), the others' volume (0x443000) and side (0x4438D0) again.
- **0x59A090** (x, y, 0 out / 1 in: 0 a ship casting off, 0x6135C0 → 0x613720; 1 its sails furled coming in,
  0x615295, 0x61689C): with the town shown and a
  volume, ShipInOutSoundList + kind in the last free of the slots 14..16, unless the same kind's started this very ms.
- **The bells** (0x58B945..0x58BA5D, each frame with a town, by GetLocalTime): at minute 30 once an hour ([+0xCB9D])
  12001; at minute 0 once an hour ([+0xCB9C]) the strikes ([+0xCB94]) its hour (13..23: − 12; midnight none), then
  12000 (reserved, [+0xCB90]) each time the last one is done, one strike less.
- The ship chosen in the port (0x5958CD, 0x598AB9: after 0x495190), and in a battle's view (0x595948: after 0x608360
  on the battle and 0x56DE80; part 5): ShipSelSoundID (1000) at 127; a building fallen
  (0x599040 from the simulation: 0x4E1DBF.., the fires and the sales) its list 9000 by its place (0x5993AA: with the
  town view on the screen, a variant `rand() % count`, 0x594B50's volume and side at the cell's point, 0x443150 not
  kept; `TownSounds::collapse`, the living town's part 8; before it, 0x5990A2: the slots of a fire's sound on that
  building's cells stopped and cleared, `TownSounds::stop_fire`); the 4 special slots
  [+0xCB30] (0x594AA0, by an id; 0x594A20 stops it) only for the battles' (0x595B31).

## The event videos

**The files**: a head of 0x20 bytes («SK10», then the width, height, frames a second and frames' count as 32-bit
numbers, then zeros), the frames' table (each frame's offset and size, 8 bytes), then each frame a JPEG (JFIF) picture.
All 32 are 400 × 300 at 15 frames a second (1 to 371 frames; `schatz.sks` a single one). p3vita:
`src/p3data/sks_video.hpp` (stb_image for the JPEG).

**The player** is the game's Vto.dll (`SKDN_InitVideo`, `SKDN_GetVideoInfos`, `SKDN_StartVideo`,
`SKDN_RenderVideoFrame`, `SKDN_CloseVideo`, the Intel JPEG library ijl11.dll), driven by the event videos' window
*0x6CC7E8 (the game's end session's): its show 0x469AF0 opens the video of its index (animation.ini [Video] Name%i,
«Videos/Feuer.sks»; [+0x3B8]), makes a texture of its size and, whatever came of the video, plays its music
(0x46AAD3); each frame 0x46AD32 asks for a frame (0 a new one, 50 none due, 100 the end: closed, 0x46AD47) and draws it
in the window 400 wide in its middle; its hide closes it (0x46AC6F). Vto.dll's timing (0x10001580): the frame due is
(now − start) / (1000 / fps), the late ones skipped; past the last frame it shows the last one if it hadn't and then
ends; its clock is put back when the frame due is past what its file has read. p3vita: `src/app/video_player.hpp`,
`start_event_video` in main.cpp (`--video N` plays one at the start, to check it).

**The music** (sound.ini [Videos] Video0..36, the files of `Musik\Rendering`, `Volume=60`): **0x442460** (file,
loudness): with the sound and the videos' volume ([+0x1C0], P2.CFG LSVIDEO, 80 by default) not 0, every sample
stopped (the town view's sounds forgotten, 0x59C010), the music and the atmosphere paused and those fading out
closed, the video's music opened at `loudness · LSVIDEO / 100` (0..127) and played once ([+0x14], [+0x1DF] set).
**0x442690**, the music director's frame instead of all else while [+0x1DF] is set (0x42C098): with the video's
music ended, **0x4425D0**: it closed, the music paused back from 0 with its fade ([+0x1C7]), the atmosphere paused
going on, [+0x1DF] cleared. The window's hide (0x469510) calls 0x4425D0 itself (0x469542), whether the music ended or
not: so the video's music plays on after the video while its window stays open, and stops when the window closes.
The window's show plays the music whatever came of the video (0x46AAAC: also with the videos off). The options'
«Videos» volume and «Event videos» (P2.CFG VIDEOS, on by default: whether the window plays its videos) are p3vita's
settings `video_volume` and `event_videos`.

## The tutorial's speech

Each window of a tutorial's chapter has its spoken text: `WindowMp3_<i>` of `scripts/tutorial_spa.ini`
(`musik\tutorial\<chapter>_<window>fr.mp3`, the Spanish version's `Musik\Tutorial`, 159 files, 45 MB); the English
version's `tutorial_eng.ini` names `…uk.mp3` files it doesn't have, so its tutorial is silent. `[GameTutorialBase]
SpeechDelayMS=300` (the tutorial object's [+0x298], 0x636FC1).

- A window shown (0x637E20, the tutorial object's vtable 0x67B6A8 [+0x120]): the building's stream stopped and closed
  (0x4438A0); with its argument 1 (the arrows 0x637C20 and 0x637CF0, also when they stay on the same window; a
  chapter's start 0x637470; after the next chapter's load) the speech is due at *0x6DCCF8 (the frames' time summed,
  0x4BD1EC) + [+0x298] (three times that for a chapter's first window) ([+0x29C], [+0x2A0] cleared); with 0 (the game's
  screen made again, 0x429A40: a load, a display mode changed) not.
- The window's frame (0x637A70, each frame while it is there, on top of the game's screen): once the speech is due and
  not played, 0x637DF0 ([+0x138]): the window's WindowMp3, if not empty, through **0x442280** with 0xFFFF: the
  building's stream closed, the file opened in it at the sound's volume (nothing with the volume 0); with [+0x1DE] on,
  Miles' low-pass on the two atmospheres (not [+0x1C5]); the music moved to its fading slot, let down to [+0x1C4] and
  left there; [+0x1E0] set (no new music or atmosphere); played once (a building's music, [+0x1DE] off, again and
  again). Then the sound's fades (0x444030), which with [+0x1DE] on close the building's stream once it has ended.
- [+0x1DE] on also lets the samples play while [+0x1E0] holds the music back (0x443192), and keeps the building's
  stream when a building is left (0x443857; leaving still lifts the filter and the music and clears [+0x1E0]).
- The tutorial object is made at each tutorial's start (0x4ABE7D → 0x6369B0, the one before not freed) and freed only
  when the game ends (0x427CC4): [+0x1DE] stays on for every game after a tutorial.

Two bugs that only change what is heard, fixed with the fixes (`audio.cpp`, `main.cpp`): the speech over, the music
let down, the atmospheres low-passed and [+0x1E0] stay so until a building is left, so most of a chapter goes nearly
silent (with the fixes, out of a building, lifted once the speech ends); and [+0x1DE] stays on after the tutorial (with
the fixes, off for a game that isn't the tutorial's). p3vita: `GameSound::play_speech`, `stop_building_stream`,
`set_tutorial`; `tutorial_show` and the window's frame in main.cpp.

## The battles' sounds

A battle on the screen ([0x6E59CC] its slot) plays its sounds from the battles' code (the engine's, in p3vita): where
the list L has variants (0x443690: with the sound on and the town view's lists loaded), **one rand() of the world**,
then 0x595B00 (x, y · 11 / 17, L + rand() % variants) on the town view. The lists (sound.ini): 60000 the guns' fire
(0x61EF71), 60010 a hit (0x603735), 60020 the water (unused), 60030 a gun destroyed (0x603694), 60040 a ship sunk
(0x6035F6), 60050 debris in the water and 61080 a catapult's impact (a ball fallen, 0x6032A5/0x6032F8: by the town
view's cell under it, the classes 0xE or 0x13 the water's), 60060 the ramming (0x60911F), 60070 a reef (0x608C98),
60080 a sand bank (0x608D71, 0x6010C7), 60090 the boarding (0x61F1ED), 60100 the surrender (0x620B5E, the view's
own: a ship of another flagged 0x20, kept in its [+0x14B]); at a town 61020 the towers' cannon (0x5FE768), 61090 a
tower hit (0x5FFAE0), 61100 a tower falling (0x60154F). The sieges' are the siege view's (the town view's creatures,
p3vita's `TownLife`, `town_life_siege.cpp`), each at its creature's pixel ([+0xE], [+0x12]) with the same rand() and
0x595B00: 61000 a soldier's scream as he falls (0x55ED6B), 61010 / 61040 / 61060 the crossbow's / bow's / musket's
shot after its projectile (0x56289E, 0x5678F5, 0x572FC4), 61070 a swordsman's blow (0x578C1F), 61030 a trebuchet's
creak at its hold's end (0x566E88), 61050 the ram's blow at its frame 6 (0x57460B), 60030 a trebuchet's, the ram's
and the gate's wreck (0x564C10, 0x57451B, 0x57DDF3), 61080 / 60050 a stone (kind 3) or a splinter fallen on land /
on the water, on the map (0x577099, 0x577114, 0x57BB4x), 61020 a tower's cannon at its muzzle (0x62F0F0).

**0x595B00** (x, y, sample; al its answer), with the town view shown: 60060..60999 to **0x594AA0**, the 4 special
slots ([+0xCB30], after the 17): none again while one holds the same, none with the 4 taken (0); else at 127 in the
middle, reserved, its end its length (1, played or not). **They are freed only by 0x59C010** (every sample stopped:
a screen changed, the director's events), not by 0x5948D0, which goes over the 17: in a battle each of those sounds
is heard once. The others: by 0x594B50's volume and side (not played without volume, answering 1), in a free one of
the slots 4..13 (none: 0), reserved, its end its length (1). The boarding (0x61F1BF) keeps the answer in the ship's
[+0x14A] and asks again, with its rand(), while it is 0: so with the special slot held, every step. 0x594A20 (stop a
special slot's sound) has no caller. p3vita: the engine asks the viewer at once (`p3data::BattleSoundPlayer`, set
with `Sailing::set_battle_sound_player`; without it, as the oracle, every list has `battle_window.sound_variants`
variants and the answer is 0), `TownSounds::battle_sound`.

## The sea map's sounds

The sea map (*0x6CBDD8; p3vita `src/app/sea_sounds.hpp`) reads scrollmaps.ini's [Navmap0] PanDist (500, [+0x2B30]) and
VolDist (750, [+0x2B34]) and loads the lists 1000 (schiffklick), 2000 (Shipalarm), 3000 (Sturm1..4), 4000 (Schiff1..3)
and 5000 (hawk, moew1..8) when it is made (0x44A9D6..0x44AAC6). **Nothing loads 3200** (Eisberg1..2: no call of
0x4439B0 asks for it), so the icebergs are never heard (a bug; loaded with the fixes on); 3100 (the calms) has no files.
Its sounds are 0x459790 (kind, id, x, y, sub), which takes **one rand() of the world first**, whatever it does next,
its `f = rand() / 32768.0` choosing the variant (`_ftol(count · f)`):

- 1, a ship chosen by a click on the sea map (0x44FB40 at 0x45101B, the click hitting one ship; more open a choice):
  with no alarm sounding ([+0x2D14]), every sample stopped (0x443940), a variant of 1000 at the sound's volume as its
  volume ([*0x6CC3E8 + 0x23]: the effects' volume twice), in the middle.
- 2, the alarm of a ship in sight (0x50D2B0 ×5, from 0x50DC50 after each advance of the time, with its last argument:
  the local player's merchant with his [+0x3B] on, the letters' «Event notification»: a storm in sight of a slot, a
  fleeing ship taken into a place, either way along the list by x, or a pirate's two ships; p3vita's `fn_50d2b0`
  takes the world's rand() there and leaves the alarm to the viewer, `SaveGame::sea_alarm`): with one sounding, kept in a
  list of 4 ([+0x2CD8], [+0x2B50]) that nothing reads; else, unless the same ship's still lasts, those past their end
  released, 2000 at 127 in the middle, its end its length + 10 s, the mark [+0x2D14] set.
- 3, a weather's object in view (0x459380 at 0x459527, from the sea map's frame: the world's 16 weather slots at
  0x6DD7C0, their kind 0 a storm, 1 a calm, 2 an iceberg; when its box meets the window and its time [+0x2A28 + 4 · n]
  is past): not while an alarm sounds; the list (30 + kind) · 100 at its point's volume and side (0x45A5F0; not played
  with the volume 0), reserved, its end its length + 6 s. The point passed is its box's left top in the map's pixels
  (32 left and up of the object, and the window's top twice).
- 4, a ship in view (0x4516B0 at 0x451DD4, each frame, each ship drawn: its picture 5 pixels wider all round meeting
  the window): 4000 by its distance (its own volume, `0.8 · sound volume + 0.5`, is overwritten), its end its length +
  4 s + `f · 2 s` (16 bits). **The point it passes is on the screen**, its box's left top, while 0x45A5F0 takes the
  map's: the ships are only heard when the view is by the map's left top (a bug; fixed in the map's pixels).
- 5, the birds (5000 at `0.8 · sound volume + 0.5`): nothing calls it (it would count its entry before writing its end).

Each kind keeps 4 entries of 0x10 bytes ([+0x2B54] + 0x40 · (kind − 1): the channel, the point, a squared sum of the
point and the view's middle that nothing reads, the id, the end; the click's count [+0x2B44] never grows), the same id
not asked again while its end is ahead. **0x45A5F0**: from the view's middle (the window's [+0x2C], [+0x30] halves and
the map's scroll [+0x29E4], [+0x29E6]; the y less the window's top [+0x18]; the point read as unsigned 16 bits) the
volume `127 − d² · 127 / VolDist²` (0 past it) and the side `dx · 64 / PanDist + 64` (0..127). **0x45A470**, the first
thing of the sea map's frame (0x44DCE0 → 0x44DCFC): the mark [+0x2D14] cleared when none of the alarms plays (Miles'
status 4); with the view moved in the frame before ([+0x2B28], set when it scrolls, 0x44E7D6, and cleared right after
0x45A470), the weather's and the ships' entries' volume and side again.

## The music director (0x42C080)

Called each frame (0x401ABA: the screen *0x6CBA64, of 0x278 bytes, the game mode 1's — [0x6DFC1C] = [0x673CA8]: shown
by the main screen's frame 0x423840 and kept on in its own loop, its frame 0x401A90 reads three keys and runs the world
and the sea map itself; not a game of one player's, it goes with the network; 0x423D26: the main screen
*0x6CBB40; 0x45F25E: the options screen *0x6CBDF0; not the saved games' screen), on the main screen, whose
[+0x287C..0x28C8] hold what sound.ini's music sections say (loaded at 0x427400): [+0x2884] the next piece's time,
[+0x2888] the last piece's index, [+0x28B4] an atmosphere's length, [+0x28B8] its start, [+0x28C4] its time. Its
choices take **the world's rand() (0x639C03)**: `f = rand() / 32768.0` (0x66CB34) as a float, then `_ftol(count × f)`
or `_ftol(f × −15000.0)` (0x66CB30; −10000 0x66CB38, −5000 0x66CB3C). p3vita: `src/app/music_director.hpp`, with a
generator of its own (as for the buildings' gestures; roadmap section 8).

1. The fades (0x444030), if one goes on.
2. With the music's volume not 0 ([*0x6CC3E8 + 0x21], LSMUSIK) and [+0x2884] past: a piece. With the options screen,
   the screen *0x6CBA64 or the sea map (0x4B2200 on *0x6CBDD8) shown, one of [SeaMap]; else one of the region's of
   the town view's town ([*0x6E51AC + 0xC324]): the region from [0x6DDBC0 + 0x34 · town], StadtDaten.ini's table by
   the town's **index** (a bug: the table goes by the town's number, 0x6DE4B8); regions 0..4 their [Region] titles,
   above 4 the first title; without a town (0xFF, a battle) the sea battles' (Region5). The same index as [+0x2888]:
   again 20 s later, the atmosphere at once. Else played (0x4426C0 without crossfade, loop or force), the atmosphere
   at its end − 5 s, the next piece at its end + 40 s + `f · 15 s`.
3. At [+0x28C4]: with more than 5 s of music left, later by that. Else an atmosphere: with the town view shown
   (0x4B2200 on *0x6E51AC), a battle's ([SeeschlachtAtmo], at the loudness 100) with a battle on the screen
   ([0x6E59CC] ≠ 0xFF), else the rain's with a storm by the town (0x59C050: the town's [+0x9C4] & 2, the view's
   [+0xC7CC] & 2), else the winter's with the town's ice ([*0x6E51AC + 0x504] 2..5), else none with its tints
   (([+0xC1A8] | [+0xC178]) & 0xFF000000), else the summer's; at sea the winter's in November and December (the month
   of 0x5311D0 above 10), else the summer's. From `_ftol(length · f)` (0 with the music's volume 0); the next time at
   its end − 5 s.

**0x42C770** (kind, stop the samples, force), the events:
- 0, the town view shown (0x589010, its Show: 0x589035 with the samples stopped) and the town's weather changed
  (0x58F975, forced: 0x58F4E0, the view's weather, with its kind [+0xC184] changed — 2 rain or snow, the town's
  [0x9C4] & 6, else 1 the plague, its [0x2C8] & 8, else 3 fog, [0x9C4] & 1, else 0 —, or in rain or snow the rain's
  bit against the tint's target's alpha; before its colours move: the tint still the one before. It runs at once when
  a town is shown, 0x58A7AF in another town after 0x59B410 cleared the tint, 0x58A68B in the same one, before the town's
  own piece and the view's Show; then from each frame of the view, 0x58C103): with a piece playing (and not forced) the atmosphere at its end − 5 s and the next piece at its end +
  10 s + `f · 10 s`; else the next piece in 15 s + `f · 5 s` and the town's atmosphere as in 3 (its start a random
  point leaving at least the time to the next piece, 0 with the music's volume 0) — but played **the summer's with the
  ice and the winter's without it** (0x42CCD1, a bug; its length is the right one's); none: 0x442A10 with an empty
  path.
- 1, the sea map shown (0x44F680, its Show; 0x44F6B9): the same with the sea's atmosphere, also when the town view's
  town is past the towns' count (a battle's), and its next time at its end, not − 5 s.
- 2, a battle on the screen (0x589E02, the town view's town 0xFF): one of the sea battles' at once, with crossfade; the
  next piece at its end + 15 s + `f · 5 s` (the same `f`).

**0x42CD90** (town): the town's own piece (StadtDaten.ini's NameDerStadtMusik and LautstaerkeDerMusik, by its number
0x6DE4B8; Rügenwald's, `Ruegenwald.mp3`, isn't the file's name, `Rügenwald.mp3`: a bug), played as in 2; the next piece
at its end + 15 s + `f · 5 s`. From 0x58A4F0 (the town view's town) when its third argument is 1: only from the sea
map into a town where the player has a ship (not in the state 0x11) or an office (0x44A113..0x44A1B7), also the town
shown last (0x58A66F in 0x58A4F0's path for the same town, 0x58A910 in another's).

The options' «OK» (0x46010A): with the music's slider at 0 and a game, every music stopped (0x442D10) and, with the sea
map made, [+0x2884] now and [+0x28C4] now − 1 s; from 0 to more, both now. The game's main screen made (0x423385):
both 0.
