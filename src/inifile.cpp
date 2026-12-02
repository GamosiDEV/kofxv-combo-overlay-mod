#include "inifile.hpp"

#include <vector>

namespace kofc {
namespace {

std::string trim(const std::string &s)
{
	size_t b = 0, e = s.size();
	while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
	return s.substr(b, e - b);
}

std::vector<std::string> split_lines(const std::string &text)
{
	std::vector<std::string> lines;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		lines.push_back(text.substr(pos, end - pos)); // mantém o '\r' de quem usa CRLF
		pos = end + 1;
	}
	return lines;
}

bool is_section(const std::string &line, std::string *name)
{
	const std::string t = trim(line);
	if (t.size() < 2 || t.front() != '[' || t.back() != ']') return false;
	if (name != nullptr) *name = t.substr(1, t.size() - 2);
	return true;
}

// Posição da linha "key=" dentro da seção (ou -1); section_line = linha do cabeçalho (ou -1)
void find_key(const std::vector<std::string> &lines, const std::string &section, const std::string &key, int &section_line, int &key_line, int &section_end)
{
	section_line = key_line = -1;
	section_end = static_cast<int>(lines.size());
	bool inside = false;
	for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
		std::string name;
		if (is_section(lines[static_cast<size_t>(i)], &name)) {
			if (inside) {
				section_end = i;
				return;
			}
			if (name == section) {
				inside = true;
				section_line = i;
			}
			continue;
		}
		if (!inside) continue;
		const std::string &l = lines[static_cast<size_t>(i)];
		const size_t eq = l.find('=');
		if (eq != std::string::npos && trim(l.substr(0, eq)) == key) key_line = i;
	}
}

} // namespace

std::string ini_get(const std::string &ini, const std::string &section, const std::string &key)
{
	const std::vector<std::string> lines = split_lines(ini);
	int sec, line, end;
	find_key(lines, section, key, sec, line, end);
	if (line < 0) return std::string();
	const std::string &l = lines[static_cast<size_t>(line)];
	return trim(l.substr(l.find('=') + 1));
}

std::string ini_set_if_empty(const std::string &ini, const std::string &section, const std::string &key, const std::string &value)
{
	if (!ini_get(ini, section, key).empty()) return ini;
	std::string escaped;
	for (char c : value) escaped.append(c == ',' ? 2 : 1, c);
	const bool crlf = ini.find("\r\n") != std::string::npos;
	std::vector<std::string> lines = split_lines(ini);
	int sec, line, end;
	find_key(lines, section, key, sec, line, end);
	const std::string entry = key + "=" + escaped + (crlf ? "\r" : "");
	if (line >= 0) lines[static_cast<size_t>(line)] = entry;
	else if (sec >= 0) lines.insert(lines.begin() + sec + 1, entry);
	else {
		if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back(crlf ? "\r" : "");
		lines.push_back("[" + section + "]" + (crlf ? "\r" : ""));
		lines.push_back(entry);
	}
	std::string out;
	for (size_t i = 0; i < lines.size(); ++i) out += lines[i] + (i + 1 < lines.size() || (!ini.empty() && ini.back() == '\n') || sec < 0 ? "\n" : "");
	return out;
}

} // namespace kofc
