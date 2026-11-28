# The Bink videos

The game's introduction and the Alderman's end are Bink 1 videos (RAD Game Tools, revision «i»). The game has no
decoder of its own: it runs RAD's player `binkplay.exe` (beside the game; «BinkPlay V 1.0v», 1994-2000, its decoder
inside it) and waits for it. p3vita: `src/p3data/bink.{hpp,cpp}` (the container, the video, the audio), its tables
taken out of `binkplay.exe` (`bink_tables.inc`, by `re/emu/sesion58/binktables.py`); test `bink`.

## The files

| File | Version | Size | Picture | Frames | Audio |
|-|-|-|-|-|-|
| `Intro_1.bik` | English | 2.0 MB | 640 × 480 at 25 | 150 (6 s: «Patrician III — For those who don't remember, this is how it began...») | none |
| `Intro_2.bik` | English | 97.7 MB | 640 × 480 at 25 | 5200 (3 min 28 s) | 44,100 Hz stereo |
| `Intro_3.bik` | English | 0.5 MB | 640 × 480 at 25 | 76 (3 s) | none |
| `Intro_1.bik`, `Intro_3.bik` | Spanish | 740 bytes | 640 × 480 at 25 | 5 (empty) | none |
| `Intro_2.bik` | Spanish | 31.6 MB | 640 × 480 at 25 | 1377 (55 s) | 44,100 Hz stereo |
| `sound.cp0` | both | 14.7 MB | 640 × 350 at 15 | 451 (30 s: the Alderman's banquet) | 44,100 Hz stereo |
| `Trailer.bik` | both | 5.5 MB | 640 × 480 at 25 | 402 (16 s; the game never plays it) | 44,100 Hz stereo |

All with the video flags 0 (no alpha plane, not grey) and their audio track's flags 0xE000 (16 bits, stereo, a real
DFT, not a DCT).

## How the game plays them

- **The introduction**, when the game starts (0x4636A5..0x463840, after the window is made): unless the command line
  has `/nointro` (or [+0x2FC] of the application is set), it looks for `binkplay.exe` and the three `Intro_N.bik`
  (0x464730 each) and, with all four found, runs (CreateProcess, then WaitForSingleObject without a limit)
  `binkplay.exe Intro_1.bik Intro_2.bik Intro_3.bik /b2 /k /r /c /z /i101 /x0 /y0 /w-1 /h-1 /e10000000 /u1 /d508`
  (format 0x698920; `/d408` instead with `/lowintro` on the command line): the three one after the other,
  stretched to the whole screen (`/w-1 /h-1`) of 640 × 480 at true colour (`/d508`; 16-bit with `/d408`), on black
  (`/r`), without the cursor (`/c`), a window without a frame always on top (`/i101`), the sound through waveOut
  (`/z`), the DIB section's blitting (`/b2`), no reading thread (`/k`), a read buffer of 10,000,000 bytes (`/e`);
  `/u1` disables only the pause: the skip and the quit stay.
- **The Alderman's end**: the event videos' window's code 0x25 (0x469AF0 → 0x46A5C6..0x46A7DA) runs
  `binkplay.exe sound.cp0 /k /r /c /u1 /d508` (format 0x698D38; `/d408` with `/lowintro`) and waits for it: at its
  own size (640 × 350) on black at 640 × 480. After it, or without `binkplay.exe` or `sound.cp0`, the news line «You
  are Alderman» by the player's sex.

binkplay.exe's controls (its window's WM_CHAR, 0x401B35; the mouse does nothing): '.' on to the next file (its
[0x442BA4], also set at a file's last frame), Escape all ended, space the pause turned over and Enter the pause
ended (both taken away by `/u1`). Its sound is its own (DirectSound, or waveOut with `/z`), at full volume: the
game's volumes have no part in it.

p3vita (`src/app/bink_player.hpp`, `start_intro` and `start_alderman_video` in main.cpp): the viewer runs nothing
else while a Bink plays (the game waits for binkplay.exe with its window hidden); the picture at the scale of the
game's 640 × 480 screen fitted to the Vita's (725 × 544 for the introduction, 725 × 397 for `sound.cp0`) on black;
a tap or X does binkplay.exe's '.', Circle or Start its Escape; the sound through the game's sound object's mixer at
full volume, the game's own sound going on unheard meanwhile (binkplay.exe has the focus). The introduction's files
by the language: `Intro_N_eng.bik` or `Intro_N_spa.bik`, else `Intro_N.bik`, all three needed.

## The container

All numbers little-endian, 32 bits.

| Offset | What |
|-|-|
| 0 | «BIK» and the revision letter («i») |
| 4 | the file's size less 8 |
| 8 | the frames |
| 12 | the largest frame's size |
| 16 | the frames again |
| 20, 24 | width, height |
| 28, 32 | frames a second: numerator, denominator |
| 36 | the video's flags (0x00100000 an alpha plane, 0x00020000 grey) |
| 40 | the audio tracks, n |
| 44 | n × the largest decoded audio packet; n × (rate, 16 bits; flags, 16 bits: 0x4000 16 bits, 0x2000 stereo, 0x1000 a DCT); n × the track's id |
| then | the frames' offsets in the file, one more than the frames (the last the end); bit 0 a key frame |

A frame: for each audio track a size, then so many bytes of its packet (none: 0); the rest is the video.

## The video

The bits are read from the lowest bit of each byte up. A frame (revision «i») starts with 32 bits not used, then the
planes Y, Cr and Cb (the revisions from «h» on put Cr before Cb), Cr and Cb at half the width and height; each plane
ends on a 32-bit boundary. A plane is cut in 8 × 8 blocks and starts with the trees of its bundles; then, for each row
of blocks, the bundles read the values they need from then on (each when it has used all it read: a count of
log2(…) + 1 bits, 0 ending the bundle for the plane), and the row's blocks use them.

- **The bundles**: the block types, the 16 × 16 blocks' types, the colours, the patterns, the motion's x and y, the
  intra blocks' DCs, the inter blocks' DCs, the runs. Each (but the DCs) has a Huffman tree: one of 16 fixed codes
  (`kTreeLengths`, `kTreeCodes`: binkplay.exe 0x439D00, 0x439E08; at most 7 bits) and its symbols' order (4 bits the
  code; 0 the 4-bit codes in order; then the first symbols listed, or the order shuffled by rounds of merges). The
  colours take two symbols, the high nibble by one of 16 more trees chosen by the high nibble before. The block types
  have runs (the symbols 12 to 15: 4, 8, 12 and 32 times the last type; 0x435AE0). The DCs: the first in 11 bits
  (the inter ones 10 and a sign), the others as differences in groups of 8.
- **The blocks** (their types): 0 skipped (the frame before's), 1 scaled (a 16 × 16 block drawn from an 8 × 8 one of
  the run, intra, fill, pattern or raw types; the bundle has one type for two columns, and on its second row stands
  for it), 2 moved (the frame before's block at an offset), 3 runs (16 scan orders, `kPatterns`, 0x4352F0; runs of one
  colour or of colours each), 4 a residue (moved, then differences read in passes by a falling mask), 5 intra DCT,
  6 filled with a colour, 7 inter DCT (moved, then the DCT added), 8 a pattern of two colours, 9 raw (64 colours).
- **The DCT blocks**: the coefficients come in passes from the highest bit count down over lists of groups of 4 in
  the order `kScan` (0x43F958), then a quantizer (4 bits): the intra or inter dequantizers, by position
  (`kIntraQuant` 0x435BD4, `kInterQuant` 0x437BD4; 11 bits of fraction). binkplay.exe's IDCT (0x41D610 put, 0x41DA30
  put as 16 × 16, 0x41DEA0 added) dequantizes in its column pass (each coefficient, a 16-bit number, times its
  quantizer, >> 11), multiplies by 2896, 2217, 3784 and −5352 (>> 11; done by shifts and adds), rounds the row pass
  by (x + 0x7F) >> 8 and keeps the low byte: no clamping (also when added, and for the residue).

## The audio

A packet starts with the size of what it decodes to (as 16-bit samples), then its blocks, each ending on a 32-bit
boundary. With the real DFT the channels are interleaved and go through one transform: as one channel at their rates
together (88,200 for the game's), 4096 coefficients a block (2048 a channel; 512 below 22,050 Hz, 1024 below 44,100).
A block: the first two coefficients (the DC and the highest frequency's) as floats (5 bits a power of two, 23 bits
the mantissa, a sign), a quantizer of 8 bits for each band (25 at 88,200: the bands by `kCriticalFreqs`, 0x43F6F8;
the quantizer 10^(0.0664 · q) · 2 / (√4096 · 32768)), then the other coefficients in runs of 8 (or after a 1 of
`kAudioRuns`[4 bits] · 8, 0x43F884) with the bits of the run's values (4 bits; 0 all zero) and a sign after each value
not 0. The samples: x[n] = c0/2 + (−1)^n c1/2 + Σ (re_k cos(2πkn/N) + im_k sin(2πkn/N)); the last sixteenth of a
block is kept and faded into the next block's first sixteenth (linearly, by the sample's place), and the block gives
the other fifteen sixteenths (3840 values, 1920 stereo samples). Up to ±1.22 at full scale in the game's files:
clamped to 16 bits.

## Checked

`re/emu/sesion58/bink_check.sh` decodes every frame and compares it with FFmpeg's decoder (outside the repository,
`ffref.ps1`: `-f framecrc`, the Adler-32 of each frame's visible planes): the eight files, 7,666 frames, all equal;
the audio equal but for the floats' rounding (at most 0.03 of a 16-bit step).
