#pragma once

#include "Core/Fade.h"
#include "Core/Hotkey.h"
#include "Core/Types.h"

namespace DIUI
{
	struct Settings
	{
		static constexpr std::size_t kAllSets = Core::kSetCount;  // index of the "show everything" key

		bool            enabled{ true };
		Core::FadeTimes times;
		float           linger{ 3.0f };  // how long a dynamic element stays after its situation ends
		// Ctrl + numpad 1 to 8 for the sets, Ctrl + numpad 0 for everything.
		std::array<Core::Hotkey, Core::kSetCount + 1> keys{ Core::kCtrl | 0x4F, Core::kCtrl | 0x50, Core::kCtrl | 0x51, Core::kCtrl | 0x4B, Core::kCtrl | 0x4C,
			Core::kCtrl | 0x4D, Core::kCtrl | 0x47, Core::kCtrl | 0x48, Core::kCtrl | 0x52 };

		// Only what the player changed. Includes elements that aren't on screen this session.
		std::unordered_map<std::string, Core::Choice> choices;

		// HUD mods whose DLLs may not write to the UI while DIUI runs.
		std::vector<std::string> overridden{ "ImmersiveHUD.dll" };

		void Load();
		void Save() const;
	};
}
