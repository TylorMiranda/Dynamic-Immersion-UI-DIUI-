#include "Watcher.h"

namespace DIUI
{
	using enum Core::Situation;

	namespace
	{
		constexpr float kSlowInterval = 0.5f;
		constexpr float kChangeTime = 6.0f;  // how long a change counts as news

		float Fraction(RE::Actor* a_actor, RE::ActorValue a_value)
		{
			const float max = a_actor->GetActorValueMax(a_value);
			return max > 0.0f ? a_actor->AsActorValueOwner()->GetActorValue(a_value) / max : 1.0f;
		}

		bool IsCasting(RE::Actor* a_actor)
		{
			using Source = RE::MagicSystem::CastingSource;
			for (const auto source : { Source::kLeftHand, Source::kRightHand, Source::kOther }) {
				const auto caster = a_actor->GetMagicCaster(source);
				if (caster && caster->currentSpell && caster->state != RE::MagicCaster::State::kNone) {
					return true;
				}
			}
			return false;
		}
	}

	void Watcher::Reset() { *this = Watcher{}; }

	void Watcher::Mark(Core::Situation a_situation, bool a_changed)
	{
		if (a_changed && _primed) {
			_left[static_cast<std::size_t>(a_situation)] = kChangeTime;
		}
	}

	void Watcher::Slow(RE::PlayerCharacter* a_player)
	{
		_slow = 0;

		const auto gold = a_player->GetGoldAmount();
		Mark(kGoldChanged, gold != _gold);
		_gold = gold;

		const auto  values = a_player->AsActorValueOwner();
		const float weight = values->GetActorValue(RE::ActorValue::kInventoryWeight);
		const float limit = values->GetActorValue(RE::ActorValue::kCarryWeight);
		Mark(kWeightChanged, std::abs(weight - _weight) > 0.05f);
		_weight = weight;
		if (limit > 0.0f && weight > limit * 0.9f) {
			_slow |= Bit(kNearlyOverloaded);
		}

		if (const auto skills = a_player->GetInfoRuntimeData().skills; skills && skills->data) {
			float total = skills->data->xp;
			for (const auto& skill : skills->data->skills) {
				total += skill.xp + skill.level;
			}
			Mark(kSkillProgress, total != _skill);
			_skill = total;
		}

		if (const auto calendar = RE::Calendar::GetSingleton()) {
			const int hour = static_cast<int>(calendar->GetHour());
			Mark(kHourChanged, hour != _hour);
			_hour = hour;
		}

		const auto cell = a_player->GetParentCell();
		const bool indoors = cell && cell->IsInteriorCell();
		const auto location = a_player->GetCurrentLocation();
		Mark(kLocationChanged, indoors != _indoors || (location && location != _location));
		_indoors = indoors;
		_location = location;

		std::uint64_t effects = 0;
		a_player->AsMagicTarget()->VisitActiveEffects([&](RE::ActiveEffect* a_effect) {
			if (a_effect && !a_effect->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
				const auto base = a_effect->GetBaseObject();
				if (base && !base->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) {
					effects += base->GetFormID() * 0x9E3779B97F4A7C15ull;  // order does not matter
				}
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		Mark(kEffectsChanged, effects != _effects);
		_effects = effects;

		if (const auto lists = RE::ProcessLists::GetSingleton()) {
			for (const auto& handle : lists->highActorHandles) {
				const auto actor = handle.get();
				if (actor && actor->IsPlayerTeammate() && !actor->IsDead() &&
					(actor->IsInCombat() || Fraction(actor.get(), RE::ActorValue::kHealth) < 0.99f)) {
					_slow |= Bit(kFollowerHurt);
					break;
				}
			}
		}
		_primed = true;
	}

	Core::Situations Watcher::Update(float a_delta)
	{
		const auto player = RE::PlayerCharacter::GetSingleton();
		if (!player || !player->Is3DLoaded()) {
			return 0;
		}

		_slowTimer -= a_delta;
		if (_slowTimer <= 0.0f) {
			_slowTimer = kSlowInterval;
			Slow(player);
		}

		Core::Situations now = _slow;
		const auto       set = [&](Core::Situation a_situation, bool a_true) { now |= a_true ? Bit(a_situation) : 0; };

		for (std::size_t i = 0; i < _left.size(); ++i) {
			if (_left[i] > 0.0f) {
				_left[i] -= a_delta;
				now |= 1u << i;
			}
		}

		const auto state = player->AsActorState();
		const bool drawn = state->IsWeaponDrawn();
		set(kInCombat, player->IsInCombat());
		set(kWeaponOut, drawn);
		set(kSneaking, player->IsSneaking());
		set(kSprinting, state->IsSprinting());
		set(kSwimming, state->IsSwimming());
		set(kMounted, player->IsOnMount());
		set(kIndoors, _indoors);
		set(kOutdoors, !_indoors);
		set(kCasting, IsCasting(player));

		const auto attack = state->GetAttackState();
		set(kAiming, attack >= RE::ATTACK_STATE_ENUM::kBowDraw && attack <= RE::ATTACK_STATE_ENUM::kBowReleasing);

		if (drawn) {
			for (const bool left : { false, true }) {
				const auto object = player->GetEquippedObject(left);
				if (!object) {
					continue;
				}
				if (object->Is(RE::FormType::Spell)) {
					set(kMagicOut, true);
				} else if (const auto weapon = object->As<RE::TESObjectWEAP>()) {
					set(kBowOut, weapon->IsBow() || weapon->IsCrossbow());
					set(kMagicOut, weapon->IsStaff());
					const auto entry = player->GetEquippedEntryData(left);
					set(kEnchantedOut, weapon->IsStaff() || (entry && entry->IsEnchanted()));
				}
			}
		}

		const float health = Fraction(player, RE::ActorValue::kHealth);
		set(kHealthNotFull, health < 0.995f);
		set(kHealthLow, health < 0.35f);
		set(kMagickaNotFull, Fraction(player, RE::ActorValue::kMagicka) < 0.995f);
		set(kStaminaNotFull, Fraction(player, RE::ActorValue::kStamina) < 0.995f);
		set(kShoutRecovering, player->GetVoiceRecoveryTime() > 0.0f);

		if (const auto crosshair = RE::CrosshairPickData::GetSingleton()) {
			set(kCrosshairTarget, static_cast<bool>(crosshair->GetActiveTarget().get()));
		}
		return now;
	}
}
