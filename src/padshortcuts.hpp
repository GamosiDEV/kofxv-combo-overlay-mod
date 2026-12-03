// Atalhos pelo controle: segurar um botão de atalho (Back/Share, por padrão) e apertar outro.
// Código portátil e testável; a leitura do controle fica no addon.
#pragma once

#include "inputs.hpp"

#include <cstdint>
#include <vector>

namespace kofc {

enum class PadAction {
	None,
	PrevCombo,      // direcional esquerda
	NextCombo,      // direcional direita
	PrevCategory,   // direcional cima
	NextCategory,   // direcional baixo
	PrevCharacter,  // LB
	NextCharacter,  // RB
	ToggleDetails,  // Y / Triângulo
	ToggleMemory,   // X / Quadrado
	NextOption,     // B / Bola
	ToggleVisible,  // A / Cruz
	ToggleFavorite, // L3
	ToggleRoutine,  // R3
};

// Botões do XInput (bits de wButtons), como entradas físicas (kPadBase + bit)
constexpr uint32_t kPadUp = kPadBase + 0, kPadDown = kPadBase + 1, kPadLeft = kPadBase + 2, kPadRight = kPadBase + 3;
constexpr uint32_t kPadStart = kPadBase + 4, kPadBack = kPadBase + 5, kPadL3 = kPadBase + 6, kPadR3 = kPadBase + 7;
constexpr uint32_t kPadLB = kPadBase + 8, kPadRB = kPadBase + 9;
constexpr uint32_t kPadA = kPadBase + 12, kPadB = kPadBase + 13, kPadX = kPadBase + 14, kPadY = kPadBase + 15;

// Ação de cada botão quando o de atalho está seguro (None = nenhuma)
PadAction pad_action_for(uint32_t input);

class PadShortcuts {
public:
	bool enabled = true;
	uint32_t hold = kPadBack; // botão de segurar

	// Uma amostra por quadro com as entradas apertadas. Devolve a ação do botão que acabou de ser
	// apertado com o de atalho seguro (no máximo uma por quadro).
	PadAction update(const std::vector<uint32_t> &pressed);
	// O botão de atalho está seguro: os outros botões são atalhos, não golpes (a marcação deve ignorar)
	bool holding() const { return holding_; }

private:
	std::vector<uint32_t> prev_;
	bool holding_ = false;
};

} // namespace kofc
