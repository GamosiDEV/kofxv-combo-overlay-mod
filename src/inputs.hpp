// Histórico de comandos e mapeamento de botões (o que você apertou no controle ou no teclado).
// Código portátil: a leitura do controle fica no addon; aqui só entram as amostras de cada quadro.
#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace kofc {

// Botões do jogo, como bits.
enum : uint8_t { kBtnA = 1, kBtnB = 2, kBtnC = 4, kBtnD = 8 };

// "AC" para kBtnA | kBtnC
std::string buttons_to_string(uint8_t mask);

// Direção no teclado numérico a partir dos eixos: x = -1 esquerda, +1 direita; y = -1 baixo, +1 cima.
char numpad_from_axes(int x, int y);

// Eixo digital de um analógico, com zona morta (valores de -32768 a 32767, como no XInput).
int axis_from_stick(int value, int deadzone);

// Entradas físicas. Controle (XInput): kPadBase + número do bit; gatilhos usam bits 16 e 17. Teclado: o código da tecla (1-254).
constexpr uint32_t kPadBase = 0x10000;
constexpr uint32_t kPadLeftTrigger = kPadBase + 16;
constexpr uint32_t kPadRightTrigger = kPadBase + 17;
inline bool is_pad_input(uint32_t id) { return id >= kPadBase; }

// Qual entrada física aperta quais botões do jogo (um atalho pode apertar mais de um, ex.: C+D).
struct ButtonMapping {
	struct Entry {
		uint32_t input;
		uint8_t buttons;
	};
	std::vector<Entry> entries;

	uint8_t buttons_for(const std::vector<uint32_t> &pressed) const;
	// Liga a entrada a esses botões, tirando ela de qualquer outro botão.
	void assign(uint32_t input, uint8_t buttons);
	// Tira todas as entradas que apertam exatamente esses botões.
	void clear_buttons(uint8_t buttons);
	// Entradas ligadas exatamente a esses botões.
	std::vector<uint32_t> inputs_for(uint8_t buttons) const;

	// Para o ReShade.ini: "65548:1 65549:2" (espaço: o ReShade usa vírgula para listas). A leitura aceita os dois.
	std::string to_string() const;
	static ButtonMapping from_string(const std::string &text);
};

// Teclas de direção do teclado (0 = não configurada).
struct KeyboardDirections {
	uint32_t up = 0, down = 0, left = 0, right = 0;
	bool configured() const { return up && down && left && right; }
	std::string to_string() const;
	static KeyboardDirections from_string(const std::string &text);
};

// Uma linha do histórico: a mesma direção e os mesmos botões seguros por um tempo.
struct HistoryEntry {
	char dir = '5';
	uint8_t held = 0;    // botões seguros
	uint8_t pressed = 0; // botões que começaram a ser apertados nesta linha
	double start_ms = 0.0;
	double end_ms = 0.0;
};

// Duração em quadros do jogo (60 por segundo), arredondada.
int frames_between(double start_ms, double end_ms);

class InputHistory {
public:
	explicit InputHistory(size_t capacity = 40) : capacity_(capacity) {}
	// Uma amostra por quadro. Abre uma linha nova quando a direção ou os botões mudam.
	void push(char dir, uint8_t buttons, double now_ms);
	void clear() { entries_.clear(); }
	const std::deque<HistoryEntry> &entries() const { return entries_; }

private:
	size_t capacity_;
	std::deque<HistoryEntry> entries_;
};

} // namespace kofc
