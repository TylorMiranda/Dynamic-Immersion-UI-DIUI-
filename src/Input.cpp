#include "Input.h"

#include "Manager.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>
#undef ERROR

namespace DIUI::Input
{
	namespace
	{
		Core::Hotkey Held()
		{
			const auto down = [](int a_key) { return (GetAsyncKeyState(a_key) & 0x8000) != 0; };
			return (down(VK_CONTROL) ? Core::kCtrl : 0) | (down(VK_SHIFT) ? Core::kShift : 0) | (down(VK_MENU) ? Core::kAlt : 0);
		}

		bool InGameplay()
		{
			const auto ui = RE::UI::GetSingleton();
			const auto controls = RE::ControlMap::GetSingleton();
			return ui && controls && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::Console::MENU_NAME) &&
			       controls->GetRuntimeData().textEntryCount == 0;
		}

		class Sink final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				for (auto event = a_events ? *a_events : nullptr; event; event = event->next) {
					if (const auto code = CodeOf(event); code != 0 && InGameplay()) {
						Manager::Get().OnKey(code);
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	std::uint32_t CodeOf(const RE::InputEvent* a_event)
	{
		const auto button = a_event && a_event->GetEventType() == RE::INPUT_EVENT_TYPE::kButton ? static_cast<const RE::ButtonEvent*>(a_event) : nullptr;
		if (!button || !button->IsDown()) {
			return 0;
		}
		switch (a_event->GetDevice()) {
		case RE::INPUT_DEVICE::kKeyboard:
			return button->GetIDCode() | Held();
		case RE::INPUT_DEVICE::kMouse:
			return (256 + button->GetIDCode()) | Held();
		case RE::INPUT_DEVICE::kGamepad:
			return 1000 + button->GetIDCode();
		default:
			return 0;
		}
	}

	void Install()
	{
		static Sink sink;
		if (const auto manager = RE::BSInputDeviceManager::GetSingleton()) {
			manager->AddEventSink(&sink);
		} else {
			REX::ERROR("No input manager, hotkeys are off");
		}
	}
}
