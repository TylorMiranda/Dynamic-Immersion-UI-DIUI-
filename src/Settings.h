#pragma once

#include "Core/Fade.h"
#include "Core/Types.h"

namespace DIUI
{
	// Key codes: keyboard scan code, 256 + mouse button, 1000 + gamepad button. 0 = not bound.
	struct Settings
	{
		static constexpr std::size_t kAllSets = Core::kSetCount;  // index of the "show everything" key

		bool            enabled{ true };
		Core::FadeTimes times;
		float           linger{ 3.0f };  // how long a dynamic element stays after its situation ends
		// Numpad 1 to 8 for the sets, numpad 0 for everything.
		std::array<std::uint32_t, Core::kSetCount + 1> keys{ 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x52 };

		// Only what the player changed. Includes elements that aren't on screen this session.
		std::unordered_map<std::string, Core::Choice> choices;

		// HUD mods whose DLLs may not write to the UI while DIUI runs.
		std::vector<std::string> overridden{ "ImmersiveHUD.dll" };

		void Load();
		void Save() const;
	};
}
