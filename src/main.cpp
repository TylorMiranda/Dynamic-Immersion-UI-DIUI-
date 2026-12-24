#include "Input.h"
#include "Manager.h"
#include "Menu.h"

namespace
{
	// The HUD menu is always open during play, so its update is the frame tick.
	struct HUDAdvance
	{
		static void Thunk(RE::HUDMenu* a_this, float a_interval, std::uint32_t a_time)
		{
			func(a_this, a_interval, a_time);
			DIUI::Manager::Get().Tick();
		}

		static inline REL::Relocation<decltype(Thunk)> func;
		static constexpr std::size_t                   kSlot = 0x05;  // IMenu::AdvanceMovie
	};

	// Two mods writing the same opacity every frame flicker, so DIUI leaves the HUD alone if another one is running.
	void FindConflicts()
	{
		std::string other;
		if (REX::W32::GetModuleHandleA("ImmersiveHUD.dll")) {
			other = "ImmersiveHUD SKSE";
		} else if (const auto data = RE::TESDataHandler::GetSingleton(); data && data->LookupLoadedModByName("iHUD.esp")) {
			other = "Immersive HUD (iHUD)";
		}
		if (!other.empty()) {
			auto&      manager = DIUI::Manager::Get();
			const auto lock = manager.Lock();
			manager.standDown = other + " is running and controls the same elements. Dynamic Immersion UI is paused until you disable it.";
			REX::WARN("{}", manager.standDown);
		}
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		switch (a_message->type) {
		case SKSE::MessagingInterface::kPostLoad:
			DIUI::Menu::Install();
			break;
		case SKSE::MessagingInterface::kInputLoaded:
			DIUI::Input::Install();
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			{
				FindConflicts();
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
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
