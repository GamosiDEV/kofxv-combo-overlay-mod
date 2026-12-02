#include "notation.hpp"

#include <cstring>

namespace kofc {
namespace {

bool is_letter(unsigned char c)
{
	// Bytes >= 0x80 fazem parte de letras acentuadas em UTF-8 (ç, ã, é...).
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80 || c == '\'';
}
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && is_space(s[b])) ++b;
	while (e > b && is_space(s[e - 1])) --e;
	return s.substr(b, e - b);
}

std::string lower(std::string s)
{
	for (char &c : s)
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
	return s;
}

// Abreviações da SuperCombo Wiki convertidas para o teclado numérico (personagem virado para a direita).
const char *motion_abbr(const std::string &w)
{
	static const struct { const char *name, *digits; } table[] = {
		{"qcf", "236"}, {"qcb", "214"}, {"hcf", "41236"}, {"hcb", "63214"}, {"dp", "623"}, {"rdp", "421"},
		{"df", "3"}, {"db", "1"}, {"uf", "9"}, {"ub", "7"}, {"f", "6"}, {"b", "4"}, {"d", "2"}, {"u", "8"},
	};
	for (const auto &m : table)
		if (w == m.name) return m.digits;
	return nullptr;
}

// Prefixos escritos com ponto: "cl.C", "j.D", "cr.B"...
const char *prefix_label(const std::string &w)
{
	static const struct { const char *name, *label; } table[] = {
		{"cl", "perto"}, {"st", "longe"}, {"f", "longe"}, {"far", "longe"}, {"cr", "agachado"},
		{"j", "no ar"}, {"sj", "super pulo"}, {"hj", "hyper pulo"}, {"h", "hop"}, {"hh", "hyper hop"},
		{"sh", "hop"}, {"dl", "espere"},
	};
	for (const auto &p : table)
		if (w == p.name) return p.label;
	return nullptr;
}

// Palavras soltas que viram etiquetas curtas.
const char *word_label(const std::string &w)
{
	static const struct { const char *name, *label; } table[] = {
		{"run", "corre"}, {"air", "no ar"}, {"dash", "dash"}, {"hop", "hop"}, {"jump", "pula"},
		{"whiff", "erra"}, {"delay", "espere"},
	};
	for (const auto &l : table)
		if (w == l.name) return l.label;
	return nullptr;
}

// Botões: A B C D, P (qualquer soco) e K (qualquer chute); também LP/LK/HP/HK do KOF XV.
bool buttons_of(const std::string &w, std::string &out)
{
	if (w == "LP") { out = "A"; return true; }
	if (w == "LK") { out = "B"; return true; }
	if (w == "HP") { out = "C"; return true; }
	if (w == "HK") { out = "D"; return true; }
	if (w.empty() || w.size() > 4) return false;
	for (char c : w)
		if (std::strchr("ABCDPK", c) == nullptr) return false;
	out = w;
	return true;
}

bool all_upper(const std::string &w)
{
	if (w.size() < 2) return false;
	for (char c : w)
		if (!((c >= 'A' && c <= 'Z') || is_digit(c))) return false;
	return true;
}

bool is_hit_count(const std::string &s)
{
	// "1", "2", "1,2", "1~3", "1-2"
	if (s.empty() || !is_digit(s[0])) return false;
	for (char c : s)
		if (!is_digit(c) && c != ',' && c != '~' && c != '-' && c != ' ') return false;
	return true;
}

// Texto entre parênteses que é uma observação, e não notação (mesma ideia do app do KOF 2002).
bool is_note(const std::string &s)
{
	static const char *notation_words[] = {
		"qcf", "qcb", "hcf", "hcb", "rdp", "qcfx", "qcbx", "hcfx", "hcbx", "xqcf", "xqcb",
		"abc", "bcd", "abcd", "run", "air", "sdm", "hsdm", "max", "neomax", "rush", "dash", "hop",
	};
	if (s.find('?') != std::string::npos) return true;
	size_t i = 0;
	while (i < s.size()) {
		if (!is_letter(static_cast<unsigned char>(s[i]))) { ++i; continue; }
		size_t j = i;
		while (j < s.size() && is_letter(static_cast<unsigned char>(s[j]))) ++j;
		const std::string w = lower(s.substr(i, j - i));
		if (w.size() >= 3) {
			bool known = false;
			for (const char *n : notation_words)
				if (w == n) { known = true; break; }
			if (!known) return true;
		}
		i = j;
	}
	return false;
}

size_t find_closing(const std::string &s, size_t open, char a, char b)
{
	int depth = 0;
	for (size_t i = open; i < s.size(); ++i) {
		if (s[i] == a) ++depth;
		else if (s[i] == b && --depth == 0) return i;
	}
	return std::string::npos;
}

void push(std::vector<Token> &out, TokenKind kind, const std::string &text)
{
	// Junta textos soltos seguidos num pedaço só.
	if (kind == TokenKind::Text && !out.empty() && out.back().kind == TokenKind::Text) {
		out.back().text += ' ';
		out.back().text += text;
		return;
	}
	out.push_back({kind, text});
}

void tokenize_into(const std::string &s, std::vector<Token> &out)
{
	size_t i = 0;
	const size_t n = s.size();
	auto starts = [&](const char *lit) { return s.compare(i, std::strlen(lit), lit) == 0; };

	while (i < n) {
		const char c = s[i];
		if (is_space(c)) { ++i; continue; }

		// Conectores
		if (starts(">>>") || starts(">>")) {
			push(out, TokenKind::SuperCancel, starts(">>>") ? ">>>" : ">>");
			i += starts(">>>") ? 3 : 2;
			continue;
		}
		if (starts("->")) { push(out, TokenKind::Cancel, ">"); i += 2; continue; }
		if (starts("\xE2\x86\x92")) { push(out, TokenKind::Cancel, ">"); i += 3; continue; } // →
		if (c == '>') { push(out, TokenKind::Cancel, ">"); ++i; continue; }
		if (c == ',' || c == ';') { push(out, TokenKind::Link, ","); ++i; continue; }
		if (c == '~') { push(out, TokenKind::Chain, "~"); ++i; continue; }
		if (c == '/') { push(out, TokenKind::Or, "/"); ++i; continue; }
		if (c == '+') { push(out, TokenKind::Plus, "+"); ++i; continue; }

		// Grupos
		if (c == '(') {
			const size_t close = find_closing(s, i, '(', ')');
			if (close == std::string::npos) { push(out, TokenKind::Text, s.substr(i)); break; }
			const std::string inner = trim(s.substr(i + 1, close - i - 1));
			const char *hold = motion_abbr(inner);
			if (inner.empty()) {
			} else if (is_hit_count(inner)) {
				push(out, TokenKind::HitCount, inner);
			} else if (hold != nullptr && std::strlen(hold) == 1) {
				push(out, TokenKind::Hold, hold);
			} else if (inner == "S" || inner == "C") {
				push(out, TokenKind::Label, "(" + inner + ")");
			} else if (is_note(inner)) {
				push(out, TokenKind::Note, inner);
			} else {
				tokenize_into(inner, out);
			}
			i = close + 1;
			continue;
		}
		if (c == '[') {
			const size_t close = find_closing(s, i, '[', ']');
			if (close == std::string::npos) { push(out, TokenKind::Text, s.substr(i)); break; }
			const std::string inner = trim(s.substr(i + 1, close - i - 1));
			bool digits = !inner.empty();
			for (char d : inner)
				if (d < '1' || d > '9') digits = false;
			if (digits) push(out, TokenKind::Hold, inner);
			else if (motion_abbr(inner) != nullptr) push(out, TokenKind::Hold, motion_abbr(inner));
			else push(out, TokenKind::Text, "[" + inner + "]");
			i = close + 1;
			continue;
		}
		if (c == '{') {
			const size_t close = find_closing(s, i, '{', '}');
			if (close == std::string::npos) { push(out, TokenKind::Text, s.substr(i)); break; }
			push(out, TokenKind::Damage, trim(s.substr(i + 1, close - i - 1)));
			i = close + 1;
			continue;
		}

		// Números: direções do teclado numérico ("236"), ou "2xqcf"
		if (is_digit(c)) {
			size_t j = i;
			while (j < n && is_digit(s[j])) ++j;
			const std::string digits = s.substr(i, j - i);
			// "2xqcf" = duas meias-luas
			if (j < n && s[j] == 'x') {
				size_t k = j + 1;
				while (k < n && is_letter(static_cast<unsigned char>(s[k]))) ++k;
				const char *m = motion_abbr(s.substr(j + 1, k - j - 1));
				if (m != nullptr && digits.size() == 1 && digits[0] >= '2' && digits[0] <= '4') {
					std::string rep;
					for (int r = 0; r < digits[0] - '0'; ++r) rep += m;
					push(out, TokenKind::Motion, rep);
					i = k;
					continue;
				}
			}
			const bool has_zero = digits.find('0') != std::string::npos;
			const bool percent = j < n && s[j] == '%';
			if (has_zero || percent) {
				push(out, TokenKind::Text, s.substr(i, j - i + (percent ? 1 : 0)));
				i = j + (percent ? 1 : 0);
			} else {
				push(out, TokenKind::Motion, digits);
				i = j;
			}
			continue;
		}

		// Palavras
		if (is_letter(static_cast<unsigned char>(c))) {
			size_t j = i;
			while (j < n && is_letter(static_cast<unsigned char>(s[j]))) ++j;
			std::string w = s.substr(i, j - i);

			// Prefixo com ponto: "cl.C", "j.236B"
			if (j < n && s[j] == '.') {
				if (const char *p = prefix_label(w)) {
					push(out, TokenKind::Prefix, p);
					i = j + 1;
					continue;
				}
			}
			// "x3" (repetir) e "xx" (cancelar)
			if (w == "x" && j < n && is_digit(s[j])) {
				size_t k = j;
				while (k < n && (is_digit(s[k]) || s[k] == '-')) ++k;
				push(out, TokenKind::Repeat, "x" + s.substr(j, k - j));
				i = k;
				continue;
			}
			if (w == "xx") { push(out, TokenKind::Cancel, ">"); i = j; continue; }
			// "qcfx2" = duas meias-luas
			if (w.size() > 1 && w.back() == 'x' && j < n && s[j] >= '2' && s[j] <= '4') {
				if (const char *m = motion_abbr(w.substr(0, w.size() - 1))) {
					std::string rep;
					for (int r = 0; r < s[j] - '0'; ++r) rep += m;
					push(out, TokenKind::Motion, rep);
					i = j + 1;
					continue;
				}
			}
			std::string btn;
			if (const char *m = motion_abbr(w)) push(out, TokenKind::Motion, m);
			else if (buttons_of(w, btn)) push(out, TokenKind::Buttons, btn);
			else if (const char *l = word_label(lower(w))) push(out, TokenKind::Label, l);
			else if (all_upper(w)) push(out, TokenKind::Label, w);
			else push(out, TokenKind::Text, w);
			i = j;
			continue;
		}

		// Qualquer outro caractere aparece como texto.
		push(out, TokenKind::Text, std::string(1, c));
		++i;
	}
}

} // namespace

std::vector<Token> tokenize(const std::string &notation)
{
	std::vector<Token> raw;
	tokenize_into(notation, raw);

	// Em "qcf + A" o "+" só separa direção e botão: some, como na notação numérica ("236A").
	std::vector<Token> out;
	for (size_t i = 0; i < raw.size(); ++i) {
		if (raw[i].kind == TokenKind::Plus && !out.empty() && i + 1 < raw.size() &&
			(out.back().kind == TokenKind::Motion || out.back().kind == TokenKind::Hold) &&
			raw[i + 1].kind == TokenKind::Buttons)
			continue;
		out.push_back(raw[i]);
	}
	return out;
}

std::string mirror_digits(const std::string &digits)
{
	std::string out = digits;
	for (char &c : out) {
		switch (c) {
		case '1': c = '3'; break;
		case '3': c = '1'; break;
		case '4': c = '6'; break;
		case '6': c = '4'; break;
		case '7': c = '9'; break;
		case '9': c = '7'; break;
		default: break;
		}
	}
	return out;
}

std::string append_piece(const std::string &notation, const std::string &piece, PieceKind kind)
{
	std::string s = notation;
	const char last = s.empty() ? '\0' : s.back();
	const bool last_is_button = std::strchr("ABCDPK", last) != nullptr && last != '\0';
	const bool last_is_dir = (last >= '1' && last <= '9') || last == ']';

	switch (kind) {
	case PieceKind::Connector:
		while (!s.empty() && s.back() == ' ') s.pop_back();
		if (piece == ",") return s + ", ";
		return s + (s.empty() ? "" : " ") + piece + " ";
	case PieceKind::Direction:
		if (s.empty() || last == ' ' || last == '.' || last_is_dir) return s + piece;
		return s + " " + piece;
	case PieceKind::Button:
		if (s.empty() || last == ' ' || last == '.' || last_is_dir || last_is_button) return s + piece;
		return s + " " + piece;
	case PieceKind::Prefix:
	case PieceKind::Other:
		if (s.empty() || last == ' ') return s + piece;
		return s + " " + piece;
	}
	return s;
}

std::string remove_last_piece(const std::string &notation)
{
	std::string s = notation;
	while (!s.empty() && s.back() == ' ') s.pop_back();
	if (s.empty()) return s;

	auto erase_group = [&](char open) {
		const size_t at = s.rfind(open);
		s.erase(at == std::string::npos ? s.size() - 1 : at);
	};
	const char last = s.back();
	if (s.size() >= 2 && s.compare(s.size() - 2, 2, ">>") == 0) {
		s.erase(s.size() - 2);
		while (!s.empty() && s.back() == '>') s.pop_back();
	} else if (last == ']') {
		erase_group('[');
	} else if (last == ')') {
		erase_group('(');
	} else if (last == '}') {
		erase_group('{');
	} else if (last == '.') {
		// prefixo "cl." / "j.": apaga as letras junto com o ponto
		s.pop_back();
		while (!s.empty() && ((s.back() >= 'a' && s.back() <= 'z') || (s.back() >= 'A' && s.back() <= 'Z'))) s.pop_back();
	} else {
		// um caractere (UTF-8 pode ocupar mais de um byte: volta até o byte inicial dele)
		size_t start = s.size() - 1;
		while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;
		s.erase(start);
	}
	while (!s.empty() && s.back() == ' ') s.pop_back();
	return s;
}

std::string describe(const std::vector<Token> &tokens)
{
	std::string out;
	for (const Token &t : tokens) {
		if (!out.empty()) out += ' ';
		switch (t.kind) {
		case TokenKind::Motion: out += "M:" + t.text; break;
		case TokenKind::Hold: out += "H:" + t.text; break;
		case TokenKind::Buttons: out += "B:" + t.text; break;
		case TokenKind::Prefix: out += "pre:" + t.text; break;
		case TokenKind::Link: out += ","; break;
		case TokenKind::Cancel: out += ">"; break;
		case TokenKind::SuperCancel: out += t.text; break;
		case TokenKind::Chain: out += "~"; break;
		case TokenKind::Or: out += "/"; break;
		case TokenKind::Plus: out += "+"; break;
		case TokenKind::Repeat: out += t.text; break;
		case TokenKind::HitCount: out += "hit:" + t.text; break;
		case TokenKind::Damage: out += "dmg:" + t.text; break;
		case TokenKind::Label: out += "L:" + t.text; break;
		case TokenKind::Note: out += "note:" + t.text; break;
		case TokenKind::Text: out += "txt:" + t.text; break;
		}
	}
	return out;
}

} // namespace kofc
