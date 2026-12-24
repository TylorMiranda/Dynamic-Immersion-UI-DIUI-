#include "Override.h"

#include "Manager.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include <MinHook.h>
#include <intrin.h>
#include <psapi.h>
#undef ERROR

namespace DIUI::Override
{
	namespace
	{
		using Interface = RE::GFxValue::ObjectInterface;

		struct Range
		{
			std::uintptr_t begin;
			std::uintptr_t end;
		};
		std::vector<Range> blocked;  // filled before the hooks go live, never changed after
		std::atomic<bool>  active{ true };

		bool Blocked(void* a_caller)
		{
			const auto address = reinterpret_cast<std::uintptr_t>(a_caller);
			return active.load(std::memory_order_relaxed) &&
			       std::ranges::any_of(blocked, [&](const Range& a_range) { return address >= a_range.begin && address < a_range.end; });
		}

		using SetDisplayInfo_t = bool (*)(Interface*, void*, const RE::GFxValue::DisplayInfo&);
		using SetMember_t = bool (*)(Interface*, void*, const char*, const RE::GFxValue&, bool);
		using Display_t = void (*)(RE::GFxMovieView*);

		SetDisplayInfo_t setDisplayInfo{ nullptr };
		SetMember_t      setMember{ nullptr };
		Display_t        display{ nullptr };

		// Reporting success keeps the other mod from retrying or logging errors every frame.
		bool SetDisplayInfoHook(Interface* a_this, void* a_data, const RE::GFxValue::DisplayInfo& a_info)
		{
			return Blocked(_ReturnAddress()) || setDisplayInfo(a_this, a_data, a_info);
		}

		bool SetMemberHook(Interface* a_this, void* a_data, const char* a_name, const RE::GFxValue& a_value, bool a_isClip)
		{
			if (a_isClip && a_name && (_stricmp(a_name, "_alpha") == 0 || _stricmp(a_name, "_visible") == 0) && Blocked(_ReturnAddress())) {
				return true;
			}
			return setMember(a_this, a_data, a_name, a_value, a_isClip);
		}

		void DisplayHook(RE::GFxMovieView* a_this)
		{
			Manager::Get().BeforeDisplay(a_this);
			display(a_this);
		}

		template <class T>
		bool Hook(std::uintptr_t a_target, T* a_hook, T** a_original, const char* a_name)
		{
			const auto target = reinterpret_cast<void*>(a_target);
			const auto status = MH_CreateHook(target, reinterpret_cast<void*>(a_hook), reinterpret_cast<void**>(a_original));
			if (status != MH_OK || MH_EnableHook(target) != MH_OK) {
				REX::ERROR("Can't hook {}: {}", a_name, MH_StatusToString(status));
				return false;
			}
			return true;
		}
	}

	void Install()
	{
		MH_Initialize();  // harmless if the overlay code got here first

		auto&      manager = Manager::Get();
		const auto lock = manager.Lock();
		for (const auto& name : manager.settings.overridden) {
			const auto module = GetModuleHandleA(name.c_str());
			MODULEINFO info{};
			if (!module || !GetModuleInformation(GetCurrentProcess(), module, &info, sizeof(info))) {
				continue;
			}
			const auto begin = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
			blocked.push_back({ begin, begin + info.SizeOfImage });
			manager.overriding += (manager.overriding.empty() ? "" : ", ") + name;
			REX::INFO("Overriding {}", name);
		}
		if (blocked.empty()) {
			return;
		}
		static const REL::Relocation<std::uintptr_t> infoAddress{ RELOCATION_ID(80263, 82287) };
		static const REL::Relocation<std::uintptr_t> memberAddress{ RELOCATION_ID(80268, 82292) };
		Hook(infoAddress.address(), SetDisplayInfoHook, &setDisplayInfo, "SetDisplayInfo");
		Hook(memberAddress.address(), SetMemberHook, &setMember, "SetMember");
	}

	void HookDisplay(RE::GFxMovieView* a_view)
	{
		static bool done = false;
		if (done || !a_view) {
			return;
		}
		done = true;
		constexpr std::size_t kDisplaySlot = 0x26;  // GFxMovieView::Display
		const auto            vtable = *reinterpret_cast<const std::uintptr_t* const*>(a_view);
		Hook(vtable[kDisplaySlot], DisplayHook, &display, "GFxMovieView::Display");
	}

	void Tick(bool a_enabled)
	{
		active.store(a_enabled, std::memory_order_relaxed);

		// iHUD polls its own on/off global and stands down when it is 0.
		static RE::TESGlobal* const iHUD = [] {
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto global = data && data->LookupLoadedModByName("iHUD.esp") ? RE::TESForm::LookupByEditorID<RE::TESGlobal>("iHUDEnabled") : nullptr;
			if (global) {
				Manager::Get().overriding += (Manager::Get().overriding.empty() ? "" : ", ") + "iHUD"s;
				REX::INFO("Overriding iHUD");
			}
			return global;
		}();
		if (iHUD && a_enabled && iHUD->value != 0.0f) {
			iHUD->value = 0.0f;
		}
	}
}
