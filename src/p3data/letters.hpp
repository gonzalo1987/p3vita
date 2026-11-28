#pragma once

// The text of a letter, as the game's letter window composes it (0x47F3B0;
// docs/formats/mail.md, §4): a header with the town and the date, then a body
// by type, from the game's texts (GameTexts::raw_at, by their address in the
// English exe) and the letter's fields.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "p3data/game_texts.hpp"
#include "p3data/savegame.hpp"

namespace p3::data {

// The raw text of mailbox entry `entry` (Windows-1252 with the game's control
// codes, 0 bytes inside included, as the window gets it) for the local player
// (save.player); nullopt for the types without a letter text (the composer's
// default case: news for the chronicle, the mission interpreter's records...)
// and for a type not rewritten yet (letter_type_rewritten: all but the
// offers 0x1E/0x1F, which only operation 0x5F, a player's action, sends).
std::optional<std::string> compose_letter(const SaveGame& save, const GameTexts& texts, uint16_t entry);

// What the game's composer writes into the save when it shows a letter: a
// loan's date (0x12, 0x26) past its month's end moved to the next month's 1st
// (0x47FDB3); the women's list's bit of a woman player's first name (0x21,
// 0x22: 0x4F6420). The viewer calls it when it shows a letter, as the game.
void letter_viewed(SaveGame& save, uint16_t entry);

// Whether compose_letter has the type's case (rewritten and checked so far).
bool letter_type_rewritten(uint8_t type);

// Whether the type has a letter text at all (0x47F3B0's table 0x48664C).
bool letter_has_text(uint8_t type);

// The letter window's list (0x47C520, which first removes the player's old
// letters, 0x4D6780): the local player's letters of one class (its tabs 1..3:
// official writings, personal letters, trading information; letter_class),
// in the order of the chain, newest first.
std::vector<uint16_t> letter_rows(const SaveGame& save, uint8_t tab);

// A row of the list as 0x47D570 draws it, raw (Windows-1252): the town (the
// table 0x6DDA00 by the letter's [+0x5], an index taken as a number: the bug
// of compose_letter), the date «DD.MM.YYYY» and the title (0x6A52D0 by type;
// for 0x3C..0x40 the first string of the letter's buffer).
struct LetterRow {
	std::string town;
	std::string date;
	std::string title;
	bool unread = false;  // The month's bit 0x80.
};
LetterRow letter_row(const SaveGame& save, const GameTexts& texts, uint16_t entry);

// The window's tab names (0x6B2DD8: 0 «Public news», 1..3 the classes),
// raw. The Spanish exe repeats the first class's name for tab 0.
const std::string& letter_tab_name(const GameTexts& texts, uint8_t tab);

// The new letter's line (0x4D7B10: «Official writing: %s» with the title,
// by its class 1..3), raw; empty for the other classes. The game shows it
// only when the local player's [+0x26] has the class's bit 8, 0x10 or 0x20
// (letter_notice_wanted).
std::string letter_notice(const SaveGame& save, const GameTexts& texts, uint16_t entry);
bool letter_notice_wanted(const SaveGame& save, uint16_t entry);

// The chronicle, as 0x47DD40 composes it for its text window, raw: a title
// with today's date («\c\f2_chronicle of 1. Apr 1362»), then the news of the
// list −2 (the letters sent to kLetterToChronicle, newest first), a header
// with each new date and a line per news by its type (21 types have one; the
// others make an empty line), each followed by the game's ornament
// («\c\t16063_», a picture). The Spanish exe's code differs in two cases (the
// siege's 0x38 passes the days first; the expedition's 0x56 takes the
// capitalized articles).
std::string compose_chronicle(const SaveGame& save, const GameTexts& texts);

// What composing the chronicle writes into the save: 0x4F6420 sets the bit
// 0x80 of [+0x1C] of each woman it names (and clears it for a man). The viewer
// calls it when it shows the chronicle, as the game.
void chronicle_viewed(SaveGame& save, const GameTexts& texts);

// The game's ticker line (0x5483D0 on the real-time object 0x6DF2F0, which
// 0x548CA0 calls for the local player): the text of `kind` (0..0x2A) with its
// argument `e` (a ship, a town or a number, by kind), raw; an empty text
// when the game shows an empty line (a ship past the ships...), nullopt when
// it shows nothing (12 kinds have no line in this build; 0x2A, «The
// Hanseatic League is blockading %s», only while the game isn't running: a
// game bug, shown with fix_game_bugs()).
std::optional<std::string> compose_ticker(const SaveGame& save, const GameTexts& texts, uint8_t kind, uint16_t e);
// The same for a line of the queue (take_ticker), also the game's own lines.
std::optional<std::string> compose_ticker(const SaveGame& save, const GameTexts& texts, const SaveGame::TickerLine& line);

// The news line the event videos' window gives with the videos off (0x469AF0's jump table 0x46AB50, then 0x42B4C0)
// for its code, a, b and its first string (raw), raw; the Alderman's (0x25) after his video (0x46A81E). nullopt for
// the codes shown in the window anyway (0x0F, 0x10, 0x19, 0x1A); an empty text for the codes without one (0x1B, 0x1C,
// past 0x25).
std::optional<std::string> compose_event_news(const SaveGame& save, const GameTexts& texts, uint32_t code, uint16_t a,
	uint16_t b, const std::string& first);

// 0x49A0F0 (the goal of the game's settings, *0x6CC3E8: its [+0xF] and its time limit [+0x8]): «%s » with the goal's
// name (0x69AA10 + 4 · goal, the game doesn't check it; 0x6B2D3C for 6), «of» and « » after it for the goals 6 and 7,
// then the time limit's text (0x69ABEC + 4 · limit for 0..14, 0x6B2D1C + 4 · (limit − 16) for 16..18); for 15 or past
// 18 the whole line is the string 0x6D1C84 (the first byte of a wide string: «d», «e» in the Spanish exe). Raw.
std::string goal_line(const SaveGame& save, const GameTexts& texts);

// What the event videos' window's drawing (0x4674E0, its jump table 0x4692E4) writes on its parchment for the code,
// a, b and the window's two strings (0x469AF0 keeps them in [+0x374] and [+0x378]): with the videos off only the end
// (0x0F the local player achieved the goal; 0x10 another merchant a did, or nobody: a past the world's merchants) and a
// mission won or lost (0x19, 0x1A) open it; with them on, every code. Its title (raw, «\c\f4_...») from the picture's
// height down (300: 40, 30 or 20 lower by the code) and its text (raw; none for some codes) under the title, 10 or 0
// lower. Each in a text box (0x420A10) 20 in from the window's left, its width less 40. Checked against the game's in
// the 12 saves and both languages by scripts/event-window-check.sh.
struct EventWindowText {
	std::string title;
	std::string text;
	int title_y = 0;  // Below the picture's height.
	int gap = 0;  // Between the title's last line and the text.
};
EventWindowText compose_event_window(const SaveGame& save, const GameTexts& texts, uint32_t code, uint16_t a,
	uint16_t b, const std::string& first, const std::string& second);

// What the end screen (*0x6CBB30) writes, prepared by 0x421F30 (`has_winner` and `winner`: the game screen's [+0x263A]
// and [+0x2638], kept in its [+0x34C] and [+0x347]; the ranking 0x4220D0 then, fn_4220d0) and drawn by 0x4218F0: its
// title «Game   ends» (0x69B238); in a campaign (the settings' [+0xD] 5) or with a goal ([+0xF] not 0) the line
// «%s %s has achieved the game objective.» with the winner's names ([+0xE8], [+0xE4]) or «The game objective was not
// achieved.», and without a campaign the goal's line in brackets under it; the columns' heads (0x69B21C..0x69B234);
// and the first 8 rows of the ranking (the game doesn't look at their «shown»): the place, «%s %s %s %s %s from %s.»
// (0x69D960: «The» by the merchant's sex, his title's adjective 0x6A0C18 by 0x4F9430, his rank in his home town by his
// sex 0x6A0608, his names, his home town) and the seven numbers, in white, red for another human (not [+0x1C]) and
// blue (0xFF5555FF) for the local player; the row's words with that colour's alpha 0xC0. All raw.
struct EndScreenText {
	std::string title;
	std::string subtitle;  // Empty when not written.
	std::string goal;  // «(…)», empty when not written.
	std::string heads[7];
	struct Row {
		std::string place;
		std::string words;
		std::string numbers[7];
		uint32_t colour = 0xFFFFFFFF;  // ARGB.
	};
	std::vector<Row> rows;
};
EndScreenText compose_end_screen(const SaveGame& save, const GameTexts& texts, bool has_winner, uint8_t winner);

// A letter's text as the game's text box reads it (0x462540): paragraphs
// (at each '\n'; a 0 byte ends the text) with the alignment set by the codes
// \l (left), \r (right) and \c (centre), which stays for the next ones, in
// UTF-8 without the other codes: \fN_ (a font: kept in `font`), \d (the next
// letter as a drop cap: the letter stays), \tN_ (a picture by its number: in the text as kTextPicture N
// kTextPictureEnd, game_texts.hpp, and its number in `picture`), \hN_ (a picture made for the letter: out, its number
// in `picture`), \C, \B and \L (the coin's, a barrel's and a load's signs: the bytes below), and
// '_' (where a word may be split with a hyphen: kLetterSoftHyphen). The
// carriage returns of the mission letters are dropped.
constexpr char kLetterCoin = kTextCoin;
constexpr char kLetterBarrel = kTextBarrel;
constexpr char kLetterLoad = kTextLoad;
constexpr char kLetterSoftHyphen = '\x1F';
struct LetterParagraph {
	enum Align : uint8_t { Left = 1, Right = 2, Center = 3 };
	Align align = Left;
	uint8_t font = 0;
	int picture = -1;  // The last picture's number (the chronicle's ornament: 16063).
	// Whether that picture is \hN_, one made for the letter (kLetterMapPicture),
	// rather than \tN_, one of the game's graphics by its TEX number.
	bool made_picture = false;
	// Its drop cap (0x4626C5: «\d» and a capital A..Z at the paragraph's start): the letter, drawn as its picture
	// (parchment.ini [TEXCOL0], images/grossbuchstaben: the letter − 'A'), taken out of the text; 0 for none.
	char drop_cap = 0;
	std::string text;
};
std::vector<LetterParagraph> letter_paragraphs(const std::string& raw);

// The picture's number in the text of the letters 0x46 (a map) and 0x6E (a
// pirate nest): the game writes there the handle of the texture 0x51AC60
// made for it (sgl_CreateMemoryTexture's, which depends on the textures the
// game has made before), p3vita this number; the viewer makes the picture
// with letter_map_picture (letter_picture.hpp), and the letter oracle's stub
// of 0x51AC60 returns this number.
constexpr int kLetterMapPicture = 1;

// 0x512B20 (on the names object 0x6DDAA0): a name of the game's ship names ([+0xD8] of them), then of the players'
// (up to [+0xDA]: none after a load, 0x5121C0 undoes them; the operations 0x2D and 0x2E add them,
// SaveGame::player_ship_names), and past them a ship type's word by (~n) & 3 (0x6C0CB4: «snaikka», «crayer», «cog»,
// «hulk»). Raw, in the game's language.
std::string ship_list_name(const SaveGame& save, const GameTexts& texts, uint32_t n);

// The mission interpreter's letter text (its instruction 0xF7, 0x4ED56A..0x4EDCD0), the bytes of its buffer: the
// program's string at `offset` (the title) as it is with its NUL, the next one with its codes («%» and a code, then a
// variable's byte: a ship's, merchant's or town's name, a title, a date, a ware, a number, the merchant's words by
// his sex...; «%+» and «%-» write the `record`'s [+0xD], [+0xE], [+0xF] instead) and its NUL, then `answers` strings
// as they are. The game's texts in the player's language (none: their pieces empty).
std::vector<uint8_t> mission_letter_text(const SaveGame& save, const GameTexts* texts, const std::vector<uint8_t>& program,
	uint32_t offset, const std::vector<uint32_t>& vars, uint8_t answers, GameMemory<0x10>& record);

}  // namespace p3::data
