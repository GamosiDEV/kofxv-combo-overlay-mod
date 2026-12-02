#include "inputs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace kofc {

std::string buttons_to_string(uint8_t mask)
{
	std::string s;
	if (mask & kBtnA) s += 'A';
	if (mask & kBtnB) s += 'B';
	if (mask & kBtnC) s += 'C';
	if (mask & kBtnD) s += 'D';
	return s;
}

char numpad_from_axes(int x, int y)
{
	x = x > 0 ? 1 : x < 0 ? -1 : 0;
	y = y > 0 ? 1 : y < 0 ? -1 : 0;
	static const char table[3][3] = {
		{'1', '2', '3'}, // baixo
		{'4', '5', '6'}, // meio
		{'7', '8', '9'}, // cima
	};
	return table[y + 1][x + 1];
}

int axis_from_stick(int value, int deadzone)
{
	if (value > deadzone) return 1;
	if (value < -deadzone) return -1;
	return 0;
}

uint8_t ButtonMapping::buttons_for(const std::vector<uint32_t> &pressed) const
{
	uint8_t out = 0;
	for (uint32_t id : pressed)
		for (const Entry &e : entries)
			if (e.input == id) out |= e.buttons;
	return out;
}

void ButtonMapping::assign(uint32_t input, uint8_t buttons)
{
	entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry &e) { return e.input == input; }), entries.end());
	if (buttons != 0) entries.push_back({input, buttons});
}

void ButtonMapping::clear_buttons(uint8_t buttons)
{
	entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry &e) { return e.buttons == buttons; }), entries.end());
}

std::vector<uint32_t> ButtonMapping::inputs_for(uint8_t buttons) const
{
	std::vector<uint32_t> out;
	for (const Entry &e : entries)
		if (e.buttons == buttons) out.push_back(e.input);
	return out;
}

std::string ButtonMapping::to_string() const
{
	std::string s;
	for (const Entry &e : entries) {
		if (!s.empty()) s += ' ';
		s += std::to_string(e.input) + ':' + std::to_string(e.buttons);
	}
	return s;
}

ButtonMapping ButtonMapping::from_string(const std::string &text)
{
	ButtonMapping m;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find_first_of(", ", pos);
		if (end == std::string::npos) end = text.size();
		const std::string item = text.substr(pos, end - pos);
		const size_t colon = item.find(':');
		if (colon != std::string::npos) {
			char *stop = nullptr;
			const unsigned long input = std::strtoul(item.c_str(), &stop, 10);
			const unsigned long buttons = std::strtoul(item.c_str() + colon + 1, nullptr, 10);
			if (stop == item.c_str() + colon && input > 0 && buttons > 0 && buttons <= 15)
				m.assign(static_cast<uint32_t>(input), static_cast<uint8_t>(buttons));
		}
		pos = end + 1;
	}
	return m;
}

std::string KeyboardDirections::to_string() const
{
	return std::to_string(up) + ' ' + std::to_string(down) + ' ' + std::to_string(left) + ' ' + std::to_string(right);
}

KeyboardDirections KeyboardDirections::from_string(const std::string &text)
{
	KeyboardDirections d;
	uint32_t *fields[4] = {&d.up, &d.down, &d.left, &d.right};
	size_t pos = text.find_first_not_of(", ");
	for (uint32_t *f : fields) {
		if (pos == std::string::npos || pos > text.size()) break;
		size_t end = text.find_first_of(", ", pos);
		if (end == std::string::npos) end = text.size();
		const unsigned long v = std::strtoul(text.substr(pos, end - pos).c_str(), nullptr, 10);
		*f = v < 255 ? static_cast<uint32_t>(v) : 0;
		pos = end == text.size() ? std::string::npos : text.find_first_not_of(", ", end);
	}
	return d;
}

int frames_between(double start_ms, double end_ms)
{
	const double frames = (end_ms - start_ms) * 60.0 / 1000.0;
	return frames <= 0.0 ? 0 : static_cast<int>(std::lround(frames));
}

void InputHistory::push(char dir, uint8_t buttons, double now_ms)
{
	if (!entries_.empty()) {
		HistoryEntry &last = entries_.back();
		if (last.dir == dir && last.held == buttons) {
			last.end_ms = now_ms;
			return;
		}
		last.end_ms = now_ms;
	}
	HistoryEntry e;
	e.dir = dir;
	e.held = buttons;
	e.pressed = static_cast<uint8_t>(buttons & ~(entries_.empty() ? 0 : entries_.back().held));
	e.start_ms = now_ms;
	e.end_ms = now_ms;
	entries_.push_back(e);
	while (entries_.size() > capacity_) entries_.pop_front();
}

} // namespace kofc
