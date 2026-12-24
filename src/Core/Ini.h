#pragma once

// Small INI reader. Pure code, unit tested natively (tests/).

#include <charconv>
#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace DIUI::Core
{
	[[nodiscard]] constexpr char Lower(char a_ch) noexcept { return a_ch >= 'A' && a_ch <= 'Z' ? static_cast<char>(a_ch + 32) : a_ch; }

	[[nodiscard]] constexpr bool IEquals(std::string_view a_lhs, std::string_view a_rhs) noexcept
	{
		if (a_lhs.size() != a_rhs.size()) {
			return false;
		}
		for (std::size_t i = 0; i < a_lhs.size(); ++i) {
			if (Lower(a_lhs[i]) != Lower(a_rhs[i])) {
				return false;
			}
		}
		return true;
	}

	[[nodiscard]] constexpr std::string_view Trim(std::string_view a_text) noexcept
	{
		constexpr std::string_view kSpace = " \t\r\n";
		const auto                 first = a_text.find_first_not_of(kSpace);
		if (first == std::string_view::npos) {
			return {};
		}
		return a_text.substr(first, a_text.find_last_not_of(kSpace) - first + 1);
	}

	struct FormSpec
	{
		std::uint32_t localID{ 0 };
		std::string   plugin;
	};

	// 0x00014132~Skyrim.esm
	[[nodiscard]] inline std::optional<FormSpec> ParseFormSpec(std::string_view a_text)
	{
		const auto split = a_text.find('~');
		if (split == std::string_view::npos) {
			return std::nullopt;
		}
		auto       id = Trim(a_text.substr(0, split));
		const auto plugin = Trim(a_text.substr(split + 1));
		if (id.starts_with("0x") || id.starts_with("0X")) {
			id.remove_prefix(2);
		}
		std::uint32_t value = 0;
		const auto [end, error] = std::from_chars(id.data(), id.data() + id.size(), value, 16);
		if (id.empty() || plugin.empty() || error != std::errc{} || end != id.data() + id.size()) {
			return std::nullopt;
		}
		return FormSpec{ value, std::string{ plugin } };
	}

	class Ini
	{
	public:
		struct Entry
		{
			std::string section;
			std::string key;
			std::string value;
		};

		void Load(std::istream& a_stream)
		{
			std::string line;
			std::string section;
			bool        first = true;
			while (std::getline(a_stream, line)) {
				std::string_view text = line;
				if (first && text.starts_with("\xEF\xBB\xBF")) {
					text.remove_prefix(3);
				}
				first = false;
				text = Trim(text.substr(0, text.find(';')));
				if (text.empty() || text.front() == '#') {
					continue;
				}
				if (text.front() == '[' && text.back() == ']') {
					section = Trim(text.substr(1, text.size() - 2));
					continue;
				}
				const auto split = text.find('=');
				_entries.push_back({ section,
					std::string{ Trim(text.substr(0, split)) },
					split == std::string_view::npos ? std::string{} : std::string{ Trim(text.substr(split + 1)) } });
			}
		}

		[[nodiscard]] std::vector<Entry> Section(std::string_view a_section) const
		{
			std::vector<Entry> result;
			for (const auto& entry : _entries) {
				if (IEquals(entry.section, a_section)) {
					result.push_back(entry);
				}
			}
			return result;
		}

		[[nodiscard]] std::optional<std::string> Get(std::string_view a_section, std::string_view a_key) const
		{
			std::optional<std::string> result;
			for (const auto& entry : _entries) {
				if (IEquals(entry.section, a_section) && IEquals(entry.key, a_key)) {
					result = entry.value;  // last one wins
				}
			}
			return result;
		}

		[[nodiscard]] bool GetBool(std::string_view a_section, std::string_view a_key, bool a_default) const
		{
			const auto value = Get(a_section, a_key);
			if (value && (*value == "1" || IEquals(*value, "true"))) {
				return true;
			}
			if (value && (*value == "0" || IEquals(*value, "false"))) {
				return false;
			}
			return a_default;
		}

	private:
		std::vector<Entry> _entries;
	};
}
