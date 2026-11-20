#pragma once
// Defend Town Hall's state (FestivalGame::Defend), shared by the two translation units that use it:
// festival_defend.cpp (the mode) and festival_defend_test.cpp (its headless checks). Private to the game.

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <vector>

#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>

#include "gen/types.h"
#include "play/defend_waves.h"
#include "play/defenses.h"
#include "play/festival_game.h"
#include "play/monsters.h"
#include "play/nav_grid.h"

namespace tot {

// A placed defense (phase 3). Plain data stepped by the game (festival_defend_build.cpp); `id` is stable
// for its life (barricade hits and the radial menu refer to it), its index in Defend::items is not.
struct DefendItem {
	int id = 0;
	DefenseKind kind = DefenseKind::Blaster;
	int tier = 1;
	godot::Vector3 pos; // on the ground
	float yaw = 0.0f;
	int spent = 0; // everything paid for it (the price and its upgrades)
	int bought_setup = -1; // the setup phase it was bought in (a sale then is an undo)
	DefenseModel model;
	godot::StaticBody3D *body = nullptr;
	bool dead = false; // a barricade chewed through: removed at the next step
	// Turrets.
	float cd = 0.0f, aim = 0.0f, retarget = 0.0f, fire_anim = 0.0f;
	Monster *target = nullptr;
	int shots = 0;
	bool manned = false;
	// Snap Trap.
	enum Trap { ARMED, CLICK, SPRUNG, RESETTING } trap = ARMED;
	float trap_t = 0.0f;
	int springs = 0, resets = 0;
	// Hay Barricade.
	float hp = 0.0f, hp_max = 0.0f, hit_flash = 0.0f;
	godot::Node3D *bar = nullptr;
	godot::MeshInstance3D *bar_fill = nullptr;
	int pops = 0; // monsters it finished off
	bool solid() const { return defense_def(kind).solid; }
	bool turret() const { return defense_def(kind).family == DefenseFamily::Turret; }
};

// Something in the kit: bought (or picked up with Move), not yet placed.
struct DefendKitItem {
	DefenseKind kind = DefenseKind::Blaster;
	int tier = 1, spent = 0, bought_setup = -1;
};

// A turret's shot (no light: a glowing ember, or a lobbed glob of goop).
struct DefendShot {
	godot::MeshInstance3D *node = nullptr;
	godot::Vector3 pos, vel, from, land;
	Monster *target = nullptr;
	float life = 0.0f, damage = 1.0f, t = 0.0f, flight = 1.0f;
	bool burst = false, goop = false, by_player = false;
	int owner = 0, tier = 1;
};

// A goop puddle on the ground.
struct DefendPuddle {
	godot::Node3D *node = nullptr;
	godot::Vector3 pos;
	float r = 1.25f, life = 4.0f, t = 0.0f, slow = 0.45f, dps = 0.0f, tick = 0.0f;
	bool sticky = false;
	int owner = 0;
};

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
	enum Highlight { HL_NONE, HL_FLAG, HL_DOOR, HL_TRAP_RESET, HL_TURRET, HL_ITEM };
	int highlight = 0; // a Highlight (1: the start flag)
	int hl_item = -1; // the DefendItem id highlighted (traps, turrets, other items)
	bool press_armed = false; // interact went down on something highlighted: it acts on release
	float press_t = 0.0f; // how long it has been held (0.35 s: the radial menu)
	godot::Label3D *prompt = nullptr; // the bubble over what X will act on (the flag has its own)
	// Tests: the monsters do not see the kid ("no player input").
	bool ignore_player = false;
	float hud_t = 0.0f;
	// ---- Phase 3: the build loop.
	godot::Vector3 door; // the hall's front door (the menu opens here)
	float hall_r = 3.2f, goal_out = 5.0f; // the hall's footprint and the flow field's goal ring (the route check floods the same ring)
	// The stock town's map, copied out for the build-zone and footpath stubs (build_zone_ok, path_dir_at).
	RoadNet roads;
	struct LotBox {
		godot::Transform3D inv; // settlement-local to lot-local
		float y = 0.0f; // its frame's height
		float width = 0.0f, depth = 0.0f;
	};
	std::vector<LotBox> lots;
	godot::Vector3 origin; // the arena's world origin
	bool zone_any = false; // tests: every spot counts as inside the build zone
	// The build zone (section 2), from the map (the stock-town stub until the crescent map merges).
	bool build_zone_ok(const godot::Vector2 &xz) const;
	// On a footpath? dir = along it (traps snap to it).
	bool path_dir_at(const godot::Vector2 &xz, godot::Vector2 *dir) const;
	// The walk grid without any defenses, and the barricades' extra cost per cell.
	std::vector<float> flow_cost;
	float flow_ms = 0.0f; // the last flow-field rebuild
	int flow_builds = 0;
	// Placed things, the kit, and the menu.
	std::vector<DefendItem> items;
	int next_item = 1;
	std::vector<DefendKitItem> kit;
	int kit_sel = 0, kit_cap = DEFEND_KIT;
	int setup_id = 0; // counts setup phases (a sale in the one an item was bought in is an undo)
	int reinforce = 0; // Reinforce levels bought (+100 max HP each)
	bool menu = false; // the hall menu is open
	int menu_tab = 0; // 0 Defenses, 1 Helpers, 2 Hall, 3 Hero
	// Build mode (section 6).
	bool build = false, build_hold = false;
	float build_t = 0.0f, ghost_dist = 3.0f, ghost_yaw = 0.0f, rot_repeat = 0.0f;
	bool ghost_manual = false; // rotate was pressed: the path snap no longer applies
	DefenseModel ghost;
	godot::Node3D *ghost_root = nullptr;
	godot::MeshInstance3D *ghost_ring = nullptr;
	godot::Label3D *ghost_label = nullptr;
	int ghost_kind = -1, ghost_tier = 0;
	godot::Vector3 ghost_pos;
	float ghost_at_yaw = 0.0f;
	bool ghost_ok = false, ghost_tint_ok = true, ghost_slid = false;
	godot::String ghost_why;
	int ghost_cell = -1; // the walk-grid cell the route check last ran for
	bool ghost_route = true;
	godot::Ref<godot::StandardMaterial3D> ghost_teal, ghost_red, ring_teal, ring_red;
	// In the field.
	int manning = -1; // the turret's id the kid is on
	bool hush = false; // X was just used (placed, got off, picked): it does nothing more until released
	bool radial = false, radial_release = false;
	int radial_item = -1, radial_sel = -1;
	godot::Label3D *radial_labels[4] = {};
	std::vector<DefendShot> shots;
	std::vector<DefendPuddle> puddles;
	godot::Ref<godot::Mesh> ember_mesh, glob_mesh, glob_sticky_mesh, puddle_mesh, puddle_sticky_mesh;
	std::vector<std::pair<Monster *, float>> thorns; // barricade thorn damage, applied at the next step
	// Ledgers (the build check's arithmetic).
	int spent_total = 0, refunded = 0, picked = 0, def_pops = 0, shots_fired = 0, trap_springs = 0, trap_resets = 0, barricade_hits = 0, puddles_made = 0;
	// The Defend profile (kept between nights, apart from any saved game).
	godot::String profile_path;
	int waves_total = 0, best_wave = 0, stars = 0;
	godot::PackedStringArray costumes;
	bool profile_ok = false;
	DefendItem *item(int id) {
		for (DefendItem &i : items) {
			if (i.id == id && !i.dead) {
				return &i;
			}
		}
		return nullptr;
	}
	bool is_alive(const Monster *m) const {
		for (const Monster *a : alive) {
			if (a == m) {
				return m->target_alive();
			}
		}
		return false;
	}
	int live() const {
		int n = 0;
		for (const Monster *m : alive) {
			n += m->target_alive() ? 1 : 0;
		}
		return n;
	}
};

} // namespace tot
