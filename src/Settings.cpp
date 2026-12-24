#include "Settings.h"

namespace DIUI
{
	namespace
	{
		constexpr auto kPath = "Data/SKSE/Plugins/DIUI.ini";

		float GetFloat(const Core::Ini& a_ini, std::string_view a_key, float a_default, float a_min, float a_max)
		{
			const auto text = a_ini.Get("General", a_key);
			float      value = a_default;
			if (text) {
				std::from_chars(text->data(), text->data() + text->size(), value);
			}
			return std::clamp(value, a_min, a_max);
		}
	}

	void Settings::Load()
	{
		std::ifstream file{ kPath };
		if (!file) {
			REX::INFO("No DIUI.ini, using defaults");
			return;
		}
		Core::Ini ini;
		ini.Load(file);

		enabled = ini.GetBool("General", "bEnabled", enabled);
		times.in = GetFloat(ini, "fFadeIn", times.in, 0.0f, 10.0f);
		times.show = GetFloat(ini, "fShow", times.show, 0.0f, 120.0f);
		times.out = GetFloat(ini, "fFadeOut", times.out, 0.0f, 10.0f);
		linger = GetFloat(ini, "fLinger", linger, 0.0f, 60.0f);

		if (const auto text = ini.Get("General", "sOverrideMods")) {
			overridden.clear();
			std::string_view rest = *text;
			while (!rest.empty()) {
				const auto comma = rest.find(',');
				if (const auto name = Core::Trim(rest.substr(0, comma)); !name.empty()) {
					overridden.emplace_back(name);
				}
				rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
			}
		}

		for (std::size_t i = 0; i < keys.size(); ++i) {
			if (const auto text = ini.Get("Hotkeys", "iHotkey" + std::to_string(i + 1))) {
				std::from_chars(text->data(), text->data() + text->size(), keys[i]);
			}
		}
		for (const auto& entry : ini.Section("Elements")) {
			if (const auto choice = Core::ParseChoice(entry.value)) {
				choices[entry.key] = *choice;
			} else {
				REX::WARN("DIUI.ini: can't read the setting for {}", entry.key);
			}
		}
		REX::INFO("Loaded DIUI.ini, {} changed elements", choices.size());
	}

	void Settings::Save() const
	{
		std::ofstream file{ kPath, std::ios::trunc };
		if (!file) {
			REX::ERROR("Can't write {}", kPath);
			return;
		}
		file << "; Written by Dynamic Immersion UI. Edit in game: SKSE Menu Framework > Dynamic Immersion UI.\n"
			 << "[General]\nbEnabled = " << (enabled ? 1 : 0) << "\nfFadeIn = " << times.in << "\nfShow = " << times.show
			 << "\nfFadeOut = " << times.out << "\nfLinger = " << linger << "\n; DLLs of other HUD mods that DIUI overrides, separated by commas\nsOverrideMods = ";
		for (std::size_t i = 0; i < overridden.size(); ++i) {
			file << (i ? ", " : "") << overridden[i];
		}
		file << "\n\n[Hotkeys]\n";
		for (std::size_t i = 0; i < keys.size(); ++i) {
			file << "iHotkey" << i + 1 << " = " << keys[i] << '\n';
		}
		file << "\n[Elements]\n";
		std::vector<std::string_view> ids;
		for (const auto& [id, choice] : choices) {
			ids.push_back(id);
		}
		std::ranges::sort(ids);
		for (const auto id : ids) {
			file << id << " = " << Core::ToText(choices.at(std::string{ id })) << '\n';
		}
	}
}
