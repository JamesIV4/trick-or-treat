#pragma once
// Defend Town Hall's state (FestivalGame::Defend), shared by the two translation units that use it:
// festival_defend.cpp (the mode) and festival_defend_test.cpp (its headless checks). Private to the game.

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <vector>

#include "gen/defend_map.h"
#include "play/defend_waves.h"
#include "play/festival_game.h"
#include "play/helper.h"
#include "play/monsters.h"
#include "play/nav_grid.h"

namespace tot {

// Crew work for helpers (section 7): what the defenses need doing. Filled in by the build loop's defenses at the
// merge; until then the list is always empty and a crew helper waits at its post.
struct CrewJob {
	int id = 0;
	int kind = 0; // 0 unjam a turret, 1 reset a sprung trap, 2 man a turret
	godot::Vector3 pos; // where the helper stands to do it
	int priority = 0; // within a kind, higher first (man: the monsters in the turret's range)
};

// The six costume kids (section 7), in the Helpers tab's order: costume id, name, total waves cleared across
// every night before it can be unlocked (0: open from the start), the one-time unlock price.
struct HelperCostume {
	const char *id, *name;
	int waves, unlock;
};
constexpr int HELPER_COSTUMES = 6;
extern const HelperCostume HELPER_COSTUME[HELPER_COSTUMES];
const HelperCostume *helper_costume(const godot::String &id);
// Section 7's hire prices (the nth hire of the night), the room (2, then 4 and 6 with Bunk Beds), the carry cap
// (20, then 35 / 50 / 80 with the Hall upgrade).
int helper_hire_price(int nth);
int helper_room(int bunk_level);
int helper_carry_cap(int level);

// One hired helper: its body (play/helper.h) and what it is doing.
struct DefendHelper {
	Helper *node = nullptr;
	godot::String costume, name;
	int role = HELPER_FOLLOW;
	int whistle_role = -1; // the role it had before the whistle called it (-1: not whistled)
	godot::Vector3 post; // where its role was set (a crew helper stays within 25 m of it)
	int carry = 0; // collector: candy in its bucket, not yet banked
	int banked = 0; // all it has banked tonight
	int job = -1; // the crew job it holds (crew_claim)
	int job_kind = 0, job_priority = 0;
	godot::Vector3 job_pos;
	int shown_carry = -1, shown_cap = -1, shown_role = -1; // what its bucket and count last showed
	enum Mode { OUT, WORK, SPOOKED, LOOKING, RETURNING } mode = OUT;
	float t = 0.0f; // seconds in the mode
	float spook_t = 0.0f; // the spook's run left (8 s, restarted by a new hit)
	godot::Vector3 spook_from, anchor; // the monster that hit it; where it was hit (the run stays within reach of it)
	godot::Vector3 flee_to;
	float flee_pick = 0.0f, think = 0.0f;
	bool banking = false;
	int slot = 0; // its place round the kid when following
	float spooked_far = 0.0f; // tests: the furthest from `post` while spooked
	int spooks = 0;
};

struct FestivalGame::Defend {
	FestivalGame *game = nullptr;
	uint64_t seed = 0;
	// The arena (the home area): the fixed crescent map (gen/defend_map.h), its Town Hall at the centre.
	bool arena = false, loaded = false, map = false; // map: the area is the crescent map (ctx.defend)
	uint64_t key = 0;
	// The map's layout in world space (hall, porch, columns, hedges, gates, footpaths, build zone, spawns, avenues):
	// what the siege, the director and the placement phase read.
	DefendLayout layout;
	godot::Vector3 hall, fwd, flag, kid; // fwd: the way the hall's door faces (north, toward the fields)
	float kid_yaw = 0.0f;
	NavGrid nav;
	FlowField flow;
	std::vector<float> flow_cost; // per walk-grid cell: the footpaths count less than the grass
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

	// ---- helpers (phase 4; festival_defend_helpers.cpp)
	std::vector<DefendHelper> helpers; // (never shrinks in a night: the index is the monsters' friend id)
	int bunk = 0; // the Bunk Beds hall upgrade (0..2): room for 2, 4, 6
	int carry_level = 0; // the carry cap hall upgrade (0..3): 20, 35, 50, 80
	bool whistled = false; // the whistle called everyone to Follow; the next press sends them back
	// The hall door's two leaves (they swing out as a hired kid comes through).
	godot::Node3D *door_leaf[2] = {};
	godot::MeshInstance3D *door_mesh[2] = {};
	godot::Label3D *door_prompt = nullptr;
	godot::OmniLight3D *door_glow = nullptr;
	float door_open = 0.0f, door_hold = 0.0f;
	int highlight_helper = -1; // the helper highlighted (highlight 2)
	float press_t = 0.0f; // interact held this long on a helper (the radial opens at 0.35 s)
	int radial_helper = -1; // the helper the radial menu is for
	bool helpers_panel = false; // the Helpers panel is open
	godot::String roster_sent; // the HUD roster as last sent
	// Hiring (section 7). why: the reason it was refused (for the HUD and the tests).
	bool hire(const godot::String &costume, godot::String *why = nullptr);
	bool unlock(const godot::String &costume, godot::String *why = nullptr);
	bool unlocked(const godot::String &costume) const { return costumes.has(costume); }
	bool hired(const godot::String &costume) const;
	int room() const { return helper_room(bunk); }
	int hire_price() const { return helper_hire_price(int(helpers.size())); }
	int carry_cap() const { return helper_carry_cap(carry_level); }
	void set_role(int i, int role, bool by_whistle = false);
	// The wallet: every helper price and every banked candy goes through these two (the merge routes them to the
	// mode's own wallet).
	int wallet() const;
	bool pay(int amount);
	void earn(int amount, const godot::Vector3 &at, bool popup);
	// Crew work (section 7). Stubs until the build loop's defenses are merged: no jobs, nothing to claim.
	std::vector<CrewJob> crew_jobs(godot::Vector3 near, float radius);
	bool crew_claim(int id, Helper *h);
	void crew_release(int id);
	void crew_work(int id, float dt);

	int live() const {
		int n = 0;
		for (const Monster *m : alive) {
			n += m->target_alive() ? 1 : 0;
		}
		return n;
	}
};

// Metres walked from p to the flow field's goal ring, following its waypoints (FlowField::next) as a marcher
// does; a huge value when p is cut off.
float defend_flow_walk(const FlowField &flow, godot::Vector3 p);
// The walk-grid cost layer for the crescent map: a metre on a footpath or an avenue counts this much of one on
// the grass (section 2: monsters prefer the footpaths, so traps placed on them get the most use).
constexpr float DEFEND_PATH_COST = 0.8f;
std::vector<float> defend_flow_cost(const NavGrid &nav, const DefendLayout &layout);

} // namespace tot
