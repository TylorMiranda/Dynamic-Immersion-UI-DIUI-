#pragma once

// Vocabulary shared by the engine code, the menu and the tests. No game headers here.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "Core/Ini.h"

namespace DIUI::Core
{
	enum class Mode : std::uint8_t
	{
		kDynamic,
		kAlwaysShowing,
		kAlwaysOff,
		kWithParent,  // parts only: no setting of its own
		kTotal
	};

	inline constexpr std::array<std::string_view, 4> kModeKeys{ "Dynamic", "AlwaysShowing", "AlwaysOff", "WithParent" };
	inline constexpr std::array<const char*, 4>      kModeNames{ "Dynamic", "Always Showing", "Always Off", "Same as parent" };

	enum class Set : std::uint8_t
	{
		kVitals,
		kCombat,
		kWeapons,
		kNavigation,
		kStatus,
		kMessages,
		kCompanions,
		kOther,
		kTotal
	};
	inline constexpr std::size_t kSetCount = static_cast<std::size_t>(Set::kTotal);

	inline constexpr std::array<const char*, kSetCount> kSetNames{
		"Vitals", "Combat", "Weapons and Magic", "Navigation", "Status and Character", "Messages and Prompts", "Companions", "Other Widgets"
	};

	enum class Situation : std::uint8_t
	{
		kOwnerDecides,
		kContentChanged,
		kInCombat,
		kWeaponOut,
		kBowOut,
		kAiming,
		kMagicOut,
		kCasting,
		kEnchantedOut,
		kSneaking,
		kSprinting,
		kSwimming,
		kMounted,
		kHealthNotFull,
		kHealthLow,
		kMagickaNotFull,
		kStaminaNotFull,
		kShoutRecovering,
		kCrosshairTarget,
		kLocationChanged,
		kOutdoors,
		kIndoors,
		kEffectsChanged,
		kGoldChanged,
		kWeightChanged,
		kNearlyOverloaded,
		kSkillProgress,
		kHourChanged,
		kFollowerHurt,
		kTotal
	};
	inline constexpr std::size_t kSituationCount = static_cast<std::size_t>(Situation::kTotal);

	struct SituationInfo
	{
		std::string_view key;
		const char*      name;
	};

	inline constexpr std::array<SituationInfo, kSituationCount> kSituations{ {
		{ "OwnerDecides", "When the game or its own mod shows it" },
		{ "ContentChanged", "When what it displays changes" },
		{ "InCombat", "In combat" },
		{ "WeaponOut", "Weapon or spell drawn" },
		{ "BowOut", "Bow or crossbow drawn" },
		{ "Aiming", "Aiming a bow or crossbow" },
		{ "MagicOut", "Spell or staff in hand" },
		{ "Casting", "Casting a spell" },
		{ "EnchantedOut", "Enchanted weapon or staff drawn" },
		{ "Sneaking", "Sneaking" },
		{ "Sprinting", "Sprinting" },
		{ "Swimming", "Swimming" },
		{ "Mounted", "Mounted" },
		{ "HealthNotFull", "Health not full" },
		{ "HealthLow", "Health below 35%" },
		{ "MagickaNotFull", "Magicka not full" },
		{ "StaminaNotFull", "Stamina not full" },
		{ "ShoutRecovering", "Shout recovering" },
		{ "CrosshairTarget", "Looking at something usable" },
		{ "LocationChanged", "Entering a new location" },
		{ "Outdoors", "Outdoors" },
		{ "Indoors", "Indoors" },
		{ "EffectsChanged", "Magic effect gained or lost" },
		{ "GoldChanged", "Gold changed" },
		{ "WeightChanged", "Carried weight changed" },
		{ "NearlyOverloaded", "Carrying over 90% of your limit" },
		{ "SkillProgress", "Skill progress gained" },
		{ "HourChanged", "A new hour begins" },
		{ "FollowerHurt", "A follower is hurt or fighting" },
	} };

	using Situations = std::uint32_t;
	static_assert(kSituationCount <= 32);

	[[nodiscard]] constexpr Situations Bit(Situation a_situation) noexcept { return 1u << static_cast<unsigned>(a_situation); }

	template <class... T>
	[[nodiscard]] constexpr Situations Bits(T... a_situations) noexcept
	{
		return (0u | ... | Bit(a_situations));
	}

	struct Choice
	{
		bool       on{ true };  // off: DIUI leaves the element to the game or its own mod
		Mode       mode{ Mode::kDynamic };
		Situations situations{ 0 };

		friend constexpr bool operator==(const Choice&, const Choice&) = default;
	};

	// "On, Dynamic, InCombat, HealthNotFull"
	[[nodiscard]] inline std::string ToText(const Choice& a_choice)
	{
		std::string text = a_choice.on ? "On, " : "Off, ";
		text += kModeKeys[static_cast<std::size_t>(a_choice.mode)];
		for (std::size_t i = 0; i < kSituationCount; ++i) {
			if (a_choice.situations & (1u << i)) {
				text += ", ";
				text += kSituations[i].key;
			}
		}
		return text;
	}

	// Unknown words are skipped, so an INI from a newer version still loads.
	[[nodiscard]] inline std::optional<Choice> ParseChoice(std::string_view a_text)
	{
		Choice      choice;
		std::size_t field = 0;
		bool        haveMode = false;
		while (true) {
			const auto comma = a_text.find(',');
			const auto word = Trim(a_text.substr(0, comma));
			if (field == 0) {
				if (!IEquals(word, "On") && !IEquals(word, "Off")) {
					return std::nullopt;
				}
				choice.on = IEquals(word, "On");
			} else if (field == 1) {
				for (std::size_t i = 0; i < kModeKeys.size(); ++i) {
					if (IEquals(word, kModeKeys[i])) {
						choice.mode = static_cast<Mode>(i);
						haveMode = true;
					}
				}
			} else {
				for (std::size_t i = 0; i < kSituationCount; ++i) {
					if (IEquals(word, kSituations[i].key)) {
						choice.situations |= 1u << i;
					}
				}
			}
			++field;
			if (comma == std::string_view::npos) {
				break;
			}
			a_text.remove_prefix(comma + 1);
		}
		return haveMode ? std::optional{ choice } : std::nullopt;
	}
}
