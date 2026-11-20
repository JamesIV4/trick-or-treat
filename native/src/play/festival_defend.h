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

#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>

#include "gen/defend_map.h"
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
	bool porch = false; // stands on the hall's porch deck (section 2: the height gives +15% range)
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
	// The arena (the home area): the fixed crescent map (gen/defend_map.h), its Town Hall at the centre.
	bool arena = false, loaded = false, map = false; // map: the area is the crescent map (ctx.defend)
	uint64_t key = 0;
	// The map's layout in world space (hall, porch, columns, hedges, gates, footpaths, build zone, spawns, avenues):
	// what the siege, the director and the placement phase read.
	DefendLayout layout;
	godot::Vector3 hall, fwd, flag, kid; // fwd: the way the hall's door faces (north, toward the fields)
	float kid_yaw = 0.0f;
	// The walk grid (solid defense bases stamped on it as walls) and the flow field over it. Its goal, the one the
	// route check floods too: the open cells within goal_out of the porch's steps (siege.hall_half round hall).
	NavGrid nav;
	FlowField flow;
	float goal_out = 2.2f;
	// The flow field over the grid as it stands, the footpath cost and the barricades' extra both kept
	// (festival_defend.cpp; the one place that spells the goal).
	void rebuild_flow();
	// The route check (section 6): every spawn point still reaches the goal with `blocked` cells shut too.
	bool routes_ok(const std::vector<int> &blocked) const;
	// A turret's or device's spot is on the porch deck (it stands there wholly: the height bonus).
	bool on_deck(const godot::Vector3 &at) const;
	std::vector<float> flow_cost; // per walk-grid cell, set once: the footpaths count less than the grass (x DEFEND_PATH_COST)
	std::vector<float> flow_extra; // per walk-grid cell, in cells: the barricades' extra cost (refilled on every rebuild)
	std::vector<godot::Vector3> spawns;
	std::vector<float> spawn_walk; // walking metres from each spawn point to the hall's porch (along the flow field)
	float wall_t = 0.0f; // the soft wall's toast (not again for a while)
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
	godot::Vector3 door; // the hall's front door, on the porch (the menu opens here): layout.door_pos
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
	bool ghost_ok = false, ghost_tint_ok = true, ghost_slid = false, ghost_porch = false;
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

// Metres walked from p to the flow field's goal ring, following its waypoints (FlowField::next) as a marcher
// does; a huge value when p is cut off.
float defend_flow_walk(const FlowField &flow, godot::Vector3 p);
// The walk-grid cost layer for the crescent map: a metre on a footpath or an avenue counts this much of one on
// the grass (section 2: monsters prefer the footpaths, so traps placed on them get the most use).
constexpr float DEFEND_PATH_COST = 0.8f;
std::vector<float> defend_flow_cost(const NavGrid &nav, const DefendLayout &layout);
// Section 2: a turret or device on the porch deck stands about 2 m higher than one on the lawn, which gives it
// this much more range.
constexpr float DEFEND_PORCH_RANGE = 1.15f;
// A defense's reach (turrets' range, from the tier's stats), with the porch bonus when it stands up there.
float defend_range(DefenseKind kind, int tier, bool porch);

} // namespace tot
