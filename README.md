# p3vita

A free reimplementation of the engine of **Patrician III** (Ascaron, 2003) for
the PS Vita, with a PC build for development.

The repository holds none of the game's files. Playing needs your own copy;
the reference version is GOG's (1.1), the one the
[P3Modding](https://p3modding.github.io/) project documents.

The plan of work is in [docs/roadmap.md](docs/roadmap.md) (in Spanish).

## Building (PC, from WSL or Linux)

```sh
source scripts/env.sh
cmake -S . -B build
cmake --build build -j 8
(cd build && ctest --output-on-failure)
```

## Tools

`cprtool` lists and extracts the contents of the game's CPR archives:

```sh
build/tools/cprtool/cprtool info    p2arch0_eng.cpr
build/tools/cprtool/cprtool list    p2arch0_eng.cpr [filter]
build/tools/cprtool/cprtool extract p2arch0_eng.cpr out/ [filter]
```

`p3img` checks that every image (AIM, BMP, TGA and JPG) decodes and exports any
of them as a PNG. The AIM format, Ascaron's own, is documented in
[docs/formats/aim.md](docs/formats/aim.md).

```sh
build/tools/p3img/p3img check p2arch0_spa.cpr
build/tools/p3img/p3img png   p2arch0_spa.cpr images/Options/Hauptmenu.jpg menu.png
build/tools/p3img/p3img png   p2arch0_spa.cpr images/Schiffe/page_schiffe.aim ships.png
```

`p3town` draws a town's map (format in [docs/formats/town.md](docs/formats/town.md));
with a last number, scaled down:

```sh
build/tools/p3town/p3town p2arch0_spa.cpr 0 town0.png
build/tools/p3town/p3town p2arch0_spa.cpr 0.editor town0_editor.png 4
build/tools/p3town/p3town p2arch0_spa.cpr 'missav/1.pat#3' town3_1300.png 4
```

The last line draws the town 3 of a saved game as it is in it (format in
[docs/formats/savegame.md](docs/formats/savegame.md)).

`p3save` lists the towns of a save and shows each one's store, its merchants
and its ships; `p3save texts EXE` prints the game's texts p3vita reads from an
executable:

```sh
build/tools/p3save/p3save p2arch0_spa.cpr missav/1.pat
build/tools/p3save/p3save p2arch0_spa.cpr missav/1.pat 9
build/tools/p3save/p3save p2arch0_spa.cpr missav/1.pat comerciantes
build/tools/p3save/p3save p2arch0_spa.cpr missav/1.pat barcos
```

`p3map` draws a save's sea map as a PNG:

```sh
build/tools/p3map/p3map p2arch0_eng.cpr missav/1.pat map.png p2arch0_spa.cpr
```

## Building for the Vita

First install VitaSDK (once, without sudo, in `~/vitasdk`):

```sh
bash scripts/setup-vitasdk.sh
```

Then each build leaves the VPK in `dist/p3vita.vpk`:

```sh
bash scripts/build-vita.sh
```

To try it on the console (with HENkaku or Enso):

1. Install `p3vita.vpk` with VitaShell.
2. Copy `p2arch0_eng.cpr` from your installation of the game to
   `ux0:data/p3vita/`; it is the base of every version. For the Spanish version
   copy `p2arch0_spa.cpr` too, which is mounted on top (Spanish texts, names and
   fonts). With only the Spanish one it starts, but data are missing.
3. Copy `Patrician3.exe` of the same installation to `ux0:data/p3vita/` too: the
   interface's texts come from it (the Spanish version's, to have them in
   Spanish; GOG 1.1's English one works as well). Without it the viewer uses its
   own texts. To be able to choose English in the options, also copy the English
   version's `Patrician3.exe` named `Patrician3_eng.exe` (the Spanish one may be
   `Patrician3.exe` or `Patrician3_spa.exe`). The first time it starts with each
   language, the viewer takes the texts it uses out of the exe and keeps them in
   a small file (`p3vita-texts-es.bin`, `p3vita-texts-en.bin`); afterwards it
   reads only that file.
4. For the music, copy the game's `Musik` folder (76 MB; the same in every
   version) to `ux0:data/p3vita/Musik/`; the Spanish version's has a
   `Tutorial` folder more (45 MB), the tutorial's speech (the English version
   has none: its tutorial is silent).
   Without it there is no music. (On the PC the viewer looks for it in the data
   folder and beside the archive given with `--cpr`.)
5. For the event videos, copy the game's `Videos` folder (142 MB, the same in
   every version) to `ux0:data/p3vita/Videos/`. Without it the events show no
   video. (`--video N` plays the event video N at the start, to check it.)
6. For the introduction, copy the game's `Intro_1.bik`, `Intro_2.bik` and
   `Intro_3.bik` (beside its exe) to `ux0:data/p3vita/`: the Spanish
   version's (31.6 MB; its Intro_1 and Intro_3 are empty) as they are, the
   English version's (100 MB) as `Intro_1_eng.bik`, `Intro_2_eng.bik` and
   `Intro_3_eng.bik` (or as they are, with only that language); the viewer
   plays those of its language before the main menu, as the game does. A tap
   or X goes on to the next one, Circle or Start ends it. For the Alderman's
   end, copy `sound.cp0` (14.7 MB, the same in every version). Without them it
   goes on without the videos. (On the PC `--no-intro` leaves the introduction
   out, as the game's `/nointro`; `--bink FILE` plays a Bink at the start.)

## The viewer

For now it is a viewer of the towns where you can already trade, sail and
look after your ship. It starts in Lübeck as the game of 1300 starts
(`missav/1.pat`), with the player's merchant (Georg Stromberg, 30,000 coins) and
a ship in the port. Time passes as in the game at normal speed (a day a
minute) and the bar shows the date. The D-pad or the left stick move the camera,
dragging a finger scrolls the map, L and R set the game's speed (slower, faster)
and Start (or the panel's gear) opens the
game's options screen: its settings (the first two the viewer's: the language,
Spanish or English, and fixing the game's bugs; the music's and the sound's
volumes, heard at once as their sliders move, and inverting the stereo; the game
speed and the tooltips; the others not yet), «Load game» and «Save game» (the game's saved
games' screen: the saves by name, as the game's, in
`ux0:data/p3vita/savegames/ein/`; Triangle writes the name), «Quit» (to the
main menu), «Cancel» (Circle) and «OK» (Start); while it is open the game
stops. On the main menu's book, «Campaign» opens the game's campaign screen:
the seven campaigns and scenarios with their picture and text (up and down
choose one, L and R move its text, a touch chooses and a second touch starts
it), «Start» (X) begins it from its own save as the game does, «Details»
(Square) the new game's details, «Back» (Circle) to the book. «Tutorial»
opens its five chapters the same way; in a chapter its steps show in a strip
at the bottom of the town view, with the part of the screen they talk about
outlined: its arrows (or the right stick, up and down) go through them, and
past the last one to the next chapter. The
hints on the screen show the buttons with their symbols (✕, ○, □, △); the rear
touch pad isn't used.

**In a town**, as in the game, you go into its buildings: touch one, or bring it
to the middle of the screen (it glows and shows its name, the game's) and press
X. The Market Hall is the market; your office (drawn where you have one)
opens its window (the balance, its goods and weapons, the warehouse and its
guards, the administrator's orders); the tavern hires sailors and captains; the
repair dock repairs your ships, and the shipyard has five pages (its side
menu's buttons): repair, order a ship, cancel an order, upgrade a ship and
rename one (left and right go through the game's names; Square types another,
with the Vita's keyboard, and X ends it). The moneylender has six pages: take
out a loan, pay one off, grant one to a townsman (the interest with
left and right; only where you have an office), the loans you granted, and buy
and sell company shares. X with no building in the middle opens the market.
Touching a building of yours opens its window: demolish it or auction it, with
the game's questions. Circle opens the messages. The way to Alderman goes
through the game's own windows: the town hall's pages (the Hanse's tasks, the
elections) and the town gate's «Overland route» (a road's materials: up and
down choose the material, left and right the amount, X hands it over).

**The side panel** on the right is the game's: the town's minimap (touch or
drag on it to move the view), its row of icons (the ship list, the game's
speed, the messages, building, leaving the town for the sea map and the menu),
its four ship buttons (your ships in port and at sea, your convoys in port and
at sea: each touch goes to the next one) and, under them, the room of its
menus. The tab on its border folds it and unfolds it; the arrow under the tab
shows the sea's minimap in the town instead of the town's (off on the sea map,
as in the game). With the buttons, Select
goes onto it: left and right go along its icons and ship buttons, up and down
between both rows, X does it, Circle or Select leave it. While a finger is on a
button, or the pad points at it, its tooltip (the game's) shows. The top bar is
the game's too: the inhabitants (the man: touching it opens the town's citizens
by class, with their mood, the beggars and the shortage of dwellings), the town,
your buildings there (the house: touching it shades the competition's buildings,
and again to undo it), your money, the date and the hourglass, which opens the
chronicle (also over a battle), in the game's places and font; the buttons' hints
go in its gaps, either side of the town's name.

**The ship list** (the panel's first icon; a town's lighthouse shows the ships
in its port, the other merchants' too) is the game's parchment window over the
town or the sea map: each ship with its type, where it is, its hull, its cargo
and the cargo's worth in coins (Square, or its button, shows the crew and the
weapons instead) and its convoy. A touch chooses a ship (its menu opens in the
panel; another merchant's ship shows its owner, its figures as you can guess
them and the ship through a telescope); a second touch or its row's arrow goes to it (a lost ship's cross
removes it); a long touch on a row of yours adds it to the ships chosen or takes
it out (the game's Ctrl), and with several the panel lists them. A ship in a
convoy shows its convoy first (yours: the convoy's head, its ships, its goods
and trade route), touched again the ship alone. With the buttons it works as
with a finger: up and down move along the rows, X chooses the row's ship and X
again goes to it, Select adds it to the ships chosen or takes it out; L and R
set the game's speed, as in a building's window. Triangle, or
the button after «Sort by:», changes the order; drag the rows or the scroll bar
to move them; Circle, the close button or a touch out of the window closes it.

**The ship menu** (a ship button, or a ship of the ship list) has the game's six
pages, by its buttons or with L and R: the goods (the hold's barrel, each ware
with its average price; drag the list to move it), the crew (morale, the
weekly wage, the sailors with the least and the most it takes; dismissing
sailors and the captain, his skills), the deck (its pieces in their slots), the
convoy (showing the one it is in) and the trade route (its stops: each one's
town, its goods and its mode; the route on or off). Up and down choose a row,
left and right the amount, X does it. Its head, as the game's, says where the
ship is or where it goes and in how many days, its speed, hull, crew and
firepower, and shows its hold in a barrel. A ship of a convoy of yours shows the
convoy first (its sums, its ships, its goods and trade route). «Form convoy»
(its button, or Square) opens the game's convoy window over the town: forming a
private convoy, a public one (its destination chosen in the game's list of
towns) or joining a convoy of the town; touch a row, then «OK» (with the
buttons: up and down pick a row, X is «OK», Circle closes it; in the list of
towns up and down, left and right a page, X chooses). «Leave convoy» (its
button, or Square in a convoy) asks first. With several ships chosen the menu
lists them, the head of the row's ship above (up and down move along the rows,
X chooses its ship alone), and «form convoy» (or Square) makes them a convoy.

**The messages** (the panel's scroll, or Circle): the game's menu in the panel's
room, with its buttons for the official and personal letters and the trade
information (or left and right), the settings and delete; touching a letter, or
X, opens it in the game's message window over the town (up and down go through
the letters, the sticks or a drag move its text, X and Triangle are its buttons,
Square deletes it, Circle closes it and then the messages; L and R the game's
speed, as in the other windows over the town). The public news (the chronicle)
are the top bar's hourglass, as in the game. Select opens the letters' settings,
as the game's: how long each kind is kept, its notice and sound, and the events'
sound (up and down choose a row, left is the game's «−» and right its «+», X
changes the row, Circle closes it, which sends them to the game). Over a battle,
where the panel is the battle's (no messages' icon, as in the game), the hourglass
opens the chronicle's window alone (up and down move it, Circle or a touch out of
it closes it).

**The statistics** (touching the money on the top bar, as in the game): the game's menu in the panel's room (its four
tabs: the company overview, the competition, the town data and the town comparison; the page's entries) and the
game's window over the town: the balance (income and expenditure of the last 4 weeks or 3, 6, 12 months), the graphs of
the company's wealth, its ships and its production (4 weeks, 6 months, 2 years, or the whole game after its second
year) with their axes, dates and legend, and the goods' supply in a town of your offices (its button by the close one
shows that town; «<», «>» and «Choose town» the others); the competition: the company value, loading capacity and
popularity of up to four merchants (6 months, 2 years or the whole game), with the averages of all of them; the town
comparison: every town's residents, and the residents, ship traffic, production and stock of a ware of up to four
towns, with the largest and the smallest town; and the town data: a town's residents by class, how their needs are
covered, their quality of life, and the export balance, production and stock of up to four wares, with the classes'
residents beside them. Touch the tabs, the entries and the window's buttons; with the buttons, left and right choose
the page, up and down the entry, Triangle the period (the supply's town), L and R set the game's speed as in the other
windows, Circle closes them. In the competition and the towns' pages, a merchant's, town's or ware's button under the
graph (and the ware's or the town's below them) opens the game's list of the others, sorted by name or, with its
button (or Triangle), by the graph's value, to put another one in its place or to leave it empty (with the buttons:
Square goes to the next button, X opens its list; in the list up and down, left and right a page, X chooses). Drag the
towns' residents, or touch their scroll bar, to see the rest.

**On the sea map** the panel stays: the sea's minimap (touch or drag to move the
map), the ship buttons (a ship at sea is chosen and centred; one in port takes
you to its town), the chosen ship's menu (Square takes the next ship) and the
messages. Building and leaving the town are off there, as in the game.

**A battle you direct** (its question's «Steer manually»): touch a ship of yours to
choose it alone (hold the finger on another to add it or take it out; L and R the
previous or next one), the water to send the chosen ships there, an enemy to
attack it; hold still and then drag for a held order; X fires, Triangle chooses
them all, up and down set the sails. The panel is the game's: the battle's
minimap, its action row (choose all, capture, plunder, the white flag, flee or,
once the enemy is gone, leave the battle; the sea map's icon gives the battle to
the computer) and the ship menu of the ships chosen, as the game's: one ship's
deck (its fire button and its sails' rope) and its other pages by their buttons,
several ships' list (a row chooses its ship alone), and «show convoy» (or Square)
chooses the whole convoy and lists it.

**Building** (the panel's hammer): the game's build menu with its five
categories (houses and warehouses, public buildings, military ones for the
mayor, and the two groups of businesses the town can produce); L and R, or
touching them, change the category, up and down and X (or a touch) choose a
building. Its page shows its costs, the days of works, the materials, the well's
or the streets' share and why it can't be built, as the game's. The streets, the
well and the town wall have a button of their own; any other building is placed
in the town: the areas where it fits are marked green (also on the minimap),
touch where it goes and drag it, green where it fits and red where it doesn't
(with the pad, the cross or the right stick move it cell by cell, the view
following it, while the left stick moves the view), and its button or X builds
it. Circle goes back to the menu, and
closes it.

In a building, as in the game, its picture shows alone and its side menu, in
the panel, opens its pages (touch a button, or up and down when the page has no
rows of its own). In a page up and down choose the row, left and right the
amount, X does it, Select takes the next ship (in the two ships' window, the
other ship) and Circle goes back to the picture, then closes it; the rows and
the buttons at its foot can be touched too. L and R set the game's speed. What each
window lists and sends is the game's (`src/p3data/player_actions.hpp`).

**The market**: the stock, the price of buying and selling a unit and what your
ship carries. Up and down choose the ware, left and right the amount (1, 5, 50
or all, as the game's window), X buys, Square sells, Select takes the next ship
in the port (or convoy of yours: it trades with your ships in it) and Circle
closes it. A row and the buttons at its foot can be touched too. The prices,
the limits (store, hold and money) and the average price of the cargo are the
game's. In a town where you have an office, L and R go through what is traded:
ship (or convoy) and town, office and town, ship (or convoy) and office, and the
ship's weapons and pieces with the office.

Triangle switches between the town and the **sea map**, with the towns and the
ships (yours has a mark; touching a town chooses it and Triangle goes into it).
As in the game, touching one of your ships at sea chooses it (several there at
once: the ship list with them), and touching a town where your ships are in
port chooses the ship (several: the ship list of that port).
On the sea map X sends your ship to the chosen town (touch a town to choose it):
it leaves the port, sails the game's route (its course is drawn) and enters the
port of destination, where it can trade. Square chooses another of your ships (the
panel's ship menu shows it, with what it does); L and R, or Select going round, change the game's speed (slowed, very
slow, slow, normal, fast, very fast and fast forward: the hourglass's tooltip says which). Touching the sea starts a
route by points (each touch a point); its two buttons at the map's bottom clear it (Circle) or send the ship along it
(X). The game's news lines hang under the top bar: its own on the left, the new letters' on the right (the messages'
icon blinks); each stays 12 seconds.
Without a game loaded, Select goes through the town's template with all the
designer's buildings (`.editor`) and with the terrain only (`.town`).

On the PC: the arrows, Page Up / Page Down, Enter (go into the building, or set
sail), E (map), F (templates), M (market), C (buy), V (sell), B (mailbox), Tab,
+ and − (speed) and Esc.

## Thanks

The file formats and the game's mechanics are based on the reverse engineering
documentation of [P3Modding](https://github.com/P3Modding).
