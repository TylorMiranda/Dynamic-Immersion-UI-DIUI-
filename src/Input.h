#pragma once

namespace DIUI::Input
{
	void Install();

	// Reads one key press for the hotkey page. Includes held modifiers. Returns 0 for anything that isn't a fresh press.
	[[nodiscard]] std::uint32_t CodeOf(const RE::InputEvent* a_event);
}
