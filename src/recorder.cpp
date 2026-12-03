#include "recorder.hpp"
#include "inputs.hpp"
#include "notation.hpp"
#include "tracker.hpp"

#include <algorithm>
#include <cctype>

namespace kofc {
namespace {

constexpr double kFrame = 1000.0 / 60.0;
constexpr int kTogether = 4;           // quadros: botões apertados juntos (AC) viram um golpe só
constexpr double kNoHitsEnd = 1500.0;  // sem os dados do jogo: termina sem botão novo por este tempo
constexpr double kMaxLength = 15000.0; // nunca grava mais que isto

// Comandos tentados, do mais longo para o mais curto (o primeiro que bater vale)
const char *const kMotions[] = {"236236", "214214", "41236", "63214", "623", "421", "236", "214", "[4]6", "[2]8"};

std::string buttons_text(uint8_t mask) { return buttons_to_string(mask); }

} // namespace

void ComboRecorder::start()
{
	state_ = State::Waiting;
	samples_.clear();
	moves_.clear();
	prev_held_ = 0;
	last_hits_ = -1;
	max_hits_ = -1;
	had_hits_ = false;
	notation_.clear();
}

void ComboRecorder::update(char dir, uint8_t held, double now, int hits)
{
	if (!active()) return;
	const uint8_t pressed = static_cast<uint8_t>(held & ~prev_held_);
	prev_held_ = held;
	if (state_ == State::Waiting) {
		samples_.push_back({dir, held, now});
		if (samples_.size() > 120) samples_.erase(samples_.begin()); // guarda o comando antes do 1º botão
		if (!pressed) return;
		state_ = State::Recording;
		last_hits_ = hits;
	} else {
		samples_.push_back({dir, held, now});
	}
	const size_t idx = samples_.size() - 1;

	if (pressed) {
		// Botão perto do anterior (poucos quadros): mesmo golpe (AC, BD...)
		if (!moves_.empty() && now - samples_[moves_.back().first].t <= kTogether * kFrame && moves_.back().hits == 0) {
			moves_.back().buttons |= pressed;
			moves_.back().last = idx;
		} else {
			moves_.push_back({idx, idx, pressed, 0});
		}
		last_press_ = now;
	}

	// Hits: cada subida conta para o último golpe apertado; o combo acaba quando o contador volta a 0
	if (hits >= 0) {
		if (last_hits_ >= 0 && hits > last_hits_ && !moves_.empty()) {
			moves_.back().hits += hits - last_hits_;
			had_hits_ = true;
		}
		if (hits > max_hits_) max_hits_ = hits;
		const bool ended = had_hits_ && hits == 0 && last_hits_ > 0;
		last_hits_ = hits;
		if (ended) {
			finish();
			return;
		}
	}
	if ((hits < 0 && now - last_press_ > kNoHitsEnd) || now - samples_[0].t > kMaxLength) finish();
}

std::string ComboRecorder::move_text(const Move &m, const Move *prev, const std::string &prev_text) const
{
	const std::string buttons = buttons_text(m.buttons);
	// Especial: o mesmo teste da marcação dos passos, refeito com os quadros gravados até o botão. Com o
	// golpe anterior como 1º passo, o comando dele não vale de novo (a mesma regra da marcação).
	const size_t anchor = prev != nullptr ? prev->last : m.last;
	const size_t from = anchor > 90 ? anchor - 90 : 0;
	const size_t want = prev != nullptr ? 2 : 1;
	for (const char *motion : kMotions) {
		const std::string text = (prev != nullptr ? prev_text + ", " : std::string()) + motion + buttons;
		const std::vector<Step> steps = build_steps(tokenize(text));
		if (steps.size() != want) continue;
		ComboTracker t;
		t.reset(steps);
		ComboTracker::Event ev = ComboTracker::Event::None;
		for (size_t i = from; i <= m.last; ++i) {
			// botões já seguros antes do trecho não contam como apertados
			const uint8_t held = i == from ? 0 : samples_[i].held;
			ev = t.update(samples_[i].dir, held, samples_[i].t);
		}
		if (ev == ComboTracker::Event::Completed) return motion + buttons;
	}
	// Golpe normal: a direção na hora do botão (para baixo = agachado)
	const char d = samples_[m.first].dir;
	if (d == '1' || d == '2' || d == '3') return "2" + buttons;
	if (d == '6' || d == '4') return std::string(1, d) + buttons;
	return buttons;
}

void ComboRecorder::finish()
{
	state_ = State::Done;
	std::vector<const Move *> kept;
	for (const Move &m : moves_)
		if (!had_hits_ || m.hits > 0) kept.push_back(&m); // com os dados do jogo, só o que acertou
	std::string out, prev_text;
	for (size_t k = 0; k < kept.size(); ++k) {
		const std::string text = move_text(*kept[k], k > 0 ? kept[k - 1] : nullptr, prev_text);
		prev_text = text;
		if (k > 0) {
			// Especial depois de outro golpe: em geral é cancelado (>); o resto, ligado (,). É um rascunho.
			const bool special = !text.empty() && (text[0] == '[' || (text.size() > 2 && std::isdigit(static_cast<unsigned char>(text[1]))));
			out += special ? " > " : ", ";
		}
		out += text;
	}
	notation_ = out;
}

} // namespace kofc
