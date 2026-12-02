#include "library.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kofc {
namespace {

std::string lower_ascii(std::string s)
{
	for (char &c : s)
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
	return s;
}

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t')) ++b;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t')) --e;
	return s.substr(b, e - b);
}

// Ordem das categorias: barras crescentes; depois inícios, finais e sem custo.
double category_rank(const std::string &category)
{
	if (category == "Sem barra") return 0.0;
	if (category == "\xC2\xBD barra") return 0.5;
	if (category == "Inícios") return 1000.0;
	if (category == "Finais") return 1001.0;
	if (category == "Custo não informado") return 1002.0;
	std::string number = category.substr(0, category.find(' '));
	std::replace(number.begin(), number.end(), ',', '.');
	return std::atof(number.c_str());
}

} // namespace

std::vector<LibraryCharacter> build_library(const ComboFile &mine, const ComboFile *guide)
{
	std::vector<LibraryCharacter> out;
	auto add = [&](const ComboFile &file, bool from_guide) {
		for (const Character &c : file.characters) {
			const std::string key = lower_ascii(trim(c.name));
			auto it = std::find_if(out.begin(), out.end(), [&](const LibraryCharacter &l) { return lower_ascii(trim(l.name)) == key; });
			if (it == out.end()) {
				out.push_back({c.name, {}});
				it = out.end() - 1;
			}
			for (const Combo &combo : c.combos) it->combos.push_back({&combo, from_guide});
		}
	};
	add(mine, false);
	if (guide != nullptr) add(*guide, true);
	return out;
}

std::string category_of(const Combo &combo)
{
	if (combo.kind == "início") return "Inícios";
	if (combo.kind == "final") return "Finais";
	if (combo.cost < 0.0) return "Custo não informado";
	const double bars = std::round(combo.cost * 2.0) / 2.0; // 1,51 na fonte conta como 1,5
	if (bars == 0.0) return "Sem barra";
	if (bars == 0.5) return "\xC2\xBD barra";
	if (bars == 1.0) return "1 barra";
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%g", bars);
	std::string text = buf;
	std::replace(text.begin(), text.end(), '.', ',');
	return text + " barras";
}

std::vector<std::string> categories_of(const LibraryCharacter &character)
{
	std::vector<std::string> out;
	for (const LibraryCombo &c : character.combos) {
		const std::string cat = category_of(*c.combo);
		if (std::find(out.begin(), out.end(), cat) == out.end()) out.push_back(cat);
	}
	std::stable_sort(out.begin(), out.end(), [](const std::string &a, const std::string &b) { return category_rank(a) < category_rank(b); });
	return out;
}

std::vector<size_t> filter_combos(const LibraryCharacter &character, const std::string &category)
{
	std::vector<size_t> out;
	for (size_t i = 0; i < character.combos.size(); ++i)
		if (category.empty() || category_of(*character.combos[i].combo) == category) out.push_back(i);
	return out;
}

std::vector<HowToStep> how_to_steps(const std::string &notation)
{
	std::vector<HowToStep> steps;
	std::vector<char> brackets;
	std::string part, next_instruction = "Comece com";
	auto flush = [&](const std::string &instruction_after) {
		const std::string t = trim(part);
		if (!t.empty()) {
			steps.push_back({next_instruction, t});
			next_instruction = instruction_after;
		} else if (steps.empty()) {
			next_instruction = "Comece com";
		} else {
			next_instruction = instruction_after;
		}
		part.clear();
	};
	const std::string &s = notation;
	for (size_t i = 0; i < s.size(); ++i) {
		const char c = s[i];
		if (c == '(' || c == '[' || c == '{') brackets.push_back(c == '(' ? ')' : c == '[' ? ']' : '}');
		else if ((c == ')' || c == ']' || c == '}') && !brackets.empty() && brackets.back() == c) brackets.pop_back();
		if (!brackets.empty() || c == ')' || c == ']' || c == '}') {
			part += c;
			continue;
		}
		if (c == '>') {
			size_t k = i;
			while (k < s.size() && s[k] == '>') ++k;
			flush(k - i >= 2 ? "Emende" : "Cancele em");
			i = k - 1;
		} else if (c == ',' || c == ';') {
			flush("Ligue com");
		} else if (c == '~') {
			flush("Continue com");
		} else if (s.compare(i, 3, "\xE2\x86\x92") == 0) { // →
			flush("Depois, faça");
			i += 2;
		} else if (s.compare(i, 2, "xx") == 0 && (i == 0 || s[i - 1] == ' ') && (i + 2 >= s.size() || s[i + 2] == ' ')) {
			flush("Cancele em");
			i += 1;
		} else {
			part += c;
		}
	}
	flush("");
	return steps;
}

} // namespace kofc
