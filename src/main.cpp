#include "Input.h"
#include "Manager.h"
#include "Menu.h"
#include "Overlay.h"
#include "Override.h"

namespace
{
	// The HUD menu is always open during play, so its update is the frame tick.
	struct HUDAdvance
	{
		static void Thunk(RE::HUDMenu* a_this, float a_interval, std::uint32_t a_time)
		{
			func(a_this, a_interval, a_time);
			DIUI::Override::HookDisplay(a_this->uiMovie.get());
			DIUI::Manager::Get().Tick();
		}

		static inline REL::Relocation<decltype(Thunk)> func;
		static constexpr std::size_t                   kSlot = 0x05;  // IMenu::AdvanceMovie
	};

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		switch (a_message->type) {
		case SKSE::MessagingInterface::kPostLoad:
			DIUI::Override::Install();
			DIUI::Menu::Install();
			break;
		case SKSE::MessagingInterface::kInputLoaded:
			DIUI::Input::Install();
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			{
				DIUI::Overlay::Install();
				REL::Relocation<std::uintptr_t> vtable{ RE::HUDMenu::VTABLE[0] };
				HUDAdvance::func = vtable.write_vfunc(HUDAdvance::kSlot, HUDAdvance::Thunk);
				REX::INFO("Watching the HUD");
			}
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			DIUI::Manager::Get().Reset();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, { .logName = "DIUI" });
	REX::INFO("Dynamic Immersion UI, runtime {}", REL::Module::get().version().string());

	DIUI::Manager::Get().settings.Load();
	DIUI::Manager::Get().LoadFound();
	DIUI::Overlay::InstallEarly();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
