#include "hotkeys.hpp"

#include <cstdlib>

namespace kofc {
namespace {

// Códigos das teclas F do Windows (VK_F3 = 0x72 ...)
constexpr uint32_t F3 = 0x72, F4 = 0x73, F5 = 0x74, F6 = 0x75, F7 = 0x76, F8 = 0x77, F9 = 0x78;

const ActionInfo kActions[kActionCount] = {
	{"KeyToggleVisible", "Mostrar / esconder a caixa", "esconder", {F5, false, false, false}},
	{"KeyToggleMemory", "Modo memória (liga / desliga)", "modo memória", {F5, false, true, false}},
	{"KeyPrevCombo", "Combo anterior", "combo", {F6, false, false, false}},
	{"KeyNextCombo", "Próximo combo", "combo", {F7, false, false, false}},
	{"KeyPrevCategory", "Categoria anterior (barras)", "barras", {F6, true, false, false}},
	{"KeyNextCategory", "Próxima categoria (barras)", "barras", {F7, true, false, false}},
	{"KeyPrevCharacter", "Personagem anterior", "personagem", {F6, false, true, false}},
	{"KeyNextCharacter", "Próximo personagem", "personagem", {F7, false, true, false}},
	{"KeyNextOption", "Trocar a opção de início", "opção de início", {F3, false, false, false}},
	{"KeyNextOption2", "Trocar a 2ª opção de início", "2ª opção", {F3, false, true, false}},
	{"KeyToggleDetails", "Como executar, dica e notas", "como executar", {F4, false, false, false}},
	{"KeyMirror", "Trocar de lado (P1 / P2)", "lado", {F8, false, false, false}},
	{"KeyToggleHistory", "Histórico de comandos", "comandos", {F9, false, false, false}},
	{"KeyCalibrate", "Configurar os botões", "botões", {F9, false, true, false}},
	{"KeyToggleFavorite", "Favoritar / tirar dos favoritos", "favoritar", {F4, true, false, false}},
	{"KeyToggleRoutine", "Rotina de treino (liga / desliga)", "rotina", {F5, true, false, false}},
	{"KeyRecordCombo", "Gravar um combo (começa / cancela)", "gravar", {F9, true, false, false}},
};

} // namespace

const ActionInfo &action_info(Action action)
{
	const int i = static_cast<int>(action);
	return kActions[i >= 0 && i < kActionCount ? i : 0];
}

std::string hotkey_to_config(const Hotkey &key)
{
	return std::to_string(key.vk) + ' ' + (key.ctrl ? '1' : '0') + ' ' + (key.shift ? '1' : '0') + ' ' + (key.alt ? '1' : '0');
}

bool hotkey_from_config(const std::string &text, Hotkey &out)
{
	long values[4] = {-1, 0, 0, 0};
	const char *p = text.c_str();
	for (long &v : values) {
		while (*p == ' ' || *p == ',') ++p;
		if (*p == '\0') break;
		char *end = nullptr;
		v = std::strtol(p, &end, 10);
		if (end == p) return false;
		p = end;
	}
	if (values[0] < 0 || values[0] > 254 || (values[0] != 0 && is_modifier_or_mouse(static_cast<uint32_t>(values[0])))) return false;
	out.vk = static_cast<uint32_t>(values[0]);
	out.ctrl = values[1] != 0;
	out.shift = values[2] != 0;
	out.alt = values[3] != 0;
	return true;
}

std::string hotkey_label(const Hotkey &key, const std::string &key_name)
{
	if (key.empty()) return "nenhum";
	std::string out;
	if (key.ctrl) out += "Ctrl+";
	if (key.shift) out += "Shift+";
	if (key.alt) out += "Alt+";
	return out + key_name;
}

bool is_modifier_or_mouse(uint32_t vk)
{
	return (vk >= 0x01 && vk <= 0x06) || (vk >= 0x10 && vk <= 0x12) || (vk >= 0xA0 && vk <= 0xA5) || vk == 0x5B || vk == 0x5C;
}

} // namespace kofc
