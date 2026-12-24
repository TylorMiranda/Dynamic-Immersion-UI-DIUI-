#pragma once

// Works out what an on-screen element is from its menu, clip path and SWF file,
// and which situations it needs. Known elements come from the table, anything
// else goes through keywords, and what is still unknown shows when its content changes.

#include <string>
#include <string_view>
#include <vector>

#include "Core/Types.h"

namespace DIUI::Core
{
	// Stands in for a menu name for widgets that mods draw themselves, outside the game's UI.
	inline constexpr std::string_view kOverlayMenu = "Overlay";

	// DLLs that draw with the same tools but are not gameplay widgets: renderers, settings pages, the Tween menu.
	[[nodiscard]] inline bool IsOffLimitsOverlay(std::string_view a_module);

	enum Flags : std::uint8_t
	{
		kNoFlags = 0,
		kSplit = 1 << 0,      // only a container: its children are the elements
		kIgnore = 1 << 1,     // never touched
		kFast = 1 << 2,       // needs to react quickly (crosshair, prompts)
		kRaise = 1 << 3,      // its owner fades it out when full or idle; show it anyway when asked
		kPauseFrame = 1 << 4  // vanilla meter: visible only while its timeline sits on "Pause"
	};

	struct Kind
	{
		std::string  label;
		Set          set{ Set::kOther };
		Situations   situations{ 0 };
		std::uint8_t flags{ kNoFlags };
		bool         known{ false };
	};

	[[nodiscard]] inline std::string ToLower(std::string_view a_text)
	{
		std::string out{ a_text };
		for (auto& ch : out) {
			ch = Lower(ch);
		}
		return out;
	}

	// '*' matches any run of characters, including '/'.
	[[nodiscard]] constexpr bool Glob(std::string_view a_pattern, std::string_view a_text) noexcept
	{
		std::size_t p = 0, t = 0, star = std::string_view::npos, mark = 0;
		while (t < a_text.size()) {
			if (p < a_pattern.size() && a_pattern[p] == '*') {
				star = p++;
				mark = t;
			} else if (p < a_pattern.size() && Lower(a_pattern[p]) == Lower(a_text[t])) {
				++p;
				++t;
			} else if (star != std::string_view::npos) {
				p = star + 1;
				t = ++mark;
			} else {
				return false;
			}
		}
		while (p < a_pattern.size() && a_pattern[p] == '*') {
			++p;
		}
		return p == a_pattern.size();
	}

	// Interface/exported/widgets/skyui/activeeffects.swf -> activeeffects
	[[nodiscard]] inline std::string FileStem(std::string_view a_url)
	{
		if (const auto query = a_url.find('?'); query != std::string_view::npos) {
			a_url = a_url.substr(0, query);
		}
		if (const auto slash = a_url.find_last_of("/\\"); slash != std::string_view::npos) {
			a_url.remove_prefix(slash + 1);
		}
		return std::string{ a_url.substr(0, a_url.rfind('.')) };
	}

	[[nodiscard]] constexpr bool IsDigit(char a_ch) noexcept { return a_ch >= '0' && a_ch <= '9'; }

	// Clips made at runtime carry a number (one per enemy, per message, per marker).
	// They share one setting: InfoBar_1048576 -> InfoBar_#
	[[nodiscard]] inline std::string StableName(std::string_view a_name)
	{
		auto end = a_name.size();
		while (end > 0 && IsDigit(a_name[end - 1])) {
			--end;
		}
		return end == a_name.size() ? std::string{ a_name } : std::string{ a_name.substr(0, end) } + '#';
	}

	// Flash names unnamed clips instance1, instance2... in creation order, so they can't be told apart between runs.
	[[nodiscard]] inline bool IsAnonymous(std::string_view a_name) { return a_name.empty() || IEquals(StableName(a_name), "instance#"); }

	// CrosshairInstance -> Crosshair, EnemyMagicka_mc -> Enemy Magicka
	[[nodiscard]] inline std::string Readable(std::string_view a_name)
	{
		static constexpr std::string_view kSuffixes[]{ "_inject", "Instance", "_mc", "_tf", "Holder", "Base" };
		bool                              again = true;
		while (again) {
			again = false;
			for (const auto suffix : kSuffixes) {
				if (a_name.size() > suffix.size() && IEquals(a_name.substr(a_name.size() - suffix.size()), suffix)) {
					a_name.remove_suffix(suffix.size());
					again = true;
				}
			}
		}
		const auto  upper = [](char a_ch) { return a_ch >= 'A' && a_ch <= 'Z'; };
		std::string out;
		for (std::size_t i = 0; i < a_name.size(); ++i) {
			const char ch = a_name[i];
			if (ch == '_' || ch == '#') {
				if (!out.empty() && out.back() != ' ') {
					out += ' ';
				}
				continue;
			}
			const bool lowerBefore = i > 0 && !upper(a_name[i - 1]) && !IsDigit(a_name[i - 1]);
			if (upper(ch) && lowerBefore && !out.empty() && out.back() != ' ') {
				out += ' ';
			}
			out += out.empty() && ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 32) : ch;
		}
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
		return out.empty() ? std::string{ a_name } : out;
	}

	// Full-screen menus, the main menu, the pause menu and the Tween menu are off limits.
	[[nodiscard]] inline bool IsOffLimits(std::string_view a_menu)
	{
		static constexpr std::string_view kDenied[]{
			"*Tween*", "Main Menu", "*MainMenu*", "Journal Menu", "Console*", "Cursor Menu", "Fader Menu", "Loading Menu", "Mist Menu",
			"InventoryMenu", "MagicMenu", "ContainerMenu", "BarterMenu", "GiftMenu", "FavoritesMenu", "Crafting Menu", "MapMenu", "StatsMenu",
			"LevelUp Menu", "Training Menu", "Lockpicking Menu", "Book Menu", "MessageBoxMenu", "Sleep/Wait Menu", "RaceSex Menu", "Dialogue Menu",
			"Credits Menu", "TitleSequence Menu", "Tutorial Menu", "Kinect Menu", "SafeZoneMenu", "StreamingInstallMenu", "ModManagerMenu",
			"Creation Club Menu", "Top Menu", "Overlay Menu", "Overlay Interaction Menu", "LoadWaitSpinner", "CustomMenu", "*PhotoMode*", "*screenarcher*"
		};
		for (const auto pattern : kDenied) {
			if (Glob(pattern, a_menu)) {
				return true;
			}
		}
		return false;
	}

	inline bool IsOffLimitsOverlay(std::string_view a_module)
	{
		static constexpr std::string_view kDenied[]{ "DIUI", "SKSEMenuFramework", "*Tween*", "CommunityShaders*", "OpenShaders*", "LTBL*", "ReShade*", "*Upscal*",
			"*ENB*", "SSEDisplayTweaks", "*PhotoMode*", "*Console*", "*Modex*", "CatMenu*", "FluidPhysics" };
		for (const auto pattern : kDenied) {
			if (Glob(pattern, a_module)) {
				return true;
			}
		}
		return false;
	}

	namespace detail
	{
		struct Rule
		{
			std::string_view pattern;
			const char*      label;
			Set              set;
			Situations       situations;
			int              flags;
		};

		using enum Situation;

		inline constexpr Situations kOwner = Bits(kOwnerDecides);

		// First match wins. Text is "<menu>:<path>".
		inline constexpr Rule kRules[]{
			// Vanilla HUD, also SkyHUD and NordenUI builds of it
			{ "HUD Menu:/", "", Set::kOther, 0, kSplit },
			{ "HUD Menu:/HUDMovieBaseInstance", "", Set::kOther, 0, kSplit },
			{ "HUD Menu:/WidgetContainer", "", Set::kOther, 0, kSplit },
			{ "HUD Menu:/AHZWidgetContainer", "", Set::kOther, 0, kSplit },
			{ "HUD Menu:*/Health", "Health Bar", Set::kVitals, Bits(kInCombat, kHealthNotFull), kRaise | kPauseFrame },
			{ "HUD Menu:*/Magica", "Magicka Bar", Set::kVitals, Bits(kMagickaNotFull, kMagicOut), kRaise | kPauseFrame },
			{ "HUD Menu:*/Stamina", "Stamina Bar", Set::kVitals, Bits(kStaminaNotFull, kSprinting), kRaise | kPauseFrame },
			{ "HUD Menu:*/ChargeMeters", "", Set::kWeapons, 0, kSplit },
			{ "HUD Menu:*/ChargeMeters/LeftHandChargeMeterInstance", "Enchantment Charge (Left)", Set::kWeapons, kOwner, 0 },
			{ "HUD Menu:*/ChargeMeters/RightHandChargeMeterInstance", "Enchantment Charge (Right)", Set::kWeapons, kOwner, 0 },
			{ "HUD Menu:*/BottomLeftLockInstance", "Enchantment Charge (Left)", Set::kWeapons, kOwner, 0 },
			{ "HUD Menu:*/BottomRightLockInstance", "Enchantment Charge (Right)", Set::kWeapons, kOwner, 0 },
			{ "HUD Menu:*/ArrowInfoInstance", "Arrow Count", Set::kWeapons, Bits(kBowOut), 0 },
			{ "HUD Menu:*/CompassShoutMeterHolder", "", Set::kNavigation, 0, kSplit },
			{ "HUD Menu:*/CompassShoutMeterHolder/Compass", "Compass", Set::kNavigation, Bits(kLocationChanged, kMounted, kInCombat), 0 },
			{ "HUD Menu:*/CompassShoutMeterHolder/Shout*", "Shout Meter", Set::kCombat, Bits(kShoutRecovering), 0 },
			{ "HUD Menu:*/Crosshair", "Crosshair", Set::kCombat, Bits(kAiming, kCasting, kMagicOut, kBowOut, kCrosshairTarget), kFast },
			{ "HUD Menu:*/StealthMeterInstance", "Sneak Eye", Set::kCombat, Bits(kSneaking), kFast },
			{ "HUD Menu:*/EnemyHealth_mc", "Enemy Health", Set::kCombat, kOwner, 0 },
			{ "HUD Menu:*/FloatingQuestMarkerInstance", "Floating Quest Marker", Set::kNavigation, Bits(kLocationChanged, kSneaking), 0 },
			{ "HUD Menu:*/LocationLockBase", "Location Name", Set::kNavigation, kOwner, 0 },
			{ "HUD Menu:*/RolloverName_mc", "Target Name", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/RolloverInfo_mc", "Target Weight and Value", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/GrayBarInstance", "Target Divider Line", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/ActivateButton", "Activate Button Prompt", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/FavorBackButtonBase", "Follower Command Back Button", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/SubtitleTextHolder", "Subtitles", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/MessagesBlock", "Corner Notifications", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/QuestUpdateBaseInstance", "Quest, Level and Shout Banners", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/TutorialLockInstance", "Tutorial Hints", Set::kMessages, kOwner, 0 },
			{ "HUD Menu:*/TimeDisplay", "Clock (SkyHUD)", Set::kStatus, Bits(kHourChanged, kLocationChanged), 0 },
			{ "HUD Menu:*/QuestItemList*", "Quest Item List", Set::kNavigation, kOwner, 0 },
			{ "HUD Menu:*/ConfigWarning", "", Set::kOther, 0, kIgnore },
			{ "HUD Menu:*/WeightTranslated", "", Set::kOther, 0, kIgnore },
			{ "HUD Menu:*/ValueTranslated", "", Set::kOther, 0, kIgnore },
			{ "HUD Menu:*RefInstance", "", Set::kOther, 0, kIgnore },

			// moreHUD
			{ "HUD Menu:/AHZWidgetContainer/*", "moreHUD Target Info", Set::kMessages, kOwner, 0 },

			// TrueHUD
			{ "TrueHUD:/", "", Set::kOther, 0, kSplit },
			{ "TrueHUD:/TrueHUD", "", Set::kOther, 0, kSplit },
			{ "TrueHUD:*VisibilityWidgets", "", Set::kOther, 0, kSplit },
			{ "TrueHUD:*PlayerWidget*/Health", "Health Bar (TrueHUD)", Set::kVitals, Bits(kInCombat, kHealthNotFull), kRaise },
			{ "TrueHUD:*PlayerWidget*/Magicka", "Magicka Bar (TrueHUD)", Set::kVitals, Bits(kMagickaNotFull, kMagicOut), kRaise },
			{ "TrueHUD:*PlayerWidget*/Stamina", "Stamina Bar (TrueHUD)", Set::kVitals, Bits(kStaminaNotFull, kSprinting), kRaise },
			{ "TrueHUD:*PlayerWidget*/Special", "Special Bar (TrueHUD)", Set::kVitals, kOwner, 0 },
			{ "TrueHUD:*PlayerWidget*/ShoutIndicator", "Shout Indicator (TrueHUD)", Set::kCombat, Bits(kShoutRecovering), 0 },
			{ "TrueHUD:*PlayerWidget*/EnchantmentChargeMeter", "Enchantment Charge (TrueHUD)", Set::kWeapons, Bits(kEnchantedOut), kRaise },
			{ "TrueHUD:*PlayerWidget*/*", "", Set::kOther, 0, kIgnore },
			{ "TrueHUD:*PlayerWidget*", "", Set::kVitals, 0, kSplit },
			{ "TrueHUD:*BossBar*", "Boss Health Bars", Set::kCombat, kOwner, 0 },
			{ "TrueHUD:*InfoBar*", "Floating Enemy Bars", Set::kCombat, kOwner, 0 },
			{ "TrueHUD:*FloatingText*", "Floating Damage Text", Set::kCombat, kOwner, 0 },
			{ "TrueHUD:*Loot*", "Recent Loot List", Set::kMessages, kOwner, 0 },
			{ "TrueHUD:*Shout*", "Shout Indicator (TrueHUD)", Set::kCombat, Bits(kShoutRecovering), 0 },
		};

		struct Keyword
		{
			std::string_view word;
			Set              set;
			Situations       situations;
			int              flags;
		};

		// Tried in order against the clip name and the SWF file name, lower case.
		inline constexpr Keyword kKeywords[]{
			{ "detectionmeter", Set::kCombat, kOwner, 0 },
			{ "followerstats", Set::kCompanions, kOwner, 0 },
			{ "follower", Set::kCompanions, Bits(kFollowerHurt), 0 },
			{ "partysheet", Set::kCompanions, Bits(kFollowerHurt, kInCombat), 0 },
			{ "party", Set::kCompanions, Bits(kFollowerHurt), 0 },
			{ "loot", Set::kMessages, kOwner, 0 },
			{ "btps", Set::kMessages, kOwner, 0 },
			{ "achievement", Set::kMessages, kOwner, 0 },
			{ "announce", Set::kMessages, kOwner, 0 },
			{ "notif", Set::kMessages, kOwner, 0 },
			{ "message", Set::kMessages, kOwner, 0 },
			{ "subtitle", Set::kMessages, kOwner, 0 },
			{ "bestiary", Set::kMessages, kOwner, 0 },
			{ "parkour", Set::kMessages, kOwner, 0 },
			{ "hotkeyreminder", Set::kMessages, kOwner, 0 },
			{ "spinicon", Set::kMessages, kOwner, 0 },
			{ "minimap", Set::kNavigation, Bits(kOutdoors, kLocationChanged), 0 },
			{ "compass", Set::kNavigation, Bits(kLocationChanged, kMounted, kInCombat), 0 },
			{ "location", Set::kNavigation, kOwner, 0 },
			{ "waypoint", Set::kNavigation, kOwner, 0 },
			{ "oxygen", Set::kVitals, kOwner, 0 },
			{ "breath", Set::kVitals, kOwner, 0 },
			{ "castingbar", Set::kWeapons, Bits(kCasting, kAiming), 0 },
			{ "damage", Set::kCombat, kOwner, 0 },
			{ "boss", Set::kCombat, kOwner, 0 },
			{ "enemy", Set::kCombat, kOwner, 0 },
			{ "target", Set::kCombat, kOwner, 0 },
			{ "stealth", Set::kCombat, Bits(kSneaking), 0 },
			{ "sneak", Set::kCombat, Bits(kSneaking), 0 },
			{ "detect", Set::kCombat, Bits(kSneaking), 0 },
			{ "crosshair", Set::kCombat, Bits(kAiming, kCasting, kCrosshairTarget), kFast },
			{ "combatalert", Set::kCombat, kOwner, 0 },
			{ "shout", Set::kCombat, Bits(kShoutRecovering), 0 },
			{ "health", Set::kVitals, Bits(kInCombat, kHealthNotFull), kRaise },
			{ "magicka", Set::kVitals, Bits(kMagickaNotFull, kMagicOut), kRaise },
			{ "stamina", Set::kVitals, Bits(kStaminaNotFull, kSprinting), kRaise },
			{ "charge", Set::kWeapons, Bits(kEnchantedOut), 0 },
			{ "ammo", Set::kWeapons, Bits(kBowOut), 0 },
			{ "arrow", Set::kWeapons, Bits(kBowOut), 0 },
			{ "durability", Set::kWeapons, Bits(kWeaponOut), 0 },
			{ "equip", Set::kWeapons, Bits(kWeaponOut, kContentChanged), 0 },
			{ "hotbar", Set::kWeapons, Bits(kWeaponOut), 0 },
			{ "activeeffect", Set::kStatus, Bits(kEffectsChanged, kInCombat), 0 },
			{ "effect", Set::kStatus, Bits(kEffectsChanged), 0 },
			{ "resist", Set::kStatus, Bits(kInCombat, kEffectsChanged), 0 },
			{ "temperature", Set::kStatus, Bits(kContentChanged), 0 },
			{ "frostfall", Set::kStatus, Bits(kContentChanged), 0 },
			{ "hunger", Set::kStatus, Bits(kContentChanged), 0 },
			{ "gold", Set::kStatus, Bits(kGoldChanged), 0 },
			{ "weight", Set::kStatus, Bits(kWeightChanged, kNearlyOverloaded), 0 },
			{ "lvl", Set::kStatus, Bits(kSkillProgress), 0 },
			{ "level", Set::kStatus, Bits(kSkillProgress), 0 },
			{ "experience", Set::kStatus, Bits(kSkillProgress), 0 },
			{ "gametime", Set::kStatus, Bits(kHourChanged, kLocationChanged), 0 },
			{ "playtime", Set::kStatus, Bits(kHourChanged), 0 },
			{ "clock", Set::kStatus, Bits(kHourChanged, kLocationChanged), 0 },
			{ "date", Set::kStatus, Bits(kHourChanged, kLocationChanged), 0 },
		};
	}

	// a_name is what the player should see when no rule has a label; a_source is the SWF it came from.
	[[nodiscard]] inline Kind Classify(std::string_view a_menu, std::string_view a_path, std::string_view a_name, std::string_view a_source)
	{
		const auto full = std::string{ a_menu } + ':' + std::string{ a_path };
		for (const auto& rule : detail::kRules) {
			if (Glob(rule.pattern, full)) {
				return { rule.label, rule.set, rule.situations, static_cast<std::uint8_t>(rule.flags), true };
			}
		}
		const auto haystack = ToLower(a_name) + '|' + ToLower(a_source) + '|' + ToLower(a_menu);
		for (const auto& entry : detail::kKeywords) {
			if (haystack.find(entry.word) != std::string::npos) {
				return { Readable(a_name), entry.set, entry.situations, static_cast<std::uint8_t>(entry.flags), true };
			}
		}
		if (a_menu == kOverlayMenu) {
			return { Readable(a_name), Set::kOther, Bits(Situation::kOwnerDecides), kNoFlags, false };
		}
		return { Readable(a_name), Set::kOther, Bits(Situation::kContentChanged), kNoFlags, false };
	}
}
