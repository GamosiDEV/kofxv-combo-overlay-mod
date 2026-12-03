// Marcação dos passos do combo: confere o que você aperta contra o combo, passo a passo.
// Olha os comandos (controle/teclado). Quando recebe os hits do jogo, também confere se cada golpe acertou.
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
// O golpe precisa acertar para contar? Não para passos só de direção (corrida), AB (rolamento) e BC (MAX).
bool step_needs_hit(const Step &step);

// Tempos em quadros do jogo (60 por segundo). Aproximados: o KOF XV não publica os valores exatos.
struct TrackerTiming {
	int together = 4;          // botões "juntos" (AC) com até esta diferença
	int motion_to_button = 10; // última direção do golpe até o botão
	int motion_step = 12;      // entre uma direção e a próxima do mesmo golpe
	int charge = 30;           // golpe de carga: tempo segurando a direção
	int recent_dir = 3;        // golpe normal com direção (2B): direção nos últimos quadros
	int restart_gap = 18;      // apertar o 1º golpe de novo depois disto recomeça a tentativa
	double drop_ms = 1500.0;   // sem avançar por este tempo = caiu
	double hit_wait_ms = 1000.0; // com os hits do jogo: golpe apertado sem acertar por este tempo = não acertou
	double hit_wait_super_ms = 3000.0; // super/climax (comando de 6 direções ou mais): a animação atrasa o acerto
	double setup_wait_ms = 10000.0;    // depois de só preparar (BC do MAX, AB, corrida), quanto esperar o 1º golpe
	int button_early = 4; // especial: botão apertado até isto antes de completar o comando também vale
	int hit_early = 12;   // hit que chegou sem golpe esperando, até isto antes do botão: reserva para o golpe
};

class ComboTracker {
public:
	enum class Event { None, Advanced, Completed, Dropped };
	enum class DropReason {
		None,
		Stopped,  // parou de apertar no meio
		Restarted, // recomeçou do primeiro golpe
		NoHit,    // apertou, mas o golpe não acertou (defendeu ou errou)
		Broke,    // os hits voltaram a 0 no meio do combo
	};

	void reset(std::vector<Step> steps);
	void reset_counts();
	// Uma amostra por quadro: direção já relativa ao lado do personagem e botões do jogo seguros.
	// hits = hits do combo que o jogador está dando, lido do jogo; -1 = não sei (só confere os comandos).
	Event update(char dir, uint8_t held, double now_ms, int hits = -1);

	size_t current() const { return current_; } // próximo passo a fazer (passos antes dele foram apertados)
	size_t confirmed() const { return confirmed_; } // passos que acertaram (sem os hits do jogo = os apertados)
	bool using_hits() const { return last_hits_ >= 0; }
	DropReason last_drop_reason() const { return last_drop_reason_; }
	size_t size() const { return steps_.size(); }
	const std::vector<Step> &steps() const { return steps_; }
	bool in_attempt() const { return current_ > 0; }
	int attempts() const { return attempts_; }
	int completions() const { return completions_; }
	int last_drop_step() const { return last_drop_step_; }
	const std::vector<int> &drops() const { return drops_; } // quedas por passo

	// Tempo de cada passo, em quadros: do acerto do golpe anterior até o botão deste; sem esse acerto
	// conhecido, do botão anterior até o deste. kNoTime = não medido. É o da tentativa atual (ou da última)
	// e fica até a próxima começar.
	static constexpr int kNoTime = -100000;
	const std::vector<int> &times() const { return times_; }
	const std::vector<bool> &times_from_hit() const { return from_hit_; }
	// Faixa dos tempos de cada passo nas tentativas que saíram inteiras
	struct TimeRange {
		int min = 0, max = 0, count = 0;
	};
	const std::vector<TimeRange> &good_times() const { return good_; }
	// Faixas guardadas de sessões anteriores (só se o combo tiver o mesmo número de passos)
	void set_good_times(const std::vector<TimeRange> &good)
	{
		if (good.size() == steps_.size()) good_ = good;
	}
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
	void drop(size_t at, DropReason why);
	Event finish();
	void pressed_step(const Step &step, double now);
	void clear_times();

	std::vector<Step> steps_;
	size_t current_ = 0;
	std::deque<DirEntry> dirs_;
	std::deque<Press> presses_;
	uint8_t prev_held_ = 0;
	double last_match_ = -1e18;    // último passo reconhecido (comandos e botões depois dele são novos)
	double last_progress_ = -1e18; // último passo ou acerto (para o tempo de "parou no meio")
	double unclaimed_hit_ = -1e18; // hit que chegou sem nenhum golpe esperando
	// O golpe esperando tem um hit adiantado de reserva (o jogo soltou o golpe antes de eu reconhecer o
	// comando). Só vale se o hit dele não chegar: assim, quando o golpe acerta de verdade, é esse hit que conta.
	bool reserve_ = false;
	int attempts_ = 0, completions_ = 0, last_drop_step_ = -1;
	size_t confirmed_ = 0;
	int last_hits_ = -1;
	double pending_since_ = -1.0; // quando foi apertado o 1º golpe que ainda não acertou (-1 = nenhum)
	double pending_deadline_ = 0.0; // até quando esperar o acerto (super espera mais)
	bool finishing_ = false;      // todos apertados, esperando o último acertar
	DropReason last_drop_reason_ = DropReason::None;
	std::vector<int> drops_;
	std::vector<double> press_ms_, hit_ms_; // quando cada passo foi apertado / acertou (-1 = ainda não)
	std::vector<int> times_;
	std::vector<bool> from_hit_;
	std::vector<TimeRange> good_;
};

} // namespace kofc
