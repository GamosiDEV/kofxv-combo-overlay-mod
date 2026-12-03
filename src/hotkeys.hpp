// Atalhos do overlay, configuráveis pelo menu do ReShade. Código portátil (só números das teclas do Windows).
#pragma once

#include <cstdint>
#include <string>

namespace kofc {

struct Hotkey {
	uint32_t vk = 0; // código da tecla no Windows (0 = sem atalho)
	bool ctrl = false, shift = false, alt = false;
	bool empty() const { return vk == 0; }
	bool operator==(const Hotkey &o) const { return vk == o.vk && ctrl == o.ctrl && shift == o.shift && alt == o.alt; }
	bool operator!=(const Hotkey &o) const { return !(*this == o); }
};

enum class Action : int {
	ToggleVisible,
	ToggleMemory,
	PrevCombo,
	NextCombo,
	PrevCategory,
	NextCategory,
	PrevCharacter,
	NextCharacter,
	NextOption,
	NextOption2,
	ToggleDetails,
	Mirror,
	ToggleHistory,
	Calibrate,
	ToggleFavorite,
	ToggleRoutine,
	RecordCombo,
	Count
};
constexpr int kActionCount = static_cast<int>(Action::Count);

struct ActionInfo {
	const char *config_key; // chave no ReShade.ini
	const char *label;      // nome no menu
	const char *short_label;// nome curto no rodapé da caixa
	Hotkey def;             // atalho padrão
};
const ActionInfo &action_info(Action action);

// ReShade.ini: "117 0 1 0" (tecla, ctrl, shift, alt). Separado por espaço porque o ReShade usa vírgula para listas.
std::string hotkey_to_config(const Hotkey &key);
bool hotkey_from_config(const std::string &text, Hotkey &out);

// "Ctrl+Shift+F6"; key_name é o nome da tecla sem modificadores ("F6")
std::string hotkey_label(const Hotkey &key, const std::string &key_name);

// Teclas que não servem sozinhas como atalho (modificadores, botões do mouse).
bool is_modifier_or_mouse(uint32_t vk);

} // namespace kofc
