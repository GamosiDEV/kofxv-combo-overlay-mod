#include "tracker.hpp"
#include "inputs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kofc {
namespace {

// "AC" -> [A],[C]; "P" -> [A|C]; "K" -> [B|D]
std::vector<uint8_t> slots_of(const std::string &buttons)
{
	std::vector<uint8_t> slots;
	for (char c : buttons) {
		switch (c) {
		case 'A': slots.push_back(kBtnA); break;
		case 'B': slots.push_back(kBtnB); break;
		case 'C': slots.push_back(kBtnC); break;
		case 'D': slots.push_back(kBtnD); break;
		case 'P': slots.push_back(kBtnA | kBtnC); break;
		case 'K': slots.push_back(kBtnB | kBtnD); break;
		default: break;
		}
	}
	return slots;
}

std::string slot_name(uint8_t slot)
{
	if (slot == (kBtnA | kBtnC)) return "P";
	if (slot == (kBtnB | kBtnD)) return "K";
	return buttons_to_string(slot);
}

// Folga das direções num golpe especial: uma direção reta também vale pela diagonal vizinha
// (em 236, o ↓ pode ser ↙ ou ↘).
bool accepts(char required, char actual, bool lenient)
{
	if (required == actual) return true;
	if (!lenient) return false;
	switch (required) {
	case '2': return actual == '1' || actual == '3';
	case '4': return actual == '1' || actual == '7';
	case '6': return actual == '3' || actual == '9';
	case '8': return actual == '7' || actual == '9';
	default: return false;
	}
}

} // namespace

std::vector<Step> build_steps(const std::vector<Token> &tokens)
{
	std::vector<Step> steps;
	std::string motion;
	char hold = 0;
	bool crouch = false, pending_or = false;
	int first = -1;

	auto clear = [&] {
		motion.clear();
		hold = 0;
		crouch = false;
		first = -1;
	};
	// Direções sem botão antes de um conector (ex.: "66 >"): vira um passo só de direção.
	auto flush_motion = [&](int last) {
		if (!motion.empty() || hold) {
			Step s;
			s.motion = motion;
			s.hold = hold;
			s.first_token = first;
			s.last_token = last;
			steps.push_back(s);
		}
		clear();
	};

	for (int i = 0; i < static_cast<int>(tokens.size()); ++i) {
		const Token &t = tokens[static_cast<size_t>(i)];
		switch (t.kind) {
		case TokenKind::Motion:
			if (first < 0) first = i;
			motion += t.text;
			break;
		case TokenKind::Hold:
			if (first < 0) first = i;
			hold = t.text.empty() ? 0 : t.text[0];
			break;
		case TokenKind::Prefix:
			if (first < 0) first = i;
			if (t.text == "agachado") crouch = true;
			break;
		case TokenKind::Buttons: {
			// "K/BD": a segunda opção de botões do mesmo golpe
			if (pending_or && !steps.empty() && motion.empty() && !hold) {
				steps.back().options.push_back(slots_of(t.text));
				steps.back().last_token = i;
				pending_or = false;
				clear();
				break;
			}
			pending_or = false;
			Step s;
			s.motion = motion.empty() && crouch ? "2" : motion;
			s.hold = hold;
			s.options.push_back(slots_of(t.text));
			s.first_token = first < 0 ? i : first;
			s.last_token = i;
			steps.push_back(s);
			clear();
			break;
		}
		case TokenKind::Label:
			if (t.text == "corre") { // run: frente, frente
				flush_motion(i - 1);
				Step s;
				s.motion = "66";
				s.first_token = s.last_token = i;
				steps.push_back(s);
			}
			break;
		case TokenKind::Repeat:
			if (!steps.empty()) {
				const int n = std::atoi(t.text.c_str() + 1); // "x3" -> 3; "x2-3" -> 2
				const Step copy = steps.back();
				for (int k = 1; k < n && k < 10; ++k) steps.push_back(copy);
			}
			break;
		case TokenKind::Or:
			pending_or = true;
			break;
		case TokenKind::Link:
		case TokenKind::Cancel:
		case TokenKind::SuperCancel:
		case TokenKind::Chain:
			flush_motion(i - 1);
			pending_or = false;
			break;
		default:
			break;
		}
	}
	flush_motion(static_cast<int>(tokens.size()) - 1);
	return steps;
}

std::string describe_steps(const std::vector<Step> &steps)
{
	std::string out;
	for (const Step &s : steps) {
		if (!out.empty()) out += " | ";
		if (s.hold) out += std::string("[") + s.hold + "]";
		out += s.motion + ":";
		for (size_t o = 0; o < s.options.size(); ++o) {
			if (o) out += '/';
			for (uint8_t slot : s.options[o]) out += slot_name(slot);
		}
	}
	return out;
}

bool step_needs_hit(const Step &step)
{
	for (const std::vector<uint8_t> &option : step.options) {
		const bool ab = option.size() == 2 && option[0] == kBtnA && option[1] == kBtnB;
		const bool bc = option.size() == 2 && option[0] == kBtnB && option[1] == kBtnC;
		if (!ab && !bc) return true;
	}
	return false;
}

void ComboTracker::reset(std::vector<Step> steps)
{
	steps_ = std::move(steps);
	current_ = 0;
	dirs_.clear();
	presses_.clear();
	prev_held_ = 0;
	last_match_ = last_progress_ = unclaimed_hit_ = -1e18;
	last_hits_ = -1;
	reset_counts();
}

void ComboTracker::reset_counts()
{
	attempts_ = completions_ = 0;
	last_drop_step_ = -1;
	last_drop_reason_ = DropReason::None;
	drops_.assign(steps_.size(), 0);
	good_.assign(steps_.size(), TimeRange{});
	clear_times();
	current_ = confirmed_ = 0;
	pending_since_ = -1.0;
	finishing_ = reserve_ = false;
}

void ComboTracker::clear_times()
{
	press_ms_.assign(steps_.size(), -1.0);
	hit_ms_.assign(steps_.size(), -1.0);
	times_.assign(steps_.size(), kNoTime);
	from_hit_.assign(steps_.size(), false);
}

void ComboTracker::drop(size_t at, DropReason why)
{
	if (at >= steps_.size() && !steps_.empty()) at = steps_.size() - 1;
	if (at < drops_.size()) drops_[at]++;
	last_drop_step_ = static_cast<int>(at);
	last_drop_reason_ = why;
	current_ = confirmed_ = 0;
	pending_since_ = -1.0;
	finishing_ = reserve_ = false;
}

ComboTracker::Event ComboTracker::finish()
{
	// Guarda os tempos desta tentativa, que saiu inteira
	for (size_t k = 1; k < times_.size() && k < good_.size(); ++k) {
		if (times_[k] == kNoTime) continue;
		TimeRange &r = good_[k];
		r.min = r.count == 0 ? times_[k] : std::min(r.min, times_[k]);
		r.max = r.count == 0 ? times_[k] : std::max(r.max, times_[k]);
		r.count++;
	}
	completions_++;
	current_ = confirmed_ = 0;
	pending_since_ = -1.0;
	finishing_ = reserve_ = false;
	return Event::Completed;
}

ComboTracker::Event ComboTracker::update(char dir, uint8_t held, double now, int hits)
{
	const uint8_t pressed = static_cast<uint8_t>(held & ~prev_held_);
	prev_held_ = held;

	bool dir_changed = false;
	if (dirs_.empty() || dirs_.back().dir != dir) {
		if (!dirs_.empty()) dirs_.back().end = now;
		dirs_.push_back({dir, now, now});
		dir_changed = true;
	} else {
		dirs_.back().end = now;
	}
	while (dirs_.size() > 2 && dirs_.front().end < now - 3000.0) dirs_.pop_front();
	if (pressed) presses_.push_back({pressed, now});
	while (!presses_.empty() && presses_.front().time < now - 1000.0) presses_.pop_front();

	if (steps_.empty()) {
		last_hits_ = hits;
		return Event::None;
	}

	// Hits do jogo: subiu = os golpes apertados acertaram; voltou a 0 no meio = o combo caiu.
	const int before = last_hits_;
	last_hits_ = hits;
	if (hits < 0) {
		confirmed_ = current_; // sem os dados do jogo, apertou = conta
		pending_since_ = -1.0;
		finishing_ = false;
	} else if (current_ > 0) {
		if (before >= 0 && hits > before) {
			// Sem golpe esperando: pode ser um golpe que o jogo soltou e eu ainda não reconheci.
			if (confirmed_ == current_ && !finishing_) unclaimed_hit_ = now;
			for (size_t i = confirmed_; i < current_ && i < hit_ms_.size(); ++i)
				if (hit_ms_[i] < 0.0) hit_ms_[i] = now;
			confirmed_ = current_;
			pending_since_ = -1.0;
			reserve_ = false; // acertou de verdade
			last_progress_ = now; // não mexe em last_match_: o comando do próximo golpe pode já ter começado
			if (finishing_) return finish();
		} else if (before > 0 && hits == 0 && confirmed_ > 0) {
			if (reserve_ && finishing_) return finish(); // o último golpe tinha acertado antes de eu reconhecer
			drop(reserve_ ? current_ : confirmed_, DropReason::Broke);
			return Event::Dropped;
		}
		if (pending_since_ >= 0.0 && now > pending_deadline_) {
			if (reserve_) { // o hit dele tinha chegado antes do botão
				confirmed_ = current_;
				pending_since_ = -1.0;
				reserve_ = false;
				if (finishing_) return finish();
			} else {
				drop(confirmed_, DropReason::NoHit);
				return Event::Dropped;
			}
		}
	}
	if (finishing_) return Event::None; // esperando o último golpe acertar

	Event ev = Event::None;
	// Parou de apertar. Com os hits do jogo, enquanto o combo está de pé (hits > 0) não conta o tempo.
	const bool alive = hits > 0 && confirmed_ == current_;
	// Só preparou até agora (BC do MAX, AB, corrida): dá para começar o combo com calma
	bool setup_only = current_ > 0;
	for (size_t k = 0; k < current_ && k < steps_.size(); ++k) setup_only = setup_only && !step_needs_hit(steps_[k]);
	const double stop_after = setup_only ? timing.setup_wait_ms : timing.drop_ms;
	// Golpe apertado esperando o acerto (o super demora a acertar): quem decide é a espera dele, não esta
	const bool waiting_hit = hits >= 0 && pending_since_ >= 0.0;
	if (current_ > 0 && !alive && !waiting_hit && now - std::max(last_match_, last_progress_) > stop_after) {
		drop(current_, DropReason::Stopped);
		ev = Event::Dropped;
	}

	const Step &step = steps_[current_];
	// Só confere quando algo novo acontece: botão apertado, ou direção mudou num passo só de direção.
	// Num especial, o botão pode vir um pouco antes de completar o comando (o jogo guarda o botão).
	bool early_button = false;
	if (!pressed && dir_changed && !step.options.empty() && (step.motion.size() >= 2 || step.hold))
		for (const Press &p : presses_)
			if (p.time > last_match_ && p.time >= now - frames(timing.button_early)) early_button = true;
	if (!pressed && !early_button && !(dir_changed && step.options.empty())) return ev;

	if (matches(step, now, pressed != 0 || early_button)) {
		if (current_ == 0) attempts_++;
		pressed_step(step, now);
		if (current_ == steps_.size()) {
			if (confirmed_ == current_) return finish();
			finishing_ = true;
		}
		return ev == Event::Dropped ? ev : Event::Advanced;
	}

	// No meio do combo, apertou o primeiro golpe de novo depois de uma pausa: era uma tentativa nova.
	if (current_ > 0 && pressed && now - last_match_ > frames(timing.restart_gap) && matches(steps_[0], now, true)) {
		drop(current_, DropReason::Restarted);
		attempts_++;
		pressed_step(steps_[0], now);
		if (steps_.size() == 1) {
			if (confirmed_ == current_) {
				finish();
				return Event::Completed;
			}
			finishing_ = true;
		}
		return Event::Dropped;
	}
	return ev;
}

void ComboTracker::pressed_step(const Step &step, double now)
{
	// Tempo deste passo: do acerto do anterior (ou do botão dele) até agora
	const size_t k = current_;
	if (k == 0) clear_times();
	if (k < press_ms_.size()) {
		press_ms_[k] = now;
		if (k > 0) {
			const bool from_hit = hit_ms_[k - 1] >= 0.0;
			const double base = from_hit ? hit_ms_[k - 1] : press_ms_[k - 1];
			if (base >= 0.0) {
				times_[k] = static_cast<int>(std::lround((now - base) * 60.0 / 1000.0));
				from_hit_[k] = from_hit;
			}
		}
	}
	current_++;
	last_match_ = last_progress_ = now;
	if (last_hits_ < 0) confirmed_ = current_;
	else if (step_needs_hit(step)) {
		// Super/climax: a animação atrasa o acerto, então espera mais (vale também se um golpe antes ainda espera)
		const double wait = step.motion.size() >= 6 ? timing.hit_wait_super_ms : timing.hit_wait_ms;
		if (pending_since_ >= 0.0) pending_deadline_ = std::max(pending_deadline_, now + wait);
		if (pending_since_ < 0.0) {
			pending_since_ = now;
			pending_deadline_ = now + wait;
			reserve_ = now - unclaimed_hit_ <= frames(timing.hit_early);
			if (reserve_ && k < hit_ms_.size()) hit_ms_[k] = unclaimed_hit_;
			unclaimed_hit_ = -1e18;
		}
	} else if (pending_since_ < 0.0) {
		confirmed_ = current_; // não precisa acertar e nada antes está esperando
	}
}

bool ComboTracker::matches(const Step &step, double now, bool pressed_now) const
{
	if (!step.options.empty()) {
		if (!pressed_now) return false;
		// Botões apertados agora e nos últimos quadros (juntos), depois do passo anterior.
		const double floor = std::max(now - frames(timing.together), last_match_ + 0.001);
		uint8_t pressed = 0;
		for (const Press &p : presses_)
			if (p.time >= floor && p.time <= now) pressed |= p.mask;
		bool any = false;
		for (const std::vector<uint8_t> &option : step.options) {
			uint8_t available = pressed;
			bool ok = !option.empty();
			for (uint8_t slot : option) {
				const uint8_t m = static_cast<uint8_t>(available & slot);
				if (!m) {
					ok = false;
					break;
				}
				available = static_cast<uint8_t>(available & ~(m & -m)); // usa um botão por vez
			}
			if (ok) {
				any = true;
				break;
			}
		}
		if (!any) return false;
	}
	if (step.motion.empty() && !step.hold) return true;
	return match_motion(step, now);
}

bool ComboTracker::match_motion(const Step &step, double now) const
{
	const std::string &m = step.motion;
	if (dirs_.empty()) return false;

	// Golpe normal com direção (2B, 6B): a direção dos últimos quadros. 2 aceita as diagonais de baixo; 5 aceita frente e trás.
	if (m.size() == 1 && !step.hold) {
		const char req = m[0];
		const double floor = now - frames(timing.recent_dir);
		for (auto it = dirs_.rbegin(); it != dirs_.rend(); ++it) {
			const char d = it->dir;
			const bool ok = req == '2' ? (d == '1' || d == '2' || d == '3') : req == '5' ? (d == '4' || d == '5' || d == '6') : d == req;
			if (ok) return true;
			if (it->start < floor) break;
		}
		return false;
	}

	const int last = static_cast<int>(dirs_.size()) - 1;
	int cur = -1;
	if (!m.empty()) {
		// Última direção do golpe: perto do botão e feita depois do passo anterior.
		const double floor = now - frames(timing.motion_to_button);
		const double fresh = last_match_; // a meia-lua do golpe anterior não vale de novo
		for (int i = last; i >= 0; --i) {
			const DirEntry &e = dirs_[static_cast<size_t>(i)];
			if (e.end < floor) break;
			if (accepts(m.back(), e.dir, true) && e.start > fresh) {
				cur = i;
				break;
			}
		}
		if (cur < 0) return false;
		// As anteriores, em ordem, cada uma perto da seguinte.
		for (int k = static_cast<int>(m.size()) - 2; k >= 0; --k) {
			int found = -1;
			const double limit = dirs_[static_cast<size_t>(cur)].start - frames(timing.motion_step);
			for (int i = cur - 1; i >= 0; --i) {
				const DirEntry &e = dirs_[static_cast<size_t>(i)];
				if (e.end < limit) break;
				if (accepts(m[static_cast<size_t>(k)], e.dir, true)) {
					found = i;
					break;
				}
			}
			if (found < 0) return false;
			cur = found;
		}
	} else {
		cur = last;
	}

	if (step.hold) {
		// Carga: a direção ficou segura tempo suficiente, terminando pouco antes do golpe começar.
		const double limit = dirs_[static_cast<size_t>(cur)].start - frames(timing.motion_step);
		double total = 0.0;
		bool started = false;
		for (int i = cur - 1; i >= 0; --i) {
			const DirEntry &e = dirs_[static_cast<size_t>(i)];
			const bool ok = accepts(step.hold, e.dir, true);
			if (!started) {
				if (e.end < limit) return false;
				if (!ok) continue;
				started = true;
			}
			if (!ok) break;
			total += e.end - e.start;
			if (total >= frames(timing.charge)) return true;
		}
		return false;
	}
	return true;
}

} // namespace kofc
