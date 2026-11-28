// The developers' debug window's menu (debug_window.hpp): the resource 0x85 of Patrician3.exe, read with
// re/emu/sesion55/menures.py, and the window's message map (0x66B3E8..0x66BB38).

#include "debug_window.hpp"

namespace p3::app {

const std::vector<DebugGroup>& debug_groups() {
	static const std::vector<DebugGroup> groups = {
		// (Simplified at the user's word, 2026-11-28: the viewer's own pages of useful facts in its language instead of
		// the game's 29 German ones; the network's two, the merchants' list and the office's automatic trade left out.)
		{"&?", "?", "?",
			{
				{0x8032, 0x41A7C0, "Gegnerinfo", "Información de los rivales", "Opponents' info"},
			}},
		{"Ansicht", "Ver", "View",
			{
				{0x8006, 0x413ED0, "Waren der Stadt", "Mercancías de la ciudad", "The town's wares"},
				{0x8009, 0x413EF0, "Gebäude der Stadt", "Edificios de la ciudad", "The town's buildings"},
				{0x804D, 0x414170, "Gebäude im Bau", "Edificios en obra", "Buildings under construction"},
				{0x800F, 0x413F30, "Waren im Händlerkontor", "Mercancías en tu oficina", "Wares in your office"},
				{0x8011, 0x413F50, "Welt-Einwohner", "Habitantes del mundo", "The world's inhabitants"},
				{0x8015, 0x413FB0, "Übersicht", "Resumen", "Overview"},
				{0x803B, 0x4140F0, "mein Ansehen", "Mi reputación", "My reputation"},
				{0x8039, 0x4140D0, "Piraten", "Piratas", "Pirates"},
				{0x8030, 0x414050, "Schiffsbeobachtung", "Observar el barco elegido", "Watch the chosen ship"},
				{0x8036, 0x414090, "Ereignisse", "Sucesos", "Events"},
				{0x803E, 0x414110, "Konvois", "Convoyes", "Convoys"},
				{0x804C, 0x414150, "Stadtkasse", "Arcas de la ciudad", "The town's treasury"},
				{0x805C, 0x4141B0, "Briefe", "Cartas", "Letters"},
			}},
		{"Einstellungen", "Ajustes", "Settings",
			{
				{0x8017, 0x41A4E0, "Zeitablauf", "Paso del tiempo", "Time flow"},
				{0x801F, 0x41A410, "aktueller Ort", "Sitio actual", "Current place"},
				{0x8021, 0x41A6E0, "Schiff auswählen", "Elegir barco", "Choose ship"},
				{0x8023, 0x41A590, "Konvoi auswähen", "Elegir convoy", "Choose convoy"},
				{0x8035, 0x41AD50, "Bürgermeister", "Alcalde", "Mayor"},
				{0x8065, 0x41BFC0, "Ratsherren", "Concejales", "Councillors"},
				{0x8041, 0x41AE10, "gute Lebensqualitaet", "Buena calidad de vida", "Good quality of life"},
				{0x8043, 0x41AE60, "miese Lebensqualität", "Mala calidad de vida", "Poor quality of life"},
				{0x8042, 0x41AEB0, "Feuer", "Fuego", "Fire"},
				{0x8050, 0x41AF90, "Pest", "Peste", "Plague"},
				{0x803F, 0x41B3D0, "Kapitän", "Capitán", "Captain"},
				{0x8044, 0x41B090, "Neue Waffen", "Armas nuevas", "New weapons"},
				{0x8046, 0x41B1A0, "Piratenangriff", "Ataque pirata", "Pirate attack"},
				{0x804A, 0x41B230, "Belagerung", "Asedio", "Siege"},
				{0x804E, 0x41B310, "Biertransport", "Transporte de cerveza", "Beer transport"},
				{0x8054, 0x41B660, "Geschenk", "Regalo", "Gift"},
				{0x8055, 0x41B6D0, "Automatischer Bau", "Construcción automática", "Automatic building"},
				{0x8059, 0x41BB80, "Mauer fertigstellen", "Acabar la muralla", "Finish the wall"},
				{0x8056, 0x41BAB0, "Hafen einfrieren", "Congelar el puerto", "Freeze the port"},
				{0x8058, 0x41BB00, "Nebel an/aus", "Niebla sí/no", "Fog on/off"},
				{0x805A, 0x41BCE0, "Landhandel fertigstellen", "Acabar el comercio por tierra", "Finish the land trade"},
				{0x8045, 0x41B0E0, "Schatzkarte", "Mapa del tesoro", "Treasure map"},
				{0x804B, 0x41B290, "NeueStadt", "Ciudad nueva", "New town"},
				{0x8052, 0x41B520, "Eldermann-Anwärter", "Candidato a Gobernador", "Alderman candidate"},
				{0x8057, 0x41B5D0, "Eldermann", "Gobernador", "Alderman"},
				{0x8053, 0x41B420, "Werberbrief", "Carta del pretendiente", "Suitor's letter"},
			}},
		{"Missionen", "Misiones", "Missions",
			{
				{0x805B, 0x41BF70, "Hochzeitsfeier", "Fiesta de boda", "Wedding party"},
				{0x805D, 0x41BF90, "Konkurrenzkampf", "Lucha con la competencia", "Fight with a competitor"},
				{0x805F, 0x41BF80, "Einbrecher", "Ladrón", "Burglar"},
				{0x8062, 0x41BFA0, "Spende", "Donativo", "Donation"},
				{0x8063, 0x41BFB0, "Wettbewerb Karte", "Concurso del mapa", "Map competition"},
			}},
	};
	return groups;
}

bool debug_entry_done(uint16_t id) {
	switch (id) {
	case 0x801F:  // The window's town, ship and convoy (0x41A410, 0x41A6E0, 0x41A590: their dialogs).
	case 0x8021:
	case 0x8023:
	case 0x8035:  // The cheats that queue an operation (src/p3data/debug_cheats.hpp).
	case 0x8042:
	case 0x8050:
	case 0x8046:
	case 0x804A:
	case 0x804B:
	case 0x804E:
	case 0x8041:  // The cheats that write directly.
	case 0x8043:
	case 0x8044:
	case 0x8045:
	case 0x803F:
	case 0x8053:
	case 0x8052:
	case 0x8057:
	case 0x8054:
	case 0x8056:
	case 0x8058:
	case 0x8065:  // «Councillors»: nothing (0x41BFC0 is a bare ret).
	case 0x8059:  // The ones that build or start again.
	case 0x805A:
	case 0x8055:
	case 0x805B:
	case 0x805F:
	case 0x805D:
	case 0x8062:
	case 0x8063:
	case 0x8017:  // The time flow, with the viewer's speeds.
	case 0x8032:  // The pages (the viewer's own).
	case 0x8006:
	case 0x8009:
	case 0x804D:
	case 0x800F:
	case 0x8011:
	case 0x8015:
	case 0x803B:
	case 0x8039:
	case 0x8030:
	case 0x8036:
	case 0x803E:
	case 0x804C:
	case 0x805C:
		return true;
	default:
		return false;
	}
}

}  // namespace p3::app
