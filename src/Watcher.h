#pragma once

#include "Core/Types.h"

namespace DIUI
{
	// Turns the state of the game into the set of situations that are true right now.
	class Watcher
	{
	public:
		[[nodiscard]] Core::Situations Update(float a_delta);
		void                           Reset();

	private:
		void Slow(RE::PlayerCharacter* a_player);
		void Mark(Core::Situation a_situation, bool a_changed);

		std::array<float, Core::kSituationCount> _left{};  // for "something changed" situations
		Core::Situations                         _slow{ 0 };
		float                                    _slowTimer{ 0.0f };
		bool                                     _primed{ false };

		std::int32_t       _gold{ 0 };
		float              _weight{ 0.0f };
		float              _skill{ 0.0f };
		int                _hour{ -1 };
		std::uint64_t      _effects{ 0 };
		RE::BGSLocation*   _location{ nullptr };
		bool               _indoors{ false };
	};
}
