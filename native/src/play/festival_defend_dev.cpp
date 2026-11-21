// Defend Town Hall's dev menu (docs/design/defend-town-hall.md, section 14, item 15). Another translation unit of
// FestivalGame. hud.gd opens the panel on Ctrl+Alt+D and reads and sets these through defend_dev_get / defend_dev_set:
//
//   - count: every wave's non-boss monsters x this (from the next group spawned; festival_defend.cpp's
//     defend_spawn_group), the alive cap raised with it (defend_dev_cap);
//   - hp, boss_hp: the hit points of monsters and of bosses spawned from then on x these
//     (festival_defend_monsters.cpp's defend_spawn_monster);
//   - ratio (section 14, item 17): spawns to health. A Normal pack comes (the wave's mean base HP / its kind's base HP /
//     hp)^ratio times as big (clamped x0.25 to x4, never below one body): weaker kinds in bigger packs, and a lower
//     health setting brings more of them. 0 turns it off; the default is 1 (half the health, twice the bodies).
//
// The values live on FestivalGame, not in Defend, so a retry or a new night keeps them; they are never saved.

#include "play/festival_defend.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

namespace tot {

namespace {
constexpr float RATIO_MIN = 0.25f, RATIO_MAX = 4.0f; // (the ratio's own swing on a pack, either way)

// The wave's mean base HP over the kinds it has unlocked: the ratio's reference, so a wave of one kind (wave 1) comes
// as planned and only the mix within a wave (and the dev menu's health) moves the counts.
float wave_mean_hp(int wave) {
	const std::vector<MonsterType> types = defend_wave_types(wave);
	if (types.empty()) {
		return 1.0f;
	}
	float sum = 0.0f;
	for (MonsterType t : types) {
		sum += float(tuning(t).hp);
	}
	return sum / float(types.size());
}
} // namespace

float FestivalGame::defend_dev_ratio_mult(const DefendGroup &g, int wave) const {
	if (g.boss != DefendBoss::None || g.exact || g.members.empty() || g.tier(0) != MonsterTier::Normal || defend_dev_ratio_ <= 0.0f) {
		return 1.0f;
	}
	const float hp = float(tuning(g.members[0]).hp) * Math::max(0.01f, defend_dev_hp_);
	return Math::clamp(std::pow(wave_mean_hp(wave) / Math::max(0.01f, hp), defend_dev_ratio_), RATIO_MIN, RATIO_MAX);
}

float FestivalGame::defend_group_bodies(const DefendGroup &g, int wave) const {
	if (g.boss != DefendBoss::None) {
		return float(g.members.size());
	}
	// The ratio never takes a pack below one body by itself (the count multiplier may).
	const float sized = Math::max(1.0f, float(g.members.size()) * defend_dev_ratio_mult(g, wave));
	return sized * Math::max(0.0f, defend_dev_count_);
}

int FestivalGame::defend_dev_cap() const {
	// Room for the count multiplier and for the ratio's health part (a lower health x the ratio: more bodies at once).
	const float hp_part = defend_dev_ratio_ > 0.0f ? Math::clamp(std::pow(1.0f / Math::max(0.01f, defend_dev_hp_), defend_dev_ratio_), RATIO_MIN, RATIO_MAX) : 1.0f;
	return Math::clamp(int(std::lround(float(DEFEND_MAX_ALIVE) * Math::max(1.0f, defend_dev_count_ * hp_part))), DEFEND_MAX_ALIVE, 160);
}

Dictionary FestivalGame::defend_dev_get() const {
	Dictionary d;
	d["count"] = defend_dev_count_;
	d["hp"] = defend_dev_hp_;
	d["boss_hp"] = defend_dev_boss_hp_;
	d["ratio"] = defend_dev_ratio_;
	d["count_default"] = DEFEND_DEV_COUNT;
	d["hp_default"] = DEFEND_DEV_HP;
	d["boss_hp_default"] = DEFEND_DEV_BOSS_HP;
	d["ratio_default"] = DEFEND_SPAWN_RATIO;
	d["cap"] = defend_dev_cap();
	d["defend"] = defend_ != nullptr;
	if (defend_) {
		d["alive"] = defend_->live();
		d["wave"] = defend_->wave;
	}
	return d;
}

void FestivalGame::defend_dev_set(const String &key, const Variant &value) {
	if (key == "panel") {
		defend_dev_panel_ = bool(value); // (the mouse is let go on a turret while it is open)
		return;
	}
	const float v = float(value);
	if (key == "count") {
		defend_dev_count_ = Math::clamp(v, 0.0f, 20.0f);
	} else if (key == "hp") {
		defend_dev_hp_ = Math::clamp(v, 0.01f, 100.0f);
	} else if (key == "boss_hp") {
		defend_dev_boss_hp_ = Math::clamp(v, 0.01f, 100.0f);
	} else if (key == "ratio") {
		defend_dev_ratio_ = Math::clamp(v, 0.0f, 3.0f);
	} else {
		return;
	}
	UtilityFunctions::print(vformat("DEFEND dev: count x%.2f (alive cap %d), HP x%.2f, boss HP x%.2f, spawns-to-health ratio %.2f", defend_dev_count_, defend_dev_cap(), defend_dev_hp_,
			defend_dev_boss_hp_, defend_dev_ratio_));
	if (defend_ && defend_->arena && defend_->phase == Defend::SETUP) {
		defend_preview(); // (the "Next:" line says so)
		defend_hud(true);
	}
}

} // namespace tot
