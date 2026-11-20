#pragma once
// Defend Town Hall's state (FestivalGame::Defend), shared by the two translation units that use it:
// festival_defend.cpp (the mode) and festival_defend_test.cpp (its headless checks). Private to the game.

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <vector>

#include "play/defend_waves.h"
#include "play/festival_game.h"
#include "play/monsters.h"
#include "play/nav_grid.h"

namespace tot {

struct FestivalGame::Defend {
	uint64_t seed = 0;
	// The arena (the home area): the hall stands where the town square's gazebo is.
	bool arena = false, loaded = false, square = false;
	uint64_t key = 0;
	godot::Vector3 hall, fwd, flag, kid; // fwd: from the hall toward the street (the gazebo's opening)
	float kid_yaw = 0.0f;
	NavGrid nav;
	FlowField flow;
	std::vector<godot::Vector3> spawns;
	std::vector<float> spawn_walk, spawn_end_walk; // walking metres to the hall: the spawn point, its road end
	MonsterSiege siege;
	MonsterWorld world;
	godot::Node3D *root = nullptr; // the wave's monsters and the flag
	godot::Node3D *flag_node = nullptr, *pennant = nullptr;
	godot::MeshInstance3D *flag_mesh = nullptr, *pennant_mesh = nullptr;
	godot::OmniLight3D *flag_light = nullptr;
	godot::Label3D *flag_prompt = nullptr;
	float flag_t = 0.0f;
	// The director.
	enum Phase { SETUP, WAVE, CLEAR, LOST } phase = SETUP;
	int wave = 1;
	float timer = -1.0f; // SETUP: seconds left (-1: waits for the flag); WAVE: seconds in; CLEAR: left; LOST: since
	DefendWavePlan plan;
	size_t next_group = 0;
	std::vector<Monster *> alive;
	int spawned = 0, popped = 0, waves_cleared = 0, bonus_paid = 0, early_paid = 0, hall_hits = 0;
	int hits_by_type[int(MonsterType::Count)] = {}; // landed hall hits per monster type
	float hall_hp = DEFEND_HALL_HP, hall_max = DEFEND_HALL_HP;
	bool hit_this_wave = false;
	float hit_flash = 0.0f, bell2 = -1.0f, clang_t = 0.0f;
	// Interact (section 10).
	int highlight = 0; // 0 nothing, 1 the start flag
	bool press_armed = false; // interact went down on something highlighted: it acts on release
	// Tests: the monsters do not see the kid ("no player input").
	bool ignore_player = false;
	float hud_t = 0.0f;
	// The Defend profile (kept between nights, apart from any saved game).
	godot::String profile_path;
	int waves_total = 0, best_wave = 0, stars = 0;
	godot::PackedStringArray costumes;
	bool profile_ok = false;
	int live() const {
		int n = 0;
		for (const Monster *m : alive) {
			n += m->target_alive() ? 1 : 0;
		}
		return n;
	}
};

} // namespace tot
