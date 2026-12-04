#include "characters.hpp"

#include <cstring>

namespace kofc {
namespace {

// ECharacterID do jogo (GameProject_enums.hpp), índice = valor
const char *const kCodes[] = {
	"NONE", "BEN", "SHU", "MTK", "HDR", "ISR", "DLR", "KYO", "IOR", "CZR", "KKR", "ASH", "ERZ", "CLN", "KLA", "AGL", "YSR",
	"SRM", "CRS", "KDS", "MXI", "WHP", "RMN", "KOD", "ANT", "LEO", "RLF", "CLK", "TRY", "ADY", "JOE", "RYO", "RBT", "KNG",
	"YRI", "MAI", "ATN", "LUO", "MRY", "VNS", "MBS", "LBS", "CMM", "D01", "D02", "D03", "D04", "D05", "D06", "D07", "D08",
	"D09", "D10", "D11", "D12", "D15", "D15_BOSS", "D13", "D14", "D16", "D17", "D18", "D19", "D20", "D21", "D21_BOSS",
	"D22", "D23",
};

// Quem é cada código. Elenco base: os códigos 1..39 vêm em grupos de 3 na ordem dos times do jogo, e cada
// grupo bate com um time do guia (ex.: KDS/MXI/WHP = K', Maxima, Whip). DLCs: escolhidos no menu "Quem é"
// jogando cada um no Treino (Windows, 2026-12-03). "conf" = conferido no jogo (capturas e leitura).
// Blue Mary (MRY) ainda falta conferir; D14 e os chefes (D15_BOSS, D21_BOSS) não apareceram.
struct Base {
	const char *code, *name;
	bool conf;
};
const Base kBase[] = {
	{"BEN", "Benimaru Nikaido", true}, {"SHU", "Shun\xE2\x80\x99" "ei", true}, {"MTK", "Meitenkun", true},
	{"HDR", "Heidern", true}, {"ISR", "Isla", true}, {"DLR", "Dolores", true},
	{"KYO", "Kyo Kusanagi", true}, {"IOR", "Iori Yagami", true}, {"CZR", "Chizuru Kagura", true},
	{"KKR", "Kukri", true}, {"ASH", "Ash Crimson", true}, {"ERZ", "Elisabeth Blanctorche", true},
	{"CLN", "Krohnen McDougall", true}, {"KLA", "Kula Diamond", true}, {"AGL", "\xC3\x81ngel", true},
	{"YSR", "Yashiro Nanakase", true}, {"SRM", "Shermie", true}, {"CRS", "Chris", true},
	{"KDS", "K\xE2\x80\x99", true}, {"MXI", "Maxima", true}, {"WHP", "Whip", true},
	{"RMN", "Ram\xC3\xB3n", true}, {"KOD", "King of Dinosaurs", true}, {"ANT", "Antonov", true},
	{"LEO", "Leona Heidern", true}, {"RLF", "Ralf Jones", true}, {"CLK", "Clark Still", true},
	{"TRY", "Terry Bogard", true}, {"ADY", "Andy Bogard", true}, {"JOE", "Joe Higashi", true},
	{"RYO", "Ryo Sakazaki", true}, {"RBT", "Robert Garcia", true}, {"KNG", "King", true},
	{"YRI", "Yuri Sakazaki", true}, {"MAI", "Mai Shiranui", true}, {"ATN", "Athena Asamiya", true},
	{"LUO", "Luong", true}, {"MRY", "Blue Mary", false}, {"VNS", "Vanessa", true},
	// DLCs
	{"D01", "Rock Howard", true}, {"D02", "B. Jenet", true}, {"D03", "Gato", true},
	{"D04", "Geese Howard", true}, {"D05", "Billy Kane", true}, {"D06", "Ryuji Yamazaki", true},
	{"D07", "Orochi Yashiro", true}, {"D08", "Orochi Shermie", true}, {"D09", "Orochi Chris", true},
	{"D10", "Haohmaru", true}, {"D11", "Nakoruru", true}, {"D12", "Darli Dagger", true},
	{"D13", "Najd", true}, {"D15", "Omega Rugal", true}, {"D16", "Kim Kaphwan", true},
	{"D17", "Sylvie Paula Paula", true}, {"D18", "Shingo Yabuki", true}, {"D19", "Hinako Shijo", true},
	{"D20", "Duo Lon", true}, {"D21", "Goenitz", true}, {"D22", "Mature", true},
	{"D23", "Vice", true},
};

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
	return s.substr(b, e - b);
}

} // namespace

const char *chara_code(int id)
{
	if (id <= 0 || id >= static_cast<int>(sizeof(kCodes) / sizeof(kCodes[0]))) return nullptr;
	return kCodes[id];
}

CharaMap::Result CharaMap::lookup(int id) const
{
	Result r;
	const char *code = chara_code(id);
	if (code == nullptr) return r;
	for (const auto &l : learned_)
		if (l.first == code) {
			r.name = l.second;
			r.confirmed = true;
			return r;
		}
	for (const Base &b : kBase)
		if (std::strcmp(b.code, code) == 0) {
			r.name = b.name;
			r.confirmed = b.conf;
			return r;
		}
	return r;
}

void CharaMap::learn(const std::string &code, const std::string &name)
{
	for (size_t i = 0; i < learned_.size(); ++i)
		if (learned_[i].first == code) {
			if (name.empty()) learned_.erase(learned_.begin() + static_cast<std::ptrdiff_t>(i));
			else learned_[i].second = name;
			return;
		}
	if (!name.empty()) learned_.emplace_back(code, name);
}

std::string CharaMap::to_string() const
{
	std::string s;
	for (const auto &l : learned_) s += (s.empty() ? "" : "|") + l.first + ":" + l.second;
	return s;
}

CharaMap CharaMap::from_string(const std::string &text)
{
	CharaMap m;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t end = text.find('|', pos);
		if (end == std::string::npos) end = text.size();
		const std::string item = text.substr(pos, end - pos);
		const size_t colon = item.find(':');
		if (colon != std::string::npos) {
			const std::string code = trim(item.substr(0, colon)), name = trim(item.substr(colon + 1));
			bool valid = false;
			for (const char *c : kCodes)
				if (code == c && code != "NONE") valid = true;
			if (valid && !name.empty()) m.learn(code, name);
		}
		pos = end + 1;
	}
	return m;
}

} // namespace kofc
