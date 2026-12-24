// Native tests for everything that doesn't need the game.
#include <cmath>
#include <iostream>
#include <sstream>

#include "Core/Catalog.h"
#include "Core/Fade.h"
#include "Core/Hotkey.h"
#include "Core/Types.h"

using namespace DIUI::Core;

static int failures = 0;
#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			++failures; \
			std::cerr << __LINE__ << ": " #cond "\n"; \
		} \
	} while (false)

static Situations Sits(std::string_view m, std::string_view p, std::string_view n, std::string_view s = "") { return Classify(m, p, n, s).situations; }

int main()
{
	using enum Situation;
	{  // one press: 1 s in, 10 s shown, 2 s out, 13 s in total
		const FadeTimes times;
		Peek            peek;
		Fader           fader;
		peek.Start(times);
		constexpr float dt = 1.0f / 128.0f;
		float           t = 0, full = -1, leaving = -1, gone = -1;
		while (t < 20.0f) {
			const bool show = peek.Active();
			fader.Update(show, dt, times.in, times.out);
			peek.Update(dt);
			t += dt;
			if (full < 0 && fader.Opacity() >= 1.0f) full = t;
			if (full >= 0 && leaving < 0 && fader.Opacity() < 1.0f) leaving = t;
			if (leaving >= 0 && gone < 0 && fader.Hidden()) gone = t;
		}
		CHECK(std::abs(full - 1.0f) < 0.02f);
		CHECK(std::abs(leaving - 11.0f) < 0.02f);
		CHECK(std::abs(gone - 13.0f) < 0.02f);
	}
	{  // opacity ownership
		OpacityTrack track;
		CHECK(track.Observe(80.0) == 80.0);
		CHECK(track.Target(0.5f, false) == 40.0);
		track.Wrote(40.0);
		CHECK(track.Observe(40.2) == 80.0);  // our own write, rounded by Scaleform
		CHECK(track.Observe(0.0) == 0.0);    // the owner faded it out
		CHECK(track.Target(1.0f, false) == 0.0);
		CHECK(track.Target(1.0f, true) == 100.0);
		(void)track.Observe(37.0);  // caught in the middle of someone else's fade
		CHECK(track.Target(1.0f, true) == 100.0);
		(void)track.Observe(0.0);
		track.Wrote(100.0);
		CHECK(track.Observe(100.0) == 0.0);  // still remembers what to hand back
		track.Release();
		CHECK(track.Observe(100.0) == 100.0);
	}
	{  // overlay windows
		const Region window{ 40, 85, 60, 98 };
		CHECK(ParseRegion(RegionKey(window))->Near(window) && !ParseRegion("Compass"));
		CHECK(WindowLabel(window) == "Bottom centre window (50%, 91%)");
		CHECK(window.Near({ 41, 84, 61, 99 }));
		CHECK(!window.Near({ 5, 85, 25, 98 }));
		CHECK((Region{ 0, 0, 100, 100 }).FullScreen() && !window.FullScreen());
		CHECK(Classify("Overlay", "/SpellHotbar", "SpellHotbar", "SpellHotbar.dll").situations == Bits(kWeaponOut));
		CHECK(Classify("Overlay", "/SkyrimPartySheet", "SkyrimPartySheet", "").set == Set::kCompanions);
		CHECK(Classify("Overlay", "/MaxsuDetectionMeter", "MaxsuDetectionMeter", "").situations == Bits(kOwnerDecides));
		CHECK(Classify("Overlay", "/Mystery", "Mystery", "").situations == Bits(kOwnerDecides));
		CHECK(IsOffLimitsOverlay("TweenMenuOverhaul") && IsOffLimitsOverlay("CommunityShaders") && !IsOffLimitsOverlay("SpellHotbar"));
	}
	{  // hotkeys
		CHECK(Matches(kCtrl | 0x4F, kCtrl | 0x4F));
		CHECK(!Matches(kCtrl | 0x4F, 0x4F));                 // no Ctrl, no peek
		CHECK(Matches(kCtrl | 0x4F, kCtrl | kAlt | 0x4F));   // while sprinting
		CHECK(!Matches(kCtrl | 0x4F, kCtrl | 0x50));
		CHECK(!Matches(0, 0) && !Matches(0, kCtrl | 0x1D));  // cleared keys stay silent
	}
	{  // names
		CHECK(StableName("InfoBar_1048576") == "InfoBar_#");
		CHECK(StableName("Compass") == "Compass");
		CHECK(StableName("0") == "#");
		CHECK(IsAnonymous("instance12") && !IsAnonymous("CrosshairInstance"));
		CHECK(FileStem("Interface/exported/widgets/skyui/activeeffects.swf") == "activeeffects");
		CHECK(FileStem("oxygenMeter2.swf") == "oxygenMeter2");
		CHECK(Readable("EnemyMagicka_mc") == "Enemy Magicka");
		CHECK(Readable("followerstats_inject") == "Followerstats");
		CHECK(Readable("ArrowNumInstance") == "Arrow Num");
	}
	{  // menus that must never be touched
		for (auto name : { "Main Menu", "TweenMenu", "EVM_TweenMenu", "Journal Menu", "InventoryMenu", "MapMenu", "Dialogue Menu" }) CHECK(IsOffLimits(name));
		for (auto name : { "HUD Menu", "TrueHUD", "MiniMapMenu", "STBActiveEffects", "oxygenMeter2", "LootMenu" }) CHECK(!IsOffLimits(name));
	}
	{  // automatic situations, using the element paths found in the installed SWFs
		const auto base = std::string{ "/HUDMovieBaseInstance" };
		CHECK(Classify("HUD Menu", "/", "", "").flags & kSplit);
		CHECK(Classify("HUD Menu", base, "", "").flags & kSplit);
		CHECK(Sits("HUD Menu", base + "/Health", "Health") == Bits(kInCombat, kHealthNotFull));
		CHECK(Classify("HUD Menu", base + "/Health", "Health", "").flags & kPauseFrame);
		CHECK(Sits("HUD Menu", base + "/ArrowInfoInstance", "ArrowInfoInstance") == Bits(kBowOut));
		CHECK(Classify("HUD Menu", base + "/CompassShoutMeterHolder", "", "").flags & kSplit);
		CHECK(Classify("HUD Menu", base + "/CompassShoutMeterHolder/Compass", "", "").set == Set::kNavigation);
		CHECK(Sits("HUD Menu", base + "/CompassShoutMeterHolder/ShoutMeterInstance", "") == Bits(kShoutRecovering));
		CHECK(Classify("HUD Menu", base + "/TopLeftRefInstance", "", "").flags & kIgnore);
		const std::string th = "/TrueHUD/TrueHUD_MainVisibilityWidgets";
		CHECK(Classify("TrueHUD", th, "", "").flags & kSplit);
		CHECK(Classify("TrueHUD", th + "/PlayerWidget", "", "").flags & kSplit);
		CHECK(Classify("TrueHUD", th + "/PlayerWidget/Health", "", "").label == "Health Bar (TrueHUD)");
		CHECK(Sits("HUD Menu", "/WidgetContainer/activeeffects", "activeeffects", "activeeffects") == Bits(kEffectsChanged, kInCombat));
		CHECK(Sits("oxygenMeter2", "/", "oxygenMeter2", "oxygenMeter2") == Bits(kOwnerDecides));
		CHECK(Sits("MiniMapMenu", "/", "MiniMapMenu", "MiniMapMenu") == Bits(kOutdoors, kLocationChanged));
		CHECK(Sits("GoldThing", "/", "goldWidget", "goldWidget") == Bits(kGoldChanged));
		CHECK(Sits("HUD Menu", "/WidgetContainer/zzz", "zzz", "zzz") == Bits(kContentChanged));
	}
	{  // settings survive a round trip through the INI, including odd ids
		const Choice choice{ Mode::kDynamic, Bits(kInCombat, kFollowerHurt) };
		std::istringstream file{ "[Elements]\nTrueHUD:/TrueHUD/InfoBar_# = " + ToText(choice) + "\n" };
		Ini ini;
		ini.Load(file);
		const auto text = ini.Get("Elements", "TrueHUD:/TrueHUD/InfoBar_#");
		CHECK(text.has_value());
		CHECK(text && ParseChoice(*text) == choice);
		CHECK(!ParseChoice("nonsense"));
		CHECK(ParseChoice("alwaysoff, SomethingNew")->mode == Mode::kAlwaysOff);
	}
	std::cout << (failures ? "FAILED\n" : "all core tests passed\n");
	return failures ? 1 : 0;
}
