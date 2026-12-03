#include "stats.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace kofc {
namespace {

std::vector<std::string> split(const std::string &s, char sep)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (true) {
		const size_t end = s.find(sep, pos);
		out.push_back(s.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
		if (end == std::string::npos) break;
		pos = end + 1;
	}
	return out;
}

int to_int(const std::string &s) { return std::atoi(s.c_str()); }

} // namespace

void StatsBook::record(const std::string &key, const std::string &date, int nsteps, bool completed, int drop_step, const std::vector<int> &times)
{
	ComboStats &c = combos_[key];
	const size_t n = nsteps > 0 ? static_cast<size_t>(nsteps) : 0;
	// O combo mudou de tamanho (outra opção de início, combo editado): quedas e tempos por passo recomeçam
	if (c.drops.size() != n) {
		c.drops.assign(n, 0);
		c.good.assign(n, StepTimes{});
	}
	c.attempts++;
	auto &day = c.days[date];
	day.first++;
	if (completed) {
		c.completions++;
		day.second++;
		for (size_t k = 1; k < n && k < times.size(); ++k) {
			if (times[k] < -1000) continue;
			StepTimes &t = c.good[k];
			t.min = t.count == 0 ? times[k] : std::min(t.min, times[k]);
			t.max = t.count == 0 ? times[k] : std::max(t.max, times[k]);
			t.count++;
		}
	} else if (drop_step >= 0 && static_cast<size_t>(drop_step) < n) {
		c.drops[static_cast<size_t>(drop_step)]++;
	}
	while (c.days.size() > kMaxDays) c.days.erase(c.days.begin()); // as datas "AAAA-MM-DD" ficam em ordem
}

const ComboStats *StatsBook::find(const std::string &key) const
{
	const auto it = combos_.find(key);
	return it == combos_.end() ? nullptr : &it->second;
}

std::string StatsBook::to_string() const
{
	std::ostringstream out;
	out << "# KOF Combos - estatisticas de treino (versao 1). Pode apagar este arquivo para zerar tudo.\n";
	for (const auto &[key, c] : combos_) {
		out << key << '\t' << c.attempts << '\t' << c.completions << '\t';
		for (size_t k = 0; k < c.drops.size(); ++k) out << (k ? "," : "") << c.drops[k];
		out << '\t';
		bool first = true;
		for (size_t k = 0; k < c.good.size(); ++k) {
			if (c.good[k].count == 0) continue;
			out << (first ? "" : ";") << k << '=' << c.good[k].min << ".." << c.good[k].max << 'x' << c.good[k].count;
			first = false;
		}
		out << '\t';
		first = true;
		for (const auto &[day, v] : c.days) {
			out << (first ? "" : ";") << day << '=' << v.first << '/' << v.second;
			first = false;
		}
		out << '\n';
	}
	return out.str();
}

StatsBook StatsBook::from_string(const std::string &text)
{
	StatsBook book;
	for (std::string line : split(text, '\n')) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;
		const std::vector<std::string> f = split(line, '\t');
		if (f.size() < 3 || f[0].empty()) continue;
		ComboStats c;
		c.attempts = to_int(f[1]);
		c.completions = to_int(f[2]);
		if (f.size() > 3 && !f[3].empty())
			for (const std::string &d : split(f[3], ',')) c.drops.push_back(to_int(d));
		c.good.assign(c.drops.size(), StepTimes{});
		if (f.size() > 4 && !f[4].empty())
			for (const std::string &item : split(f[4], ';')) {
				// "2=4..9x5"
				const size_t eq = item.find('='), dots = item.find(".."), x = item.rfind('x');
				if (eq == std::string::npos || dots == std::string::npos || x == std::string::npos || x < dots) continue;
				const int k = to_int(item.substr(0, eq));
				if (k < 0 || static_cast<size_t>(k) >= c.good.size()) continue;
				StepTimes &t = c.good[static_cast<size_t>(k)];
				t.min = to_int(item.substr(eq + 1, dots - eq - 1));
				t.max = to_int(item.substr(dots + 2, x - dots - 2));
				t.count = to_int(item.substr(x + 1));
			}
		if (f.size() > 5 && !f[5].empty())
			for (const std::string &item : split(f[5], ';')) {
				const size_t eq = item.find('='), slash = item.find('/');
				if (eq == std::string::npos || slash == std::string::npos || slash < eq) continue;
				c.days[item.substr(0, eq)] = {to_int(item.substr(eq + 1, slash - eq - 1)), to_int(item.substr(slash + 1))};
			}
		book.combos_[f[0]] = c;
	}
	return book;
}

} // namespace kofc
