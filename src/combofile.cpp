#include "combofile.hpp"

#include <cstdlib>

namespace kofc {
namespace {

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
	return s.substr(b, e - b);
}

bool valid_utf8(const std::string &s)
{
	size_t i = 0;
	while (i < s.size()) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		int extra;
		if (c < 0x80) extra = 0;
		else if ((c & 0xE0) == 0xC0 && c >= 0xC2) extra = 1;
		else if ((c & 0xF0) == 0xE0) extra = 2;
		else if ((c & 0xF8) == 0xF0 && c <= 0xF4) extra = 3;
		else return false;
		for (int k = 1; k <= extra; ++k) {
			if (i + k >= s.size()) return false;
			if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
		}
		i += extra + 1;
	}
	return true;
}

void append_utf8(std::string &out, unsigned cp)
{
	if (cp < 0x80) out += static_cast<char>(cp);
	else if (cp < 0x800) {
		out += static_cast<char>(0xC0 | (cp >> 6));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		out += static_cast<char>(0xE0 | (cp >> 12));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	}
}

bool is_blank_or_comment(const std::string &trimmed)
{
	return trimmed.empty() || trimmed[0] == '#' || trimmed.compare(0, 2, "//") == 0;
}

bool is_meta(const std::string &trimmed) { return !trimmed.empty() && trimmed[0] == '@'; }

// Chave sem acentos e em minúsculas: "Posição" -> "posicao"
std::string meta_key(const std::string &key)
{
	std::string out;
	for (size_t i = 0; i < key.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(key[i]);
		if (c == 0xC3 && i + 1 < key.size()) {
			const unsigned char d = static_cast<unsigned char>(key[++i]) | 0x20; // maiúscula -> minúscula
			if (d >= 0xA0 && d <= 0xA5) out += 'a';      // à á â ã ä å
			else if (d >= 0xA8 && d <= 0xAB) out += 'e'; // è é ê ë
			else if (d >= 0xAC && d <= 0xAF) out += 'i';
			else if (d >= 0xB2 && d <= 0xB6) out += 'o';
			else if (d >= 0xB9 && d <= 0xBC) out += 'u';
			else if (d == 0xA7) out += 'c';
			continue;
		}
		out += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
	}
	return out;
}

// "notação | texto"
void split_bar(const std::string &value, std::string &left, std::string &right)
{
	const size_t bar = value.find('|');
	left = trim(bar == std::string::npos ? value : value.substr(0, bar));
	right = bar == std::string::npos ? std::string() : trim(value.substr(bar + 1));
}

void apply_meta(Combo &combo, const std::string &key, const std::string &value)
{
	const std::string k = meta_key(key);
	std::string a, b;
	if (k == "barras" || k == "barra") combo.cost = parse_cost(value);
	else if (k == "tipo") combo.kind = meta_key(value) == "final" ? "final" : meta_key(value) == "inicio" ? "início" : value;
	else if (k == "posicao") combo.position = value;
	else if (k == "dano") combo.damage = value;
	else if (k == "grupo") combo.group = value;
	else if (k == "dica") combo.tip += (combo.tip.empty() ? "" : " ") + value;
	else if (k == "nota") { if (!value.empty()) combo.notes.push_back(value); }
	else if (k == "passo") {
		split_bar(value, a, b);
		if (!a.empty()) combo.steps.push_back({a, b});
	} else if (k == "variacao") combo.variations.push_back({value, {}});
	else if (k == "opcao") {
		split_bar(value, a, b);
		if (a.empty()) return;
		if (combo.variations.empty()) combo.variations.push_back({"Início do combo", {}});
		combo.variations.back().options.push_back({a, b});
	}
	// chaves desconhecidas são ignoradas (arquivos de versões novas continuam abrindo)
}

// "[Personagem]" ou "== Personagem ==". Devolve true se a linha (já sem espaços nas pontas) é um cabeçalho.
bool header_of(const std::string &line, std::string &name)
{
	if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
		name = trim(line.substr(1, line.size() - 2));
		return true;
	}
	if (line.size() > 4 && line.compare(0, 2, "==") == 0 && line.compare(line.size() - 2, 2, "==") == 0) {
		name = trim(line.substr(2, line.size() - 4));
		return true;
	}
	return false;
}

// Caracteres 0x80-0x9F do Windows-1252 (o resto coincide com o Latin-1).
const unsigned short kCp1252High[32] = {
	0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
	0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178,
};

} // namespace

std::string to_utf8(const std::string &bytes)
{
	std::string s = bytes;
	if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB &&
		static_cast<unsigned char>(s[2]) == 0xBF)
		s.erase(0, 3);
	if (valid_utf8(s)) return s;

	std::string out;
	out.reserve(s.size() + s.size() / 4);
	for (char ch : s) {
		const unsigned char c = static_cast<unsigned char>(ch);
		if (c < 0x80) out += ch;
		else if (c < 0xA0) append_utf8(out, kCp1252High[c - 0x80]);
		else append_utf8(out, c);
	}
	return out;
}

ComboFile parse_combo_file(const std::string &bytes)
{
	ComboFile file;
	const std::string text = to_utf8(bytes);

	const size_t none = static_cast<size_t>(-1);
	size_t current = none; // índice do personagem atual
	int last_combo_line = -1; // as linhas "@" valem para o combo logo acima
	int line_no = 0;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		const std::string line = trim(text.substr(pos, end - pos));
		pos = end + 1;
		++line_no;

		if (is_blank_or_comment(line)) continue;

		// "@chave: valor": informação do combo de cima
		if (is_meta(line)) {
			Character *owner = current == none ? nullptr : &file.characters[current];
			if (owner == nullptr || owner->combos.empty() || last_combo_line < 0) {
				file.problems.push_back({line_no, "linha com @ sem um combo logo acima"});
				continue;
			}
			const size_t colon = line.find(':');
			const std::string key = trim(line.substr(1, colon == std::string::npos ? std::string::npos : colon - 1));
			const std::string value = colon == std::string::npos ? std::string() : trim(line.substr(colon + 1));
			apply_meta(owner->combos.back(), key, value);
			continue;
		}
		last_combo_line = -1;

		std::string header;
		if (header_of(line, header)) {
			if (header.empty()) {
				file.problems.push_back({line_no, "nome de personagem vazio entre os colchetes"});
				continue;
			}
			current = none;
			for (size_t c = 0; c < file.characters.size(); ++c)
				if (file.characters[c].name == header) current = c;
			if (current == none) {
				file.characters.push_back({header, {}});
				current = file.characters.size() - 1;
			}
			continue;
		}

		Combo combo;
		combo.line = line_no;
		combo.raw = line;
		std::string rest = line;
		const size_t bar = rest.find('|');
		if (bar != std::string::npos) {
			combo.note = trim(rest.substr(bar + 1));
			rest = rest.substr(0, bar);
		}
		const size_t colon = rest.find(':');
		if (colon != std::string::npos) {
			combo.name = trim(rest.substr(0, colon));
			combo.notation = trim(rest.substr(colon + 1));
		} else {
			combo.notation = trim(rest);
		}
		if (combo.notation.empty()) {
			file.problems.push_back({line_no, "combo sem notação depois dos dois-pontos"});
			continue;
		}
		if (current == none) {
			file.characters.push_back({"Geral", {}});
			current = file.characters.size() - 1;
		}
		Character &ch = file.characters[current];
		if (combo.name.empty()) combo.name = "Combo " + std::to_string(ch.combos.size() + 1);
		ch.combos.push_back(std::move(combo));
		last_combo_line = line_no;
	}
	// Desenho de cada combo com a 1ª opção das variações (as linhas "@" já foram lidas).
	for (Character &ch : file.characters)
		for (Combo &combo : ch.combos) combo.tokens = tokenize(resolve_notation(combo, {}));
	return file;
}

std::string resolve_notation(const Combo &combo, const std::vector<int> &selection)
{
	std::string out;
	const std::string &s = combo.notation;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '$' && i + 1 < s.size() && s[i + 1] >= '1' && s[i + 1] <= '9') {
			const size_t v = static_cast<size_t>(s[i + 1] - '1');
			const Variation *var = v < combo.variations.size() ? &combo.variations[v] : nullptr;
			if (var != nullptr && !var->options.empty()) {
				const int pick = v < selection.size() ? selection[v] : 0;
				const size_t o = pick >= 0 && static_cast<size_t>(pick) < var->options.size() ? static_cast<size_t>(pick) : 0;
				out += var->options[o].notation;
			} else {
				out += "(início a confirmar)";
			}
			++i;
			continue;
		}
		out += s[i];
	}
	return out;
}

double parse_cost(const std::string &text)
{
	std::string t = trim(text);
	const size_t half = t.find("\xC2\xBD"); // ½
	if (half != std::string::npos) t.replace(half, 2, "0.5");
	for (char &c : t)
		if (c == ',') c = '.';
	if (meta_key(t).compare(0, 8, "sem barr") == 0) return 0.0;
	char *end = nullptr;
	const double v = std::strtod(t.c_str(), &end);
	if (end == t.c_str() || v < 0.0) return -1.0;
	return v;
}

// ---------------------------------------------------------------- edição do arquivo

namespace {

const char kBom[] = "\xEF\xBB\xBF";

// O arquivo em linhas, lembrando o formato original para gravar do mesmo jeito.
struct Lines {
	std::vector<std::string> lines; // sem "\r\n"
	bool bom = false;
	bool crlf = false;
};

Lines split_lines(const std::string &bytes)
{
	Lines out;
	out.bom = bytes.compare(0, 3, kBom) == 0;
	const std::string text = to_utf8(bytes);
	out.crlf = text.find("\r\n") != std::string::npos;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(pos, end - pos);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		out.lines.push_back(line);
		pos = end + 1;
	}
	// Um arquivo que termina com quebra de linha deixa uma "linha" vazia no fim: some aqui e volta ao gravar.
	if (!out.lines.empty() && out.lines.back().empty()) out.lines.pop_back();
	return out;
}

std::string join_lines(const Lines &l)
{
	const char *eol = l.crlf ? "\r\n" : "\n";
	std::string out = l.bom ? kBom : "";
	for (const std::string &line : l.lines) {
		out += line;
		out += eol;
	}
	return out;
}

bool has_any(const std::string &s, const char *chars) { return s.find_first_of(chars) != std::string::npos; }

EditResult fail(const std::string &message) { return {false, {}, message, 0}; }

// Confere que a linha ainda é o combo que a pessoa viu (o arquivo pode ter mudado no Bloco de Notas).
bool line_matches(const Lines &l, int line, const std::string &expected)
{
	return line >= 1 && static_cast<size_t>(line) <= l.lines.size() && trim(l.lines[static_cast<size_t>(line) - 1]) == trim(expected);
}

} // namespace

std::string validate_combo(const std::string &character, const std::string &name, const std::string &notation, const std::string &note)
{
	const std::string c = trim(character), n = trim(name), x = trim(notation);
	if (c.empty()) return "Escreva o nome do personagem.";
	if (has_any(c, "[]\r\n")) return "O nome do personagem não pode ter colchetes.";
	if (n.empty()) return "Dê um nome para o combo.";
	if (has_any(n, ":|\r\n")) return "O nome do combo não pode ter \":\" nem \"|\".";
	if (n[0] == '#' || n[0] == '[' || n[0] == '@' || n.compare(0, 2, "==") == 0 || n.compare(0, 2, "//") == 0)
		return "O nome do combo não pode começar com #, [, @, == ou //.";
	if (x.empty()) return "Escreva a notação do combo.";
	if (has_any(x, "|\r\n")) return "A notação não pode ter \"|\" (ele separa a observação).";
	if (has_any(note, "\r\n")) return "A observação precisa ficar numa linha só.";
	return {};
}

std::string format_combo_line(const std::string &name, const std::string &notation, const std::string &note)
{
	std::string line = trim(name) + ": " + trim(notation);
	if (!trim(note).empty()) line += " | " + trim(note);
	return line;
}

EditResult add_combo(const std::string &bytes, const std::string &character, const std::string &combo_line)
{
	Lines l = split_lines(bytes);
	const std::string wanted = trim(character);

	// Procura a seção do personagem; o combo entra depois do último combo dela.
	size_t header = l.lines.size();
	for (size_t i = 0; i < l.lines.size(); ++i) {
		std::string name;
		if (header_of(trim(l.lines[i]), name) && name == wanted) {
			header = i;
			break;
		}
	}
	if (header == l.lines.size()) {
		if (!l.lines.empty() && !trim(l.lines.back()).empty()) l.lines.emplace_back();
		l.lines.push_back("[" + wanted + "]");
		l.lines.push_back(combo_line);
		return {true, join_lines(l), {}, static_cast<int>(l.lines.size())};
	}

	size_t insert_at = header + 1;
	for (size_t i = header + 1; i < l.lines.size(); ++i) {
		const std::string t = trim(l.lines[i]);
		std::string other;
		if (header_of(t, other)) break;
		if (!is_blank_or_comment(t)) insert_at = i + 1;
	}
	l.lines.insert(l.lines.begin() + static_cast<std::ptrdiff_t>(insert_at), combo_line);
	return {true, join_lines(l), {}, static_cast<int>(insert_at) + 1};
}

EditResult replace_combo(const std::string &bytes, int line, const std::string &expected_old, const std::string &combo_line)
{
	Lines l = split_lines(bytes);
	if (!line_matches(l, line, expected_old))
		return fail("O arquivo mudou desde que ele foi carregado. Recarreguei: confira o combo e tente de novo.");
	l.lines[static_cast<size_t>(line) - 1] = combo_line;
	return {true, join_lines(l), {}, line};
}

EditResult remove_combo(const std::string &bytes, int line, const std::string &expected_old)
{
	Lines l = split_lines(bytes);
	if (!line_matches(l, line, expected_old))
		return fail("O arquivo mudou desde que ele foi carregado. Recarreguei: confira o combo e tente de novo.");
	size_t end = static_cast<size_t>(line);
	while (end < l.lines.size() && is_meta(trim(l.lines[end]))) ++end;
	l.lines.erase(l.lines.begin() + (line - 1), l.lines.begin() + static_cast<std::ptrdiff_t>(end));
	return {true, join_lines(l), {}, 0};
}

} // namespace kofc
