// Marcação dos passos do combo: confere o que você aperta contra o combo, passo a passo.
// Só olha os comandos (controle/teclado). Não sabe se o golpe saiu ou acertou.
// Código portátil e testável; os tempos são aproximados e ficam juntos em TrackerTiming.
#pragma once

#include "notation.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace kofc {

// Um passo: as direções (com o personagem virado para a direita) e os botões de um golpe.
struct Step {
	std::string motion; // "236", "2", "" = sem direção
	char hold = 0;      // golpe de carga: direção que precisa ficar segura antes ('4', '2'...), 0 = nenhuma
	// Opções de botões (ex.: "K/BD" tem duas). Cada opção é uma lista de botões apertados juntos;
	// cada botão é uma máscara do que serve ali (P = A ou C).
	std::vector<std::vector<uint8_t>> options;
	int first_token = 0, last_token = 0; // partes da notação que este passo ocupa (para destacar na tela)
};

std::vector<Step> build_steps(const std::vector<Token> &tokens);
// Para os testes: "2:B | 2:A | 236:AC"
std::string describe_steps(const std::vector<Step> &steps);

// Tempos em quadros do jogo (60 por segundo). Aproximados: o KOF XV não publica os valores exatos.
struct TrackerTiming {
	int together = 4;          // botões "juntos" (AC) com até esta diferença
	int motion_to_button = 10; // última direção do golpe até o botão
	int motion_step = 12;      // entre uma direção e a próxima do mesmo golpe
	int charge = 30;           // golpe de carga: tempo segurando a direção
	int recent_dir = 3;        // golpe normal com direção (2B): direção nos últimos quadros
	int restart_gap = 18;      // apertar o 1º golpe de novo depois disto recomeça a tentativa
	double drop_ms = 1500.0;   // sem avançar por este tempo = caiu
};

class ComboTracker {
public:
	enum class Event { None, Advanced, Completed, Dropped };

	void reset(std::vector<Step> steps);
	void reset_counts();
	// Uma amostra por quadro: direção já relativa ao lado do personagem e botões do jogo seguros.
	Event update(char dir, uint8_t held, double now_ms);

	size_t current() const { return current_; } // próximo passo a fazer
	size_t size() const { return steps_.size(); }
	const std::vector<Step> &steps() const { return steps_; }
	bool in_attempt() const { return current_ > 0; }
	int attempts() const { return attempts_; }
	int completions() const { return completions_; }
	int last_drop_step() const { return last_drop_step_; }
	const std::vector<int> &drops() const { return drops_; } // quedas por passo
	TrackerTiming timing;

private:
	struct DirEntry {
		char dir;
		double start, end;
	};
	struct Press {
		uint8_t mask;
		double time;
	};
	bool matches(const Step &step, double now, bool pressed_now) const;
	bool match_motion(const Step &step, double now) const;
	double frames(int n) const { return n * 1000.0 / 60.0; }
	void drop(size_t at);

	std::vector<Step> steps_;
	size_t current_ = 0;
	std::deque<DirEntry> dirs_;
	std::deque<Press> presses_;
	uint8_t prev_held_ = 0;
	double last_match_ = -1e18;
	int attempts_ = 0, completions_ = 0, last_drop_step_ = -1;
	std::vector<int> drops_;
};

} // namespace kofc
