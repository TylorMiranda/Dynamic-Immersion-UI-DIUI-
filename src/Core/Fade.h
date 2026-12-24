#pragma once

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>

namespace DIUI::Core
{
	struct FadeTimes
	{
		float in{ 1.0f };
		float show{ 10.0f };
		float out{ 2.0f };
	};

	// Overlay windows have no names, only a place on screen. Corners and centre in percent of the screen.
	struct Region
	{
		int left{ 0 }, top{ 0 }, right{ 0 }, bottom{ 0 };

		// A window that nudges by a couple of percent is still the same window.
		[[nodiscard]] constexpr bool Near(const Region& a_other) const
		{
			const auto close = [](int a_lhs, int a_rhs) { return a_lhs - a_rhs <= 3 && a_rhs - a_lhs <= 3; };
			return close(left, a_other.left) && close(top, a_other.top) && close(right, a_other.right) && close(bottom, a_other.bottom);
		}
		[[nodiscard]] constexpr bool Empty() const { return right <= left || bottom <= top; }
		[[nodiscard]] constexpr bool FullScreen() const { return right - left >= 95 && bottom - top >= 95; }
	};

	[[nodiscard]] inline std::string RegionKey(const Region& a_region)
	{
		return std::to_string(a_region.left) + '_' + std::to_string(a_region.top) + '_' + std::to_string(a_region.right) + '_' + std::to_string(a_region.bottom) + "_window";
	}

	[[nodiscard]] inline std::optional<Region> ParseRegion(std::string_view a_key)
	{
		Region      region;
		const char* at = a_key.data();
		const char* end = at + a_key.size();
		for (int* const value : { &region.left, &region.top, &region.right, &region.bottom }) {
			const auto [next, error] = std::from_chars(at, end, *value);
			if (error != std::errc{} || next == end || *next != '_') {
				return std::nullopt;
			}
			at = next + 1;
		}
		return region;
	}

	[[nodiscard]] inline std::string WindowLabel(const Region& a_region)
	{
		const int  x = (a_region.left + a_region.right) / 2;
		const int  y = (a_region.top + a_region.bottom) / 2;
		const auto row = y < 34 ? "Top" : y > 66 ? "Bottom" : "Middle";
		const auto column = x < 34 ? "left" : x > 66 ? "right" : "centre";
		return std::string{ row } + ' ' + column + " window (" + std::to_string(x) + "%, " + std::to_string(y) + "%)";
	}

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
		[[nodiscard]] double Target(float a_opacity, bool a_raise) const { return (a_raise ? 100.0 : _base) * a_opacity; }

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
