#pragma once

#include <algorithm>

namespace DIUI::Core
{
	struct FadeTimes
	{
		float in{ 1.0f };
		float show{ 10.0f };
		float out{ 2.0f };
	};

	// 0 = hidden, 1 = fully shown. Reversing midway continues from the current level.
	class Fader
	{
	public:
		explicit Fader(float a_level = 0.0f) :
			_level(a_level) {}

		void Update(bool a_show, float a_delta, float a_in, float a_out)
		{
			const float time = a_show ? a_in : a_out;
			const float step = time > 0.0f ? a_delta / time : 1.0f;
			_level = std::clamp(_level + (a_show ? step : -step), 0.0f, 1.0f);
		}

		[[nodiscard]] float Opacity() const { return _level * _level * (3.0f - 2.0f * _level); }
		[[nodiscard]] bool  Hidden() const { return _level <= 0.0f; }

	private:
		float _level;
	};

	// One hotkey press: fade in, stay, then let go so the fade out can run. Defaults: 1 + 10 + 2 = 13 s.
	class Peek
	{
	public:
		void Start(const FadeTimes& a_times) { _left = a_times.in + a_times.show; }
		void Update(float a_delta) { _left = (std::max)(0.0f, _left - a_delta); }

		[[nodiscard]] bool Active() const { return _left > 0.0f; }

	private:
		float _left{ 0.0f };
	};

	// Splits "the opacity its owner wants" from "the opacity DIUI last wrote".
	// If the value on the clip is not what DIUI wrote, somebody else wrote it, and that is the new base.
	class OpacityTrack
	{
	public:
		[[nodiscard]] double Observe(double a_current)
		{
			if (!_owned || a_current < _written - kTolerance || a_current > _written + kTolerance) {
				_base = a_current;
			}
			_owned = true;
			return _base;
		}

		// a_raise: the element must be seen even though its owner has it faded out.
		[[nodiscard]] double Target(float a_opacity, bool a_raise) const
		{
			const double base = a_raise && _base < 1.0 ? 100.0 : _base;
			return base * a_opacity;
		}

		void Wrote(double a_value) { _written = a_value; }
		void Release() { _owned = false; }

		[[nodiscard]] bool   Owned() const { return _owned; }
		[[nodiscard]] double Base() const { return _base; }

	private:
		static constexpr double kTolerance = 0.75;  // Scaleform stores opacity in 1/256 steps

		double _base{ 100.0 };
		double _written{ 0.0 };
		bool   _owned{ false };
	};
}
