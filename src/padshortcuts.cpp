#include "padshortcuts.hpp"

#include <algorithm>

namespace kofc {

PadAction pad_action_for(uint32_t input)
{
	switch (input) {
	case kPadLeft: return PadAction::PrevCombo;
	case kPadRight: return PadAction::NextCombo;
	case kPadUp: return PadAction::PrevCategory;
	case kPadDown: return PadAction::NextCategory;
	case kPadLB: return PadAction::PrevCharacter;
	case kPadRB: return PadAction::NextCharacter;
	case kPadY: return PadAction::ToggleDetails;
	case kPadX: return PadAction::ToggleMemory;
	case kPadB: return PadAction::NextOption;
	case kPadA: return PadAction::ToggleVisible;
	case kPadL3: return PadAction::ToggleFavorite;
	case kPadR3: return PadAction::ToggleRoutine;
	default: return PadAction::None;
	}
}

PadAction PadShortcuts::update(const std::vector<uint32_t> &pressed)
{
	auto has = [](const std::vector<uint32_t> &v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
	PadAction action = PadAction::None;
	holding_ = enabled && has(pressed, hold);
	if (holding_) {
		for (uint32_t id : pressed) {
			if (id == hold || has(prev_, id)) continue; // só o que acabou de ser apertado
			const PadAction a = pad_action_for(id);
			if (a != PadAction::None) {
				action = a;
				break;
			}
		}
	}
	prev_ = pressed;
	return action;
}

} // namespace kofc
