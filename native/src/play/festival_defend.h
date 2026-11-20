#pragma once
// Defend Town Hall's state (FestivalGame::Defend), shared by the two translation units that use it:
// festival_defend.cpp (the mode) and festival_defend_test.cpp (its headless checks). Private to the game.

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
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

	// ---- Phase 5 (festival_defend_monsters.cpp): tiers, bosses, roles, the next-wave preview.
	godot::Ref<godot::ShaderMaterial> bar_mat; // every health bar's (HealthBar::make_material)
	// The boss avenues (section 2; on the stock town: three road routes from spread-out spawn points to the hall,
	// pushed off the walls). Each starts at spawns[avenue_spawn[k]] and ends by the hall.
	std::vector<std::vector<godot::Vector3>> avenues;
	std::vector<int> avenue_spawn;
	// The preview: the next wave's plan (made when its setup begins; defend_start_wave uses this same plan), the
	// beacons on its spawn points and its boss's avenue, the HUD line.
	DefendWavePlan next;
	bool next_ok = false;
	std::vector<godot::MeshInstance3D *> beacons;
	godot::String next_line;
	Monster *boss = nullptr; // the live boss (the HUD's wide bar)
	godot::String boss_name;
	// Per-wave tallies (the night check prints them) and the night's.
	int spawned_by[int(MonsterType::Count)][4] = {};
	int leaks = 0, candy_dropped = 0, wave_candy = 0, splits = 0, broods = 0, heals = 0, stomps = 0, wraps = 0, tramples = 0, max_live = 0;
	float hall_damage_taken = 0.0f;
	DefendBoss boss_spawned = DefendBoss::None;
	bool invulnerable = false; // tests: hits count, the hall's HP never falls
	// Monsters that come out of other monsters (slime splits, brood packs) wait for the next frame step: the
	// hooks fire from inside a hit or a physics tick, perhaps while something walks the alive list.
	struct Pending {
		MonsterType type;
		MonsterTier tier;
		godot::Vector3 at;
	};
	std::vector<Pending> pending;
	std::vector<const Monster *> leaked; // reached the hall this wave (counted once each)
	// Hooks for defenses that do not exist on this branch yet: no-op stubs the defenses merge fills in
	// (festival_defend_monsters.cpp, "hooks").
	void on_boss_shockwave(const godot::Vector3 &pos, float radius); // King Pumpkin landed: spring every trap within radius
	void on_wrap_turrets(const godot::Vector3 &pos, float radius, float secs); // The Wrapped One: wrap every turret within radius
	void on_boss_trample(const godot::Vector3 &pos, float radius); // a boss's footprint: flatten barricades (and decoys) within radius
};

} // namespace tot
