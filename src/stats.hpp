// Estatísticas de treino guardadas entre as sessões (arquivo kof-estatisticas.txt). Código portátil e testável.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace kofc {

struct StepTimes {
	int min = 0, max = 0, count = 0; // quadros entre o acerto do passo anterior e o botão, nas vezes que saiu
};

struct ComboStats {
	int attempts = 0, completions = 0;
	std::vector<int> drops;        // quedas por passo
	std::vector<StepTimes> good;   // por passo (o 0 não tem tempo)
	std::map<std::string, std::pair<int, int>> days; // "2026-12-03" -> (tentativas, completos)
};

class StatsBook {
public:
	// Uma tentativa terminou. drop_step = passo onde caiu (ignorado quando completed). times = tempo de cada
	// passo (valores < -1000 = não medido), só usado quando completou.
	void record(const std::string &key, const std::string &date, int nsteps, bool completed, int drop_step, const std::vector<int> &times);
	const ComboStats *find(const std::string &key) const;
	void erase(const std::string &key) { combos_.erase(key); }
	size_t size() const { return combos_.size(); }

	// Texto do arquivo. Uma linha por combo, campos separados por TAB:
	// chave, tentativas, completos, quedas "0,2,1", tempos "1=3..8x5;2=4..9x5", dias "2026-12-03=12/7;..."
	std::string to_string() const;
	static StatsBook from_string(const std::string &text);

	static constexpr size_t kMaxDays = 60; // guarda só os dias mais recentes

private:
	std::map<std::string, ComboStats> combos_;
};

} // namespace kofc
