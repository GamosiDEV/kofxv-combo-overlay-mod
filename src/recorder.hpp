// Gravar um combo: transforma o que a pessoa apertou (e os hits do jogo) em notação, para o editor.
// Código portátil e testável. Usa as mesmas regras de comando da marcação dos passos (tracker).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kofc {

class ComboRecorder {
public:
	// Começa a esperar o primeiro botão
	void start();
	void cancel() { state_ = State::Idle; }
	bool active() const { return state_ == State::Waiting || state_ == State::Recording; }
	bool recording() const { return state_ == State::Recording; }
	bool finished() const { return state_ == State::Done; }

	// Uma amostra por quadro: direção já relativa ao lado do personagem, botões do jogo seguros, tempo e
	// hits do combo (-1 = sem os dados do jogo: termina depois de 1,5 s sem botão novo).
	void update(char dir, uint8_t held, double now_ms, int hits);

	// Depois de terminar: a notação ("2B, 2A > 236A") e quantos hits o combo deu (-1 = desconhecido)
	const std::string &notation() const { return notation_; }
	int hits() const { return max_hits_; }

private:
	enum class State { Idle, Waiting, Recording, Done };
	struct Sample {
		char dir;
		uint8_t held;
		double t;
	};
	struct Move {
		size_t first, last; // amostras do aperto (botões juntos entram no mesmo golpe)
		uint8_t buttons;
		int hits = 0; // hits que subiram enquanto este era o último golpe apertado
	};
	void finish();
	// prev / prev_text: o golpe anterior (o comando dele não vale de novo para este)
	std::string move_text(const Move &m, const Move *prev, const std::string &prev_text) const;

	State state_ = State::Idle;
	std::vector<Sample> samples_;
	std::vector<Move> moves_;
	uint8_t prev_held_ = 0;
	int last_hits_ = -1, max_hits_ = -1;
	bool had_hits_ = false;
	double last_press_ = 0.0;
	std::string notation_;
};

} // namespace kofc
