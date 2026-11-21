// Defend Town Hall's dev menu (docs/design/defend-town-hall.md, section 14, item 15). Another translation unit of
// FestivalGame. hud.gd opens the panel on Ctrl+Alt+D and reads and sets these through defend_dev_get / defend_dev_set:
//
//   - count: every wave's non-boss monsters x this (from the next group spawned; festival_defend.cpp's
//     defend_spawn_group), the alive cap raised with it (defend_dev_cap);
//   - hp, boss_hp: the hit points of monsters and of bosses spawned from then on x these
//     (festival_defend_monsters.cpp's defend_spawn_monster).
//
// The values live on FestivalGame, not in Defend, so a retry or a new night keeps them; they are never saved.

#include "play/festival_defend.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

namespace tot {

int FestivalGame::defend_dev_cap() const {
	return Math::clamp(int(std::lround(float(DEFEND_MAX_ALIVE) * Math::max(1.0f, defend_dev_count_))), DEFEND_MAX_ALIVE, 160);
}

Dictionary FestivalGame::defend_dev_get() const {
	Dictionary d;
	d["count"] = defend_dev_count_;
	d["hp"] = defend_dev_hp_;
	d["boss_hp"] = defend_dev_boss_hp_;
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
	} else {
		return;
	}
	UtilityFunctions::print(vformat("DEFEND dev: count x%.2f (alive cap %d), HP x%.2f, boss HP x%.2f", defend_dev_count_, defend_dev_cap(), defend_dev_hp_, defend_dev_boss_hp_));
	if (defend_ && defend_->arena && defend_->phase == Defend::SETUP) {
		defend_preview(); // (the "Next:" line says so)
		defend_hud(true);
	}
}

} // namespace tot
