#include "Menu.h"

#include "Input.h"
#include "Manager.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include "SKSEMenuFramework.h"

namespace DIUI::Menu
{
	namespace ui = ImGuiMCP;
	using Core::Mode;

	namespace
	{
		constexpr int kNotCapturing = -1;

		std::atomic<int> capturing{ kNotCapturing };
		char             filter[64]{};

		std::string KeyName(Core::Hotkey a_hotkey)
		{
			const auto a_code = Core::KeyOf(a_hotkey);
			if (a_code == 0) {
				return "Not set";
			}
			if (a_hotkey & Core::kModifiers) {
				return std::string{ a_hotkey & Core::kCtrl ? "Ctrl + " : "" } + (a_hotkey & Core::kShift ? "Shift + " : "") + (a_hotkey & Core::kAlt ? "Alt + " : "") + KeyName(a_code);
			}
			if (a_code >= 1000) {
				return "Gamepad " + std::to_string(a_code - 1000);
			}
			if (a_code >= 256) {
				return "Mouse " + std::to_string(a_code - 256 + 1);
			}
			char       name[64]{};
			const LONG scan = static_cast<LONG>((a_code & 0x7F) << 16 | ((a_code & 0x80) ? 1u << 24 : 0u));
			return GetKeyNameTextA(scan, name, sizeof(name)) > 0 ? name : "Key " + std::to_string(a_code);
		}

		bool __stdcall OnInput(RE::InputEvent* a_event)
		{
			const int slot = capturing.load();
			if (slot == kNotCapturing) {
				return false;
			}
			const auto code = Input::CodeOf(a_event);
			const auto key = Core::KeyOf(code);
			if (key == 0 || key == 256 || Core::IsModifierKey(key)) {  // 256: the left click that pressed the button
				return false;
			}
			auto&      manager = Manager::Get();
			const auto lock = manager.Lock();
			if (key != 0x01) {  // Escape cancels
				manager.settings.keys[static_cast<std::size_t>(slot)] = code;
				manager.settings.Save();
			}
			capturing = kNotCapturing;
			return true;
		}

		void Banner(const Manager& a_manager)
		{
			if (!a_manager.overriding.empty()) {
				ui::TextWrapped("Overriding: %s", a_manager.overriding.c_str());
				ui::Separator();
			}
		}

		std::string Summary(const Core::Choice& a_choice)
		{
			std::string text;
			int         more = 0;
			for (std::size_t i = 0; i < Core::kSituationCount; ++i) {
				if (a_choice.situations & (1u << i)) {
					if (text.empty()) {
						text = Core::kSituations[i].name;
					} else {
						++more;
					}
				}
			}
			if (text.empty()) {
				return "Hotkey only";
			}
			return more ? text + " +" + std::to_string(more) : text;
		}

		void SituationDropdown(Manager& a_manager, Element& a_element)
		{
			ui::SetNextItemWidth(-1.0f);
			if (!ui::BeginCombo("##when", Summary(a_element.choice).c_str())) {
				return;
			}
			if (ui::Button("Use automatic picks")) {
				a_element.choice.situations = a_element.automatic.situations;
				a_manager.Changed(a_element);
			}
			ui::Separator();
			for (std::size_t i = 0; i < Core::kSituationCount; ++i) {
				const auto  bit = 1u << i;
				bool        ticked = (a_element.choice.situations & bit) != 0;
				std::string label = Core::kSituations[i].name;
				if (a_element.automatic.situations & bit) {
					label += "  (automatic)";
				}
				if (ui::Checkbox(label.c_str(), &ticked)) {
					a_element.choice.situations ^= bit;
					a_manager.Changed(a_element);
				}
			}
			ui::EndCombo();
		}

		void Row(Manager& a_manager, Element& a_element)
		{
			ui::TableNextRow();
			ui::PushID(a_element.id.c_str());

			ui::TableNextColumn();
			bool open = false;
			if (a_element.parts.empty()) {
				ui::Indent();
				ui::Text("%s", a_element.label.c_str());
				ui::Unindent();
			} else {
				open = ui::TreeNodeEx("##parts", 0, "%s", a_element.label.c_str());
			}
			if (ui::IsItemHovered()) {
				ui::SetTooltip("%s\nFrom %s%s", a_element.id.c_str(), a_element.origin.c_str(), a_element.clips ? "" : "\nNot on screen right now");
			}

			ui::TableNextColumn();
			ui::SetNextItemWidth(-1.0f);
			int mode = static_cast<int>(a_element.choice.mode);
			if (ui::Combo("##mode", &mode, Core::kModeNames.data(), a_element.parent ? 4 : 3)) {
				a_element.choice.mode = static_cast<Mode>(mode);
				a_manager.Changed(a_element);
			}
			ui::TableNextColumn();
			if (a_element.choice.mode == Mode::kDynamic) {
				SituationDropdown(a_manager, a_element);
			}

			if (open) {
				for (const auto part : a_element.parts) {
					Row(a_manager, *part);
				}
				ui::TreePop();
			}
			ui::PopID();
		}

		bool Matches(const Element& a_element)
		{
			const auto wanted = Core::ToLower(filter);
			return wanted.empty() || Core::ToLower(a_element.label + ' ' + a_element.id).find(wanted) != std::string::npos ||
			       std::ranges::any_of(a_element.parts, [](const Element* a_part) { return Matches(*a_part); });
		}

		void __stdcall ElementsPage()
		{
			auto&      manager = Manager::Get();
			const auto lock = manager.Lock();
			Banner(manager);
			ui::InputTextWithHint("##filter", "Search", filter, sizeof(filter));
			ui::SameLine();
			if (ui::Button("Reset everything to automatic")) {
				manager.ResetAll();
			}

			for (std::size_t set = 0; set < Core::kSetCount; ++set) {
				std::vector<Element*> shown;
				for (const auto& element : manager.Elements()) {
					if (!element->parent && static_cast<std::size_t>(element->kind.set) == set && Matches(*element)) {
						shown.push_back(element.get());
					}
				}
				if (shown.empty()) {
					continue;
				}
				std::ranges::sort(shown, {}, &Element::label);
				const auto title = std::string{ Core::kSetNames[set] } + "  [" + KeyName(manager.settings.keys[set]) + "]###set" + std::to_string(set);
				if (!ui::CollapsingHeader(title.c_str(), ui::ImGuiTreeNodeFlags_DefaultOpen)) {
					continue;
				}
				if (ui::BeginTable(("##table" + std::to_string(set)).c_str(), 3, ui::ImGuiTableFlags_RowBg | ui::ImGuiTableFlags_BordersInnerH)) {
					ui::TableSetupColumn("Element", ui::ImGuiTableColumnFlags_WidthStretch, 3.0f);
					ui::TableSetupColumn("Mode", ui::ImGuiTableColumnFlags_WidthStretch, 1.6f);
					ui::TableSetupColumn("Show when", ui::ImGuiTableColumnFlags_WidthStretch, 3.0f);
					ui::TableHeadersRow();
					for (const auto element : shown) {
						Row(manager, *element);
					}
					ui::EndTable();
				}
			}
			if (manager.Elements().empty()) {
				ui::TextWrapped("Nothing found yet. Load a save, wait a few seconds, then open this page again.");
			}
		}

		void __stdcall HotkeysPage()
		{
			auto&      manager = Manager::Get();
			const auto lock = manager.Lock();
			Banner(manager);
			ui::TextWrapped("A key shows every Dynamic element in its set. Elements set to Always Off stay off.");
			ui::Separator();
			for (std::size_t i = 0; i < manager.settings.keys.size(); ++i) {
				ui::PushID(static_cast<int>(i));
				const bool waiting = capturing == static_cast<int>(i);
				const auto label = waiting ? "Press a key or combination (Esc cancels)"s : KeyName(manager.settings.keys[i]);
				if (ui::Button((label + "###key").c_str(), ui::ImVec2{ 320.0f, 0.0f })) {
					capturing = waiting ? kNotCapturing : static_cast<int>(i);
				}
				ui::SameLine();
				if (ui::Button("Clear")) {
					manager.settings.keys[i] = 0;
					manager.settings.Save();
				}
				ui::SameLine();
				ui::Text("%s", i == Settings::kAllSets ? "Everything" : Core::kSetNames[i]);
				ui::PopID();
			}
		}

		void __stdcall SettingsPage()
		{
			auto&      manager = Manager::Get();
			const auto lock = manager.Lock();
			Banner(manager);
			auto& settings = manager.settings;
			bool  changed = ui::Checkbox("Dynamic Immersion UI on", &settings.enabled);
			changed |= ui::SliderFloat("Fade in (seconds)", &settings.times.in, 0.0f, 5.0f, "%.1f");
			changed |= ui::SliderFloat("Hotkey: time on screen (seconds)", &settings.times.show, 1.0f, 60.0f, "%.0f");
			changed |= ui::SliderFloat("Fade out (seconds)", &settings.times.out, 0.0f, 5.0f, "%.1f");
			changed |= ui::SliderFloat("Dynamic: stay after the situation ends (seconds)", &settings.linger, 0.0f, 15.0f, "%.1f");
			if (changed) {
				settings.Save();
			}
			ui::Text("One key press lasts %.1f seconds.", static_cast<double>(settings.times.in + settings.times.show + settings.times.out));

			ui::SeparatorText("True right now");
			for (std::size_t i = 0; i < Core::kSituationCount; ++i) {
				if (manager.Now() & (1u << i)) {
					ui::Text("%s", Core::kSituations[i].name);
				}
			}
		}
	}

	void Install()
	{
		if (!GetMenuFrameworkModule()) {
			REX::WARN("SKSE Menu Framework is not loaded. DIUI works from DIUI.ini, but has no in-game page");
			return;
		}
		SKSEMenuFramework::SetSection("Dynamic Immersion UI");
		SKSEMenuFramework::AddSectionItem("Elements", ElementsPage);
		SKSEMenuFramework::AddSectionItem("Hotkeys", HotkeysPage);
		SKSEMenuFramework::AddSectionItem("Settings", SettingsPage);
		SKSEMenuFramework::AddInputEvent(OnInput);
	}
}
