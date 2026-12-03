// KOF Combos: addon do ReShade que mostra na tela os combos escritos em kof-combos.txt.
//
// Desenha pelo próprio ReShade (Dear ImGui), então funciona igual no Windows e no Linux com Proton,
// inclusive em tela cheia. Não lê nem altera a memória do jogo.

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define ImTextureID ImU64
#include <imgui.h>
#include <reshade.hpp>

#include <windows.h>
#include <shellapi.h>
#include <Xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "combofile.hpp"
#include "inputs.hpp"
#include "tracker.hpp"
#include "library.hpp"
#include "hotkeys.hpp"
#include "gamestate.hpp"
#include "characters.hpp"
#include "inifile.hpp"
#include "padshortcuts.hpp"
#include "stats.hpp"
#include "recorder.hpp"

extern "C" __declspec(dllexport) const char *NAME = "KOF Combos";
// O ReShade chama isto antes de descarregar o addon: para a vigia rápida dos sinais da luta
extern "C" __declspec(dllexport) void AddonUninit(HMODULE, HMODULE);

extern "C" __declspec(dllexport) const char *DESCRIPTION =
	"Mostra na tela os combos que você escreveu em kof-combos.txt, para consultar durante o treino. "
	"Atalhos (configuráveis no menu): F5 mostra/esconde, Shift+F5 modo memória, F6/F7 combo, Ctrl+F6/F7 categoria de barras, "
	"Shift+F6/F7 personagem, F3 opção de início, F4 como executar, F8 lado, F9 histórico de comandos, Shift+F9 botões.";

namespace {

const char kTemplate[] =
#include "template_combos.inc"
	;

const char *kSection = "KOF_COMBOS";

struct State {
	std::wstring path;
	std::string path_utf8;
	bool have_write_time = false;
	FILETIME write_time{};
	ULONGLONG last_check = 0;
	bool template_written = false;
	std::string load_error; // problema ao abrir o arquivo (não de conteúdo)

	kofc::ComboFile file; // seus combos (kof-combos.txt): é o que o editor altera

	// Combos do guia (kof-guia.txt, só leitura)
	std::wstring guide_path;
	bool guide_have_time = false;
	FILETIME guide_time{};
	bool guide_found = false;
	std::string guide_error;
	kofc::ComboFile guide;
	bool use_guide = true;

	// O que aparece na tela: seus combos + guia, por personagem
	std::vector<kofc::LibraryCharacter> lib;
	int character = 0; // índice em lib
	int category = 0;  // 0 = todos; k = categories_of(personagem)[k - 1]
	int combo = 0;     // índice na lista filtrada pela categoria
	bool restore_pending = true; // aplicar a seleção salva no ReShade.ini depois do primeiro carregamento
	std::string wanted_character, wanted_category, wanted_combo_name;
	int wanted_combo = 0;

	// Variações (início do combo etc.) do combo da tela
	std::string variation_key;
	std::vector<int> variation_sel;
	bool show_details = false; // F4: como executar, dica e notas

	// Atalhos (configuráveis no menu)
	kofc::Hotkey keys[kofc::kActionCount];
	int capturing_key = -1;            // ação esperando a nova tecla no menu (-1 = nenhuma)
	kofc::Hotkey reshade_menu_key{0x24}, reshade_shot_key{0x2C}; // teclas do próprio ReShade (lidas do ReShade.ini)

	// Modo memória: a caixa some enquanto você executa o combo e volta quando termina (certo ou errado)
	bool memory = false;
	int memory_after = 1; // some depois de quantos golpes do combo

	// Pesquisa: registra no ReShade.log o que o addon lê da luta (GameDiagnostics=1 no ReShade.ini)
	bool game_diag = false;
	std::string game_diag_key;
	ULONGLONG game_diag_last = 0;

	// Dados da luta lidos da memória do jogo (só leitura): personagem, lado da tela e hits
	bool game_data = true;
	int player = 0;             // 0 = jogador 1, 1 = jogador 2
	bool auto_side = true;      // vira o combo sozinho; F8 desliga
	bool auto_character = true; // troca a lista para o personagem que está jogando
	kofc::CharaMap chara_map;   // quem é cada código (DLCs e correções)
	kofc_game::Snapshot game;
	int detected_id = 0; // personagem do jogo já aplicado na lista (0 = ainda não)
	int unknown_id = 0;  // personagem do jogo que não sei quem é
	// Defesa: a guarda do adversário cai quando ele defende (conferido no jogo)
	int last_opp_guard = -1;
	ULONGLONG opp_guard_drop = 0; // quando a guarda do adversário caiu pela última vez

	bool config_loaded = false;
	bool visible = true;
	bool mirrored = false;
	float scale = 1.0f;
	float opacity = 0.90f;
	bool compact = false; // caixa compacta: só o combo, os passos e a situação

	// Primeiro uso guiado (só para quem ainda não configurou os botões):
	// 0 = desligado, 1 = configurar os botões, 2 = escolher o combo, 3 = pronto
	int first_use = 0;
	bool first_use_done = false;
	bool nav_used = false;          // trocou personagem, barras ou combo pelos atalhos
	ULONGLONG first_use_until = 0;  // o passo 3 some sozinho
	int first_use_attempts = 0;     // tentativas quando o passo 2 começou

	// Atalhos pelo controle: segurar um botão (Back/Share) e apertar outro
	kofc::PadShortcuts pad_keys;
	bool capturing_pad_hold = false; // menu: esperando o novo botão de segurar
	std::vector<uint32_t> pad_prev;  // para achar o botão recém-apertado na troca

	// Estatísticas guardadas entre as sessões (kof-estatisticas.txt)
	kofc::StatsBook stats;
	bool stats_loaded = false, stats_dirty = false;
	ULONGLONG stats_saved = 0;
	std::string stats_key; // combo da tela (personagem:nome#opções)

	// Rotina de treino: passa pelos favoritos do personagem, trocando depois de N acertos seguidos
	bool routine = false;
	int routine_need = 5;
	int streak = 0;
	std::string routine_msg;
	ULONGLONG routine_msg_until = 0;

	// Gravar um combo (Ctrl+F9): o que acertou vira notação no editor
	kofc::ComboRecorder recorder;
	std::string recorded;      // última gravação
	int recorded_hits = -1;
	ULONGLONG recorded_until = 0;

	// Favoritos ("Personagem:Nome do combo") e busca no menu
	std::set<std::string> favorites;
	char search[128] = {};

	// Arrastar a caixa com o mouse (com o menu do ReShade aberto na aba Add-ons)
	ULONGLONG settings_seen = 0; // última vez que o menu do mod foi desenhado
	bool card_valid = false, dragging = false;
	ImVec2 card_min{}, card_max{}, drag_offset{};

	// Letra Lato: o addon põe no ReShade uma vez (se o campo Font estiver vazio) e confere ao fechar,
	// porque o ReShade regrava a configuração dele ao sair e apagaria o valor.
	bool font_auto_done = false;
	std::string font_pending; // caminho gravado nesta sessão (vale ao abrir o jogo de novo)
	ULONGLONG font_notice_until = 0;
	float pos_x = 0.02f; // canto superior esquerdo da caixa (ela cresce para a direita e para baixo)
	float pos_y = 0.55f;

	// Controle e histórico de comandos
	bool show_history = false; // o histórico aparece sozinho ao configurar os botões; F9 liga quando quiser
	bool show_hint = true;     // dica curta no rodapé: Shift+F9 / F9
	kofc::ButtonMapping mapping;
	kofc::KeyboardDirections kbd;
	kofc::InputHistory history;

	// Marcação dos passos
	bool track = true;
	kofc::ComboTracker tracker;
	std::string tracker_key; // combo que o tracker está seguindo
	int flash = 0;           // 1 = completou, 2 = caiu
	int flash_step = -1;
	kofc::ComboTracker::DropReason flash_reason = kofc::ComboTracker::DropReason::None;
	int flash_guard = 0; // na queda: 1 = o adversário defendeu, -1 = não encostou, 0 = sem os dados da guarda
	uint32_t attempt_flags = 0; // contra-ataque / punição / cancelamentos desta tentativa (sinais do jogo, lado de quem acertou)
	std::vector<uint32_t> step_flags; // cancelamentos por passo da tentativa (no golpe apertado por último)
	ULONGLONG flash_until = 0;
};

HMODULE g_module = nullptr;
State g;

// ---------------------------------------------------------------- utilidades

std::string to_utf8(const std::wstring &w)
{
	if (w.empty()) return {};
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
	std::string out(static_cast<size_t>(n), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
	return out;
}

std::wstring module_dir()
{
	wchar_t buf[MAX_PATH * 4];
	const DWORD n = GetModuleFileNameW(g_module, buf, static_cast<DWORD>(std::size(buf)));
	std::wstring p(buf, n);
	const size_t slash = p.find_last_of(L"\\/");
	return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash + 1);
}

bool read_file(const std::wstring &path, std::string &out)
{
	FILE *f = _wfopen(path.c_str(), L"rb");
	if (f == nullptr) return false;
	out.clear();
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
	fclose(f);
	return true;
}

int clamp_index(int i, int count) { return count <= 0 ? 0 : std::clamp(i, 0, count - 1); }

const kofc::LibraryCharacter *current_character()
{
	if (g.lib.empty()) return nullptr;
	return &g.lib[static_cast<size_t>(clamp_index(g.character, static_cast<int>(g.lib.size())))];
}

const char *const kFavorites = "Favoritos";

std::string favorite_key(const std::string &character, const kofc::Combo &c) { return character + ":" + c.name; }
bool is_favorite(const std::string &character, const kofc::Combo &c) { return g.favorites.count(favorite_key(character, c)) > 0; }

// Categorias do personagem; "Favoritos" vem primeiro quando ele tem algum
std::vector<std::string> current_categories()
{
	const kofc::LibraryCharacter *ch = current_character();
	if (ch == nullptr) return {};
	std::vector<std::string> cats = kofc::categories_of(*ch);
	for (const kofc::LibraryCombo &e : ch->combos)
		if (is_favorite(ch->name, *e.combo)) {
			cats.insert(cats.begin(), kFavorites);
			break;
		}
	return cats;
}

// "" = todos
std::string current_category_label()
{
	const std::vector<std::string> cats = current_categories();
	if (g.category <= 0 || cats.empty()) return std::string();
	return cats[static_cast<size_t>(clamp_index(g.category - 1, static_cast<int>(cats.size())))];
}

std::vector<size_t> current_filtered()
{
	const kofc::LibraryCharacter *ch = current_character();
	if (ch == nullptr) return {};
	const std::string cat = current_category_label();
	if (cat == kFavorites) {
		std::vector<size_t> out;
		for (size_t i = 0; i < ch->combos.size(); ++i)
			if (is_favorite(ch->name, *ch->combos[i].combo)) out.push_back(i);
		return out;
	}
	return kofc::filter_combos(*ch, cat);
}

const kofc::LibraryCombo *current_entry()
{
	const kofc::LibraryCharacter *ch = current_character();
	const std::vector<size_t> list = current_filtered();
	if (ch == nullptr || list.empty()) return nullptr;
	return &ch->combos[list[static_cast<size_t>(clamp_index(g.combo, static_cast<int>(list.size())))]];
}

const kofc::Combo *current_combo()
{
	const kofc::LibraryCombo *e = current_entry();
	return e != nullptr ? e->combo : nullptr;
}

// Seleção pelo nome do personagem, da categoria e do combo (sobrevive a recarregar os arquivos).
void select_by_names(const std::string &character, const std::string &category, const std::string &combo_name, const std::string &combo_notation, int fallback_combo)
{
	auto lower = [](std::string t) { for (char &c : t) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return t; };
	g.character = clamp_index(g.character, static_cast<int>(g.lib.size()));
	for (size_t i = 0; i < g.lib.size(); ++i)
		if (lower(g.lib[i].name) == lower(character)) g.character = static_cast<int>(i);
	g.category = 0;
	const std::vector<std::string> cats = current_categories();
	for (size_t k = 0; k < cats.size(); ++k)
		if (cats[k] == category) g.category = static_cast<int>(k) + 1;
	const kofc::LibraryCharacter *ch = current_character();
	const std::vector<size_t> list = current_filtered();
	g.combo = clamp_index(fallback_combo, static_cast<int>(list.size()));
	if (ch != nullptr && !combo_name.empty())
		for (size_t k = 0; k < list.size(); ++k) {
			const kofc::Combo *c = ch->combos[list[k]].combo;
			if (c->name == combo_name && (combo_notation.empty() || c->notation == combo_notation)) { g.combo = static_cast<int>(k); break; }
		}
}

void rebuild_library()
{
	std::string ch_name, cat, combo_name, combo_notation;
	int combo_index = g.combo;
	if (g.restore_pending) {
		ch_name = g.wanted_character;
		cat = g.wanted_category;
		combo_name = g.wanted_combo_name;
		combo_index = g.wanted_combo;
	} else {
		if (const kofc::LibraryCharacter *c = current_character()) ch_name = c->name;
		cat = current_category_label();
		if (const kofc::Combo *c = current_combo()) { combo_name = c->name; combo_notation = c->notation; }
	}
	g.lib = kofc::build_library(g.file, g.use_guide && g.guide_found ? &g.guide : nullptr);
	select_by_names(ch_name, cat, combo_name, combo_notation, combo_index);
}

// ---------------------------------------------------------------- configuração (ReShade.ini)

void save_config()
{
	reshade::set_config_value(nullptr, kSection, "Visible", g.visible);
	reshade::set_config_value(nullptr, kSection, "RightSide", g.mirrored);
	reshade::set_config_value(nullptr, kSection, "Scale", g.scale);
	reshade::set_config_value(nullptr, kSection, "Opacity", g.opacity);
	reshade::set_config_value(nullptr, kSection, "Compact", g.compact);
	reshade::set_config_value(nullptr, kSection, "FontAutoSet", g.font_auto_done);
	reshade::set_config_value(nullptr, kSection, "FirstUseDone", g.first_use_done);
	reshade::set_config_value(nullptr, kSection, "PadShortcuts", g.pad_keys.enabled);
	reshade::set_config_value(nullptr, kSection, "Routine", g.routine);
	reshade::set_config_value(nullptr, kSection, "RoutineStreak", g.routine_need);
	reshade::set_config_value(nullptr, kSection, "PadHold", static_cast<int>(g.pad_keys.hold));
	std::string favs;
	for (const std::string &f : g.favorites) favs += (favs.empty() ? "" : "|") + f;
	reshade::set_config_value(nullptr, kSection, "Favorites", favs.c_str());
	reshade::set_config_value(nullptr, kSection, "PanelLeft", g.pos_x);
	reshade::set_config_value(nullptr, kSection, "PanelTop", g.pos_y);
	if (const kofc::LibraryCharacter *c = current_character()) {
		reshade::set_config_value(nullptr, kSection, "Character", c->name.c_str());
		reshade::set_config_value(nullptr, kSection, "Category", current_category_label().c_str());
		reshade::set_config_value(nullptr, kSection, "Combo", g.combo);
		if (const kofc::Combo *co = current_combo()) reshade::set_config_value(nullptr, kSection, "ComboName", co->name.c_str());
	}
	reshade::set_config_value(nullptr, kSection, "UseGuide", g.use_guide);
	reshade::set_config_value(nullptr, kSection, "MemoryMode", g.memory);
	reshade::set_config_value(nullptr, kSection, "MemoryHideAfter", g.memory_after);
	for (int a = 0; a < kofc::kActionCount; ++a)
		reshade::set_config_value(nullptr, kSection, kofc::action_info(static_cast<kofc::Action>(a)).config_key, kofc::hotkey_to_config(g.keys[a]).c_str());
	reshade::set_config_value(nullptr, kSection, "ShowDetails", g.show_details);
	reshade::set_config_value(nullptr, kSection, "ShowInputHistory", g.show_history);
	reshade::set_config_value(nullptr, kSection, "ShowShortcutHint", g.show_hint);
	reshade::set_config_value(nullptr, kSection, "TrackSteps", g.track);
	reshade::set_config_value(nullptr, kSection, "Buttons", g.mapping.to_string().c_str());
	reshade::set_config_value(nullptr, kSection, "KeyboardDirections", g.kbd.to_string().c_str());
	reshade::set_config_value(nullptr, kSection, "UseGameData", g.game_data);
	reshade::set_config_value(nullptr, kSection, "Player", g.player + 1);
	reshade::set_config_value(nullptr, kSection, "AutoSide", g.auto_side);
	reshade::set_config_value(nullptr, kSection, "AutoCharacter", g.auto_character);
	reshade::set_config_value(nullptr, kSection, "CharacterMap", g.chara_map.to_string().c_str());
}

void load_config()
{
	reshade::get_config_value(nullptr, kSection, "Visible", g.visible);
	reshade::get_config_value(nullptr, kSection, "RightSide", g.mirrored);
	reshade::get_config_value(nullptr, kSection, "Scale", g.scale);
	reshade::get_config_value(nullptr, kSection, "Opacity", g.opacity);
	reshade::get_config_value(nullptr, kSection, "Compact", g.compact);
	reshade::get_config_value(nullptr, kSection, "FontAutoSet", g.font_auto_done);
	reshade::get_config_value(nullptr, kSection, "PanelLeft", g.pos_x);
	reshade::get_config_value(nullptr, kSection, "PanelTop", g.pos_y);
	char name[256] = {};
	size_t size = sizeof(name);
	if (reshade::get_config_value(nullptr, kSection, "Character", name, &size)) g.wanted_character = name;
	reshade::get_config_value(nullptr, kSection, "Combo", g.wanted_combo);
	reshade::get_config_value(nullptr, kSection, "UseGuide", g.use_guide);
	reshade::get_config_value(nullptr, kSection, "MemoryMode", g.memory);
	reshade::get_config_value(nullptr, kSection, "GameDiagnostics", g.game_diag);
	reshade::get_config_value(nullptr, kSection, "MemoryHideAfter", g.memory_after);
	g.memory_after = std::clamp(g.memory_after, 1, 3);
	reshade::get_config_value(nullptr, kSection, "ShowDetails", g.show_details);
	// Valores com vírgula viram lista no ReShade.ini e voltam com os itens separados por '\0':
	// junta de novo com vírgula (assim a configuração gravada no formato antigo continua valendo).
	auto read_text = [](const char *key, std::string &out) {
		std::vector<char> text(65536, '\0');
		size_t n = text.size();
		if (!reshade::get_config_value(nullptr, kSection, key, text.data(), &n)) return false;
		n = std::min(n, text.size());
		out.assign(text.data(), n);
		while (!out.empty() && out.back() == '\0') out.pop_back();
		std::replace(out.begin(), out.end(), '\0', ',');
		return true;
	};
	reshade::get_config_value(nullptr, kSection, "ShowInputHistory", g.show_history);
	reshade::get_config_value(nullptr, kSection, "ShowShortcutHint", g.show_hint);
	reshade::get_config_value(nullptr, kSection, "TrackSteps", g.track);
	std::string text;
	for (int a = 0; a < kofc::kActionCount; ++a) {
		const kofc::ActionInfo &info = kofc::action_info(static_cast<kofc::Action>(a));
		g.keys[a] = info.def;
		if (read_text(info.config_key, text)) kofc::hotkey_from_config(text, g.keys[a]);
	}
	// Teclas do próprio ReShade (menu e captura de tela), para avisar se um atalho bater com elas
	auto read_reshade_key = [](const char *key, kofc::Hotkey &out) {
		char buf[64] = {};
		size_t n = sizeof(buf);
		if (!reshade::get_config_value(nullptr, "INPUT", key, buf, &n)) return;
		std::string t(buf, std::min(n, sizeof(buf)));
		std::replace(t.begin(), t.end(), '\0', ',');
		kofc::hotkey_from_config(t, out);
	};
	read_reshade_key("KeyOverlay", g.reshade_menu_key);
	read_reshade_key("KeyScreenshot", g.reshade_shot_key);
	if (read_text("Category", text)) g.wanted_category = text;
	if (read_text("ComboName", text)) g.wanted_combo_name = text;
	if (read_text("Buttons", text)) g.mapping = kofc::ButtonMapping::from_string(text);
	reshade::get_config_value(nullptr, kSection, "FirstUseDone", g.first_use_done);
	reshade::get_config_value(nullptr, kSection, "PadShortcuts", g.pad_keys.enabled);
	reshade::get_config_value(nullptr, kSection, "Routine", g.routine);
	reshade::get_config_value(nullptr, kSection, "RoutineStreak", g.routine_need);
	g.routine_need = std::clamp(g.routine_need, 1, 20);
	int pad_hold = static_cast<int>(g.pad_keys.hold);
	reshade::get_config_value(nullptr, kSection, "PadHold", pad_hold);
	if (kofc::is_pad_input(static_cast<uint32_t>(pad_hold))) g.pad_keys.hold = static_cast<uint32_t>(pad_hold);
	if (!g.first_use_done) {
		if (g.mapping.entries.empty()) g.first_use = 1; // instalação nova: mostra os primeiros passos
		else g.first_use_done = true;                   // quem já usava o mod não precisa
	}
	if (read_text("KeyboardDirections", text)) g.kbd = kofc::KeyboardDirections::from_string(text);
	reshade::get_config_value(nullptr, kSection, "UseGameData", g.game_data);
	int player = g.player + 1;
	reshade::get_config_value(nullptr, kSection, "Player", player);
	g.player = player == 2 ? 1 : 0;
	reshade::get_config_value(nullptr, kSection, "AutoSide", g.auto_side);
	reshade::get_config_value(nullptr, kSection, "AutoCharacter", g.auto_character);
	if (read_text("CharacterMap", text)) g.chara_map = kofc::CharaMap::from_string(text);
	if (read_text("Favorites", text)) {
		g.favorites.clear();
		size_t pos = 0;
		while (pos <= text.size()) {
			size_t end = text.find('|', pos);
			if (end == std::string::npos) end = text.size();
			if (end > pos) g.favorites.insert(text.substr(pos, end - pos));
			pos = end + 1;
		}
	}
	g.scale = std::clamp(g.scale, 0.4f, 3.0f);
	g.opacity = std::clamp(g.opacity, 0.0f, 1.0f);
	g.pos_x = std::clamp(g.pos_x, 0.0f, 1.0f);
	g.pos_y = std::clamp(g.pos_y, 0.0f, 1.0f);
}

// ---------------------------------------------------------------- arquivos de combos

// Confere os arquivos uma vez por segundo e recarrega o que mudou.
void poll_file(bool force)
{
	const ULONGLONG now = GetTickCount64();
	if (!force && now - g.last_check < 1000) return;
	g.last_check = now;
	bool changed = false;

	// Seus combos (kof-combos.txt)
	WIN32_FILE_ATTRIBUTE_DATA info{};
	if (!GetFileAttributesExW(g.path.c_str(), GetFileExInfoStandard, &info)) {
		// Primeira vez: cria o arquivo com as instruções, para a pessoa só abrir e escrever.
		if (!g.template_written) {
			g.template_written = true;
			if (FILE *f = _wfopen(g.path.c_str(), L"wb")) {
				fwrite(kTemplate, 1, sizeof(kTemplate) - 1, f);
				fclose(f);
				g.last_check = 0;
				return;
			}
		}
		g.load_error = "Arquivo não encontrado: " + g.path_utf8;
		if (g.have_write_time) {
			g.have_write_time = false;
			g.file = {};
			changed = true;
		}
	} else if (force || !g.have_write_time || CompareFileTime(&info.ftLastWriteTime, &g.write_time) != 0) {
		std::string bytes;
		if (!read_file(g.path, bytes)) {
			// O editor pode estar no meio do salvamento; tenta de novo no próximo segundo.
			g.load_error = "Não consegui abrir o arquivo (ele está aberto em outro programa?)";
		} else {
			g.write_time = info.ftLastWriteTime;
			g.have_write_time = true;
			g.load_error.clear();
			g.file = kofc::parse_combo_file(bytes);
			changed = true;
		}
	}

	// Combos do guia (kof-guia.txt): opcional, só leitura
	WIN32_FILE_ATTRIBUTE_DATA ginfo{};
	if (!GetFileAttributesExW(g.guide_path.c_str(), GetFileExInfoStandard, &ginfo)) {
		if (g.guide_found) {
			g.guide_found = false;
			g.guide = {};
			changed = true;
		}
		g.guide_have_time = false;
	} else if (force || !g.guide_have_time || CompareFileTime(&ginfo.ftLastWriteTime, &g.guide_time) != 0) {
		std::string bytes;
		if (read_file(g.guide_path, bytes)) {
			g.guide_time = ginfo.ftLastWriteTime;
			g.guide_have_time = true;
			g.guide = kofc::parse_combo_file(bytes);
			g.guide_found = true;
			g.guide_error.clear();
			changed = true;
		} else {
			g.guide_error = "Não consegui abrir o kof-guia.txt.";
		}
	}

	if (changed || g.restore_pending) {
		rebuild_library();
		g.restore_pending = false;
	}
}

// ---------------------------------------------------------------- controle (XInput) e teclado

using XInputGetStateFn = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);

struct Pad {
	XInputGetStateFn get_state = nullptr;
	bool tried_load = false;
	int index = -1;          // controle em uso (0-3), -1 = nenhum
	ULONGLONG last_scan = 0; // procurar controle desconectado é lento: no máximo a cada 2 s
};
Pad xpad;

struct RawInput {
	std::vector<uint32_t> pressed; // entradas físicas apertadas (controle e teclado)
	int x = 0, y = 0;              // direção na tela: x +1 = direita, y +1 = cima
	bool pad_connected = false;
};

void load_xinput()
{
	if (xpad.tried_load) return;
	xpad.tried_load = true;
	for (const wchar_t *dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
		if (HMODULE m = LoadLibraryW(dll)) {
			xpad.get_state = reinterpret_cast<XInputGetStateFn>(GetProcAddress(m, "XInputGetState"));
			if (xpad.get_state != nullptr) return;
		}
	}
}

// Teclas que nunca viram botão do jogo: mouse, modificadores, F1-F24 (atalhos do overlay), Home (menu do ReShade)...
bool ignored_key(uint32_t vk)
{
	return vk <= 0x06 || (vk >= 0x10 && vk <= 0x12) || vk == VK_ESCAPE || vk == VK_CAPITAL || vk == VK_HOME || vk == VK_SNAPSHOT ||
		vk == VK_LWIN || vk == VK_RWIN || vk == VK_APPS || (vk >= VK_F1 && vk <= VK_F24) || vk == VK_NUMLOCK || vk == VK_SCROLL ||
		(vk >= 0xA0 && vk <= 0xA5);
}

// all_keys: varre o teclado inteiro (só durante a calibração); fora dela, só as teclas configuradas.
RawInput read_raw(reshade::api::effect_runtime *rt, bool all_keys)
{
	RawInput r;
	load_xinput();
	if (xpad.get_state != nullptr) {
		XINPUT_STATE st{};
		bool ok = xpad.index >= 0 && xpad.get_state(static_cast<DWORD>(xpad.index), &st) == ERROR_SUCCESS;
		if (!ok) {
			xpad.index = -1;
			const ULONGLONG now = GetTickCount64();
			if (now - xpad.last_scan > 2000) {
				xpad.last_scan = now;
				for (DWORD i = 0; i < 4 && !ok; ++i) {
					if (xpad.get_state(i, &st) == ERROR_SUCCESS) {
						xpad.index = static_cast<int>(i);
						ok = true;
					}
				}
			}
		}
		if (ok) {
			r.pad_connected = true;
			const WORD b = st.Gamepad.wButtons;
			for (uint32_t bit = 0; bit < 16; ++bit)
				if (b & (1u << bit)) r.pressed.push_back(kofc::kPadBase + bit);
			if (st.Gamepad.bLeftTrigger > 64) r.pressed.push_back(kofc::kPadLeftTrigger);
			if (st.Gamepad.bRightTrigger > 64) r.pressed.push_back(kofc::kPadRightTrigger);
			r.x = ((b & XINPUT_GAMEPAD_DPAD_RIGHT) ? 1 : 0) - ((b & XINPUT_GAMEPAD_DPAD_LEFT) ? 1 : 0);
			r.y = ((b & XINPUT_GAMEPAD_DPAD_UP) ? 1 : 0) - ((b & XINPUT_GAMEPAD_DPAD_DOWN) ? 1 : 0);
			if (r.x == 0 && r.y == 0) {
				r.x = kofc::axis_from_stick(st.Gamepad.sThumbLX, 16000);
				r.y = kofc::axis_from_stick(st.Gamepad.sThumbLY, 16000);
			}
		}
	}

	if (all_keys) {
		for (uint32_t vk = 0x07; vk <= 0xFE; ++vk)
			if (!ignored_key(vk) && rt->is_key_down(vk)) r.pressed.push_back(vk);
	} else {
		for (const kofc::ButtonMapping::Entry &e : g.mapping.entries)
			if (!kofc::is_pad_input(e.input) && rt->is_key_down(e.input)) r.pressed.push_back(e.input);
	}
	if (r.x == 0 && r.y == 0 && g.kbd.configured()) {
		// Esquerda + direita juntas = neutro (o mesmo vale para cima + baixo).
		r.x = (rt->is_key_down(g.kbd.right) ? 1 : 0) - (rt->is_key_down(g.kbd.left) ? 1 : 0);
		r.y = (rt->is_key_down(g.kbd.up) ? 1 : 0) - (rt->is_key_down(g.kbd.down) ? 1 : 0);
	}
	return r;
}

bool game_has_focus()
{
	DWORD pid = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &pid);
	return pid == GetCurrentProcessId();
}

double now_ms()
{
	static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<double>(t.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

std::string input_name(uint32_t id)
{
	if (kofc::is_pad_input(id)) {
		switch (id - kofc::kPadBase) {
		case 0: return "Direcional cima";
		case 1: return "Direcional baixo";
		case 2: return "Direcional esquerda";
		case 3: return "Direcional direita";
		case 4: return "Start/Options";
		case 5: return "Back/Share";
		case 6: return "L3";
		case 7: return "R3";
		case 8: return "LB/L1";
		case 9: return "RB/R1";
		case 12: return "A/Cruz";
		case 13: return "B/Bola";
		case 14: return "X/Quadrado";
		case 15: return "Y/Triângulo";
		case 16: return "LT/L2";
		case 17: return "RT/R2";
		default: return "Botão " + std::to_string(id - kofc::kPadBase);
		}
	}
	UINT scan = MapVirtualKeyW(id, MAPVK_VK_TO_VSC_EX);
	LONG lparam = static_cast<LONG>((scan & 0xFF) << 16);
	if ((scan & 0xFF00) == 0xE000) lparam |= 1 << 24;
	wchar_t name[64] = {};
	if (scan != 0 && GetKeyNameTextW(lparam, name, 64) > 0) return "Tecla " + to_utf8(name);
	return "Tecla " + std::to_string(id);
}

std::string inputs_text(const std::vector<uint32_t> &ids)
{
	std::string s;
	for (uint32_t id : ids) s += (s.empty() ? "" : ", ") + input_name(id);
	return s.empty() ? "nenhum" : s;
}

// ---------------------------------------------------------------- calibração (configurar os botões)

// Passos: 0-3 = botões A-D; 10-13 = teclas de direção (cima, baixo, esquerda, direita); 20 = atalho.
struct Calibration {
	bool active = false;
	std::vector<int> steps;
	size_t step = 0;
	bool waiting_release = true; // espera soltar tudo antes de ler o próximo botão
	uint8_t shortcut = 0;        // botões do atalho (passo 20)
	std::vector<uint32_t> prev;
	std::string done_message;
	bool done_ok = true;
	ULONGLONG done_until = 0;
};
Calibration cal;

const char *kButtonNames[4] = {"A (soco fraco)", "B (chute fraco)", "C (soco forte)", "D (chute forte)"};
const char *kDirNames[4] = {"CIMA", "BAIXO", "ESQUERDA", "DIREITA"};
const char *kButtonWords[4] = {"Soco fraco", "Chute fraco", "Soco forte", "Chute forte"};
const char *kDirWords[4] = {"Cima", "Baixo", "Esquerda", "Direita"};

void start_calibration(std::vector<int> steps, uint8_t shortcut = 0)
{
	cal = Calibration{};
	cal.active = true;
	cal.steps = std::move(steps);
	cal.shortcut = shortcut;
}

void finish_calibration(const std::string &message, bool ok)
{
	cal.active = false;
	cal.done_message = message;
	cal.done_ok = ok;
	cal.done_until = GetTickCount64() + 15000; // histórico fica na tela para conferir, depois sai
	save_config();
}

std::string calibration_prompt()
{
	const int s = cal.steps[cal.step];
	std::string text;
	if (s < 4) text = std::string("Aperte o botão que é o ") + kButtonNames[s] + " no seu jogo";
	else if (s < 20) text = std::string("Teclado: aperte a tecla de ") + kDirNames[s - 10];
	else text = "Aperte o botão de atalho para " + kofc::buttons_to_string(cal.shortcut);
	if (cal.steps.size() > 1) text += "   (" + std::to_string(cal.step + 1) + "/" + std::to_string(cal.steps.size()) + ")";
	return text;
}

void update_calibration(reshade::api::effect_runtime *rt, const RawInput &raw)
{
	if (!cal.active) return;
	if (rt->is_key_pressed(VK_ESCAPE)) {
		finish_calibration("Configuração cancelada", false);
		return;
	}
	if (cal.waiting_release) {
		if (raw.pressed.empty()) cal.waiting_release = false;
		cal.prev = raw.pressed;
		return;
	}
	const int s = cal.steps[cal.step];
	uint32_t got = 0;
	for (uint32_t id : raw.pressed) {
		if (std::find(cal.prev.begin(), cal.prev.end(), id) != cal.prev.end()) continue;
		const bool is_pad = kofc::is_pad_input(id);
		if (s >= 10 && s < 20 && is_pad) continue;                         // direções: só teclado
		if ((s < 10 || s == 20) && is_pad && id - kofc::kPadBase <= 3) continue; // botões: o direcional não conta
		if (!is_pad && (id == g.kbd.up || id == g.kbd.down || id == g.kbd.left || id == g.kbd.right) && s < 10) continue;
		got = id;
		break;
	}
	cal.prev = raw.pressed;
	if (got == 0) return;

	if (s < 4) {
		// Troca o botão desse tipo de aparelho (controle ou teclado); o do outro aparelho continua.
		const uint8_t bit = static_cast<uint8_t>(1u << s);
		for (uint32_t old : g.mapping.inputs_for(bit))
			if (kofc::is_pad_input(old) == kofc::is_pad_input(got)) g.mapping.assign(old, 0);
		g.mapping.assign(got, bit);
		// Jogando no teclado: depois dos botões, pede as direções.
		const bool has_dirs = std::find(cal.steps.begin(), cal.steps.end(), 10) != cal.steps.end();
		if (!kofc::is_pad_input(got) && !has_dirs && cal.steps.size() == 4 && !g.kbd.configured())
			cal.steps.insert(cal.steps.end(), {10, 11, 12, 13});
	} else if (s < 20) {
		uint32_t *fields[4] = {&g.kbd.up, &g.kbd.down, &g.kbd.left, &g.kbd.right};
		*fields[s - 10] = got;
	} else {
		g.mapping.assign(got, cal.shortcut);
	}

	cal.step++;
	cal.waiting_release = true;
	if (cal.step >= cal.steps.size())
		finish_calibration("Botões configurados", true);
}

// ---------------------------------------------------------------- atalhos

int wrap(int value, int count) { return count <= 0 ? 0 : ((value % count) + count) % count; }

void step_combo(int delta)
{
	const int n = static_cast<int>(current_filtered().size());
	if (n > 0) g.combo = wrap(clamp_index(g.combo, n) + delta, n);
}

void step_character(int delta)
{
	const int n = static_cast<int>(g.lib.size());
	if (n == 0) return;
	const std::string category = current_category_label(); // fica na mesma categoria, se o outro personagem tiver
	g.character = wrap(clamp_index(g.character, n) + delta, n);
	select_by_names(g.lib[static_cast<size_t>(g.character)].name, category, std::string(), std::string(), 0);
}

// Categorias: 0 = todos, depois as de barras e as outras
void step_category(int delta)
{
	const int n = static_cast<int>(current_categories().size()) + 1;
	g.category = wrap(g.category + delta, n);
	g.combo = 0;
}

// Variações do combo da tela: a escolhida de cada uma (reinicia quando o combo muda)
std::vector<int> &variation_selection(const kofc::Combo *co)
{
	const std::string key = co != nullptr ? co->name + '\n' + co->notation : std::string();
	if (key != g.variation_key) {
		g.variation_key = key;
		g.variation_sel.assign(co != nullptr ? co->variations.size() : 0, 0);
	}
	return g.variation_sel;
}

// F3: próxima opção da 1ª variação que tem mais de uma; Shift+F3: da 2ª.
void step_variation(int which)
{
	const kofc::Combo *co = current_combo();
	if (co == nullptr) return;
	std::vector<int> &sel = variation_selection(co);
	int seen = 0;
	for (size_t v = 0; v < co->variations.size(); ++v) {
		const int n = static_cast<int>(co->variations[v].options.size());
		if (n < 2) continue;
		if (seen++ == which) {
			sel[v] = wrap(sel[v] + 1, n);
			return;
		}
	}
}

std::string key_name(uint32_t vk)
{
	if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x70 + 1);
	// Teclas do bloco de edição: o Wine devolve o nome do teclado numérico ("KP_Home")
	switch (vk) {
	case VK_HOME: return "Home";
	case VK_END: return "End";
	case VK_INSERT: return "Insert";
	case VK_DELETE: return "Delete";
	case VK_PRIOR: return "Page Up";
	case VK_NEXT: return "Page Down";
	case VK_UP: return "Seta para cima";
	case VK_DOWN: return "Seta para baixo";
	case VK_LEFT: return "Seta para a esquerda";
	case VK_RIGHT: return "Seta para a direita";
	default: break;
	}
	UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
	LONG lparam = static_cast<LONG>((scan & 0xFF) << 16);
	if ((scan & 0xFF00) == 0xE000) lparam |= 1 << 24;
	wchar_t name[64] = {};
	if (scan != 0 && GetKeyNameTextW(lparam, name, 64) > 0) return to_utf8(name);
	return "tecla " + std::to_string(vk);
}

std::string key_label(kofc::Action a) { const kofc::Hotkey &k = g.keys[static_cast<int>(a)]; return k.empty() ? std::string() : kofc::hotkey_label(k, key_name(k.vk)); }

// "Ctrl+F6/F7" quando os dois usam os mesmos modificadores; senão "Ctrl+F6/Alt+F7"
std::string pair_label(kofc::Action a, kofc::Action b)
{
	const kofc::Hotkey &x = g.keys[static_cast<int>(a)], &y = g.keys[static_cast<int>(b)];
	if (x.empty() && y.empty()) return std::string();
	if (x.empty() || y.empty()) return x.empty() ? key_label(b) : key_label(a);
	if (x.ctrl == y.ctrl && x.shift == y.shift && x.alt == y.alt) return key_label(a) + "/" + key_name(y.vk);
	return key_label(a) + "/" + key_label(b);
}

bool hotkey_pressed(reshade::api::effect_runtime *rt, kofc::Action a)
{
	const kofc::Hotkey &k = g.keys[static_cast<int>(a)];
	return !k.empty() && rt->is_key_pressed(k.vk) && rt->is_key_down(VK_CONTROL) == k.ctrl && rt->is_key_down(VK_SHIFT) == k.shift &&
		rt->is_key_down(VK_MENU) == k.alt;
}

// Menu: esperando a nova tecla de um atalho
void update_key_capture(reshade::api::effect_runtime *rt)
{
	if (g.capturing_key < 0) return;
	if (rt->is_key_pressed(VK_ESCAPE)) {
		g.capturing_key = -1;
		return;
	}
	for (uint32_t vk = 0x07; vk <= 0xFE; ++vk) {
		if (vk == VK_ESCAPE || kofc::is_modifier_or_mouse(vk) || !rt->is_key_pressed(vk)) continue;
		kofc::Hotkey k;
		k.vk = vk;
		k.ctrl = rt->is_key_down(VK_CONTROL);
		k.shift = rt->is_key_down(VK_SHIFT);
		k.alt = rt->is_key_down(VK_MENU);
		g.keys[g.capturing_key] = k;
		g.capturing_key = -1;
		save_config();
		return;
	}
}

void toggle_favorite(); // mais abaixo (precisam dos favoritos e da rotina)
void toggle_routine();
void toggle_recording();
void fill_editor_with_recording(); // no editor, mais abaixo

void handle_keys(reshade::api::effect_runtime *rt)
{
	using A = kofc::Action;
	if (g.capturing_key >= 0) return; // a tecla apertada vai virar atalho, não executa nada
	bool changed = false;
	if (hotkey_pressed(rt, A::ToggleVisible)) { g.visible = !g.visible; changed = true; }
	if (hotkey_pressed(rt, A::ToggleMemory)) { g.memory = !g.memory; changed = true; }
	if (hotkey_pressed(rt, A::Mirror)) { g.mirrored = !g.mirrored; g.auto_side = false; changed = true; }
	if (hotkey_pressed(rt, A::PrevCombo)) { g.nav_used = true; step_combo(-1); changed = true; }
	if (hotkey_pressed(rt, A::NextCombo)) { g.nav_used = true; step_combo(+1); changed = true; }
	if (hotkey_pressed(rt, A::PrevCategory)) { g.nav_used = true; step_category(-1); changed = true; }
	if (hotkey_pressed(rt, A::NextCategory)) { g.nav_used = true; step_category(+1); changed = true; }
	if (hotkey_pressed(rt, A::PrevCharacter)) { g.nav_used = true; step_character(-1); changed = true; }
	if (hotkey_pressed(rt, A::NextCharacter)) { g.nav_used = true; step_character(+1); changed = true; }
	if (hotkey_pressed(rt, A::NextOption)) step_variation(0);
	if (hotkey_pressed(rt, A::NextOption2)) step_variation(1);
	if (hotkey_pressed(rt, A::ToggleDetails)) { g.show_details = !g.show_details; changed = true; }
	if (hotkey_pressed(rt, A::ToggleHistory)) { g.show_history = !g.show_history; changed = true; }
	if (hotkey_pressed(rt, A::Calibrate)) { start_calibration({0, 1, 2, 3}); changed = true; }
	if (hotkey_pressed(rt, A::ToggleFavorite)) toggle_favorite();
	if (hotkey_pressed(rt, A::ToggleRoutine)) toggle_routine();
	if (hotkey_pressed(rt, A::RecordCombo)) toggle_recording();
	if (changed) save_config();
}

// Atalho pelo controle: o mesmo que a tecla correspondente
void apply_pad_action(kofc::PadAction a)
{
	using P = kofc::PadAction;
	if (a == P::None) return;
	switch (a) {
	case P::PrevCombo: step_combo(-1); g.nav_used = true; break;
	case P::NextCombo: step_combo(+1); g.nav_used = true; break;
	case P::PrevCategory: step_category(-1); g.nav_used = true; break;
	case P::NextCategory: step_category(+1); g.nav_used = true; break;
	case P::PrevCharacter: step_character(-1); g.nav_used = true; break;
	case P::NextCharacter: step_character(+1); g.nav_used = true; break;
	case P::ToggleDetails: g.show_details = !g.show_details; break;
	case P::ToggleMemory: g.memory = !g.memory; break;
	case P::NextOption: step_variation(0); break;
	case P::ToggleVisible: g.visible = !g.visible; break;
	case P::ToggleFavorite: toggle_favorite(); break;
	case P::ToggleRoutine: toggle_routine(); break;
	default: break;
	}
	save_config();
}

// Explicação dos atalhos pelo controle, para o rodapé e o menu
std::string pad_hint()
{
	return "Segure " + input_name(g.pad_keys.hold) + " e aperte: direcional para os lados = combo, para cima/baixo = barras, LB/RB = personagem, "
		"Y = como executar, X = mem\xC3\xB3ria, B = op\xC3\xA7\xC3\xA3o de in\xC3\xAD" "cio, A = esconder a caixa, L3 = favoritar, R3 = rotina de treino.";
}

// ---------------------------------------------------------------- desenho

// Cores dos botões do Neo Geo, as mesmas do guia do KOF 2002.
const ImU32 kButtonColor[4] = {IM_COL32(255, 135, 151, 255), IM_COL32(255, 206, 110, 255), IM_COL32(135, 230, 174, 255), IM_COL32(156, 191, 255, 255)};
const ImU32 kWhite = IM_COL32(242, 239, 232, 255);
const ImU32 kMuted = IM_COL32(174, 170, 162, 255);
const ImU32 kAccent = IM_COL32(255, 196, 64, 255);
const ImU32 kPill = IM_COL32(255, 255, 255, 36);
const ImU32 kInk = IM_COL32(28, 23, 25, 255);

// Paleta da caixa (modelo escolhido pelo usuário)
namespace pal {
const ImU32 bg = IM_COL32(25, 27, 32, 255);
const ImU32 border = IM_COL32(75, 74, 81, 255);
const ImU32 gold = IM_COL32(255, 206, 110, 255);
const ImU32 gold_soft = IM_COL32(241, 216, 168, 255);
const ImU32 gold_text = IM_COL32(255, 225, 163, 255);
const ImU32 text = IM_COL32(248, 246, 242, 255);
const ImU32 muted = IM_COL32(183, 182, 188, 255);
const ImU32 ok = IM_COL32(165, 237, 190, 255);
const ImU32 bad = IM_COL32(255, 170, 165, 255);
} // namespace pal

ImVec2 measure(const char *text, float size)
{
	ImGui::PushFont(nullptr, size);
	const ImVec2 s = ImGui::CalcTextSize(text, nullptr, false, -1.0f);
	ImGui::PopFont();
	return s;
}

ImVec2 measure_wrapped(const char *text, float size, float wrap)
{
	ImGui::PushFont(nullptr, size);
	const ImVec2 s = ImGui::CalcTextSize(text, nullptr, false, wrap);
	ImGui::PopFont();
	return s;
}

// Mede e desenha pelo mesmo caminho (PushFont com o tamanho), para respeitar a escala de fonte do ReShade.
void draw_text(ImDrawList *dl, ImVec2 pos, float size, ImU32 col, const std::string &text, float wrap = 0.0f)
{
	ImGui::PushFont(nullptr, size);
	dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, col, text.c_str(), text.c_str() + text.size(), wrap, nullptr);
	ImGui::PopFont();
}

void draw_arrow(ImDrawList *dl, ImVec2 c, float s, char d, ImU32 col)
{
	if (d == '5') {
		dl->AddCircleFilled(c, s * 0.12f, col, 0);
		return;
	}
	float dx = (d == '3' || d == '6' || d == '9') ? 1.0f : (d == '1' || d == '4' || d == '7') ? -1.0f : 0.0f;
	float dy = (d == '1' || d == '2' || d == '3') ? 1.0f : (d == '7' || d == '8' || d == '9') ? -1.0f : 0.0f;
	const float len = std::sqrt(dx * dx + dy * dy);
	if (len == 0.0f) return;
	dx /= len;
	dy /= len;
	const ImVec2 tip(c.x + dx * s * 0.40f, c.y + dy * s * 0.40f);
	const ImVec2 tail(c.x - dx * s * 0.36f, c.y - dy * s * 0.36f);
	const ImVec2 base(tip.x - dx * s * 0.34f, tip.y - dy * s * 0.34f);
	const ImVec2 perp(-dy, dx);
	dl->AddLine(tail, base, col, s * 0.13f);
	dl->AddTriangleFilled(tip, ImVec2(base.x + perp.x * s * 0.25f, base.y + perp.y * s * 0.25f),
		ImVec2(base.x - perp.x * s * 0.25f, base.y - perp.y * s * 0.25f), col);
}

void draw_button(ImDrawList *dl, ImVec2 c, float s, char b, bool dim = false)
{
	const float r = s * 0.44f;
	auto color = [dim](char ch) { return dim ? (kButtonColor[ch - 'A'] & 0x00FFFFFFu) | 0x50000000u : kButtonColor[ch - 'A']; };
	if (b == 'P' || b == 'K') {
		// P = A ou C (meio vermelho, meio verde); K = B ou D (meio amarelo, meio azul).
		const ImU32 left = color(b == 'P' ? 'A' : 'B');
		const ImU32 right = color(b == 'P' ? 'C' : 'D');
		const float pi = 3.14159265f;
		dl->PathArcTo(c, r, pi * 0.5f, pi * 1.5f, 0);
		dl->PathFillConvex(left);
		dl->PathArcTo(c, r, -pi * 0.5f, pi * 0.5f, 0);
		dl->PathFillConvex(right);
	} else {
		dl->AddCircleFilled(c, r, color(b), 0);
	}
	const float fs = s * 0.62f;
	const char text[2] = {b, 0};
	const ImVec2 ts = measure(text, fs);
	draw_text(dl, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), fs, dim ? IM_COL32(28, 23, 25, 140) : kInk, text);
	draw_text(dl, ImVec2(c.x - ts.x * 0.5f + std::max(1.0f, fs * 0.04f), c.y - ts.y * 0.5f), fs, dim ? IM_COL32(28, 23, 25, 140) : kInk, text);
}

// Uma peça desenhável do combo, já com tamanho medido.
struct Piece {
	enum Kind { Arrow, Hold, Button, Pill, Text } kind;
	std::string text;
	ImU32 color = 0;
	float font = 0.0f;
	float w = 0.0f;
	float gap = 0.0f; // espaço antes da peça
	int token = -1;   // parte da notação (para destacar os passos)
	float x = 0.0f, y = 0.0f;
};

using Group = std::vector<Piece>; // golpe + conector; a quebra de linha só acontece entre grupos

std::vector<Group> build_groups(const std::vector<kofc::Token> &tokens, float s, bool mirrored, bool chip = false)
{
	std::vector<Group> groups(1);
	const float small = s * 0.58f;
	const float tok_gap = s * 0.16f;

	int token = 0;
	auto add_text = [&](Piece::Kind kind, const std::string &text, ImU32 color, float font) {
		Piece p{kind, text, color, font};
		p.token = token;
		const ImVec2 m = measure(text.c_str(), font);
		p.w = m.x + (kind == Piece::Pill ? font * 0.7f : 0.0f);
		p.gap = tok_gap;
		groups.back().push_back(p);
	};
	auto connector = [&](const std::string &text, ImU32 color, float font) {
		add_text(Piece::Text, text, color, font);
		groups.back().back().gap = s * 0.10f;
		groups.emplace_back();
	};

	for (; token < static_cast<int>(tokens.size()); ++token) {
		const kofc::Token &t = tokens[static_cast<size_t>(token)];
		using K = kofc::TokenKind;
		switch (t.kind) {
		case K::Motion: {
			const std::string d = mirrored ? kofc::mirror_digits(t.text) : t.text;
			for (size_t i = 0; i < d.size(); ++i) {
				Piece p{Piece::Arrow, std::string(1, d[i]), kWhite, 0.0f, s * 0.78f};
				p.gap = i == 0 ? tok_gap : 0.0f;
				p.token = token;
				groups.back().push_back(p);
			}
			break;
		}
		case K::Hold: {
			const std::string d = mirrored ? kofc::mirror_digits(t.text) : t.text;
			for (char ch : d) {
				Piece p{Piece::Hold, std::string(1, ch), kAccent, 0.0f, s * 0.95f};
				p.gap = tok_gap;
				p.token = token;
				groups.back().push_back(p);
			}
			break;
		}
		case K::Buttons:
			for (size_t i = 0; i < t.text.size(); ++i) {
				Piece p{Piece::Button, std::string(1, t.text[i]), 0, 0.0f, s * 0.92f};
				p.token = token;
				// Direção + botão ficam colados, como num golpe só.
				const bool after_motion = i == 0 && !groups.back().empty() &&
					(groups.back().back().kind == Piece::Arrow || groups.back().back().kind == Piece::Hold);
				p.gap = i == 0 ? (after_motion ? s * 0.04f : tok_gap) : s * 0.02f;
				if (chip && after_motion) { // nos blocos: ↓ + B
					Piece plus{Piece::Text, "+", pal::muted, s * 0.45f};
					plus.token = token;
					plus.w = measure("+", plus.font).x;
					plus.gap = s * 0.05f;
					groups.back().push_back(plus);
					p.gap = s * 0.05f;
				}
				groups.back().push_back(p);
			}
			break;
		case K::Prefix:
			if (chip) { // "Perto", "Agachado" em texto dourado, como no modelo
				std::string label = t.text;
				if (!label.empty() && label[0] >= 'a' && label[0] <= 'z') label[0] = static_cast<char>(label[0] - 'a' + 'A');
				add_text(Piece::Text, label, pal::gold_text, s * 0.5f);
			} else add_text(Piece::Pill, t.text, kMuted, small);
			break;
		case K::Label: add_text(Piece::Pill, t.text, kAccent, small); break;
		case K::HitCount: add_text(Piece::Pill, "acerto " + t.text, kMuted, small); break;
		case K::Damage: add_text(Piece::Pill, t.text, kMuted, small); break;
		case K::Note: add_text(Piece::Text, "(" + t.text + ")", kMuted, small); break;
		case K::Text: add_text(Piece::Text, t.text, kWhite, s * 0.7f); break;
		case K::Repeat: add_text(Piece::Text, t.text, kWhite, s * 0.7f); break;
		case K::Plus: add_text(Piece::Text, "+", kMuted, s * 0.7f); break;
		case K::Link: connector(",", kWhite, s * 0.8f); break;
		case K::Cancel: connector(">", kAccent, s * 0.8f); break;
		case K::SuperCancel: connector(t.text, kAccent, s * 0.8f); break;
		case K::Chain: connector("~", kAccent, s * 0.8f); break;
		case K::Or: connector("ou", kMuted, small); break;
		}
	}
	if (groups.back().empty()) groups.pop_back();
	return groups;
}

// Posiciona os grupos em linhas de até max_w de largura. Devolve o tamanho ocupado.
ImVec2 flow(std::vector<Group> &groups, float s, float max_w)
{
	const float line_h = s * 1.12f;
	float x = 0.0f, y = 0.0f, used_w = 0.0f;
	for (Group &g : groups) {
		float gw = 0.0f;
		for (size_t i = 0; i < g.size(); ++i) gw += (i == 0 ? 0.0f : g[i].gap) + g[i].w;
		const float lead = x == 0.0f ? 0.0f : g.front().gap;
		if (x > 0.0f && x + lead + gw > max_w) {
			x = 0.0f;
			y += line_h;
		}
		x += x == 0.0f ? 0.0f : g.front().gap;
		for (size_t i = 0; i < g.size(); ++i) {
			if (i > 0) x += g[i].gap;
			g[i].x = x;
			g[i].y = y;
			x += g[i].w;
		}
		used_w = std::max(used_w, x);
	}
	return ImVec2(used_w, groups.empty() ? 0.0f : y + line_h);
}

// Estado de cada parte da notação na marcação dos passos.
enum : uint8_t { kTokNone = 0, kTokDone, kTokCurrent, kTokDropped, kTokCompleted, kTokPressed };

void draw_pieces(ImDrawList *dl, const std::vector<Group> &groups, ImVec2 origin, float s, const std::vector<uint8_t> *states = nullptr)
{
	const float line_h = s * 1.12f;
	// Fundo dos passos (acertou = verde, apertado esperando acertar = amarelo, próximo = borda amarela,
	// onde caiu = vermelho), antes das peças.
	if (states != nullptr) {
		for (const Group &g : groups) {
			for (size_t i = 0; i < g.size(); ++i) {
				const Piece &p = g[i];
				const uint8_t st = p.token >= 0 && static_cast<size_t>(p.token) < states->size() ? (*states)[static_cast<size_t>(p.token)] : kTokNone;
				if (st == kTokNone) continue;
				// junta com a peça anterior do mesmo estado, para formar uma faixa só
				const bool joined = i > 0 && g[i - 1].token >= 0 && static_cast<size_t>(g[i - 1].token) < states->size() && (*states)[static_cast<size_t>(g[i - 1].token)] == st;
				const float x0 = origin.x + p.x - (joined ? p.gap : s * 0.08f), x1 = origin.x + p.x + p.w + s * 0.08f;
				const float y0 = origin.y + p.y + s * 0.02f, y1 = origin.y + p.y + line_h - s * 0.02f;
				if (st == kTokDone) dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(83, 208, 140, 70), s * 0.15f, 0);
				else if (st == kTokCompleted) dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(83, 208, 140, 150), s * 0.15f, 0);
				else if (st == kTokDropped) dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(255, 90, 90, 130), s * 0.15f, 0);
				else if (st == kTokPressed) dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(255, 196, 64, 90), s * 0.15f, 0);
				else if (st == kTokCurrent) {
					dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(255, 196, 64, 40), s * 0.15f, 0);
					dl->AddLine(ImVec2(x0, y1), ImVec2(x1, y1), kAccent, s * 0.07f);
				}
			}
		}
	}
	for (const Group &g : groups) {
		for (const Piece &p : g) {
			const ImVec2 tl(origin.x + p.x, origin.y + p.y);
			const ImVec2 c(tl.x + p.w * 0.5f, tl.y + line_h * 0.5f);
			switch (p.kind) {
			case Piece::Arrow: draw_arrow(dl, c, s, p.text[0], p.color); break;
			case Piece::Hold:
				// Golpe de carga: seta dentro de uma caixa ("segure").
				dl->AddRect(ImVec2(c.x - s * 0.44f, c.y - s * 0.44f), ImVec2(c.x + s * 0.44f, c.y + s * 0.44f), p.color, s * 0.12f, 0, s * 0.06f);
				draw_arrow(dl, c, s * 0.8f, p.text[0], p.color);
				break;
			case Piece::Button: draw_button(dl, c, s, p.text[0]); break;
			case Piece::Pill: {
				const ImVec2 m = measure(p.text.c_str(), p.font);
				const float h = m.y + p.font * 0.3f;
				dl->AddRectFilled(ImVec2(tl.x, c.y - h * 0.5f), ImVec2(tl.x + p.w, c.y + h * 0.5f), kPill, h * 0.5f, 0);
				draw_text(dl, ImVec2(tl.x + p.font * 0.35f, c.y - m.y * 0.5f), p.font, p.color, p.text);
				break;
			}
			case Piece::Text: {
				const ImVec2 m = measure(p.text.c_str(), p.font);
				draw_text(dl, ImVec2(tl.x, c.y - m.y * 0.5f), p.font, p.color, p.text);
				break;
			}
			}
		}
	}
}

// ---------------------------------------------------------------- histórico de comandos na tela

struct HistoryCell {
	const kofc::HistoryEntry *entry;
	float w;
	std::string frames;
};

// Escolhe as linhas mais novas que cabem em max_w (a mais nova fica à direita).
std::vector<HistoryCell> layout_history(float s, float max_w, float &total_w)
{
	const float arrow = s * 0.62f, btn = s * 0.52f, gap = s * 0.16f, tiny = s * 0.42f, box = s * 0.14f;
	std::vector<HistoryCell> cells;
	total_w = 0.0f;
	const auto &entries = g.history.entries();
	for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
		int nbtn = 0;
		for (int b = 0; b < 4; ++b) nbtn += (it->held >> b) & 1;
		const int frames = kofc::frames_between(it->start_ms, it->end_ms);
		HistoryCell c{&*it, 0.0f, frames > 99 ? "99+" : std::to_string(std::max(frames, 1))};
		c.w = std::max(arrow + btn * static_cast<float>(nbtn), measure(c.frames.c_str(), tiny).x) + box * 2.0f;
		const float add = c.w + (cells.empty() ? 0.0f : gap);
		if (total_w + add > max_w) break;
		total_w += add;
		cells.push_back(c);
	}
	std::reverse(cells.begin(), cells.end());
	return cells;
}

float history_height(float s) { return s * 0.62f + s * 0.42f * 1.25f + s * 0.14f * 2.0f; }

void draw_history(ImDrawList *dl, const std::vector<HistoryCell> &cells, ImVec2 origin, float s)
{
	const float arrow = s * 0.62f, btn = s * 0.52f, gap = s * 0.16f, tiny = s * 0.42f, box = s * 0.14f;
	float x = origin.x;
	for (const HistoryCell &c : cells) {
		// Caixinha: comando em cima, duração embaixo
		dl->AddRectFilled(ImVec2(x, origin.y), ImVec2(x + c.w, origin.y + history_height(s)), IM_COL32(37, 38, 44, 255), s * 0.1f, 0);
		dl->AddRect(ImVec2(x, origin.y), ImVec2(x + c.w, origin.y + history_height(s)), IM_COL32(75, 76, 84, 255), s * 0.1f, 0, 1.0f);
		int nbtn = 0;
		for (int b = 0; b < 4; ++b) nbtn += (c.entry->held >> b) & 1;
		const float content = arrow + btn * static_cast<float>(nbtn);
		const float cx0 = x + (c.w - content) * 0.5f;
		const float cy = origin.y + box + arrow * 0.5f;
		draw_arrow(dl, ImVec2(cx0 + arrow * 0.5f, cy), arrow, c.entry->dir, pal::text);
		float bx = cx0 + arrow;
		for (int b = 0; b < 4; ++b) {
			if (!((c.entry->held >> b) & 1)) continue;
			// Botão que começou nesta linha: cor cheia; botão que só continuou seguro: apagado.
			draw_button(dl, ImVec2(bx + btn * 0.5f, cy), btn, static_cast<char>('A' + b), !((c.entry->pressed >> b) & 1));
			bx += btn;
		}
		const ImVec2 fm = measure(c.frames.c_str(), tiny);
		draw_text(dl, ImVec2(x + (c.w - fm.x) * 0.5f, origin.y + box + arrow + s * 0.04f), tiny, IM_COL32(200, 197, 207, 255), c.frames);
		x += c.w + gap;
	}
}

// Notação do combo da tela com as opções escolhidas nas variações, já quebrada em partes.
struct ResolvedCombo {
	std::string notation;
	std::vector<kofc::Token> tokens;
};
ResolvedCombo resolve_current(const kofc::Combo *co)
{
	static std::string cache_key;
	static ResolvedCombo cache;
	if (co == nullptr) return {};
	const std::vector<int> &sel = variation_selection(co);
	std::string key = co->name + '\n' + co->notation;
	for (int v : sel) key += '\n' + std::to_string(v);
	if (key != cache_key) {
		cache_key = key;
		cache.notation = kofc::resolve_notation(*co, sel);
		cache.tokens = kofc::tokenize(cache.notation);
	}
	return cache;
}

// "1 barra · No canto · dano 284 · guia"
std::string meta_line(const kofc::LibraryCombo &entry)
{
	const kofc::Combo &c = *entry.combo;
	std::string out;
	auto add = [&](const std::string &part) {
		if (!part.empty()) out += (out.empty() ? "" : "  \xC2\xB7  ") + part;
	};
	if (c.cost >= 0.0 || !c.kind.empty()) add(kofc::category_of(c));
	add(c.position);
	if (!c.damage.empty()) add("dano " + c.damage);
	if (entry.from_guide) add("guia");
	return out;
}

// Uma linha do painel: mede o tamanho e se desenha na posição dada.
struct Row {
	float w = 0.0f, h = 0.0f, gap = 0.0f; // gap = espaço antes da linha
	std::function<void(ImDrawList *, float x, float y, float inner_w)> draw;
};

// Um cartão: linhas desenhadas dentro de um fundo escuro com borda (o principal tem a faixa dourada).
struct Card {
	std::vector<Row> rows;
	bool accent = false;
	bool highlight = false; // borda dourada (primeiros passos)
};

ImVec2 card_size(const Card &c, float pad, float &inner_w)
{
	inner_w = 0.0f;
	float inner_h = 0.0f;
	for (const Row &r : c.rows) {
		inner_w = std::max(inner_w, r.w);
		inner_h += r.gap + r.h;
	}
	return ImVec2(inner_w + pad * 2.0f + (c.accent ? pad * 0.15f : 0.0f), inner_h + pad * 2.0f);
}

void draw_card(ImDrawList *dl, const Card &c, ImVec2 pos, ImVec2 size, float inner_w, float s, float pad)
{
	const ImVec2 end(pos.x + size.x, pos.y + size.y);
	const float round = s * 0.22f;
	const int alpha = static_cast<int>(std::clamp(g.opacity, 0.0f, 1.0f) * 255.0f);
	dl->AddRectFilled(pos, end, (pal::bg & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24), round, 0);
	if (c.highlight) dl->AddRect(pos, end, pal::gold, round, 0, std::max(1.5f, s * 0.06f));
	else dl->AddRect(pos, end, (pal::border & 0x00FFFFFFu) | (static_cast<ImU32>(std::min(255, alpha + 30)) << 24), round, 0, 1.0f);
	if (c.accent) dl->AddRectFilled(pos, ImVec2(pos.x + std::max(3.0f, s * 0.1f), end.y), pal::gold, round, ImDrawFlags_RoundCornersLeft);
	float y = pos.y + pad;
	const float x = pos.x + pad + (c.accent ? pad * 0.15f : 0.0f);
	for (const Row &r : c.rows) {
		y += r.gap;
		r.draw(dl, x, y, inner_w);
		y += r.h;
	}
}

// O primeiro cartão fica preso pelo canto superior esquerdo (PanelLeft/PanelTop) e cresce para a direita e
// para baixo; os outros vão embaixo dele, ou numa coluna ao lado quando não cabem na altura da tela.
void draw_cards(const std::vector<Card> &cards, float s, float pad, float W, float H)
{
	// Lista de fundo: fica atrás das janelas do ReShade quando o menu está aberto.
	ImDrawList *dl = ImGui::GetBackgroundDrawList(nullptr);
	const float spacing = s * 0.3f;
	bool first = true;
	float top = 0.0f, x = 0.0f, y = 0.0f, col_w = 0.0f;
	for (const Card &c : cards) {
		if (c.rows.empty()) continue;
		float inner_w = 0.0f;
		const ImVec2 size = card_size(c, pad, inner_w);
		ImVec2 pos;
		if (first) {
			pos = ImVec2(std::clamp(g.pos_x * W, 0.0f, std::max(0.0f, W - size.x)), std::clamp(g.pos_y * H, 0.0f, std::max(0.0f, H - size.y)));
			top = pos.y;
			x = pos.x;
			first = false;
		} else {
			if (y + size.y > H) { // não cabe embaixo: coluna ao lado
				x += col_w + spacing;
				y = top;
				col_w = 0.0f;
			}
			pos = ImVec2(std::clamp(x, 0.0f, std::max(0.0f, W - size.x)), std::clamp(y, 0.0f, std::max(0.0f, H - size.y)));
		}
		draw_card(dl, c, pos, size, inner_w, s, pad);
		if (c.accent) {
			g.card_valid = true;
			g.card_min = pos;
			g.card_max = ImVec2(pos.x + size.x, pos.y + size.y);
		}
		y = pos.y + size.y + spacing;
		col_w = std::max(col_w, size.x);
	}
}

Row text_row(const std::string &text, float font, ImU32 col, float wrap, float gap)
{
	Row r;
	const ImVec2 sz = measure_wrapped(text.c_str(), font, wrap);
	r.w = sz.x;
	r.h = sz.y;
	r.gap = gap;
	r.draw = [text, font, col, wrap](ImDrawList *dl, float x, float y, float) { draw_text(dl, ImVec2(x, y), font, col, text, wrap); };
	return r;
}

Row separator_row(float gap)
{
	Row r;
	r.h = gap * 1.5f;
	r.draw = [gap](ImDrawList *dl, float x, float y, float inner_w) {
		dl->AddLine(ImVec2(x, y + gap * 0.75f), ImVec2(x + inner_w, y + gap * 0.75f), IM_COL32(255, 255, 255, 40), 1.0f);
	};
	return r;
}

// Um passo do "Como executar": [instrução] desenho [descrição]
Row step_row(const std::string &instruction, const std::string &notation, const std::string &text, float s, float max_w, float gap)
{
	const float ss = s * 0.6f, font = s * 0.5f;
	auto groups = std::make_shared<std::vector<Group>>(build_groups(kofc::tokenize(notation), ss, g.mirrored));
	const float lead = instruction.empty() ? 0.0f : measure(instruction.c_str(), font).x + ss * 0.3f;
	const ImVec2 dsz = flow(*groups, ss, std::max(max_w - lead, ss * 4.0f));
	const float tx = lead + dsz.x + (text.empty() ? 0.0f : ss * 0.4f);
	const bool same_line = text.empty() || tx + measure(text.c_str(), font).x <= max_w;
	const ImVec2 tsz = text.empty() ? ImVec2(0, 0) : measure_wrapped(text.c_str(), font, same_line ? max_w - tx : max_w);
	Row r;
	r.gap = gap;
	r.w = same_line ? tx + tsz.x : std::max(lead + dsz.x, tsz.x);
	r.h = same_line ? std::max(dsz.y, tsz.y) : dsz.y + tsz.y;
	r.draw = [=](ImDrawList *dl, float x, float y, float) {
		const float line_h = ss * 1.12f;
		if (!instruction.empty()) draw_text(dl, ImVec2(x, y + (line_h - font) * 0.5f), font, kAccent, instruction);
		draw_pieces(dl, *groups, ImVec2(x + lead, y), ss);
		if (!text.empty()) {
			if (same_line) draw_text(dl, ImVec2(x + tx, y + (line_h - font) * 0.5f), font, kMuted, text, max_w - tx);
			else draw_text(dl, ImVec2(x, y + dsz.y), font, kMuted, text, max_w);
		}
	};
	return r;
}

// ---------------------------------------------------------------- caixa nova (cartão com blocos por passo)

ImVec2 measure_bold(const char *text, float size)
{
	ImVec2 m = measure(text, size);
	m.x += std::max(1.0f, size * 0.035f);
	return m;
}

// Negrito: o ReShade só tem uma fonte, então desenha duas vezes, um pouco deslocado.
void draw_bold(ImDrawList *dl, ImVec2 pos, float size, ImU32 col, const std::string &text, float wrap = 0.0f)
{
	draw_text(dl, pos, size, col, text, wrap);
	draw_text(dl, ImVec2(pos.x + std::max(1.0f, size * 0.035f), pos.y), size, col, text, wrap);
}

// Maiúsculas em UTF-8 (ASCII e acentos do português; o resto fica como está)
std::string upper_utf8(const std::string &in)
{
	std::string out = in;
	for (size_t i = 0; i < out.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(out[i]);
		if (c >= 'a' && c <= 'z') out[i] = static_cast<char>(c - 32);
		else if (c == 0xC3 && i + 1 < out.size()) {
			const unsigned char d = static_cast<unsigned char>(out[i + 1]);
			if (d >= 0xA0 && d <= 0xBE && d != 0xB7) out[i + 1] = static_cast<char>(d - 0x20);
			++i;
		}
	}
	return out;
}

// Os símbolos ✓ e setas não estão na fonte do ReShade: desenhados à mão.
void draw_check(ImDrawList *dl, ImVec2 c, float size, ImU32 col)
{
	const ImVec2 pts[3] = {ImVec2(c.x - size * 0.36f, c.y + size * 0.02f), ImVec2(c.x - size * 0.10f, c.y + size * 0.28f), ImVec2(c.x + size * 0.38f, c.y - size * 0.30f)};
	dl->AddPolyline(pts, 3, col, 0, std::max(1.5f, size * 0.16f));
}

// Uma etiqueta com moldura ("Guia F4", "Início 1/2 F3")
struct Badge {
	std::string text;
	ImU32 fill, line, color;
	float w = 0.0f, h = 0.0f;
};
Badge make_badge(const std::string &text, float font, ImU32 fill, ImU32 line, ImU32 color)
{
	Badge b{text, fill, line, color};
	const ImVec2 m = measure_bold(text.c_str(), font);
	b.w = m.x + font * 0.9f;
	b.h = m.y + font * 0.35f;
	return b;
}
void draw_badge(ImDrawList *dl, const Badge &b, ImVec2 pos, float font)
{
	dl->AddRectFilled(pos, ImVec2(pos.x + b.w, pos.y + b.h), b.fill, font * 0.25f, 0);
	dl->AddRect(pos, ImVec2(pos.x + b.w, pos.y + b.h), b.line, font * 0.25f, 0, 1.0f);
	draw_bold(dl, ImVec2(pos.x + font * 0.45f, pos.y + font * 0.175f), font, b.color, b.text);
}

// Um bloco da sequência: um passo do combo (com moldura e número) ou uma peça solta (conector, rótulo)
struct Chip {
	bool step = false;
	int index = -1;          // passo (build_steps)
	int first = 0, last = 0; // partes da notação
	std::string instruction; // "Comece com", "Cancele em"...
	std::vector<Piece> pieces;
	float lead = 0.0f, w = 0.0f, x = 0.0f, y = 0.0f;
};

// Peças de um trecho da notação, numa linha só (sem quebra)
std::vector<Piece> flat_pieces(const std::vector<kofc::Token> &tokens, int first, int last, float s, bool mirrored)
{
	std::vector<Piece> out;
	if (first < 0 || last < first || static_cast<size_t>(last) >= tokens.size()) return out;
	const std::vector<kofc::Token> part(tokens.begin() + first, tokens.begin() + last + 1);
	float x = 0.0f;
	for (Group &gr : build_groups(part, s, mirrored, true))
		for (Piece p : gr) {
			if (!out.empty()) x += p.gap;
			p.x = x;
			p.y = 0.0f;
			if (p.token >= 0) p.token += first;
			x += p.w;
			out.push_back(p);
		}
	return out;
}
float pieces_width(const std::vector<Piece> &v) { return v.empty() ? 0.0f : v.back().x + v.back().w; }

std::vector<Chip> build_chips(const std::vector<kofc::Token> &tokens, const std::vector<kofc::Step> &steps, float cs, bool mirrored)
{
	std::vector<Chip> chips;
	std::string next = "Comece com";
	bool repeated = false;
	const float ord = measure("10", cs * 0.42f).x;
	for (int i = 0; i < static_cast<int>(tokens.size());) {
		std::vector<int> here; // passos que começam aqui (repetições "x3" viram cópias)
		for (size_t k = 0; k < steps.size(); ++k)
			if (steps[k].first_token == i) here.push_back(static_cast<int>(k));
		if (!here.empty()) {
			const int last = std::max(i, steps[static_cast<size_t>(here[0])].last_token);
			const std::vector<Piece> pieces = flat_pieces(tokens, i, last, cs, mirrored);
			for (size_t n = 0; n < here.size(); ++n) {
				Chip c;
				c.step = true;
				c.index = here[n];
				c.first = i;
				c.last = last;
				c.instruction = n == 0 ? next : "Repita";
				c.pieces = pieces;
				c.lead = ord + cs * 0.22f;
				c.w = cs * 0.24f + c.lead + pieces_width(pieces) + cs * 0.24f;
				chips.push_back(std::move(c));
			}
			repeated = here.size() > 1;
			next = "Depois, faça";
			i = last + 1;
			continue;
		}
		using K = kofc::TokenKind;
		const kofc::Token &t = tokens[static_cast<size_t>(i)];
		if (t.kind == K::Repeat && repeated) { // já virou blocos repetidos
			++i;
			continue;
		}
		if (t.kind == K::Cancel) next = "Cancele em";
		else if (t.kind == K::SuperCancel) next = "Emende";
		else if (t.kind == K::Link) next = "Ligue com";
		else if (t.kind == K::Chain) next = "Continue com";
		const bool connector = t.kind == K::Cancel || t.kind == K::SuperCancel || t.kind == K::Link || t.kind == K::Chain || t.kind == K::Or;
		Chip c;
		c.first = c.last = i;
		if (!connector) c.pieces = flat_pieces(tokens, i, i, cs * 0.8f, mirrored); // rótulos e notas soltos
		c.w = pieces_width(c.pieces);
		if (c.w > 0.0f) chips.push_back(std::move(c));
		++i;
	}
	return chips;
}

// Posiciona os blocos em linhas de até max_w. Devolve o tamanho ocupado.
// below = espaço embaixo de cada linha de blocos (para o tempo de cada passo)
ImVec2 flow_chips(std::vector<Chip> &chips, float cs, float max_w, float below = 0.0f)
{
	const float h = cs * 1.18f + below, gap = cs * 0.2f, line_gap = cs * 0.22f;
	float x = 0.0f, y = 0.0f, used = 0.0f;
	for (Chip &c : chips) {
		if (x > 0.0f && x + gap + c.w > max_w) {
			x = 0.0f;
			y += h + line_gap;
		}
		if (x > 0.0f) x += gap;
		c.x = x;
		c.y = y;
		x += c.w;
		used = std::max(used, x);
	}
	return ImVec2(used, chips.empty() ? 0.0f : y + h);
}

enum : uint8_t { kChipPending = 0, kChipDone, kChipPressed, kChipCurrent, kChipFailed };

// Texto do tempo embaixo do bloco: "+9" (quadros). Verde dentro da faixa das vezes que saiu, dourado fora.
struct ChipTimes {
	const std::vector<int> *times = nullptr;
	const std::vector<kofc::ComboTracker::TimeRange> *good = nullptr;
	std::string first_label; // embaixo do 1º bloco: "Contra-ataque" / "Punição"
	const std::vector<uint32_t> *step_flags = nullptr; // cancelamentos por passo
};

std::string cancel_label(uint32_t f)
{
	std::string out;
	if (f & kofc_game::kSuperCancel) out = "Super cancel";
	if (f & kofc_game::kAdvancedCancel) out += std::string(out.empty() ? "" : " + ") + "Advanced cancel";
	if (f & kofc_game::kClimaxCancel) out += std::string(out.empty() ? "" : " + ") + "Climax cancel";
	return out;
}

void draw_chips(ImDrawList *dl, const std::vector<Chip> &chips, ImVec2 origin, float cs, const std::vector<uint8_t> &states, bool numbered,
	ChipTimes times = {})
{
	const float h = cs * 1.18f, line_h = cs * 1.12f, ord_font = cs * 0.42f;
	for (const Chip &c : chips) {
		if (c.step && c.index == 0 && !times.first_label.empty()) {
			const float tf = cs * 0.5f;
			const ImVec2 m = measure_bold(times.first_label.c_str(), tf);
			draw_bold(dl, ImVec2(origin.x + c.x + std::max(0.0f, (c.w - m.x) * 0.5f), origin.y + c.y + h + cs * 0.02f), tf, pal::gold, times.first_label);
		}
		// Cancelamento que o jogo registrou neste golpe (dourado), com o tempo antes, se houver
		std::string cancel;
		if (c.step && times.step_flags != nullptr && c.index >= 0 && static_cast<size_t>(c.index) < times.step_flags->size())
			cancel = cancel_label((*times.step_flags)[static_cast<size_t>(c.index)]);
		if (!cancel.empty() && c.index > 0) {
			const float tf = cs * 0.5f;
			std::string tl;
			ImU32 tcol = pal::muted;
			if (times.times != nullptr && static_cast<size_t>(c.index) < times.times->size()) {
				const int t = (*times.times)[static_cast<size_t>(c.index)];
				if (t != kofc::ComboTracker::kNoTime) {
					tl = (t >= 0 ? "+" : "") + std::to_string(t) + "  ";
					if (times.good != nullptr && static_cast<size_t>(c.index) < times.good->size()) {
						const auto &r = (*times.good)[static_cast<size_t>(c.index)];
						if (r.count > 0) tcol = (t >= r.min && t <= r.max) ? pal::ok : pal::gold;
					}
				}
			}
			const ImVec2 m1 = measure_bold(tl.c_str(), tf), m2 = measure_bold(cancel.c_str(), tf);
			const float x0 = origin.x + c.x + (c.w - m1.x - m2.x) * 0.5f, y0 = origin.y + c.y + h + cs * 0.02f;
			if (!tl.empty()) draw_bold(dl, ImVec2(x0, y0), tf, tcol, tl);
			draw_bold(dl, ImVec2(x0 + m1.x, y0), tf, pal::gold, cancel);
		} else if (c.step && times.times != nullptr && c.index > 0 && static_cast<size_t>(c.index) < times.times->size()) {
			const int t = (*times.times)[static_cast<size_t>(c.index)];
			if (t != kofc::ComboTracker::kNoTime) {
				ImU32 col = pal::muted;
				if (times.good != nullptr && static_cast<size_t>(c.index) < times.good->size()) {
					const auto &r = (*times.good)[static_cast<size_t>(c.index)];
					if (r.count > 0) col = (t >= r.min && t <= r.max) ? pal::ok : pal::gold;
				}
				const std::string label = (t >= 0 ? "+" : "") + std::to_string(t);
				const float tf = cs * 0.5f;
				const ImVec2 m = measure_bold(label.c_str(), tf);
				draw_bold(dl, ImVec2(origin.x + c.x + (c.w - m.x) * 0.5f, origin.y + c.y + h + cs * 0.02f), tf, col, label);
			}
		}
		const ImVec2 p0(origin.x + c.x, origin.y + c.y), p1(p0.x + c.w, p0.y + h);
		if (c.step) {
			const uint8_t st = c.index >= 0 && static_cast<size_t>(c.index) < states.size() ? states[static_cast<size_t>(c.index)] : kChipPending;
			ImU32 fill = IM_COL32(36, 38, 45, 255), line = IM_COL32(72, 75, 86, 255), ord = IM_COL32(205, 203, 211, 255);
			if (st == kChipDone) { fill = IM_COL32(37, 53, 46, 255); line = IM_COL32(83, 105, 94, 255); ord = pal::ok; }
			else if (st == kChipPressed) { fill = IM_COL32(58, 50, 36, 255); line = IM_COL32(138, 116, 66, 255); ord = pal::gold_text; }
			else if (st == kChipCurrent) { fill = IM_COL32(68, 53, 34, 255); line = pal::gold; ord = pal::gold_text; }
			else if (st == kChipFailed) { fill = IM_COL32(74, 41, 43, 255); line = pal::bad; ord = pal::bad; }
			dl->AddRectFilled(p0, p1, fill, cs * 0.16f, 0);
			dl->AddRect(p0, p1, line, cs * 0.16f, 0, 1.0f);
			if (st == kChipCurrent || st == kChipFailed)
				dl->AddLine(ImVec2(p0.x + cs * 0.12f, p1.y - cs * 0.05f), ImVec2(p1.x - cs * 0.12f, p1.y - cs * 0.05f), line, std::max(2.0f, cs * 0.07f));
			const float ox = p0.x + cs * 0.24f, cy = p0.y + h * 0.5f;
			if (st == kChipDone) draw_check(dl, ImVec2(ox + c.lead * 0.35f, cy), cs * 0.42f, ord);
			else {
				const std::string n = st == kChipFailed ? "!" : numbered ? std::to_string(c.index + 1) : std::string();
				const ImVec2 m = measure_bold(n.c_str(), ord_font);
				draw_bold(dl, ImVec2(ox, cy - m.y * 0.5f), ord_font, ord, n);
			}
			const std::vector<Group> one{c.pieces};
			draw_pieces(dl, one, ImVec2(ox + c.lead, p0.y + (h - line_h) * 0.5f), cs);
		} else {
			const std::vector<Group> one{c.pieces};
			draw_pieces(dl, one, ImVec2(p0.x, p0.y + (h - line_h) * 0.5f), cs * 0.8f);
		}
	}
}

// ---------------------------------------------------------------- letra Lato

std::wstring lato_path() { return module_dir() + L"Lato-Medium.ttf"; }

std::string reshade_font()
{
	char buf[1024] = {};
	size_t n = sizeof(buf);
	if (!reshade::get_config_value(nullptr, "STYLE", "Font", buf, &n)) return std::string();
	return std::string(buf, strnlen(buf, sizeof(buf)));
}

// Primeira vez: se o ReShade está com a letra padrão e a Lato veio junto, passa a usar a Lato.
void setup_font()
{
	if (g.font_auto_done) return;
	g.font_auto_done = true;
	const std::wstring font = lato_path();
	if (GetFileAttributesW(font.c_str()) != INVALID_FILE_ATTRIBUTES && reshade_font().empty()) {
		g.font_pending = to_utf8(font);
		reshade::set_config_value(nullptr, "STYLE", "Font", g.font_pending.c_str());
		g.font_notice_until = GetTickCount64() + 30000;
		reshade::log::message(reshade::log::level::info, ("Letra Lato configurada no ReShade: " + g.font_pending).c_str());
	}
	save_config();
}

// Ao fechar: o ReShade já gravou a configuração dele; se apagou a letra, põe de novo direto no arquivo.
// ---------------------------------------------------------------- estatísticas guardadas

std::wstring stats_path() { return module_dir() + L"kof-estatisticas.txt"; }

std::string today()
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u", t.wYear, t.wMonth, t.wDay);
	return buf;
}

void load_stats()
{
	if (g.stats_loaded) return;
	g.stats_loaded = true;
	std::string text;
	if (read_file(stats_path(), text)) g.stats = kofc::StatsBook::from_string(text);
}

// Grava num arquivo temporário e troca, para não deixar o arquivo pela metade
void save_stats()
{
	if (!g.stats_dirty) return;
	g.stats_dirty = false;
	g.stats_saved = GetTickCount64();
	const std::wstring path = stats_path(), tmp = path + L".tmp";
	const std::string text = g.stats.to_string();
	FILE *f = _wfopen(tmp.c_str(), L"wb");
	if (f == nullptr) return;
	const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
	fclose(f);
	if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void finish_font()
{
	if (g.font_pending.empty()) return;
	const std::wstring ini_path = module_dir() + L"ReShade.ini";
	std::string text;
	if (!read_file(ini_path, text)) return;
	const std::string fixed = kofc::ini_set_if_empty(text, "STYLE", "Font", g.font_pending);
	if (fixed == text) return;
	if (FILE *f = _wfopen(ini_path.c_str(), L"wb")) {
		fwrite(fixed.data(), 1, fixed.size(), f);
		fclose(f);
	}
}

// ---------------------------------------------------------------- cartão "Como executar" (F4)

// Título à esquerda e um texto apagado à direita, na mesma linha
Row title_row(const std::string &title, float font, const std::string &right, float right_font, float gap)
{
	const ImVec2 tm = measure_bold(title.c_str(), font), rm = measure(right.c_str(), right_font);
	Row r;
	r.gap = gap;
	r.w = tm.x + (right.empty() ? 0.0f : font * 1.5f + rm.x);
	r.h = tm.y;
	r.draw = [=](ImDrawList *dl, float x, float y, float inner_w) {
		draw_bold(dl, ImVec2(x, y), font, pal::text, title);
		if (!right.empty()) draw_text(dl, ImVec2(x + inner_w - rm.x, y + (tm.y - rm.y) * 0.5f), right_font, pal::muted, right);
	};
	return r;
}

// "Comece com" -> "Comece" (a lista mostra o comando ao lado)
std::string short_instruction(const std::string &instruction)
{
	for (const char *suffix : {" com", " em", ", fa\xC3\xA7" "a"}) {
		const std::string sfx = suffix;
		if (instruction.size() > sfx.size() && instruction.compare(instruction.size() - sfx.size(), sfx.size(), sfx) == 0)
			return instruction.substr(0, instruction.size() - sfx.size());
	}
	return instruction;
}

void add_guide_rows(std::vector<Row> &rows, const kofc::LibraryCombo &entry, const ResolvedCombo &resolved, float s, float max_w, float max_h)
{
	const kofc::Combo &co = *entry.combo;
	const float font = s * 0.48f, small_font = s * 0.42f, cs = s * 0.62f, gap = s * 0.25f;
	std::vector<Row> out;
	const std::string close_key = key_label(kofc::Action::ToggleDetails);
	out.push_back(title_row("Como executar", s * 0.66f, close_key.empty() ? std::string() : close_key + " fecha", small_font, 0.0f));

	// 5 de 15 · Sem barra · Qualquer posição · Dano de referência 194 · Início 1 de 2
	std::string meta;
	auto add = [&](const std::string &part) {
		if (!part.empty()) meta += (meta.empty() ? "" : "  \xC2\xB7  ") + part;
	};
	const size_t total = current_filtered().size();
	if (total > 0) add(std::to_string(clamp_index(g.combo, static_cast<int>(total)) + 1) + " de " + std::to_string(total));
	if (co.cost >= 0.0 || !co.kind.empty()) add(kofc::category_of(co));
	add(co.position);
	if (!co.damage.empty()) add("Dano de refer\xC3\xAAncia " + co.damage);
	const std::vector<int> &sel = variation_selection(&co);
	for (size_t v = 0; v < co.variations.size(); ++v)
		if (co.variations[v].options.size() > 1)
			add(co.variations[v].label + " " + std::to_string(clamp_index(v < sel.size() ? sel[v] : 0, static_cast<int>(co.variations[v].options.size())) + 1) +
				" de " + std::to_string(co.variations[v].options.size()));
	if (!meta.empty()) out.push_back(text_row(meta, small_font, IM_COL32(204, 200, 210, 255), max_w, gap * 0.6f));

	// A sequência: número | comando | o que fazer
	const std::vector<kofc::Step> steps = kofc::build_steps(resolved.tokens);
	const std::vector<Chip> chips = build_chips(resolved.tokens, steps, cs, g.mirrored);
	const bool guide_text = !co.steps.empty() && co.variations.empty() && co.steps.size() == steps.size();
	bool cancel_or_link = false;
	float cmd_col = 0.0f;
	for (const Chip &c : chips)
		if (c.step) cmd_col = std::max(cmd_col, pieces_width(c.pieces));
	cmd_col = std::min(cmd_col, max_w * 0.55f);
	const float num_col = measure("10", small_font).x + s * 0.25f;
	bool first_item = true;
	for (const Chip &c : chips) {
		if (!c.step) continue;
		std::string label = guide_text ? co.steps[static_cast<size_t>(c.index)].text : std::string();
		if (label.empty()) label = short_instruction(c.instruction);
		cancel_or_link = cancel_or_link || c.instruction.rfind("Cancele", 0) == 0 || c.instruction.rfind("Ligue", 0) == 0;
		const std::string num = std::to_string(c.index + 1);
		auto pieces = std::make_shared<std::vector<Piece>>(c.pieces);
		const float text_x = num_col + cmd_col + s * 0.35f;
		const float text_w = std::max(max_w - text_x, s * 4.0f);
		const ImVec2 lm = measure_wrapped(label.c_str(), font, text_w);
		Row r;
		r.gap = first_item ? gap * 0.7f : 0.0f;
		r.w = text_x + lm.x;
		r.h = std::max(cs * 1.12f, lm.y) + s * 0.22f;
		r.draw = [=](ImDrawList *dl, float x, float y, float inner_w) {
			const float cy = y + (r.h - s * 0.22f) * 0.5f;
			const ImVec2 nm = measure(num.c_str(), small_font);
			draw_text(dl, ImVec2(x, cy - nm.y * 0.5f), small_font, IM_COL32(199, 197, 205, 255), num);
			const std::vector<Group> one{*pieces};
			draw_pieces(dl, one, ImVec2(x + num_col, cy - cs * 0.56f), cs);
			draw_text(dl, ImVec2(x + text_x, cy - lm.y * 0.5f), font, pal::text, label, x + text_x + text_w);
			dl->AddLine(ImVec2(x, y + r.h - 1.0f), ImVec2(x + inner_w, y + r.h - 1.0f), IM_COL32(56, 57, 64, 255), 1.0f);
		};
		out.push_back(std::move(r));
		first_item = false;
	}
	if (first_item) { // sem golpes reconhecidos: o passo a passo pelos conectores
		for (const kofc::HowToStep &st : kofc::how_to_steps(resolved.notation))
			out.push_back(step_row(st.instruction, st.notation, std::string(), s, max_w, gap * 0.3f));
	}
	out.push_back(text_row("Nota\xC3\xA7\xC3\xA3o: " + resolved.notation, small_font, pal::muted, max_w, gap * 0.6f));
	if (cancel_or_link)
		out.push_back(text_row("\"Cancele\" pede o pr\xC3\xB3ximo comando durante o golpe anterior. \"Ligue\" pede o comando logo depois que o seu personagem se recuperar.",
			small_font, pal::muted, max_w, gap * 0.4f));

	// Notas do combo: opção de início escolhida, dica e notas
	std::vector<std::string> notes;
	for (size_t v = 0; v < co.variations.size(); ++v) {
		const auto &opts = co.variations[v].options;
		if (opts.empty()) continue;
		const auto &o = opts[static_cast<size_t>(clamp_index(v < sel.size() ? sel[v] : 0, static_cast<int>(opts.size())))];
		if (!o.note.empty()) notes.push_back(co.variations[v].label + ": " + o.note);
	}
	if (!co.tip.empty()) notes.push_back("Dica: " + co.tip);
	for (const std::string &n : co.notes) notes.push_back(n);
	if (!co.note.empty() && co.note != co.tip) notes.push_back(co.note);
	if (!notes.empty()) {
		out.push_back(title_row("Notas do combo", s * 0.52f, std::string(), small_font, gap * 0.9f));
		for (const std::string &n : notes) out.push_back(text_row("\xC2\xB7 " + n, font, IM_COL32(209, 207, 216, 255), max_w, gap * 0.35f));
	}

	float used = 0.0f;
	for (size_t i = 0; i < out.size(); ++i) {
		if (used + out[i].gap + out[i].h > max_h && i > 1) {
			rows.push_back(text_row("Continua no menu do ReShade (Home > Add-ons > KOF Combos).", small_font, pal::gold, max_w, gap * 0.5f));
			return;
		}
		used += out[i].gap + out[i].h;
		rows.push_back(std::move(out[i]));
	}
}

// ---------------------------------------------------------------- tempo dos links

std::string frames_words(int n)
{
	const int a = n < 0 ? -n : n;
	return std::to_string(a) + (a == 1 ? " quadro" : " quadros");
}

std::string range_words(const kofc::ComboTracker::TimeRange &r)
{
	if (r.min == r.max) return frames_words(r.min);
	return std::to_string(r.min) + " a " + std::to_string(r.max) + " quadros";
}

// "Desta vez: 15 quadros depois do acerto do golpe anterior. Quando saiu: 9 a 11 quadros."
std::string timing_line(size_t k)
{
	const auto &t = g.tracker.times();
	const auto &from_hit = g.tracker.times_from_hit();
	const auto &good = g.tracker.good_times();
	std::string out;
	if (k < t.size() && t[k] != kofc::ComboTracker::kNoTime)
		out = "Desta vez: " + frames_words(t[k]) + (t[k] < 0 ? " antes " : " depois ") +
			(from_hit[k] ? "do acerto do golpe anterior." : "do bot\xC3\xA3o anterior.");
	if (k < good.size() && good[k].count > 0) out += (out.empty() ? "" : "  ") + std::string("Quando saiu: ") + range_words(good[k]) + ".";
	return out;
}

// ---------------------------------------------------------------- dados da luta

bool game_live() { return g.game_data && g.game.supported && g.game.in_battle; }

int find_character(const std::string &name)
{
	auto lower = [](std::string t) { for (char &c : t) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return t; };
	for (size_t i = 0; i < g.lib.size(); ++i)
		if (lower(g.lib[i].name) == lower(name)) return static_cast<int>(i);
	return -1;
}

// "Kyo Kusanagi", ou o código do jogo quando não sei quem é
std::string chara_label(int id)
{
	const std::string name = g.chara_map.lookup(id).name;
	if (!name.empty()) return name;
	const char *code = kofc::chara_code(id);
	return code != nullptr ? code : "-";
}

// Leva a lista para o personagem que está jogando (mantém a categoria de barras).
void apply_detected_character()
{
	const kofc::CharaMap::Result r = g.chara_map.lookup(g.detected_id);
	g.unknown_id = r.name.empty() ? g.detected_id : 0;
	if (r.name.empty() || !g.auto_character) return;
	const int idx = find_character(r.name);
	if (idx < 0 || idx == g.character) return;
	select_by_names(r.name, current_category_label(), std::string(), std::string(), 0);
	save_config();
}

void update_game()
{
	if (!g.game_data) {
		g.game = kofc_game::Snapshot();
		g.detected_id = g.unknown_id = 0;
		return;
	}
	kofc_game::start_watch();
	g.game = kofc_game::read();
	// Uma vez: o resultado da varredura no ReShade.log
	static bool scan_logged = false;
	if (!scan_logged && !kofc_game::scan_status().empty()) {
		scan_logged = true;
		reshade::log::message(g.game.supported ? reshade::log::level::info : reshade::log::level::warning, kofc_game::scan_status().c_str());
	}
	// Pesquisa (GameDiagnostics=1): sinais da tela e guarda, quadro a quadro, só quando mudam
	if (g.game_diag && g.game.in_battle) {
		static uint32_t last_flags[2] = {0, 0}; // sinais vistos pela vigia rápida
		static int last_guard[2] = {0, 0}, last_hits[2] = {0, 0};
		const kofc_game::Snapshot &gs = g.game;
		bool log = false;
		for (int i = 0; i < 2; ++i) {
			if (gs.flags_known && gs.flags_seen[i] != last_flags[i]) log = true;
			if (gs.guard_known && gs.guard[i] < last_guard[i]) log = true; // só quando cai (defesa)
			if (gs.combo_known && gs.combo[i] != last_hits[i]) log = true;
		}
		if (log) {
			char buf[256];
			std::snprintf(buf, sizeof(buf), "Pesquisa: sinais P1=%03x P2=%03x (conhecidos=%d) | guarda P1=%d/%d P2=%d/%d (conhecida=%d) | hits P1=%d P2=%d",
				gs.flags_seen[0], gs.flags_seen[1], gs.flags_known ? 1 : 0, gs.guard[0], gs.guard_max[0], gs.guard[1], gs.guard_max[1], gs.guard_known ? 1 : 0,
				gs.combo[0], gs.combo[1]);
			reshade::log::message(reshade::log::level::info, buf);
		}
		for (int i = 0; i < 2; ++i) {
			last_flags[i] = gs.flags_seen[i];
			last_guard[i] = gs.guard[i];
			last_hits[i] = gs.combo[i];
		}
	}
	if (!g.game.supported || !g.game.in_battle) {
		g.last_opp_guard = -1;
		g.detected_id = 0; // na próxima luta aplica de novo
		return;
	}
	const int me = g.player, op = 1 - g.player;
	if (g.game.guard_known) {
		if (g.last_opp_guard >= 0 && g.game.guard[op] < g.last_opp_guard) g.opp_guard_drop = GetTickCount64();
		g.last_opp_guard = g.game.guard[op];
	}
	if (g.auto_side) {
		// O combo é escrito virado para a direita: à direita do adversário, espelha. Folga de 1 unidade.
		const float d = g.game.x[me] - g.game.x[op];
		if (d > 1.0f) g.mirrored = true;
		else if (d < -1.0f) g.mirrored = false;
	}
	const int id = g.game.chara_id[me];
	if (id <= 0) g.detected_id = 0;
	else if (id != g.detected_id && !g.lib.empty()) {
		g.detected_id = id;
		apply_detected_character();
	}
}

// ---------------------------------------------------------------- primeiro uso guiado

void finish_first_use()
{
	g.first_use = 0;
	g.first_use_done = true;
	save_config();
}

void start_first_use()
{
	g.first_use = g.mapping.entries.empty() ? 1 : 2;
	g.first_use_done = false;
	g.nav_used = false;
	g.first_use_attempts = g.tracker.attempts();
	save_config();
}

// Cada passo avança sozinho quando a pessoa faz o que ele pede.
void update_first_use()
{
	if (g.first_use == 1 && !cal.active && !g.mapping.entries.empty()) {
		g.first_use = 2;
		g.nav_used = false;
		g.first_use_attempts = g.tracker.attempts();
	} else if (g.first_use == 2 && (g.nav_used || g.tracker.attempts() > g.first_use_attempts)) {
		g.first_use = 3;
		g.first_use_until = GetTickCount64() + 25000;
	} else if (g.first_use == 3 && GetTickCount64() > g.first_use_until) {
		finish_first_use();
	}
}

std::vector<Row> first_use_rows(float s, float max_w)
{
	using A = kofc::Action;
	std::vector<Row> rows;
	const std::string menu = kofc::hotkey_label(g.reshade_menu_key, key_name(g.reshade_menu_key.vk));
	rows.push_back(title_row("Primeiros passos", s * 0.5f, "Passo " + std::to_string(g.first_use) + " de 3", s * 0.42f, 0.0f));
	std::string head;
	std::vector<std::string> lines;
	if (g.first_use == 1) {
		head = "Configure os seus bot\xC3\xB5" "es";
		lines.push_back("O mod precisa saber qual bot\xC3\xA3o do seu controle (ou teclado) \xC3\xA9 o A, B, C e D do jogo.");
		lines.push_back("Abra a tela de configura\xC3\xA7\xC3\xA3o de bot\xC3\xB5" "es do KOF XV, que mostra qual \xC3\xA9 qual, e aperte " + key_label(A::Calibrate) + ".");
	} else if (g.first_use == 2) {
		head = "Escolha o combo";
		if (game_live() && g.auto_character && g.detected_id > 0 && g.unknown_id == 0)
			lines.push_back("A lista j\xC3\xA1 est\xC3\xA1 no personagem que voc\xC3\xAA est\xC3\xA1 jogando.");
		else
			lines.push_back("Personagem: " + pair_label(A::PrevCharacter, A::NextCharacter) + ".");
		lines.push_back("Barras: " + pair_label(A::PrevCategory, A::NextCategory) + ".   Combo: " + pair_label(A::PrevCombo, A::NextCombo) +
			".   Como executar: " + key_label(A::ToggleDetails) + ".");
		if (g.pad_keys.enabled && xpad.index >= 0)
			lines.push_back("No controle: segure " + input_name(g.pad_keys.hold) + " e use o direcional (para os lados = combo, para cima/baixo = barras).");
		lines.push_back("Tamb\xC3\xA9m d\xC3\xA1 para procurar o combo pelo nome no menu: " + menu + " > Add-ons > KOF Combos.");
	} else {
		head = "Pronto! Fa\xC3\xA7" "a o combo no modo Treino";
		lines.push_back("Cada golpe vira um bloco: fica verde quando acerta e vermelho onde o combo cai.");
		lines.push_back(key_label(A::ToggleVisible) + " esconde a caixa.   " + key_label(A::ToggleMemory) + " liga o modo mem\xC3\xB3ria.");
		lines.push_back("Para treinar v\xC3\xA1rios combos em sequ\xC3\xAAncia: favorite cada um com " + key_label(A::ToggleFavorite) + " e ligue a rotina com " +
			key_label(A::ToggleRoutine) + ". Ela troca de combo depois de " + std::to_string(g.routine_need) + " acertos seguidos.");
		lines.push_back("Para mudar a caixa de lugar, abra o menu (" + menu + ") e arraste a caixa com o mouse.");
	}
	{
		const float hf = s * 0.62f;
		const ImVec2 hm = measure_bold(head.c_str(), hf);
		Row r;
		r.gap = s * 0.2f;
		r.w = hm.x;
		r.h = hm.y;
		r.draw = [=](ImDrawList *dl, float x, float y, float) { draw_bold(dl, ImVec2(x, y), hf, pal::gold, head); };
		rows.push_back(std::move(r));
	}
	for (const std::string &l : lines) rows.push_back(text_row(l, s * 0.46f, IM_COL32(230, 228, 234, 255), max_w, s * 0.14f));
	if (g.first_use < 3)
		rows.push_back(text_row("Para pular esta ajuda: menu " + menu + " > Add-ons > KOF Combos > aba Treino.", s * 0.4f, pal::muted, max_w, s * 0.25f));
	return rows;
}

// ---------------------------------------------------------------- favoritos e rotina de treino

void notice(const std::string &text)
{
	g.routine_msg = text;
	g.routine_msg_until = GetTickCount64() + 5000;
}

// Favorita ou tira dos favoritos o combo da tela (continua nele)
void toggle_favorite()
{
	const kofc::LibraryCharacter *ch = current_character();
	const kofc::Combo *co = current_combo();
	if (ch == nullptr || co == nullptr) return;
	const std::string name = co->name, notation = co->notation, character = ch->name;
	const bool fav = is_favorite(character, *co);
	std::string keep_cat = current_category_label();
	if (fav) g.favorites.erase(favorite_key(character, *co));
	else g.favorites.insert(favorite_key(character, *co));
	if (keep_cat == kFavorites && fav) keep_cat.clear(); // saiu dos favoritos: volta para "Todos"
	select_by_names(character, keep_cat, name, notation, 0);
	notice(fav ? "Tirado dos favoritos." : "Favoritado! Os favoritos ficam na categoria \"Favoritos\" e s\xC3\xA3o os combos da rotina de treino.");
	save_config();
}

bool enter_favorites();

void toggle_recording()
{
	if (g.recorder.active()) {
		g.recorder.cancel();
		notice("Grava\xC3\xA7\xC3\xA3o cancelada.");
		return;
	}
	g.recorder.start();
	g.recorded.clear();
	g.recorded_until = 0;
}

void toggle_routine()
{
	g.routine = !g.routine;
	g.streak = 0;
	if (g.routine) {
		if (enter_favorites())
			notice("Rotina ligada: " + std::to_string(g.routine_need) + " acertos seguidos e ela passa para o pr\xC3\xB3ximo favorito.");
		else
			notice("Rotina ligada, mas este personagem n\xC3\xA3o tem favoritos: favorite combos com " + key_label(kofc::Action::ToggleFavorite) + ".");
	} else {
		notice("Rotina desligada.");
	}
	save_config();
}

// Vai para os favoritos do personagem (se ainda não estiver neles). Devolve false se ele não tem favoritos.
bool enter_favorites()
{
	const std::vector<std::string> cats = current_categories();
	for (size_t k = 0; k < cats.size(); ++k)
		if (cats[k] == kFavorites) {
			if (g.category != static_cast<int>(k) + 1) {
				g.category = static_cast<int>(k) + 1;
				g.combo = 0;
			}
			return true;
		}
	return false;
}

// N acertos seguidos: próximo favorito
void advance_routine()
{
	g.streak = 0;
	g.routine_msg_until = GetTickCount64() + 5000;
	if (!enter_favorites()) {
		g.routine_msg = "Rotina: favorite combos deste personagem (menu, aba Combos) para a rotina passar por eles.";
		return;
	}
	const size_t n = current_filtered().size();
	if (n <= 1) {
		g.routine_msg = std::to_string(g.routine_need) + " seguidos! Favorite mais combos para a rotina trocar.";
		return;
	}
	step_combo(+1);
	g.routine_msg = std::to_string(g.routine_need) + " seguidos! Pr\xC3\xB3ximo favorito: " + std::to_string(clamp_index(g.combo, static_cast<int>(n)) + 1) +
		" de " + std::to_string(n) + ".";
	save_config();
}

// Com o menu do mod aberto, clicar na caixa e arrastar muda o lugar dela.
void handle_drag()
{
	const ImGuiIO &io = ImGui::GetIO();
	const bool menu_open = GetTickCount64() - g.settings_seen < 500;
	const ImVec2 m = ImGui::GetMousePos();
	if (!g.dragging) {
		if (menu_open && g.card_valid && ImGui::IsMouseClicked(ImGuiMouseButton_Left, false) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) &&
			m.x >= g.card_min.x && m.x <= g.card_max.x && m.y >= g.card_min.y && m.y <= g.card_max.y) {
			g.dragging = true;
			g.drag_offset = ImVec2(m.x - g.card_min.x, m.y - g.card_min.y);
		}
		return;
	}
	if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f) {
		g.pos_x = std::clamp((m.x - g.drag_offset.x) / io.DisplaySize.x, 0.0f, 1.0f);
		g.pos_y = std::clamp((m.y - g.drag_offset.y) / io.DisplaySize.y, 0.0f, 1.0f);
	} else {
		g.dragging = false;
		save_config();
	}
}

void on_overlay(reshade::api::effect_runtime *rt)
{
	if (!g.config_loaded) {
		g.config_loaded = true;
		load_config();
		setup_font();
		load_stats();
	}
	poll_file(false);
	update_key_capture(rt);
	handle_keys(rt);
	handle_drag();
	if (g.stats_dirty && GetTickCount64() - g.stats_saved > 5000) save_stats();
	update_game();
	update_first_use();

	// Pesquisa: o que dá para ler da luta (só leitura de memória)
	if (g.game_diag && GetTickCount64() - g.game_diag_last >= 250) {
		g.game_diag_last = GetTickCount64();
		const kofc_game::Snapshot gs = kofc_game::read();
		std::string key = std::to_string(gs.supported) + std::to_string(gs.in_battle);
		for (int i = 0; i < 2; ++i)
			key += '|' + std::to_string(gs.chara_id[i]) + ',' + std::to_string(gs.combo[i]);
		key += gs.x[0] < gs.x[1] ? "|P1esq" : "|P1dir";
		if (key != g.game_diag_key) {
			g.game_diag_key = key;
			reshade::log::message(reshade::log::level::info, kofc_game::diagnostics(gs).c_str());
		}
	}

	const kofc::LibraryCharacter *ch = current_character();
	const kofc::LibraryCombo *entry = current_entry();
	const kofc::Combo *co = entry != nullptr ? entry->combo : nullptr;
	const ResolvedCombo resolved = resolve_current(co);

	// Controle e teclado: um retrato por quadro, como o jogo lê.
	const bool focused = game_has_focus();
	const bool checking = !cal.done_message.empty() && cal.done_ok && GetTickCount64() < cal.done_until; // conferindo depois de configurar
	// Marcação dos passos: segue o combo da tela com as opções escolhidas (recomeça quando ele muda).
	const bool tracking = g.track && g.visible && !cal.active && ch != nullptr && co != nullptr && !g.mapping.entries.empty();
	if (tracking) {
		const std::string key = ch->name + '\n' + co->name + '\n' + resolved.notation;
		if (key != g.tracker_key) {
			g.tracker.reset(kofc::build_steps(resolved.tokens));
			g.tracker_key = key;
			g.flash = 0;
			g.streak = 0;
			// Chave das estatísticas: personagem:nome, mais as opções de início escolhidas
			g.stats_key = ch->name + ":" + co->name;
			if (!co->variations.empty()) {
				g.stats_key += "#";
				for (int v : variation_selection(co)) g.stats_key += std::to_string(v) + ",";
			}
			// Os tempos de quando saiu, das sessões anteriores
			if (const kofc::ComboStats *st = g.stats.find(g.stats_key)) {
				std::vector<kofc::ComboTracker::TimeRange> good(st->good.size());
				for (size_t k = 0; k < good.size(); ++k) good[k] = {st->good[k].min, st->good[k].max, st->good[k].count};
				g.tracker.set_good_times(good);
			}
		}
	}

	RawInput raw;
	if (focused && (g.show_history || cal.active || checking || tracking || g.pad_keys.enabled || g.capturing_pad_hold || g.recorder.active())) {
		raw = read_raw(rt, cal.active);
		update_calibration(rt, raw);
		// Menu: trocar o botão de segurar (o primeiro botão do controle que for apertado, menos o direcional)
		if (g.capturing_pad_hold) {
			for (uint32_t id : raw.pressed)
				if (kofc::is_pad_input(id) && id > kofc::kPadRight && std::find(g.pad_prev.begin(), g.pad_prev.end(), id) == g.pad_prev.end()) {
					g.pad_keys.hold = id;
					g.capturing_pad_hold = false;
					save_config();
					break;
				}
		} else if (!cal.active) {
			apply_pad_action(g.pad_keys.update(raw.pressed));
		}
		g.pad_prev = raw.pressed;
		const char dir = kofc::numpad_from_axes(raw.x, raw.y);
		const uint8_t buttons = g.mapping.buttons_for(raw.pressed);
		const double t = now_ms();
		g.history.push(dir, buttons, t);
		// Gravando um combo: o que for apertado vai para o gravador (a marcação fica parada)
		if (g.recorder.active() && !g.pad_keys.holding()) {
			const char relative = g.mirrored ? kofc::mirror_digits(std::string(1, dir))[0] : dir;
			const int hits = game_live() && g.game.combo_known ? g.game.combo[g.player] : -1;
			g.recorder.update(relative, buttons, t, hits);
			if (g.recorder.finished()) {
				g.recorded = g.recorder.notation();
				g.recorded_hits = g.recorder.hits();
				g.recorded_until = GetTickCount64() + 30000;
				g.recorder.cancel();
				if (!g.recorded.empty()) fill_editor_with_recording();
				else notice("Nada foi gravado: nenhum golpe acertou. Aperte " + key_label(kofc::Action::RecordCombo) + " para tentar de novo.");
				reshade::log::message(reshade::log::level::info, ("Gravado: " + g.recorded).c_str());
			}
		}
		// Segurando o botão de atalho, os botões são atalhos, não golpes: a marcação não conta
		else if (tracking && !g.pad_keys.holding()) {
			// O combo é escrito com o personagem virado para a direita: do lado P2, frente é a esquerda da tela.
			const char relative = g.mirrored ? kofc::mirror_digits(std::string(1, dir))[0] : dir;
			// Com os dados do jogo, o passo só fica verde quando o golpe acerta.
			const int hits = game_live() && g.game.combo_known ? g.game.combo[g.player] : -1;
			const auto ev = g.tracker.update(relative, buttons, t, hits);
			// O resultado (saiu / onde caiu) fica na tela até você começar a próxima tentativa.
			if (ev == kofc::ComboTracker::Event::Advanced && g.tracker.current() == 1) g.flash = 0;
			// Tentativa nova: zera; depois junta os sinais que o jogo ligar (o do 1º acerto vem logo depois do botão)
			if (g.tracker.current() == 1 && (ev == kofc::ComboTracker::Event::Advanced || ev == kofc::ComboTracker::Event::Dropped)) {
				g.attempt_flags = 0;
				g.step_flags.assign(g.tracker.size(), 0);
			}
			if (game_live() && g.game.flags_known) {
				const uint32_t seen = g.game.flags_seen[g.player];
				g.attempt_flags |= seen & (kofc_game::kCounter | kofc_game::kPunish | kofc_game::kAnyCancel);
				// O cancelamento é do golpe apertado por último (ou do último, se o combo acabou de sair)
				if (seen & kofc_game::kAnyCancel) {
					const int k = g.tracker.current() > 0 ? static_cast<int>(g.tracker.current()) - 1 : g.flash == 1 ? static_cast<int>(g.tracker.size()) - 1 : -1;
					if (g.step_flags.size() != g.tracker.size()) g.step_flags.assign(g.tracker.size(), 0);
					if (k >= 0 && static_cast<size_t>(k) < g.step_flags.size()) g.step_flags[static_cast<size_t>(k)] |= seen & kofc_game::kAnyCancel;
				}
			}
			if (ev == kofc::ComboTracker::Event::Completed) {
				g.flash = 1;
				g.flash_until = GetTickCount64() + 900;
			} else if (ev == kofc::ComboTracker::Event::Dropped) {
				g.flash = 2;
				g.flash_step = g.tracker.last_drop_step();
				g.flash_reason = g.tracker.last_drop_reason();
				// A guarda do adversário caiu desde o botão (até 3,5 s, por causa do super): foi defesa
				g.flash_guard = !(game_live() && g.game.guard_known) ? 0 : (GetTickCount64() - g.opp_guard_drop <= 3500 ? 1 : -1); // o super espera até 3 s
				g.flash_until = GetTickCount64() + 1200;
			}
			// No ReShade.log, para entender depois um resultado estranho
			// Estatísticas guardadas e rotina de treino
			if (ev == kofc::ComboTracker::Event::Completed || ev == kofc::ComboTracker::Event::Dropped) {
				const bool done = ev == kofc::ComboTracker::Event::Completed;
				g.stats.record(g.stats_key, today(), static_cast<int>(g.tracker.size()), done, g.tracker.last_drop_step(), g.tracker.times());
				g.stats_dirty = true;
				g.streak = done ? g.streak + 1 : 0;
				if (done && g.routine && g.streak >= g.routine_need) advance_routine();
			}
			if (ev == kofc::ComboTracker::Event::Completed || ev == kofc::ComboTracker::Event::Dropped) {
				using R = kofc::ComboTracker::DropReason;
				const R why = g.tracker.last_drop_reason();
				std::string line = "Marcação: " + co->name + " | ";
				if (ev == kofc::ComboTracker::Event::Completed) line += "saiu";
				else
					line += "caiu no passo " + std::to_string(g.tracker.last_drop_step() + 1) + " (" +
						(why == R::NoHit ? "não acertou" : why == R::Broke ? "hits voltaram a 0" : why == R::Restarted ? "recomeçou" : "parou") +
						(g.flash_guard > 0 ? ", defendeu" : g.flash_guard < 0 && why == R::NoHit ? ", não encostou" : "") + ")";
				line += " | hits " + (hits < 0 ? std::string("desconhecidos") : std::to_string(hits)) + " | " +
					std::to_string(g.tracker.completions()) + " de " + std::to_string(g.tracker.attempts());
				std::string tl;
				for (size_t k = 1; k < g.tracker.times().size(); ++k)
					if (g.tracker.times()[k] != kofc::ComboTracker::kNoTime)
						tl += " " + std::to_string(k + 1) + ":" + std::to_string(g.tracker.times()[k]) + (g.tracker.times_from_hit()[k] ? "" : "b");
				if (!tl.empty()) line += " | tempos (quadros; b = desde o botão)" + tl;
				if (g.attempt_flags & kofc_game::kCounter) line += " | contra-ataque";
				if (g.attempt_flags & kofc_game::kPunish) line += " | punição";
				if (g.attempt_flags & kofc_game::kSuperCancel) line += " | super cancel";
				if (g.attempt_flags & kofc_game::kAdvancedCancel) line += " | advanced cancel";
				if (g.attempt_flags & kofc_game::kClimaxCancel) line += " | climax cancel";
				reshade::log::message(reshade::log::level::info, line.c_str());
				// Pesquisa: o que o mod leu do controle/teclado antes da queda (direção na tela, quadros, botões)
				if (g.game_diag && ev == kofc::ComboTracker::Event::Dropped) {
					std::string h = "Comandos lidos antes da queda (" + std::to_string(static_cast<int>(ImGui::GetIO().Framerate + 0.5f)) + " quadros/s desenhados):";
					const auto &en = g.history.entries();
					const size_t first = en.size() > 30 ? en.size() - 30 : 0;
					for (size_t i = first; i < en.size(); ++i) {
						h += " " + std::string(1, en[i].dir);
						if (en[i].pressed) h += "+" + kofc::buttons_to_string(en[i].pressed);
						h += "(" + std::to_string(kofc::frames_between(en[i].start_ms, en[i].end_ms)) + ")";
					}
					reshade::log::message(reshade::log::level::info, h.c_str());
				}
			}
		}
	}

	const bool show_done = !cal.done_message.empty() && GetTickCount64() < cal.done_until;
	const bool show_inputs = g.show_history || cal.active || show_done;
	// Modo memória: depois dos primeiros golpes do combo a caixa some; volta quando você termina ou erra.
	// Enquanto mostra o resultado (completou / onde parou), ela fica na tela.
	const bool result_shown = tracking && g.flash != 0 && g.tracker.current() == 0;
	const bool memory_hidden = g.memory && tracking && !result_shown && g.tracker.size() > static_cast<size_t>(g.memory_after) &&
		g.tracker.current() >= static_cast<size_t>(g.memory_after);
	if ((!g.visible || memory_hidden) && !show_inputs) return;

	const ImGuiIO &io = ImGui::GetIO();
	const float W = io.DisplaySize.x, H = io.DisplaySize.y;
	if (W <= 0.0f || H <= 0.0f) return;

	const float s = std::max(14.0f, H * 0.032f) * g.scale; // altura de uma seta/botão
	const float pad = s * 0.45f;
	const float tiny = s * 0.45f;
	const float max_body = std::max(W * 0.6f, s * 6.0f);
	const float gap = s * 0.25f;
	std::vector<Row> rows, guide_rows;

	if (g.visible && !memory_hidden) {
		const float hdr = s * 0.42f;     // cabeçalho e dados
		const float body_font = s * 0.5f; // situação e notas
		const float cs = s * 0.8f;        // tamanho das setas e botões nos blocos

		// Cabeçalho: SHUN'EI  Esquerda →                     [Guia F4]
		{
			const std::string who = ch != nullptr ? upper_utf8(ch->name) : std::string("KOF COMBOS");
			const std::string side = g.mirrored ? "Direita" : "Esquerda";
			const std::string guide_key = key_label(kofc::Action::ToggleDetails);
			const Badge guide = make_badge("Guia" + (guide_key.empty() ? std::string() : " " + guide_key), hdr * 0.9f,
				g.show_details ? IM_COL32(54, 48, 42, 255) : IM_COL32(36, 37, 42, 255), g.show_details ? IM_COL32(103, 85, 56, 255) : IM_COL32(77, 77, 86, 255),
				g.show_details ? pal::gold_text : IM_COL32(234, 232, 237, 255));
			std::string tags;
			if (g.memory) tags = "Memória";
			if (g.routine) tags += std::string(tags.empty() ? "" : "   ") + "Rotina " + std::to_string(g.streak) + "/" + std::to_string(g.routine_need);
			if (ch != nullptr && co != nullptr && is_favorite(ch->name, *co)) tags = "Favorito" + std::string(tags.empty() ? "" : "   ") + tags;
			const ImVec2 wm = measure_bold(who.c_str(), hdr), sm = measure(side.c_str(), hdr), tm = measure(tags.c_str(), hdr);
			Row r;
			r.w = wm.x + hdr * 0.7f + sm.x + hdr * 1.2f + s + (tags.empty() ? 0.0f : tm.x + hdr) + guide.w;
			r.h = std::max(wm.y, guide.h);
			const bool mirrored = g.mirrored;
			r.draw = [=](ImDrawList *dl, float x, float y, float inner_w) {
				const float ty = y + (r.h - wm.y) * 0.5f;
				draw_bold(dl, ImVec2(x, ty), hdr, pal::gold_soft, who);
				const float sx = x + wm.x + hdr * 0.7f;
				draw_text(dl, ImVec2(sx, ty), hdr, pal::muted, side);
				draw_arrow(dl, ImVec2(sx + sm.x + hdr * 0.65f, ty + wm.y * 0.5f), hdr * 1.1f, mirrored ? '4' : '6', pal::muted);
				float rx = x + inner_w - guide.w;
				draw_badge(dl, guide, ImVec2(rx, y + (r.h - guide.h) * 0.5f), hdr * 0.9f);
				if (!tags.empty()) draw_bold(dl, ImVec2(rx - hdr * 0.8f - tm.x, ty), hdr, pal::gold, tags);
			};
			rows.push_back(std::move(r));
		}

		if (co != nullptr) {
			// Título do combo
			{
				const float tf = s * 0.74f;
				const std::string name = co->name;
				const ImVec2 m = measure_wrapped(name.c_str(), tf, max_body);
				Row r;
				r.w = m.x + tf * 0.05f;
				r.h = m.y;
				r.gap = gap * 0.35f;
				r.draw = [=](ImDrawList *dl, float x, float y, float) { draw_bold(dl, ImVec2(x, y), tf, pal::text, name, max_body); };
				rows.push_back(std::move(r));
			}

			// Dados: Sem barra · No canto · Dano ref. 194 · 3 de 15   [Início 1/2 F3]
			const std::vector<int> &sel = variation_selection(co);
			if (!g.compact) {
				std::string meta;
				auto add = [&](const std::string &part) {
					if (!part.empty()) meta += (meta.empty() ? "" : "  \xC2\xB7  ") + part;
				};
				if (co->cost >= 0.0 || !co->kind.empty()) add(kofc::category_of(*co));
				add(co->position);
				if (!co->damage.empty()) add("Dano ref. " + co->damage);
				const size_t total = current_filtered().size();
				if (total > 1) add(std::to_string(clamp_index(g.combo, static_cast<int>(total)) + 1) + " de " + std::to_string(total));
				std::vector<Badge> badges;
				int with_choice = 0;
				for (size_t v = 0; v < co->variations.size(); ++v) {
					const auto &var = co->variations[v];
					std::string label = var.label;
					if (label.rfind("In\xC3\xAD" "cio", 0) == 0) label = "In\xC3\xAD" "cio";
					if (var.options.empty())
						badges.push_back(make_badge(label + ": a fonte n\xC3\xA3o confirma", hdr * 0.9f, IM_COL32(74, 41, 43, 255), pal::bad, pal::bad));
					else if (var.options.size() > 1) {
						const std::string key = key_label(with_choice++ == 0 ? kofc::Action::NextOption : kofc::Action::NextOption2);
						const int cur = clamp_index(v < sel.size() ? sel[v] : 0, static_cast<int>(var.options.size())) + 1;
						badges.push_back(make_badge(label + " " + std::to_string(cur) + "/" + std::to_string(var.options.size()) + (key.empty() ? std::string() : "  " + key),
							hdr * 0.9f, IM_COL32(52, 44, 33, 255), IM_COL32(118, 96, 62, 255), pal::gold_text));
					}
				}
				if (!meta.empty() || !badges.empty()) {
					const ImVec2 mm = measure(meta.c_str(), hdr);
					// Linha 1: os dados; as etiquetas vão ao lado se couberem, senão na linha de baixo
					float bw = 0.0f, bh = 0.0f;
					for (const Badge &b : badges) {
						bw += b.w + hdr * 0.5f;
						bh = std::max(bh, b.h);
					}
					const bool same_line = meta.empty() || mm.x + hdr + bw <= max_body;
					Row r;
					r.gap = gap * 0.3f;
					r.w = same_line ? mm.x + (meta.empty() ? 0.0f : hdr) + bw : std::max(mm.x, bw);
					r.h = same_line ? std::max(mm.y, bh) : mm.y + gap * 0.3f + bh;
					r.draw = [=](ImDrawList *dl, float x, float y, float) {
						if (!meta.empty()) draw_text(dl, ImVec2(x, y + (same_line ? (r.h - mm.y) * 0.5f : 0.0f)), hdr, IM_COL32(214, 210, 219, 255), meta);
						float bx = same_line ? x + mm.x + (meta.empty() ? 0.0f : hdr) : x;
						const float by = same_line ? y + (r.h - bh) * 0.5f : y + mm.y + gap * 0.3f;
						for (const Badge &b : badges) {
							draw_badge(dl, b, ImVec2(bx, by), hdr * 0.9f);
							bx += b.w + hdr * 0.5f;
						}
					};
					rows.push_back(std::move(r));
				}
			}

			// A sequência em blocos, um por golpe
			const std::vector<kofc::Step> steps = tracking && g.tracker.size() > 0 ? g.tracker.steps() : kofc::build_steps(resolved.tokens);
			auto chips = std::make_shared<std::vector<Chip>>(build_chips(resolved.tokens, steps, cs, g.mirrored));
			const bool has_steps = std::any_of(chips->begin(), chips->end(), [](const Chip &c) { return c.step; });
			if (has_steps) {
				auto states = std::make_shared<std::vector<uint8_t>>(steps.size(), kChipPending);
				const bool show_track = tracking && g.tracker.size() > 0;
				if (show_track) {
					for (size_t k = 0; k < steps.size(); ++k) {
						uint8_t v = kChipPending;
						if (result_shown && g.flash == 1) v = kChipDone;
						else if (result_shown && g.flash == 2) v = static_cast<int>(k) < g.flash_step ? kChipDone : static_cast<int>(k) == g.flash_step ? kChipFailed : kChipPending;
						else v = k < g.tracker.confirmed() ? kChipDone : k < g.tracker.current() ? kChipPressed : k == g.tracker.current() ? kChipCurrent : kChipPending;
						(*states)[k] = v;
					}
				}
				// Com a marcação, cada bloco ganha embaixo o tempo dele (quadros desde o acerto do anterior)
				const bool with_times = show_track && (steps.size() > 1 || g.attempt_flags != 0);
				const ImVec2 sz = flow_chips(*chips, cs, max_body, with_times ? cs * 0.6f : 0.0f);
				Row r;
				r.w = sz.x;
				r.h = sz.y;
				r.gap = gap * 0.6f;
				ChipTimes ct;
				if (with_times) {
					ct.times = &g.tracker.times();
					ct.good = &g.tracker.good_times();
				}
				if (show_track) {
					if (g.attempt_flags & kofc_game::kCounter) ct.first_label = "Contra-ataque";
					else if (g.attempt_flags & kofc_game::kPunish) ct.first_label = "Puni\xC3\xA7\xC3\xA3o";
					if (g.step_flags.size() == steps.size()) ct.step_flags = &g.step_flags;
				}
				r.draw = [chips, states, cs, ct](ImDrawList *dl, float x, float y, float) { draw_chips(dl, *chips, ImVec2(x, y), cs, *states, true, ct); };
				rows.push_back(std::move(r));
			} else {
				// Sem golpes reconhecidos (só texto): desenha a notação como antes
				auto groups = std::make_shared<std::vector<Group>>(build_groups(resolved.tokens, cs, g.mirrored));
				const ImVec2 body = flow(*groups, cs, max_body);
				Row r;
				r.w = body.x;
				r.h = body.y;
				r.gap = gap * 0.6f;
				r.draw = [groups, cs](ImDrawList *dl, float x, float y, float) { draw_pieces(dl, *groups, ImVec2(x, y), cs); };
				rows.push_back(std::move(r));
			}

			// Situação: Agora <passo>          Passo 2 de 3 / Completos 1 de 2
			{
				using R = kofc::ComboTracker::DropReason;
				const size_t nsteps = steps.size();
				std::string lead, text, advice, right1, right2;
				ImU32 lead_col = pal::gold;
				bool check = false;
				std::shared_ptr<std::vector<Piece>> cmd;
				if (tracking && nsteps > 0) {
					const size_t cur = std::min(g.tracker.current(), nsteps - 1);
					right1 = result_shown ? std::string("Fim da sequ\xC3\xAA" "ncia") : "Passo " + std::to_string(cur + 1) + " de " + std::to_string(nsteps);
					if (g.tracker.attempts() > 0) right2 = "Completos " + std::to_string(g.tracker.completions()) + " de " + std::to_string(g.tracker.attempts());
					// Total guardado (todas as sessões), quando já passou da sessão de agora
					if (const kofc::ComboStats *st = g.stats.find(g.stats_key))
						if (st->attempts > g.tracker.attempts())
							right2 += std::string(right2.empty() ? "" : "  \xC2\xB7  ") + "total " + std::to_string(st->completions * 100 / std::max(1, st->attempts)) +
								"% de " + std::to_string(st->attempts);
					if (result_shown && g.flash == 1) {
						check = true;
						lead_col = pal::ok;
						lead = "Combo conclu\xC3\xAD" "do.";
						if (g.tracker.using_hits()) advice = "Acertou tudo.";
						if (g.attempt_flags & kofc_game::kCounter) advice += std::string(advice.empty() ? "" : " ") + "Come\xC3\xA7ou com contra-ataque.";
						else if (g.attempt_flags & kofc_game::kPunish) advice += std::string(advice.empty() ? "" : " ") + "Come\xC3\xA7ou com puni\xC3\xA7\xC3\xA3o.";
						if (g.attempt_flags & kofc_game::kAnyCancel)
							advice += std::string(advice.empty() ? "" : " ") + "Com " + cancel_label(g.attempt_flags & kofc_game::kAnyCancel) + ".";
						right1 = "Fim da sequ\xC3\xAA" "ncia";
					} else if (result_shown && g.flash == 2) {
						lead_col = pal::bad;
						const std::string n = std::to_string(g.flash_step + 1);
						right1 = "Passo " + n + " de " + std::to_string(nsteps);
						const bool blocked = g.flash_guard > 0, whiffed = g.flash_guard < 0;
						if (g.flash_reason == R::NoHit && g.flash_step == 0) {
							if (blocked) { lead = "! O primeiro golpe foi defendido."; advice = "O advers\xC3\xA1rio estava defendendo."; }
							else if (whiffed) { lead = "! O primeiro golpe n\xC3\xA3o encostou."; advice = "Confira a dist\xC3\xA2ncia."; }
							else { lead = "! O primeiro golpe n\xC3\xA3o acertou."; advice = "Confira a dist\xC3\xA2ncia e a guarda."; }
						} else if (g.flash_reason == R::NoHit) {
							if (blocked) { lead = "! O passo " + n + " foi defendido."; advice = "O advers\xC3\xA1rio j\xC3\xA1 tinha se recuperado."; }
							else if (whiffed) { lead = "! O passo " + n + " n\xC3\xA3o encostou."; advice = "O golpe saiu, mas n\xC3\xA3o pegou no advers\xC3\xA1rio."; }
							else { lead = "! O passo " + n + " n\xC3\xA3o acertou."; advice = "Defendeu ou errou."; }
						} else if (g.flash_reason == R::Broke) {
							lead = "! O combo caiu no passo " + n + ".";
							advice = blocked ? "O advers\xC3\xA1rio se recuperou e defendeu." : "Confira o tempo desse comando.";
						}
						// Golpe que entra cancelando (>>), mas o jogo não registrou cancelamento nele
						if (g.flash_step >= 1 && game_live() && g.game.flags_known) {
							const size_t k = static_cast<size_t>(g.flash_step);
							const bool cancelled = k < g.step_flags.size() && (g.step_flags[k] & kofc_game::kAnyCancel);
							for (const Chip &c : *chips)
								if (c.step && c.index == g.flash_step && c.instruction == "Emende" && !cancelled)
									advice = "O jogo n\xC3\xA3o registrou o cancelamento (>>) nesse golpe.";
						}
						// Combo que começa com contra-ataque, mas o 1º acerto não foi contra-ataque
						if (g.flash_step >= 1 && game_live() && g.game.flags_known && !(g.attempt_flags & kofc_game::kCounter)) {
							bool needs_counter = false;
							for (const kofc::Token &t : resolved.tokens) needs_counter = needs_counter || t.text == "contra-ataque";
							if (needs_counter) advice = "Este combo come\xC3\xA7" "a com contra-ataque, e o primeiro golpe n\xC3\xA3o foi.";
						}
						else if (g.flash_reason == R::Restarted) { lead = "! Recome\xC3\xA7ou no meio."; advice = "Tinha parado no passo " + n + "."; }
						else { lead = "! Parou no passo " + n + "."; }
					} else if (g.memory && g.tracker.current() == 0) {
						lead = "Mem\xC3\xB3ria";
						text = "Leia o combo. Ele some quando voc\xC3\xAA come\xC3\xA7" "ar.";
					} else {
						lead = "Agora";
						// O texto do guia para o passo, quando ele tem; senão, a instrução e o comando
						if (!co->steps.empty() && co->variations.empty() && co->steps.size() == nsteps && !co->steps[cur].text.empty())
							text = co->steps[cur].text;
						else
							for (const Chip &c : *chips)
								if (c.step && c.index == static_cast<int>(cur)) {
									text = c.instruction;
									cmd = std::make_shared<std::vector<Piece>>(flat_pieces(resolved.tokens, c.first, c.last, body_font * 1.25f, g.mirrored));
									break;
								}
					}
				} else if (!g.track) {
					// marcação desligada: sem linha de situação
				} else if (g.mapping.entries.empty()) {
					lead = "Bot\xC3\xB5" "es";
					text = "Aperte " + key_label(kofc::Action::Calibrate) + " para configurar e marcar os passos.";
				}
				if (!lead.empty() || !right1.empty()) {
					const float bf = body_font;
					const ImVec2 lm = measure_bold(lead.c_str(), bf), tm = measure(text.c_str(), bf), am = measure(advice.c_str(), bf);
					const float cmd_s = bf * 1.25f, cmd_w = cmd ? pieces_width(*cmd) : 0.0f;
					const ImVec2 r1 = measure(right1.c_str(), bf * 0.92f), r2 = measure(right2.c_str(), bf * 0.8f);
					const float check_w = check ? bf * 1.1f : 0.0f;
					const float left_w = check_w + lm.x + (text.empty() ? 0.0f : bf * 0.5f + tm.x) + (cmd ? bf * 0.4f + cmd_w : 0.0f) + (advice.empty() ? 0.0f : bf * 0.7f + am.x);
					const float right_w = std::max(r1.x, r2.x);
					Row r;
					r.gap = gap * 0.6f;
					r.w = left_w + (right_w > 0.0f ? s * 0.8f + right_w : 0.0f);
					r.h = std::max({lm.y, cmd ? cmd_s * 1.12f : 0.0f, r1.y + (right2.empty() ? 0.0f : r2.y)});
					r.draw = [=](ImDrawList *dl, float x, float y, float inner_w) {
						const float ty = y + std::max(0.0f, (std::max(lm.y, cmd ? cmd_s * 1.12f : 0.0f) - lm.y) * 0.5f);
						float cx = x;
						if (check) {
							draw_check(dl, ImVec2(cx + bf * 0.4f, ty + lm.y * 0.5f), bf * 0.8f, pal::ok);
							cx += check_w;
						}
						draw_bold(dl, ImVec2(cx, ty), bf, lead_col, lead);
						cx += lm.x;
						if (!text.empty()) {
							cx += bf * 0.5f;
							draw_text(dl, ImVec2(cx, ty), bf, IM_COL32(241, 237, 242, 255), text);
							cx += tm.x;
						}
						if (cmd) {
							cx += bf * 0.4f;
							const std::vector<Group> one{*cmd};
							draw_pieces(dl, one, ImVec2(cx, ty + lm.y * 0.5f - cmd_s * 0.56f), cmd_s);
							cx += cmd_w;
						}
						if (!advice.empty()) draw_text(dl, ImVec2(cx + bf * 0.7f, ty), bf, IM_COL32(241, 237, 242, 255), advice);
						if (!right1.empty()) draw_text(dl, ImVec2(x + inner_w - r1.x, y), bf * 0.92f, IM_COL32(206, 204, 215, 255), right1);
						if (!right2.empty()) draw_text(dl, ImVec2(x + inner_w - r2.x, y + r1.y), bf * 0.8f, IM_COL32(188, 186, 195, 255), right2);
					};
					rows.push_back(std::move(r));
				}
			}

			// Golpe de dois botões juntos que nem foi reconhecido: talvez a pessoa use um atalho do jogo (ex.: L = CD)
			if (tracking && result_shown && g.flash == 2 && g.flash_step >= 0 && static_cast<size_t>(g.flash_step) < steps.size()) {
				const kofc::Step &st = steps[static_cast<size_t>(g.flash_step)];
				const auto &tm = g.tracker.times();
				const bool pressed = static_cast<size_t>(g.flash_step) < tm.size() && tm[static_cast<size_t>(g.flash_step)] != kofc::ComboTracker::kNoTime;
				bool two = !st.options.empty();
				for (const auto &opt : st.options) two = two && opt.size() >= 2;
				if (two && !pressed && g.flash_step > 0) {
					std::string b;
					for (uint8_t slot : st.options[0]) b += kofc::buttons_to_string(slot);
					rows.push_back(text_row("Usa um bot\xC3\xA3o de atalho do jogo para " + b + "? O mod s\xC3\xB3 v\xC3\xAA esse bot\xC3\xA3o se voc\xC3\xAA ensinar: menu > Add-ons > KOF Combos > aba Controle > Atalhos.",
						body_font * 0.9f, pal::gold_text, max_body, gap * 0.3f));
				}
			}
			// Onde caiu: o tempo desse passo comparado com as vezes que saiu
			if (tracking && result_shown && g.flash == 2 && g.flash_step >= 1) {
				const std::string line = timing_line(static_cast<size_t>(g.flash_step));
				if (!line.empty()) rows.push_back(text_row(line, body_font * 0.92f, pal::gold_text, max_body, gap * 0.3f));
			}
			if (!g.compact && !g.show_details && !co->note.empty()) rows.push_back(text_row(co->note, body_font * 0.9f, pal::muted, max_body, gap * 0.6f));
			if (g.show_details) add_guide_rows(guide_rows, *entry, resolved, s, std::min(max_body, std::max(W * 0.42f, s * 14.0f)), H * 0.8f);
		} else {
			const std::string message = ch != nullptr ? "Nenhum combo nesta categoria." :
				"Nenhum combo ainda. Abra o menu do ReShade (Home) > Add-ons > KOF Combos e adicione um.";
			rows.push_back(text_row(message, s * 0.6f, pal::text, max_body, gap));
		}

		std::string warn;
		if (!g.load_error.empty()) warn = g.load_error;
		else if (!g.file.problems.empty()) {
			warn = "kof-combos.txt, linha " + std::to_string(g.file.problems[0].line) + ": " + g.file.problems[0].message;
			if (g.file.problems.size() > 1) warn += " (+" + std::to_string(g.file.problems.size() - 1) + ")";
		}
		if (!warn.empty()) rows.push_back(text_row(warn, body_font, pal::bad, max_body, gap * 0.5f));
		if (g.unknown_id != 0 && game_live())
			rows.push_back(text_row(std::string("N\xC3\xA3o sei quem \xC3\xA9 o personagem ") + kofc::chara_code(g.unknown_id) +
				" do jogo. Diga no menu: Home > Add-ons > KOF Combos > Dados da luta.", hdr, pal::bad, max_body, gap * 0.5f));
		if (GetTickCount64() < g.routine_msg_until && !g.routine_msg.empty())
			rows.push_back(text_row(g.routine_msg, s * 0.5f, pal::gold, max_body, gap * 0.5f));
		if (GetTickCount64() < g.font_notice_until)
			rows.push_back(text_row("Letra nova (Lato) configurada: ela aparece a partir da pr\xC3\xB3xima vez que voc\xC3\xAA abrir o jogo.", hdr, pal::gold, max_body, gap * 0.5f));
		if (g.memory && g.mapping.entries.empty())
			rows.push_back(text_row("Modo mem\xC3\xB3ria precisa dos bot\xC3\xB5" "es configurados (" + key_label(kofc::Action::Calibrate) + ").", body_font, pal::bad, max_body, gap * 0.5f));
	}

	// Cartão da gravação: "Gravando..." e, depois, o combo gravado
	std::vector<Row> record_rows;
	if (g.recorder.active() || (!g.recorded.empty() && GetTickCount64() < g.recorded_until)) {
		const float rf = s * 0.48f;
		const std::string rec_key = key_label(kofc::Action::RecordCombo);
		if (g.recorder.active()) {
			record_rows.push_back(title_row(g.recorder.recording() ? "Gravando..." : "Gravar um combo", s * 0.62f, rec_key.empty() ? std::string() : rec_key + " cancela", s * 0.42f, 0.0f));
			record_rows.push_back(text_row(g.recorder.recording() ? "Fa\xC3\xA7" "a o combo. A grava\xC3\xA7\xC3\xA3o termina quando o contador de hits voltar a zero."
				: "Fa\xC3\xA7" "a o combo no Treino: a grava\xC3\xA7\xC3\xA3o come\xC3\xA7" "a no primeiro bot\xC3\xA3o.", rf, pal::text, max_body, s * 0.2f));
			if (!game_live()) record_rows.push_back(text_row("Sem os dados da luta: entra tudo o que voc\xC3\xAA apertar, e termina 1,5 s depois do \xC3\xBAltimo bot\xC3\xA3o.", s * 0.42f, pal::muted, max_body, s * 0.15f));
		} else {
			record_rows.push_back(title_row("Combo gravado", s * 0.62f, g.recorded_hits > 0 ? std::to_string(g.recorded_hits) + " hits" : std::string(), s * 0.42f, 0.0f));
			const float cs2 = s * 0.7f;
			const std::vector<kofc::Token> toks = kofc::tokenize(g.recorded);
			auto chips = std::make_shared<std::vector<Chip>>(build_chips(toks, kofc::build_steps(toks), cs2, g.mirrored));
			const ImVec2 sz = flow_chips(*chips, cs2, max_body);
			auto states = std::make_shared<std::vector<uint8_t>>(chips->size() + 8, kChipPending);
			Row r;
			r.w = sz.x;
			r.h = sz.y;
			r.gap = s * 0.25f;
			r.draw = [chips, states, cs2](ImDrawList *dl, float x, float y, float) { draw_chips(dl, *chips, ImVec2(x, y), cs2, *states, true); };
			record_rows.push_back(std::move(r));
			record_rows.push_back(text_row(g.recorded, s * 0.44f, pal::muted, max_body, s * 0.15f));
			record_rows.push_back(text_row("Para salvar: menu " + kofc::hotkey_label(g.reshade_menu_key, key_name(g.reshade_menu_key.vk)) +
				" > Add-ons > KOF Combos > aba Meus combos: j\xC3\xA1 est\xC3\xA1 preenchido. Confira antes: \">\" cancela e \",\" liga, e perto/longe (cl./f.) n\xC3\xA3o d\xC3\xA1 para saber.",
				s * 0.42f, pal::gold_text, max_body, s * 0.2f));
		}
	}

	// Cartão do controle: configuração dos botões, avisos e histórico de comandos
	std::vector<Row> inputs;
	const float cf = s * 0.48f, cf_small = s * 0.42f;
	if (cal.active) {
		const int st = cal.steps[cal.step];
		inputs.push_back(title_row("Configurar bot\xC3\xB5" "es", s * 0.62f,
			cal.steps.size() > 1 ? "Passo " + std::to_string(cal.step + 1) + " de " + std::to_string(cal.steps.size()) : std::string(), cf_small, 0.0f));
		// O que apertar agora: bolinha do botão + nome do golpe, ou a seta da direção
		std::string what, help;
		char letter = 0, dir = 0;
		if (st < 4) {
			letter = static_cast<char>('A' + st);
			what = kButtonWords[st];
			help = "Aperte o bot\xC3\xA3o que faz esse golpe no jogo.";
		} else if (st < 20) {
			dir = "8246"[st - 10];
			what = std::string("Dire\xC3\xA7\xC3\xA3o: ") + kDirWords[st - 10];
			help = "Aperte a tecla do teclado que voc\xC3\xAA usa para essa dire\xC3\xA7\xC3\xA3o.";
		} else {
			what = "Atalho para " + kofc::buttons_to_string(cal.shortcut);
			help = "Aperte o bot\xC3\xA3o do controle ou a tecla que deve valer como esses bot\xC3\xB5" "es juntos.";
		}
		{
			const float bf = s * 0.62f;
			const ImVec2 wm = measure_bold(what.c_str(), bf);
			const float icon = (letter || dir) ? s * 0.75f : 0.0f;
			Row r;
			r.gap = s * 0.25f;
			r.w = icon + (icon > 0.0f ? s * 0.25f : 0.0f) + wm.x;
			r.h = std::max(wm.y, icon);
			r.draw = [=](ImDrawList *dl, float x, float y, float) {
				const ImVec2 c(x + icon * 0.5f, y + r.h * 0.5f);
				if (letter) draw_button(dl, c, icon, letter);
				else if (dir) draw_arrow(dl, c, icon, dir, pal::text);
				draw_bold(dl, ImVec2(x + icon + (icon > 0.0f ? s * 0.25f : 0.0f), y + (r.h - wm.y) * 0.5f), bf, pal::text, what);
			};
			inputs.push_back(std::move(r));
		}
		inputs.push_back(text_row(help, cf, IM_COL32(220, 218, 226, 255), max_body, s * 0.2f));
		inputs.push_back(text_row("Esc cancela. Dica: fa\xC3\xA7" "a isto na tela de configura\xC3\xA7\xC3\xA3o de bot\xC3\xB5" "es do jogo, que mostra qual bot\xC3\xA3o \xC3\xA9 qual.", cf_small, pal::muted, max_body, s * 0.15f));
	} else if (show_done) {
		const bool ok = cal.done_ok;
		const std::string head = cal.done_message;
		const float bf = s * 0.6f;
		const ImVec2 hm = measure_bold(head.c_str(), bf);
		Row r;
		r.w = (ok ? bf * 1.2f : 0.0f) + hm.x;
		r.h = hm.y;
		r.draw = [=](ImDrawList *dl, float x, float y, float) {
			if (ok) draw_check(dl, ImVec2(x + bf * 0.4f, y + hm.y * 0.5f), bf * 0.8f, pal::ok);
			draw_bold(dl, ImVec2(x + (ok ? bf * 1.2f : 0.0f), y), bf, ok ? pal::ok : pal::bad, head);
		};
		inputs.push_back(std::move(r));
		if (!ok) inputs.push_back(text_row("Os bot\xC3\xB5" "es que voc\xC3\xAA j\xC3\xA1 tinha apertado ficaram configurados; os outros n\xC3\xA3o mudaram.", cf, IM_COL32(220, 218, 226, 255), max_body, s * 0.2f));
		if (ok) inputs.push_back(text_row("Teste A, B, C e D: as letras aparecem no hist\xC3\xB3rico abaixo (d\xC3\xA1 para comparar com o button check do jogo).", cf, IM_COL32(220, 218, 226, 255), max_body, s * 0.2f));
	} else if (g.show_history && xpad.tried_load && !xpad.get_state) {
		inputs.push_back(text_row("N\xC3\xA3o consegui carregar o XInput: s\xC3\xB3 o teclado funciona.", cf, pal::bad, max_body, 0.0f));
	} else if (g.show_history && xpad.index < 0 && !g.kbd.configured()) {
		inputs.push_back(text_row("Nenhum controle encontrado (XInput). No teclado, configure as dire\xC3\xA7\xC3\xB5" "es no menu (Home > Add-ons).", cf, pal::bad, max_body, 0.0f));
	} else if (g.mapping.entries.empty()) {
		inputs.push_back(text_row("Bot\xC3\xB5" "es n\xC3\xA3o configurados: aperte " + key_label(kofc::Action::Calibrate) + " para configurar.", cf, pal::bad, max_body, 0.0f));
	}
	if (show_inputs) {
		float hist_w = 0.0f;
		auto cells = std::make_shared<std::vector<HistoryCell>>(layout_history(s, max_body, hist_w));
		inputs.push_back(title_row("Hist\xC3\xB3rico", s * 0.55f, "Dura\xC3\xA7\xC3\xA3o em quadros", cf_small, inputs.empty() ? 0.0f : s * 0.45f));
		if (!cells->empty()) {
			Row r;
			r.w = hist_w;
			r.h = history_height(s);
			r.gap = s * 0.2f;
			r.draw = [cells, s](ImDrawList *dl, float x, float y, float) { draw_history(dl, *cells, ImVec2(x, y), s); };
			inputs.push_back(std::move(r));
		} else {
			inputs.push_back(text_row("Aperte uma dire\xC3\xA7\xC3\xA3o ou um bot\xC3\xA3o.", cf_small, pal::muted, max_body, s * 0.2f));
		}
	}

	// Todos os atalhos (os que você configurou), para não se perder
	if (g.visible && !memory_hidden && g.show_hint && !g.compact) {
		using A = kofc::Action;
		auto join = [](std::initializer_list<std::pair<std::string, const char *>> parts) {
			std::string out;
			for (const auto &[keys, what] : parts)
				if (!keys.empty()) out += (out.empty() ? "" : "  \xC2\xB7  ") + keys + " " + what;
			return out;
		};
		rows.push_back(separator_row(gap));
		rows.push_back(text_row(join({{key_label(A::ToggleVisible), "esconder"}, {key_label(A::ToggleMemory), "memória"},
			{pair_label(A::PrevCombo, A::NextCombo), "combo"}, {pair_label(A::PrevCategory, A::NextCategory), "barras"},
			{pair_label(A::PrevCharacter, A::NextCharacter), "personagem"}}), tiny, kMuted, max_body, 0.0f));
		rows.push_back(text_row(join({{key_label(A::NextOption), "opção de início"}, {key_label(A::ToggleDetails), "como executar"},
			{key_label(A::ToggleFavorite), "favoritar"}, {key_label(A::ToggleRoutine), "rotina"}, {key_label(A::RecordCombo), "gravar"},
			{key_label(A::Mirror), "lado"}, {key_label(A::ToggleHistory), "comandos"}, {key_label(A::Calibrate), "botões"},
			{kofc::hotkey_label(g.reshade_menu_key, key_name(g.reshade_menu_key.vk)), "menu"}}), tiny, kMuted, max_body, gap * 0.2f));
		if (g.pad_keys.enabled && xpad.index >= 0)
			rows.push_back(text_row("Controle: segure " + input_name(g.pad_keys.hold) + " + direcional (lados = combo, cima/baixo = barras), LB/RB = personagem, Y = como executar, L3 = favoritar, R3 = rotina",
				tiny, kMuted, max_body, gap * 0.2f));
	}
	g.card_valid = false;
	std::vector<Card> cards(5);
	cards[0].rows = std::move(rows);
	cards[0].accent = true;
	cards[4].rows = std::move(record_rows);
	cards[4].highlight = true;
	if (g.first_use != 0 && g.visible && !cal.active) {
		cards[1].rows = first_use_rows(s, std::min(max_body, std::max(W * 0.4f, s * 14.0f)));
		cards[1].highlight = true;
	}
	cards[2].rows = std::move(guide_rows);
	cards[3].rows = std::move(inputs);
	draw_cards(cards, s, pad, W, H);
}

// ---------------------------------------------------------------- editor de combos (dentro do menu do ReShade)

struct Editor {
	char character[128] = {};
	char name[128] = {};
	char notation[512] = {};
	char note[256] = {};
	int editing_line = 0;           // 0 = combo novo
	std::string editing_raw;        // linha original, para conferir antes de gravar
	std::string editing_character;  // personagem original (se mudar, o combo muda de seção)
	int pending_delete_line = 0;
	std::string message;
	bool message_is_error = false;
};
Editor ed;

void copy_to(char *dst, size_t size, const std::string &src);

// Depois de gravar: o editor (aba Meus combos) já fica com o personagem, um nome e a notação
void fill_editor_with_recording()
{
	if (const kofc::LibraryCharacter *ch = current_character()) copy_to(ed.character, sizeof(ed.character), ch->name);
	SYSTEMTIME t;
	GetLocalTime(&t);
	char name[64];
	std::snprintf(name, sizeof(name), "Gravado %02u/%02u %02u:%02u", t.wDay, t.wMonth, t.wHour, t.wMinute);
	copy_to(ed.name, sizeof(ed.name), name);
	copy_to(ed.notation, sizeof(ed.notation), g.recorded);
	copy_to(ed.note, sizeof(ed.note), g.recorded_hits > 0 ? std::to_string(g.recorded_hits) + " hits" : std::string());
	ed.editing_line = 0;
	ed.message = "Combo gravado: confira a nota\xC3\xA7\xC3\xA3o e o nome, e salve.";
	ed.message_is_error = false;
}

void copy_to(char *dst, size_t size, const std::string &src)
{
	const size_t n = std::min(size - 1, src.size());
	std::memcpy(dst, src.data(), n);
	dst[n] = '\0';
}

void set_message(const std::string &text, bool error)
{
	ed.message = text;
	ed.message_is_error = error;
}

// Grava com cópia de segurança (kof-combos.txt.bak) e por um arquivo temporário, para nunca deixar o arquivo pela metade.
bool write_file_safely(const std::wstring &path, const std::string &bytes, std::string &error)
{
	CopyFileW(path.c_str(), (path + L".bak").c_str(), FALSE);
	const std::wstring tmp = path + L".tmp";
	FILE *f = _wfopen(tmp.c_str(), L"wb");
	if (f == nullptr) {
		error = "Não consegui gravar na pasta do jogo.";
		return false;
	}
	const bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && fflush(f) == 0;
	fclose(f);
	if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		DeleteFileW(tmp.c_str());
		error = "Não consegui gravar o arquivo (ele está aberto em outro programa?).";
		return false;
	}
	return true;
}

// Depois de gravar: recarrega e mostra no overlay o combo que acabou de ser salvo.
// Mostra na tela um dos seus combos (achado pela linha no kof-combos.txt), com a categoria "todos".
void show_my_combo(const std::string &character, int line)
{
	select_by_names(character, std::string(), std::string(), std::string(), 0);
	if (const kofc::LibraryCharacter *ch = current_character())
		for (size_t k = 0; k < ch->combos.size(); ++k)
			if (!ch->combos[k].from_guide && ch->combos[k].combo->line == line) g.combo = static_cast<int>(k);
	save_config();
}

void select_saved(const std::string &character, int line)
{
	poll_file(true);
	show_my_combo(character, line);
}

void start_new_combo()
{
	ed.editing_line = 0;
	ed.editing_raw.clear();
	ed.editing_character.clear();
	ed.name[0] = ed.notation[0] = ed.note[0] = '\0';
}

void start_editing(const kofc::Character &c, const kofc::Combo &combo)
{
	copy_to(ed.character, sizeof(ed.character), c.name);
	copy_to(ed.name, sizeof(ed.name), combo.name);
	copy_to(ed.notation, sizeof(ed.notation), combo.notation);
	copy_to(ed.note, sizeof(ed.note), combo.note);
	ed.editing_line = combo.line;
	ed.editing_raw = combo.raw;
	ed.editing_character = c.name;
	ed.pending_delete_line = 0;
	set_message("Editando \"" + combo.name + "\". Mude o que quiser e clique em Salvar alterações.", false);
}

void save_editor()
{
	std::string character = ed.character, name = ed.name;
	while (!character.empty() && character.back() == ' ') character.pop_back();
	while (!character.empty() && character.front() == ' ') character.erase(0, 1);
	if (std::string(name).find_first_not_of(' ') == std::string::npos) {
		// Sem nome: "Combo N", contando os combos que o personagem já tem.
		size_t count = 0;
		for (const kofc::Character &c : g.file.characters)
			if (c.name == character) count = c.combos.size();
		name = "Combo " + std::to_string(count + (ed.editing_line != 0 ? 0 : 1));
	}
	const std::string problem = kofc::validate_combo(character, name, ed.notation, ed.note);
	if (!problem.empty()) {
		set_message(problem, true);
		return;
	}
	const std::string line = kofc::format_combo_line(name, ed.notation, ed.note);

	// Sempre parte do arquivo como está no disco, não do que estava carregado.
	std::string bytes;
	read_file(g.path, bytes);
	kofc::EditResult r;
	if (ed.editing_line == 0) {
		r = kofc::add_combo(bytes, character, line);
	} else if (character == ed.editing_character) {
		r = kofc::replace_combo(bytes, ed.editing_line, ed.editing_raw, line);
	} else {
		r = kofc::remove_combo(bytes, ed.editing_line, ed.editing_raw);
		if (r.ok) r = kofc::add_combo(r.bytes, character, line);
	}
	if (!r.ok) {
		poll_file(true);
		start_new_combo();
		set_message(r.error, true);
		return;
	}
	std::string error;
	if (!write_file_safely(g.path, r.bytes, error)) {
		set_message(error, true);
		return;
	}
	const bool was_editing = ed.editing_line != 0;
	select_saved(character, r.line);
	start_new_combo();
	set_message(was_editing ? "Alterações salvas." : "Combo salvo: \"" + name + "\". Ele já está na tela.", false);
}

void delete_combo(const kofc::Combo &combo)
{
	std::string bytes;
	read_file(g.path, bytes);
	const kofc::EditResult r = kofc::remove_combo(bytes, combo.line, combo.raw);
	std::string error;
	if (!r.ok) {
		poll_file(true);
		set_message(r.error, true);
	} else if (!write_file_safely(g.path, r.bytes, error)) {
		set_message(error, true);
	} else {
		const std::string name = combo.name; // a referência some ao recarregar
		poll_file(true);
		set_message("Combo \"" + name + "\" apagado. A versão anterior do arquivo ficou em kof-combos.txt.bak.", false);
	}
	if (ed.editing_line != 0) start_new_combo();
	ed.pending_delete_line = 0;
}

// Botão desenhado com setas; digits pode ser uma direção ("6") ou um golpe ("236").
bool arrow_button(const char *id, const std::string &digits, float b, bool hold = false)
{
	const float step = b * 0.5f;
	const float w = digits.size() == 1 ? b : step * static_cast<float>(digits.size()) + b * 0.4f;
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, b), 0);
	const bool hovered = ImGui::IsItemHovered(0);
	ImDrawList *dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, ImVec2(p.x + w, p.y + b), ImGui::GetColorU32(hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button, 1.0f), 4.0f, 0);
	const ImU32 col = hold ? kAccent : kWhite;
	if (hold) dl->AddRect(ImVec2(p.x + 3, p.y + 3), ImVec2(p.x + w - 3, p.y + b - 3), col, 3.0f, 0, 1.5f);
	if (digits.size() == 1) {
		draw_arrow(dl, ImVec2(p.x + b * 0.5f, p.y + b * 0.5f), b * 0.7f, digits[0], col);
	} else {
		for (size_t i = 0; i < digits.size(); ++i)
			draw_arrow(dl, ImVec2(p.x + b * 0.2f + step * (static_cast<float>(i) + 0.5f), p.y + b * 0.5f), step * 0.95f, digits[i], col);
	}
	return clicked;
}

bool round_button(const char *id, char letter, float b)
{
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const bool clicked = ImGui::InvisibleButton(id, ImVec2(b, b), 0);
	ImDrawList *dl = ImGui::GetWindowDrawList();
	if (ImGui::IsItemHovered(0)) dl->AddCircleFilled(ImVec2(p.x + b * 0.5f, p.y + b * 0.5f), b * 0.5f, IM_COL32(255, 255, 255, 60), 0);
	draw_button(dl, ImVec2(p.x + b * 0.5f, p.y + b * 0.5f), b, letter);
	return clicked;
}

void append_to_notation(const char *piece, kofc::PieceKind kind)
{
	copy_to(ed.notation, sizeof(ed.notation), kofc::append_piece(ed.notation, piece, kind));
}

void draw_keypad()
{
	using kofc::PieceKind;
	const float b = ImGui::GetFrameHeight() * 1.5f;
	const float sp = ImGui::GetStyle().ItemSpacing.x;

	ImGui::TextDisabled("Clique para montar a notação (setas com o personagem virado para a direita, P1):");

	// Direções 3x3 + golpes ao lado
	ImGui::BeginGroup();
	static const char *grid[3] = {"789", "456", "123"};
	for (int row = 0; row < 3; ++row) {
		for (int col = 0; col < 3; ++col) {
			const char d[2] = {grid[row][col], 0};
			ImGui::PushID(d);
			if (col > 0) ImGui::SameLine(0.0f, 2.0f);
			if (arrow_button("##dir", d, b)) append_to_notation(d, PieceKind::Direction);
			ImGui::SetItemTooltip(d[0] == '5' ? "neutro (5)" : "direção %s", d);
			ImGui::PopID();
		}
	}
	ImGui::EndGroup();
	ImGui::SameLine(0.0f, sp * 3.0f);

	ImGui::BeginGroup();
	static const struct { const char *digits, *tip; } motions[] = {
		{"236", "meia-lua para frente (236)"}, {"214", "meia-lua para trás (214)"},
		{"623", "Z: frente, baixo, diagonal (623)"}, {"421", "Z invertido (421)"},
		{"41236", "meia-volta para frente (41236)"}, {"63214", "meia-volta para trás (63214)"},
		{"236236", "duas meias-luas para frente (236236)"}, {"214214", "duas meias-luas para trás (214214)"},
	};
	for (size_t i = 0; i < std::size(motions); ++i) {
		ImGui::PushID(static_cast<int>(i));
		if (i % 2 == 1) ImGui::SameLine(0.0f, 4.0f);
		if (arrow_button("##mot", motions[i].digits, b * 0.75f)) append_to_notation(motions[i].digits, PieceKind::Direction);
		ImGui::SetItemTooltip("%s", motions[i].tip);
		ImGui::PopID();
	}
	ImGui::EndGroup();
	ImGui::SameLine(0.0f, sp * 3.0f);

	ImGui::BeginGroup();
	static const struct { const char *piece, *digit, *tip; } holds[] = {
		{"[4]", "4", "segurar trás (carga)"}, {"[1]", "1", "segurar diagonal trás-baixo (carga)"}, {"[2]", "2", "segurar baixo (carga)"},
	};
	for (size_t i = 0; i < std::size(holds); ++i) {
		ImGui::PushID(static_cast<int>(100 + i));
		if (arrow_button("##hold", holds[i].digit, b * 0.75f, true)) append_to_notation(holds[i].piece, PieceKind::Direction);
		ImGui::SetItemTooltip("%s", holds[i].tip);
		ImGui::PopID();
	}
	ImGui::EndGroup();

	// Botões
	static const struct { char letter; const char *tip; } buttons[] = {
		{'A', "A: soco fraco (LP)"}, {'B', "B: chute fraco (LK)"}, {'C', "C: soco forte (HP)"}, {'D', "D: chute forte (HK)"},
		{'P', "P: qualquer soco (A ou C)"}, {'K', "K: qualquer chute (B ou D)"},
	};
	for (size_t i = 0; i < std::size(buttons); ++i) {
		ImGui::PushID(static_cast<int>(200 + i));
		if (i > 0) ImGui::SameLine(0.0f, i == 4 ? sp * 3.0f : 4.0f);
		const char piece[2] = {buttons[i].letter, 0};
		if (round_button("##btn", buttons[i].letter, b)) append_to_notation(piece, PieceKind::Button);
		ImGui::SetItemTooltip("%s. Clique em dois seguidos para apertar juntos (ex.: AC).", buttons[i].tip);
		ImGui::PopID();
	}

	// Posição, conectores e edição
	static const struct { const char *label, *piece; kofc::PieceKind kind; const char *tip; } words[] = {
		{"perto", "cl.", PieceKind::Prefix, "golpe de perto (cl.)"},
		{"longe", "f.", PieceKind::Prefix, "golpe de longe (f.)"},
		{"no ar", "j.", PieceKind::Prefix, "golpe no ar (j.)"},
		{"hop", "h.", PieceKind::Prefix, "golpe no hop, pulo curto (h.)"},
		{", depois", ",", PieceKind::Connector, "próximo golpe depois que o anterior termina (,)"},
		{"> cancela", ">", PieceKind::Connector, "cancela o golpe anterior (>)"},
		{">> super", ">>", PieceKind::Connector, "cancelamento de super / MAX (>>)"},
		{"~ segue", "~", PieceKind::Connector, "continuação do mesmo golpe (~)"},
	};
	for (size_t i = 0; i < std::size(words); ++i) {
		if (i != 0 && i != 4) ImGui::SameLine(0.0f, 4.0f);
		ImGui::PushID(static_cast<int>(300 + i));
		if (ImGui::Button(words[i].label, ImVec2(0, 0))) append_to_notation(words[i].piece, words[i].kind);
		ImGui::SetItemTooltip("%s", words[i].tip);
		ImGui::PopID();
	}
	ImGui::SameLine(0.0f, sp * 3.0f);
	if (ImGui::Button("Apagar último", ImVec2(0, 0))) copy_to(ed.notation, sizeof(ed.notation), kofc::remove_last_piece(ed.notation));
	ImGui::SameLine(0.0f, 4.0f);
	if (ImGui::Button("Limpar", ImVec2(0, 0))) ed.notation[0] = '\0';
}

// Mostra a notação desenhada do mesmo jeito que no overlay.
void draw_preview()
{
	const std::vector<kofc::Token> tokens = kofc::tokenize(ed.notation);
	if (tokens.empty()) {
		ImGui::TextDisabled("Prévia: o combo aparece aqui desenhado, como vai ficar na tela.");
		return;
	}
	const float s = ImGui::GetFontSize() * 1.8f;
	const float pad = s * 0.3f;
	const float avail = std::max(ImGui::GetContentRegionAvail().x - pad * 2.0f, s * 4.0f);
	std::vector<Group> groups = build_groups(tokens, s, false);
	const ImVec2 size = flow(groups, s, avail);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList *dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, ImVec2(p.x + size.x + pad * 2.0f, p.y + size.y + pad * 2.0f), IM_COL32(12, 12, 16, 230), 6.0f, 0);
	draw_pieces(dl, groups, ImVec2(p.x + pad, p.y + pad), s);
	ImGui::Dummy(ImVec2(size.x + pad * 2.0f, size.y + pad * 2.0f));

	// Avisa o que ficou como texto simples (não virou seta nem botão).
	std::string loose;
	for (const kofc::Token &t : tokens)
		if (t.kind == kofc::TokenKind::Text) loose += (loose.empty() ? "" : ", ") + ("\"" + t.text + "\"");
	if (!loose.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "Ficou como texto (não virou seta nem botão): %s", loose.c_str());
}

void draw_editor()
{
	const kofc::LibraryCharacter *current = current_character();
	if (ed.character[0] == '\0' && current != nullptr && ed.editing_line == 0)
		copy_to(ed.character, sizeof(ed.character), current->name);

	if (ed.editing_line != 0)
		ImGui::TextColored(ImVec4(1.0f, 0.77f, 0.25f, 1.0f), "Editando um combo (linha %d do arquivo)", ed.editing_line);

	ImGui::InputTextWithHint("##character", "ex.: Kyo Kusanagi", ed.character, sizeof(ed.character), 0, nullptr, nullptr);
	ImGui::SameLine(0.0f, 2.0f);
	if (ImGui::BeginCombo("##pick", nullptr, ImGuiComboFlags_NoPreview)) {
		for (size_t i = 0; i < g.lib.size(); ++i) {
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(g.lib[i].name.c_str(), false, 0, ImVec2(0, 0)))
				copy_to(ed.character, sizeof(ed.character), g.lib[i].name);
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("Escolher um personagem da lista (seus e do guia)");
	ImGui::SameLine(0.0f, -1.0f);
	ImGui::TextUnformatted("Personagem");

	ImGui::InputTextWithHint("Nome do combo", "ex.: Básico meio da tela (vazio = Combo N)", ed.name, sizeof(ed.name), 0, nullptr, nullptr);
	ImGui::InputTextWithHint("Notação", "clique no teclado abaixo ou escreva, ex.: 2B 2A > 236A", ed.notation, sizeof(ed.notation), 0, nullptr, nullptr);
	draw_preview();
	draw_keypad();
	ImGui::InputTextWithHint("Observação", "opcional, ex.: só no canto", ed.note, sizeof(ed.note), 0, nullptr, nullptr);

	if (ed.editing_line == 0) {
		if (ImGui::Button("Salvar novo combo", ImVec2(0, 0))) save_editor();
	} else {
		if (ImGui::Button("Salvar alterações", ImVec2(0, 0))) save_editor();
		ImGui::SameLine(0.0f, -1.0f);
		if (ImGui::Button("Cancelar edição", ImVec2(0, 0))) {
			start_new_combo();
			set_message("", false);
		}
	}
	if (!ed.message.empty()) {
		ImGui::SameLine(0.0f, -1.0f);
		ImGui::TextColored(ed.message_is_error ? ImVec4(1.0f, 0.5f, 0.5f, 1.0f) : ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "%s", ed.message.c_str());
	}

	// Seus combos do personagem que está na tela
	const kofc::LibraryCharacter *shown = current_character();
	const kofc::Character *mine = nullptr;
	if (shown != nullptr) {
		auto lower = [](std::string t) { for (char &c : t) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return t; };
		for (const kofc::Character &c : g.file.characters)
			if (lower(c.name) == lower(shown->name)) mine = &c;
	}
	if (mine == nullptr || mine->combos.empty()) {
		if (shown != nullptr) ImGui::TextDisabled("Você ainda não tem combos seus de %s (os do guia não são editados aqui).", shown->name.c_str());
		return;
	}
	const kofc::Combo *on_screen = current_combo();
	ImGui::Spacing();
	ImGui::Text("Seus combos de %s (clique no nome para mostrar na tela):", mine->name.c_str());
	for (size_t i = 0; i < mine->combos.size(); ++i) {
		const kofc::Combo &combo = mine->combos[i];
		ImGui::PushID(combo.line);
		if (ImGui::Selectable(combo.name.c_str(), &combo == on_screen, 0, ImVec2(ImGui::GetContentRegionAvail().x * 0.5f, 0)))
			show_my_combo(mine->name, combo.line);
		ImGui::SetItemTooltip("%s", combo.notation.c_str());
		ImGui::SameLine(0.0f, -1.0f);
		if (ImGui::SmallButton("Editar")) start_editing(*mine, combo);
		ImGui::SameLine(0.0f, -1.0f);
		if (ed.pending_delete_line == combo.line) {
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.15f, 0.15f, 1.0f));
			const bool confirm = ImGui::SmallButton("Confirmar: apagar");
			ImGui::PopStyleColor(1);
			ImGui::SameLine(0.0f, -1.0f);
			const bool cancel = ImGui::SmallButton("Não apagar");
			if (confirm) {
				delete_combo(combo);
				ImGui::PopID();
				return; // a lista mudou
			}
			if (cancel) ed.pending_delete_line = 0;
		} else if (ImGui::SmallButton("Apagar")) {
			ed.pending_delete_line = combo.line;
		}
		ImGui::PopID();
	}
}

// ---------------------------------------------------------------- controle: configuração no menu

void draw_controls_settings(reshade::api::effect_runtime *rt)
{
	const ImVec4 warn(1.0f, 0.5f, 0.5f, 1.0f), good(0.45f, 0.85f, 0.55f, 1.0f), accent(1.0f, 0.77f, 0.25f, 1.0f);

	// Situação e o que está apertado agora (prova de que a leitura funciona)
	if (xpad.tried_load && xpad.get_state == nullptr) ImGui::TextColored(warn, "Não consegui carregar o XInput: só o teclado funciona.");
	else if (xpad.index >= 0) ImGui::TextColored(good, "Controle encontrado (XInput %d).", xpad.index + 1);
	else ImGui::TextColored(warn, "Nenhum controle XInput encontrado. No Windows, controles de PlayStation precisam do Steam Input ligado.");
	const RawInput raw = read_raw(rt, false);
	std::string now = inputs_text(raw.pressed);
	const char dir = kofc::numpad_from_axes(raw.x, raw.y);
	if (dir != '5') now = std::string("direção ") + dir + (raw.pressed.empty() ? "" : ", " + now);
	ImGui::Text("Apertando agora: %s", now.c_str());
	const uint8_t game_buttons = g.mapping.buttons_for(raw.pressed);
	if (game_buttons != 0) {
		ImGui::SameLine(0.0f, -1.0f);
		ImGui::TextColored(accent, "= %s no jogo", kofc::buttons_to_string(game_buttons).c_str());
	}

	ImGui::Spacing();
	if (cal.active) {
		ImGui::TextColored(accent, "%s", calibration_prompt().c_str());
		ImGui::TextDisabled("Esc cancela.");
		if (ImGui::Button("Cancelar configuração", ImVec2(0, 0))) finish_calibration("Configuração cancelada", false);
	} else {
		if (ImGui::Button(("Configurar botões A, B, C e D (" + key_label(kofc::Action::Calibrate) + ")###cal").c_str(), ImVec2(0, 0))) start_calibration({0, 1, 2, 3});
		ImGui::TextDisabled("Dica: abra a configuração de botões do KOF XV, que mostra qual botão é qual, e faça isto por cima dela.");
	}

	// Botões do jogo
	for (int b = 0; b < 4; ++b) {
		const uint8_t bit = static_cast<uint8_t>(1u << b);
		ImGui::PushID(b);
		ImGui::Text("%s:", kButtonNames[b]);
		ImGui::SameLine(0.0f, -1.0f);
		const std::vector<uint32_t> ids = g.mapping.inputs_for(bit);
		if (ids.empty()) ImGui::TextColored(warn, "não configurado");
		else ImGui::TextUnformatted(inputs_text(ids).c_str());
		ImGui::SameLine(0.0f, -1.0f);
		if (ImGui::SmallButton("Trocar") && !cal.active) start_calibration({b});
		if (!ids.empty()) {
			ImGui::SameLine(0.0f, -1.0f);
			if (ImGui::SmallButton("Limpar")) { g.mapping.clear_buttons(bit); save_config(); }
		}
		ImGui::PopID();
	}

	// Atalhos: um botão que aperta mais de um (ex.: C+D)
	ImGui::Spacing();
	ImGui::TextUnformatted("Atalhos (opcional): um botão que aperta vários de uma vez, como C+D.");
	for (size_t i = 0; i < g.mapping.entries.size(); ++i) {
		const kofc::ButtonMapping::Entry e = g.mapping.entries[i];
		int count = 0;
		for (int b = 0; b < 4; ++b) count += (e.buttons >> b) & 1;
		if (count < 2) continue;
		ImGui::PushID(static_cast<int>(100 + i));
		ImGui::BulletText("%s = %s", input_name(e.input).c_str(), kofc::buttons_to_string(e.buttons).c_str());
		ImGui::SameLine(0.0f, -1.0f);
		const bool remove = ImGui::SmallButton("Remover");
		ImGui::PopID();
		if (remove) {
			g.mapping.assign(e.input, 0);
			save_config();
			break;
		}
	}
	static bool combo_bits[4] = {false, false, true, true};
	for (int b = 0; b < 4; ++b) {
		if (b > 0) ImGui::SameLine(0.0f, -1.0f);
		const char label[2] = {static_cast<char>('A' + b), 0};
		ImGui::PushID(200 + b);
		ImGui::Checkbox(label, &combo_bits[b]);
		ImGui::PopID();
	}
	ImGui::SameLine(0.0f, -1.0f);
	uint8_t shortcut = 0;
	for (int b = 0; b < 4; ++b) if (combo_bits[b]) shortcut |= static_cast<uint8_t>(1u << b);
	ImGui::BeginDisabled(cal.active || shortcut == 0 || (shortcut & (shortcut - 1)) == 0);
	if (ImGui::Button("Gravar atalho", ImVec2(0, 0))) start_calibration({20}, shortcut);
	ImGui::EndDisabled();

	// Direções no teclado
	ImGui::Spacing();
	if (g.kbd.configured())
		ImGui::Text("Direções no teclado: cima %s, baixo %s, esquerda %s, direita %s", input_name(g.kbd.up).c_str(), input_name(g.kbd.down).c_str(),
			input_name(g.kbd.left).c_str(), input_name(g.kbd.right).c_str());
	else
		ImGui::TextDisabled("Direções no teclado: não configuradas (só precisa se você joga no teclado).");
	if (ImGui::SmallButton("Configurar direções do teclado") && !cal.active) start_calibration({10, 11, 12, 13});
	if (g.kbd.configured()) {
		ImGui::SameLine(0.0f, -1.0f);
		if (ImGui::SmallButton("Limpar direções")) { g.kbd = {}; save_config(); }
	}
}

// ---------------------------------------------------------------- aba "Add-ons" do menu do ReShade

// Seção "Dados da luta": o que o addon lê do jogo e quem é cada personagem.
bool draw_game_settings()
{
	const ImVec4 warn(1.0f, 0.5f, 0.5f, 1.0f);
	bool changed = false;
	if (ImGui::Checkbox("Ler os dados da luta (personagem, lado da tela e se o golpe acertou)", &g.game_data)) {
		g.detected_id = 0;
		changed = true;
	}
	if (!g.game_data) {
		ImGui::TextDisabled("Desligado: a marcação só confere os comandos, e o lado e o personagem você escolhe à mão.");
		return changed;
	}
	if (!g.game.supported) {
		const std::string st = kofc_game::scan_status();
		if (st.empty()) ImGui::TextDisabled("Procurando os pontos da luta no jogo...");
		else ImGui::TextColored(warn, "%s A marcação continua conferindo os comandos.", st.c_str());
		return changed;
	}
	if (!g.game.in_battle) ImGui::TextDisabled("Fora da luta. Entre no modo Treino para ver os dados.");
	else {
		ImGui::Text("Jogador 1: %s     Jogador 2: %s", chara_label(g.game.chara_id[0]).c_str(), chara_label(g.game.chara_id[1]).c_str());
		if (g.game.combo_known) ImGui::Text("Hits do combo agora: %d (jogador 1)   %d (jogador 2)", g.game.combo[0], g.game.combo[1]);
		else ImGui::TextColored(warn, "Não consegui ler os hits: a marcação só confere os comandos.");
	}

	ImGui::TextUnformatted("Eu sou o:");
	ImGui::SameLine(0.0f, -1.0f);
	int player = g.player;
	ImGui::RadioButton("Jogador 1", &player, 0);
	ImGui::SameLine(0.0f, -1.0f);
	ImGui::RadioButton("Jogador 2", &player, 1);
	if (player != g.player) {
		g.player = player;
		g.detected_id = 0;
		changed = true;
	}
	changed |= ImGui::Checkbox("Virar o combo sozinho conforme o lado da tela", &g.auto_side);
	if (!g.auto_side) ImGui::TextDisabled("Desligado (usar %s ou a caixa do lado desliga). Marque para voltar ao automático.", key_label(kofc::Action::Mirror).c_str());
	if (ImGui::Checkbox("Mostrar os combos do personagem que estou jogando", &g.auto_character)) {
		g.detected_id = 0;
		changed = true;
	}

	// Quem é o personagem detectado (DLCs a pessoa diz uma vez; os outros dá para conferir ou corrigir)
	const int id = g.game.in_battle ? g.game.chara_id[g.player] : 0;
	const char *code = kofc::chara_code(id);
	if (code != nullptr) {
		const kofc::CharaMap::Result r = g.chara_map.lookup(id);
		if (r.name.empty()) ImGui::TextColored(warn, "Não sei quem é o personagem %s do jogo. Escolha abaixo quem é (fica salvo):", code);
		else if (!r.confirmed) {
			ImGui::TextWrapped("Personagem do jogo %s = %s (pela ordem dos times; ainda não conferido).", code, r.name.c_str());
			ImGui::SameLine(0.0f, -1.0f);
			if (ImGui::SmallButton("Está certo")) {
				g.chara_map.learn(code, r.name);
				changed = true;
			}
		} else ImGui::Text("Personagem do jogo %s = %s", code, r.name.c_str());
		if (ImGui::BeginCombo("Quem é###whois", r.name.empty() ? "escolha..." : r.name.c_str(), 0)) {
			for (size_t i = 0; i < g.lib.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));
				if (ImGui::Selectable(g.lib[i].name.c_str(), g.lib[i].name == r.name, 0, ImVec2(0, 0))) {
					g.chara_map.learn(code, g.lib[i].name);
					g.detected_id = 0; // aplica de novo
					changed = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		bool learned = false;
		for (const auto &l : g.chara_map.learned()) learned = learned || l.first == code;
		if (learned) {
			ImGui::SameLine(0.0f, -1.0f);
			if (ImGui::SmallButton("Esquecer")) {
				g.chara_map.learn(code, std::string());
				g.detected_id = 0;
				changed = true;
			}
		}
	}
	ImGui::TextDisabled("Tudo lido da memória do jogo, sem alterar nada. Use no Treino e offline, não em partidas online.");
	return changed;
}

// Busca: minúsculas e sem acento (para "ramon" achar "Ramón")
std::string fold(const std::string &in)
{
	std::string out;
	out.reserve(in.size());
	for (size_t i = 0; i < in.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(in[i]);
		if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
		else if (c == 0xC3 && i + 1 < in.size()) {
			// 2º byte de U+00C0..U+00FF: 0x80..0xBF; | 0x20 junta maiúscula e minúscula em 0xA0..0xBF
			const unsigned char d = static_cast<unsigned char>(in[++i]) | 0x20;
			const char *map = "aaaaaaeceeeeiiiidnooooo/ouuuuyty";
			out += d >= 0xA0 ? map[d - 0xA0] : '?';
		} else out += static_cast<char>(c);
	}
	return out;
}

// "(?)" com a explicação ao passar o mouse
void help(const char *text)
{
	ImGui::SameLine(0.0f, -1.0f);
	ImGui::TextDisabled("(?)");
	ImGui::SetItemTooltip("%s", text);
}

const ImVec4 kMenuWarn(1.0f, 0.55f, 0.55f, 1.0f), kMenuGold(1.0f, 0.81f, 0.43f, 1.0f), kMenuOk(0.65f, 0.93f, 0.75f, 1.0f);

bool tab_combos()
{
	bool changed = false;
	ImGui::TextDisabled("Escolha o combo que aparece na tela. Os atalhos fazem o mesmo durante o treino.");

	// Busca em todos os personagens
	ImGui::SetNextItemWidth(-1.0f);
	ImGui::InputTextWithHint("###search", "Procurar combo (nome, personagem ou comando)", g.search, sizeof(g.search), 0, nullptr, nullptr);
	const std::string query = fold(g.search);
	if (!query.empty()) {
		int found = 0;
		if (ImGui::BeginChild("###results", ImVec2(0.0f, ImGui::GetFontSize() * 12.0f), ImGuiChildFlags_Borders, 0)) {
			for (const kofc::LibraryCharacter &lc : g.lib) {
				const bool char_match = fold(lc.name).find(query) != std::string::npos;
				for (const kofc::LibraryCombo &e : lc.combos) {
					if (found >= 80) break;
					if (!char_match && fold(e.combo->name).find(query) == std::string::npos && fold(e.combo->notation).find(query) == std::string::npos) continue;
					++found;
					const std::string label = lc.name + "  \xC2\xB7  " + e.combo->name + "###r" + std::to_string(found);
					if (ImGui::Selectable(label.c_str(), false, 0, ImVec2(0, 0))) {
						select_by_names(lc.name, std::string(), e.combo->name, e.combo->notation, 0);
						g.search[0] = '\0';
						changed = true;
					}
					ImGui::SetItemTooltip("%s", e.combo->notation.c_str());
				}
			}
			if (found == 0) ImGui::TextDisabled("Nenhum combo com \"%s\".", g.search);
			else if (found >= 80) ImGui::TextDisabled("Mostrando os 80 primeiros. Escreva mais para filtrar.");
		}
		ImGui::EndChild();
	}

	const kofc::LibraryCharacter *ch = current_character();
	if (ImGui::BeginCombo(("Personagem###char"), ch != nullptr ? ch->name.c_str() : "-", 0)) {
		for (size_t i = 0; i < g.lib.size(); ++i) {
			const bool selected = static_cast<int>(i) == g.character;
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(g.lib[i].name.c_str(), selected, 0, ImVec2(0, 0))) {
				select_by_names(g.lib[i].name, current_category_label(), std::string(), std::string(), 0);
				changed = true;
			}
			ImGui::PopID();
			if (selected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	help(("Atalho: " + pair_label(kofc::Action::PrevCharacter, kofc::Action::NextCharacter) + ". Com os dados da luta ligados, ele troca sozinho para o personagem que você está jogando.").c_str());
	const std::vector<std::string> cats = current_categories();
	const std::string cat = current_category_label();
	if (ImGui::BeginCombo("Barras###cat", cat.empty() ? "Todos" : cat.c_str(), 0)) {
		for (int k = 0; k <= static_cast<int>(cats.size()); ++k) {
			const bool selected = k == g.category;
			ImGui::PushID(k);
			if (ImGui::Selectable(k == 0 ? "Todos" : cats[static_cast<size_t>(k - 1)].c_str(), selected, 0, ImVec2(0, 0))) {
				g.category = k;
				g.combo = 0;
				changed = true;
			}
			ImGui::PopID();
			if (selected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	help(("Quantas barras de especial o combo gasta. Atalho: " + pair_label(kofc::Action::PrevCategory, kofc::Action::NextCategory) + ".").c_str());
	const kofc::LibraryCombo *entry = current_entry();
	const kofc::Combo *co = entry != nullptr ? entry->combo : nullptr;
	if (ImGui::BeginCombo("Combo###combo", co != nullptr ? co->name.c_str() : "-", 0)) {
		const std::vector<size_t> list = current_filtered();
		for (size_t i = 0; ch != nullptr && i < list.size(); ++i) {
			const kofc::LibraryCombo &e = ch->combos[list[i]];
			const bool selected = static_cast<int>(i) == g.combo;
			const std::string label = (is_favorite(ch->name, *e.combo) ? "* " : "") + e.combo->name + (e.from_guide ? "" : "  (meu)");
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(label.c_str(), selected, 0, ImVec2(0, 0))) {
				g.combo = static_cast<int>(i);
				changed = true;
			}
			ImGui::PopID();
			if (selected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	help(("Atalho: " + pair_label(kofc::Action::PrevCombo, kofc::Action::NextCombo) + ". \"(meu)\" = combo que você escreveu; \"*\" = favorito.").c_str());

	if (co != nullptr && ch != nullptr) {
		// Favorito: vira a categoria "Favoritos" deste personagem
		const bool fav = is_favorite(ch->name, *co);
		if (ImGui::Button((std::string(fav ? "Tirar dos favoritos" : "Favoritar este combo") + " (" + key_label(kofc::Action::ToggleFavorite) + ")###fav").c_str(), ImVec2(0, 0)))
			toggle_favorite();
		help("Os favoritos ficam juntos na categoria \"Favoritos\" de cada personagem, a primeira da lista de barras. São os combos da rotina de treino (aba Treino).");

		// Opções das partes variáveis (início do combo etc.)
		std::vector<int> &sel = variation_selection(co);
		int with_choice = 0;
		for (size_t v = 0; v < co->variations.size(); ++v) {
			const kofc::Variation &var = co->variations[v];
			ImGui::PushID(static_cast<int>(500 + v));
			if (var.options.empty()) {
				ImGui::TextColored(kMenuWarn, "%s: a fonte não confirma esta parte.", var.label.c_str());
			} else if (var.options.size() > 1) {
				if (ImGui::BeginCombo(var.label.c_str(), var.options[static_cast<size_t>(clamp_index(sel[v], static_cast<int>(var.options.size())))].notation.c_str(), 0)) {
					for (size_t o = 0; o < var.options.size(); ++o) {
						ImGui::PushID(static_cast<int>(o));
						if (ImGui::Selectable(var.options[o].notation.c_str(), static_cast<int>(o) == sel[v], 0, ImVec2(0, 0))) sel[v] = static_cast<int>(o);
						if (!var.options[o].note.empty()) ImGui::SetItemTooltip("%s", var.options[o].note.c_str());
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				const std::string key = key_label(with_choice++ == 0 ? kofc::Action::NextOption : kofc::Action::NextOption2);
				help(("O combo serve para mais de um começo. Escolha aqui ou troque com " + (key.empty() ? std::string("o atalho") : key) + ".").c_str());
			}
			ImGui::PopID();
		}
		// Tudo do combo, sem cortar (na tela, F4 mostra o que couber)
		if (ImGui::CollapsingHeader("Como executar, dica e notas", 0)) {
			const std::string meta = meta_line(*entry);
			if (!meta.empty()) ImGui::TextDisabled("%s", meta.c_str());
			if (!co->group.empty()) ImGui::TextDisabled("Na fonte: %s", co->group.c_str());
			const std::string notation = kofc::resolve_notation(*co, sel);
			ImGui::TextWrapped("%s", notation.c_str());
			if (!co->steps.empty() && co->variations.empty()) {
				for (const kofc::ComboStep &st : co->steps) ImGui::BulletText("%s  %s", st.notation.c_str(), st.text.c_str());
			} else {
				for (const kofc::HowToStep &st : kofc::how_to_steps(notation)) ImGui::BulletText("%s %s", st.instruction.c_str(), st.notation.c_str());
			}
			for (size_t v = 0; v < co->variations.size(); ++v) {
				const auto &opts = co->variations[v].options;
				if (opts.empty()) continue;
				const auto &o = opts[static_cast<size_t>(clamp_index(sel[v], static_cast<int>(opts.size())))];
				if (!o.note.empty()) ImGui::TextWrapped("%s: %s", co->variations[v].label.c_str(), o.note.c_str());
			}
			if (!co->tip.empty()) ImGui::TextWrapped("Dica: %s", co->tip.c_str());
			for (const std::string &n : co->notes) ImGui::TextWrapped("- %s", n.c_str());
		}
	}

	ImGui::Spacing();
	if (g.guide_found) {
		size_t guide_total = 0;
		for (const kofc::Character &c : g.guide.characters) guide_total += c.combos.size();
		if (ImGui::Checkbox("Mostrar os combos do guia", &g.use_guide)) {
			rebuild_library();
			changed = true;
		}
		ImGui::SameLine(0.0f, -1.0f);
		ImGui::TextDisabled("%d personagens, %d combos", static_cast<int>(g.guide.characters.size()), static_cast<int>(guide_total));
		for (const kofc::Problem &p : g.guide.problems)
			ImGui::TextColored(kMenuWarn, "kof-guia.txt, linha %d: %s", p.line, p.message.c_str());
	} else {
		ImGui::TextDisabled("Combos do guia: coloque o kof-guia.txt na pasta do jogo para ver os mais de 5 mil combos do guia.");
	}
	if (!g.guide_error.empty()) ImGui::TextColored(kMenuWarn, "%s", g.guide_error.c_str());
	return changed;
}

bool tab_training()
{
	bool changed = false;
	ImGui::TextDisabled("O que a caixa mostra enquanto você treina.");
	changed |= ImGui::Checkbox(("Mostrar a caixa na tela (" + key_label(kofc::Action::ToggleVisible) + ")###vis").c_str(), &g.visible);

	changed |= ImGui::Checkbox("Marcar os passos do combo enquanto voc\xC3\xAA executa", &g.track);
	help("Cada golpe vira um bloco: fica verde quando acerta, dourado no golpe da vez e vermelho onde o combo caiu. Precisa dos botões configurados (aba Controle).");
	if (g.track) {
		if (g.mapping.entries.empty()) ImGui::TextColored(kMenuWarn, "   Configure os botões na aba Controle para a marcação funcionar.");
		if (g.tracker.attempts() > 0) {
			std::string where;
			const auto &drops = g.tracker.drops();
			for (size_t k = 0; k < drops.size(); ++k)
				if (drops[k] > 0) where += (where.empty() ? "" : ", ") + ("passo " + std::to_string(k + 1) + ": " + std::to_string(drops[k]) + "x");
			ImGui::Text("   Neste combo: %d completo(s) de %d tentativa(s).", g.tracker.completions(), g.tracker.attempts());
			if (!where.empty()) ImGui::Text("   Onde mais caiu: %s", where.c_str());
			ImGui::SameLine(0.0f, -1.0f);
			if (ImGui::SmallButton("Zerar contagem")) g.tracker.reset_counts();
			help("Zera só a contagem desta sessão. As estatísticas guardadas ficam (veja abaixo).");
			std::string good;
			const auto &gt = g.tracker.good_times();
			for (size_t k = 1; k < gt.size(); ++k)
				if (gt[k].count > 0)
					good += (good.empty() ? "" : ";  ") + ("passo " + std::to_string(k + 1) + ": " + range_words(gt[k]) + " (" + std::to_string(gt[k].count) + "x)");
			if (!good.empty()) {
				ImGui::TextWrapped("   Tempos quando saiu: %s", good.c_str());
				help("Quadros entre o acerto do golpe anterior e o botão deste passo (60 quadros = 1 segundo), nas vezes que o combo saiu inteiro. "
					"Embaixo de cada bloco da caixa aparece o tempo da tentativa atual: verde se está nessa faixa, dourado se está fora.");
			}
		}
	}

	// Estatísticas guardadas deste combo
	if (const kofc::ComboStats *st = g.stats.find(g.stats_key)) {
		ImGui::Spacing();
		ImGui::TextUnformatted("Este combo, em todas as sess\xC3\xB5" "es:");
		ImGui::Text("   %d completo(s) de %d tentativa(s) (%d%%).", st->completions, st->attempts, st->completions * 100 / std::max(1, st->attempts));
		std::string where;
		for (size_t k = 0; k < st->drops.size(); ++k)
			if (st->drops[k] > 0) where += (where.empty() ? "" : ", ") + ("passo " + std::to_string(k + 1) + ": " + std::to_string(st->drops[k]) + "x");
		if (!where.empty()) ImGui::Text("   Onde mais caiu: %s", where.c_str());
		std::string days;
		int shown = 0;
		for (auto it = st->days.rbegin(); it != st->days.rend() && shown < 7; ++it, ++shown) {
			const std::string &d = it->first; // AAAA-MM-DD -> DD/MM
			const std::string label = d.size() == 10 ? d.substr(8, 2) + "/" + d.substr(5, 2) : d;
			days += (days.empty() ? "" : "  \xC2\xB7  ") + label + ": " + std::to_string(it->second.second) + " de " + std::to_string(it->second.first);
		}
		if (!days.empty()) ImGui::TextWrapped("   Por dia: %s", days.c_str());
		if (ImGui::SmallButton("Zerar as estat\xC3\xADsticas deste combo")) {
			g.stats.erase(g.stats_key);
			g.stats_dirty = true;
			save_stats();
		}
		help("Ficam no arquivo kof-estatisticas.txt, na pasta do jogo. Apagar o arquivo zera todas.");
	}

	// Rotina de treino
	ImGui::Spacing();
	if (ImGui::Checkbox("Rotina de treino com os favoritos###routine", &g.routine)) {
		g.streak = 0;
		if (g.routine) enter_favorites();
		changed = true;
	}
	help("O mod passa pelos combos favoritos do personagem, um de cada vez: depois de alguns acertos seguidos, troca para o próximo.");
	if (g.routine) {
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
		changed |= ImGui::SliderInt("   Trocar depois de quantos acertos seguidos###routineneed", &g.routine_need, 1, 20, "%d", 0);
		const std::vector<std::string> cats = current_categories();
		if (std::find(cats.begin(), cats.end(), std::string(kFavorites)) == cats.end())
			ImGui::TextColored(kMenuWarn, "   Este personagem ainda n\xC3\xA3o tem favoritos: favorite combos na aba Combos.");
		else ImGui::Text("   Seguidos agora: %d de %d.", g.streak, g.routine_need);
	}

	changed |= ImGui::Checkbox(("Modo mem\xC3\xB3ria (" + key_label(kofc::Action::ToggleMemory) + ")###memory").c_str(), &g.memory);
	help("Para decorar: leia o combo; quando você começa, a caixa some, e volta quando você termina, certo ou errado.");
	if (g.memory) {
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
		changed |= ImGui::SliderInt("   Some depois de quantos golpes###memafter", &g.memory_after, 1, 3, "%d", 0);
		if (g.mapping.entries.empty()) ImGui::TextColored(kMenuWarn, "   Precisa dos botões configurados (aba Controle).");
		if (!g.track) ImGui::TextColored(kMenuWarn, "   Precisa da marcação dos passos ligada (acima).");
	}
	changed |= ImGui::Checkbox("Caixa compacta (s\xC3\xB3 o combo, os passos e a situa\xC3\xA7\xC3\xA3o)###compact", &g.compact);
	changed |= ImGui::Checkbox(("Mostrar o hist\xC3\xB3rico de comandos (" + key_label(kofc::Action::ToggleHistory) + ")###hist").c_str(), &g.show_history);
	help("Mostra cada direção e botão que você aperta, com quantos quadros durou. Bom para achar onde o comando saiu errado.");
	changed |= ImGui::Checkbox("Mostrar os atalhos no rodap\xC3\xA9 da caixa###hint", &g.show_hint);

	ImGui::Spacing();
	if (g.first_use != 0) {
		if (ImGui::Button("Pular a ajuda de primeiros passos", ImVec2(0, 0))) finish_first_use();
	} else if (ImGui::Button("Ver a ajuda de primeiros passos de novo", ImVec2(0, 0))) {
		start_first_use();
	}
	help("Um cartão que explica, em 3 passos, como configurar os botões, escolher o combo e treinar. Aparece sozinho na primeira vez.");
	return changed;
}

bool tab_appearance()
{
	bool changed = false;
	ImGui::TextDisabled("Tamanho, transpar\xC3\xAAncia, lugar da caixa e a letra.");
	changed |= ImGui::SliderFloat("Tamanho", &g.scale, 0.4f, 3.0f, "%.1fx", 0);
	changed |= ImGui::SliderFloat("Fundo", &g.opacity, 0.0f, 1.0f, "%.2f", 0);
	help("0 = fundo invisível, 1 = fundo escuro por inteiro.");
	ImGui::Spacing();
	ImGui::TextColored(kMenuGold, "Para mudar a caixa de lugar: com este menu aberto, clique nela na tela e arraste.");
	ImGui::TextDisabled("Ela fica presa pelo canto de cima \xC3\xA0 esquerda e cresce para a direita e para baixo.");
	if (ImGui::TreeNodeEx("Posi\xC3\xA7\xC3\xA3o exata", 0)) {
		changed |= ImGui::SliderFloat("Da esquerda", &g.pos_x, 0.0f, 1.0f, "%.2f", 0);
		changed |= ImGui::SliderFloat("De cima", &g.pos_y, 0.0f, 1.0f, "%.2f", 0);
		ImGui::TreePop();
	}

	ImGui::Separator();
	ImGui::TextUnformatted("Letra");
	const std::wstring font = lato_path();
	const std::string current_font = reshade_font();
	if (!g.font_pending.empty()) {
		ImGui::TextWrapped("A Lato foi configurada agora. Ela aparece a partir da pr\xC3\xB3xima vez que voc\xC3\xAA abrir o jogo.");
	} else if (!current_font.empty() && current_font == to_utf8(font)) {
		ImGui::TextColored(kMenuOk, "Usando a Lato, que vem com o mod.");
		ImGui::TextDisabled("Para voltar \xC3\xA0 letra padr\xC3\xA3o, apague o campo Font na aba Settings do ReShade.");
	} else if (GetFileAttributesW(font.c_str()) == INVALID_FILE_ATTRIBUTES) {
		ImGui::TextDisabled("Coloque o arquivo Lato-Medium.ttf (vem no pacote do mod) na pasta do jogo, junto do kof_combos.addon64.");
	} else {
		const std::string font_utf8 = to_utf8(font);
		ImGui::TextWrapped("Voc\xC3\xAA est\xC3\xA1 usando outra letra no ReShade. Para usar a Lato, que vem com o mod:");
		ImGui::TextWrapped("1. Clique em \"Copiar o caminho da fonte\".");
		ImGui::TextWrapped("2. Na aba Settings do ReShade, no campo Font, apague o que tiver e cole (Ctrl+V).");
		ImGui::TextWrapped("3. Aperte Enter. A letra muda na hora.");
		if (ImGui::Button("Copiar o caminho da fonte", ImVec2(0, 0))) ImGui::SetClipboardText(font_utf8.c_str());
	}
	return changed;
}

bool tab_my_combos()
{
	ImGui::TextDisabled("Escreva seus pr\xC3\xB3prios combos. Eles ficam no arquivo kof-combos.txt, na pasta do jogo.");
	size_t total = 0;
	for (const kofc::Character &c : g.file.characters) total += c.combos.size();
	ImGui::Text("%d personagem(ns), %d combo(s) seus.", static_cast<int>(g.file.characters.size()), static_cast<int>(total));
	ImGui::SameLine(0.0f, -1.0f);
	if (ImGui::SmallButton("Abrir o arquivo")) ShellExecuteW(nullptr, L"open", g.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	ImGui::SameLine(0.0f, -1.0f);
	if (ImGui::SmallButton("Abrir a pasta")) ShellExecuteW(nullptr, L"open", module_dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	ImGui::SameLine(0.0f, -1.0f);
	if (ImGui::SmallButton("Recarregar")) poll_file(true);
	help("O arquivo recarrega sozinho quando você salva. Também dá para usar o editor-de-combos.html, que vem no pacote, para colar muitos combos de uma vez.");
	if (!g.load_error.empty()) ImGui::TextColored(kMenuWarn, "%s", g.load_error.c_str());
	for (const kofc::Problem &p : g.file.problems) ImGui::TextColored(kMenuWarn, "Linha %d: %s", p.line, p.message.c_str());
	ImGui::Separator();
	if (ImGui::Button(g.recorder.active() ? "Cancelar a grava\xC3\xA7\xC3\xA3o###rec" : ("Gravar um combo (" + key_label(kofc::Action::RecordCombo) + ")###rec").c_str(), ImVec2(0, 0)))
		toggle_recording();
	help("Feche este menu e faça o combo no Treino: o que acertou vira notação aqui no editor, pronta para salvar. Confira antes de salvar: \">\" cancela e \",\" liga, e perto/longe (cl./f.) não dá para saber pelo controle.");
	ImGui::PushID("editor");
	draw_editor();
	ImGui::PopID();
	return false;
}

bool tab_shortcuts()
{
	bool changed = false;
	ImGui::TextDisabled("Clique em Trocar e aperte a tecla nova (pode segurar Ctrl, Shift ou Alt).");
	if (g.capturing_key >= 0)
		ImGui::TextColored(kMenuGold, "Aperte a nova tecla para \"%s\". Esc cancela.", kofc::action_info(static_cast<kofc::Action>(g.capturing_key)).label);
	for (int a = 0; a < kofc::kActionCount; ++a) {
		const kofc::ActionInfo &info = kofc::action_info(static_cast<kofc::Action>(a));
		const std::string label = key_label(static_cast<kofc::Action>(a));
		ImGui::PushID(1000 + a);
		ImGui::TextUnformatted(info.label);
		ImGui::SameLine(ImGui::GetFontSize() * 17.0f, -1.0f);
		if (g.capturing_key == a) ImGui::TextColored(kMenuGold, "aperte a tecla...");
		else ImGui::TextUnformatted(label.empty() ? "nenhum" : label.c_str());
		ImGui::SameLine(ImGui::GetFontSize() * 26.0f, -1.0f);
		if (ImGui::SmallButton("Trocar")) g.capturing_key = a;
		ImGui::SameLine(0.0f, -1.0f);
		if (ImGui::SmallButton("Limpar")) { g.keys[a] = {}; save_config(); }
		// Conflitos: outro atalho igual, ou tecla do próprio ReShade
		if (!g.keys[a].empty()) {
			for (int b = 0; b < kofc::kActionCount; ++b)
				if (b != a && g.keys[b] == g.keys[a])
					ImGui::TextColored(kMenuWarn, "   Igual a \"%s\": troque um dos dois.", kofc::action_info(static_cast<kofc::Action>(b)).label);
			if (g.keys[a] == g.reshade_menu_key) ImGui::TextColored(kMenuWarn, "   \xC3\x89 a tecla que abre o menu do ReShade.");
			if (g.keys[a] == g.reshade_shot_key) ImGui::TextColored(kMenuWarn, "   \xC3\x89 a tecla de captura de tela do ReShade.");
		}
		ImGui::PopID();
	}
	if (ImGui::Button("Voltar aos atalhos padr\xC3\xA3o", ImVec2(0, 0))) {
		for (int a = 0; a < kofc::kActionCount; ++a) g.keys[a] = kofc::action_info(static_cast<kofc::Action>(a)).def;
		g.capturing_key = -1;
		changed = true;
	}
	ImGui::TextDisabled("Os atalhos funcionam com o jogo em foco. Evite teclas que o jogo usa para lutar.");
	return changed;
}

void on_settings(reshade::api::effect_runtime *rt)
{
	g.settings_seen = GetTickCount64();
	bool changed = false;
	if (!g.load_error.empty() || !g.file.problems.empty())
		ImGui::TextColored(kMenuWarn, "Tem um problema no kof-combos.txt: veja a aba Meus combos.");
	if (ImGui::BeginTabBar("###kofc_tabs", 0)) {
		if (ImGui::BeginTabItem("Combos", nullptr, 0)) {
			changed |= tab_combos();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Treino", nullptr, 0)) {
			changed |= tab_training();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Controle", nullptr, 0)) {
			ImGui::TextDisabled("Quais bot\xC3\xB5" "es do seu controle ou teclado s\xC3\xA3o o A, B, C e D do jogo.");
			ImGui::PushID("controls");
			draw_controls_settings(rt);
			ImGui::PopID();

			// Atalhos pelo controle
			ImGui::Separator();
			ImGui::TextUnformatted("Atalhos pelo controle");
			changed |= ImGui::Checkbox("Trocar de combo e o resto sem largar o controle###padkeys", &g.pad_keys.enabled);
			if (g.pad_keys.enabled) {
				ImGui::TextWrapped("%s", pad_hint().c_str());
				ImGui::Text("Bot\xC3\xA3o de segurar: %s", input_name(g.pad_keys.hold).c_str());
				ImGui::SameLine(0.0f, -1.0f);
				if (g.capturing_pad_hold) {
					ImGui::TextColored(kMenuGold, "aperte o bot\xC3\xA3o no controle...");
					ImGui::SameLine(0.0f, -1.0f);
					if (ImGui::SmallButton("Cancelar")) g.capturing_pad_hold = false;
				} else if (ImGui::SmallButton("Trocar###padhold")) {
					g.capturing_pad_hold = true;
				}
				if (g.mapping.buttons_for({g.pad_keys.hold}) != 0)
					ImGui::TextColored(kMenuWarn, "Esse bot\xC3\xA3o tamb\xC3\xA9m est\xC3\xA1 configurado como bot\xC3\xA3o do jogo (acima). Escolha outro para segurar.");
				ImGui::TextDisabled("O jogo tamb\xC3\xA9m recebe esses bot\xC3\xB5" "es: enquanto voc\xC3\xAA segura o bot\xC3\xA3o de atalho, o personagem pode andar ou golpear,");
				ImGui::TextDisabled("e a marca\xC3\xA7\xC3\xA3o dos passos n\xC3\xA3o conta. Se o jogo usar esse bot\xC3\xA3o para alguma coisa, troque por outro (L3 ou R3, por exemplo).");
			}
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Dados da luta", nullptr, 0)) {
			ImGui::TextDisabled("O que o mod l\xC3\xAA do jogo: personagem, lado da tela e se o golpe acertou.");
			if (ImGui::Checkbox(("Estou do lado direito da tela (" + key_label(kofc::Action::Mirror) + ")###mirror").c_str(), &g.mirrored)) {
				g.auto_side = false; // escolheu à mão
				changed = true;
			}
			help("Com o personagem do lado direito, as setas do combo viram. Com os dados da luta ligados, isso é automático.");
			ImGui::PushID("game");
			changed |= draw_game_settings();
			ImGui::PopID();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Meus combos", nullptr, 0)) {
			changed |= tab_my_combos();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Apar\xC3\xAAncia", nullptr, 0)) {
			changed |= tab_appearance();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Atalhos", nullptr, 0)) {
			changed |= tab_shortcuts();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	if (changed) save_config();
}

} // namespace

// O ReShade chama isto antes de descarregar o addon: grava as estatísticas e para a vigia rápida
extern "C" __declspec(dllexport) void AddonUninit(HMODULE, HMODULE)
{
	save_stats();
	kofc_game::stop_watch();
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
	switch (reason) {
	case DLL_PROCESS_ATTACH:
		if (!reshade::register_addon(module)) return FALSE;
		g_module = module;
		g.path = module_dir() + L"kof-combos.txt";
		g.path_utf8 = to_utf8(g.path);
		g.guide_path = module_dir() + L"kof-guia.txt";
		reshade::register_event<reshade::addon_event::reshade_overlay>(on_overlay);
		reshade::register_overlay(nullptr, on_settings);
		break;
	case DLL_PROCESS_DETACH:
		save_stats();
		finish_font();
		reshade::unregister_event<reshade::addon_event::reshade_overlay>(on_overlay);
		reshade::unregister_overlay(nullptr, on_settings);
		reshade::unregister_addon(module);
		break;
	}
	return TRUE;
}
