#pragma once

#include <cstdint>

namespace DIUI::Core
{
	// Low bits: keyboard scan code, 256 + mouse button, or 1000 + gamepad button. High bits: modifiers. 0 = not bound.
	using Hotkey = std::uint32_t;

	inline constexpr Hotkey kCtrl = 1u << 16;
	inline constexpr Hotkey kShift = 1u << 17;
	inline constexpr Hotkey kAlt = 1u << 18;
	inline constexpr Hotkey kModifiers = kCtrl | kShift | kAlt;

	[[nodiscard]] constexpr Hotkey KeyOf(Hotkey a_hotkey) noexcept { return a_hotkey & ~kModifiers; }

	[[nodiscard]] constexpr bool IsModifierKey(Hotkey a_key) noexcept
	{
		return a_key == 0x1D || a_key == 0x9D || a_key == 0x2A || a_key == 0x36 || a_key == 0x38 || a_key == 0xB8;
	}

	// Extra modifiers are fine: Alt is sprint and Shift is walk, so they are often held during play.
	[[nodiscard]] constexpr bool Matches(Hotkey a_bound, Hotkey a_pressed) noexcept
	{
		return KeyOf(a_bound) != 0 && KeyOf(a_bound) == KeyOf(a_pressed) && (a_bound & kModifiers & ~a_pressed) == 0;
	}
}
