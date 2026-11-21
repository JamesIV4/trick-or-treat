#pragma once
// Defend Town Hall's state (FestivalGame::Defend), shared by the two translation units that use it:
// festival_defend.cpp (the mode) and festival_defend_test.cpp (its headless checks). Private to the game.

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/core/object_id.hpp>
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
#include "play/helper.h"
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
	// Jams (section 3's roles and bosses; never destroyed): wrapped in bandages (a Mummy's grab: until someone fixes
	// it; The Wrapped One's pulse: until fixed or wrap_t runs out), gummed (a Slime's goo: half the fire rate while
	// gum_t lasts). A wrapped turret neither turns nor fires.
	bool wrapped = false;
	float wrap_t = -1.0f; // seconds the wrap has left (-1: until fixed)
	float gum_t = 0.0f;
	godot::Node3D *wrap_node = nullptr, *gum_node = nullptr;
	int wraps = 0, gums = 0, knocks = 0, fixes = 0; // (tests)
	// Crew (section 7): the helper on it (an index into Defend::helpers; it fires at x1.75 as if manned), and the
	// one holding a crew job on it (its kind: 0 unjam, 1 reset, 2 man) with that job's progress.
	int crew = -1, claimed = -1, claimed_kind = -1;
	float work_t = 0.0f;
	int crew_shots = 0; // (tests: shots fired with a helper on it)
	// Phase 5 (festival_defend_catalogue.cpp). The Moonbeam's beam: seconds on this target, damage owed, the next
	// tick, the strongest it got and all it dealt; its look (under the model: rebuilt after an upgrade).
	float beam_t = 0.0f, beam_acc = 0.0f, beam_tick = 0.0f, beam_peak = 0.0f, beam_dealt = 0.0f;
	godot::Node3D *beam = nullptr;
	godot::MeshInstance3D *beam_shaft = nullptr, *beam_spot = nullptr;
	Monster *beam_of = nullptr; // the target the beam has been growing on
	godot::MeshInstance3D *aura = nullptr; // the Porch Lantern's ring
	int uses = 0; // Taffy Patch: monsters held so far
	int last_chain = 0; // Spark Coil: monsters in the last discharge
	int last_hits = 0; // Boo Balloon: monsters scared by the last shout
	std::vector<Monster *> seen; // Taffy: monsters counted; Boing Pad: monsters its kid-only bounce body ignores
	float buff_rate = 1.0f, buff_range = 1.0f; // a Porch Lantern within reach (turrets)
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
	// Phase 5: a Gumball Mortar shell (lobbed from `from` to `land`; a split's side shells start along the middle
	// one's arc toward `split` and peel off).
	bool mortar = false, shown = true;
	float radius = 0.0f, peak = 6.0f;
	godot::Vector3 split;
	float power = 1.0f; // phase 6, section 7's perks: a Little Witch's goop (its puddle slows and burns 25% more), a Dragon's Blaster
};

// A Spark Coil's arc (one link of a chain): a pooled jagged ribbon shown for a moment.
struct DefendArc {
	godot::MeshInstance3D *node = nullptr;
	float life = 0.0f;
};

// A monster flung by a Boing Pad: hurt where it lands.
struct DefendFlung {
	Monster *m = nullptr;
	float damage = 1.0f, t = 0.0f;
	godot::Vector3 from;
	float from_walk = 0.0f; // its walk to the hall when launched
	int owner = 0;
};

// A goop puddle on the ground.
struct DefendPuddle {
	godot::Node3D *node = nullptr;
	godot::Vector3 pos;
	float r = 1.25f, life = 4.0f, t = 0.0f, slow = 0.45f, dps = 0.0f, tick = 0.0f;
	bool sticky = false;
	int owner = 0;
};

// Crew work for helpers (section 7): what the defenses need doing (Defend::crew_jobs, from Defend::items; in
// festival_defend_helpers.cpp). Nothing to do: a crew helper waits at its post.
struct CrewJob {
	int id = 0;
	int kind = 0; // 0 unjam a turret, 1 reset a sprung trap, 2 man a turret
	godot::Vector3 pos; // where the helper stands to do it
	int priority = 0; // within a kind, higher first (man: the monsters in the turret's range)
};

// The six costume kids (section 7), in the Helpers tab's order: costume id, name, total waves cleared across
// every night before it can be unlocked (0: open from the start), the one-time unlock price, and its perk as the
// one line its tile in the Helpers tab shows.
struct HelperCostume {
	const char *id, *name;
	int waves, unlock;
	const char *perk;
};
// Section 7's costume perks (phase 6, festival_defend_perks.cpp). "It mans" means a helper of that costume on the
// turret's seat (DefendItem::crew); the kid on a turret brings no perk.
constexpr float PERK_DRAGON_DAMAGE = 1.25f; // a Blaster it mans
constexpr float PERK_WITCH_POWER = 1.25f; // a Goop Cauldron (its puddle's slow and burn), Spark Coil or Moonbeam it mans
constexpr float PERK_CAT_RUN = 1.2f; // the Black Cat runs this much faster (and resets a sprung trap with no 2 s of work)
constexpr float PERK_SKELETON_CARRY = 1.5f; // the Skeleton's bucket holds this much more
constexpr float PERK_PUMPKIN_RANGE = 1.2f; // a turret it mans (through defend_range)
// Section 9's Town Hall bell (a Hall-tab upgrade): a rope on the porch by the door; pulled when charged, every
// monster is stunned for 3 s (a boss is slowed instead: Monster::siege_stun); then it recharges over 90 s.
constexpr int DEFEND_BELL_PRICE = 200;
constexpr float DEFEND_BELL_STUN = 3.0f;
constexpr float DEFEND_BELL_RECHARGE = 90.0f;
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
	int crew_on = -1; // the turret id it sits on, manning it (-1: none)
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
	// The walk grid (solid defense bases stamped on it as walls) and the flow field over it. Its goal, the one the
	// route check floods too: the open cells within goal_out of the porch's steps (siege.hall_half round hall).
	NavGrid nav;
	FlowField flow;
	// Ghosts drift through hedges (role ignores_hedges): their own field over a copy of the grid with the hedges open,
	// and the arena's hedge body (shot_through) as a collision exception. Rebuilt with the main field.
	NavGrid ghost_nav;
	FlowField ghost_flow;
	godot::StaticBody3D *hedge_body = nullptr;
	std::vector<int> hedge_cells; // the walk-grid cells the hedges block (open on ghost_nav)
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
	// The march's spread (section 14, item 14): DEFEND_LANES fields like `flow`, each with its own smooth random cost
	// laid over the grass (lane_cost, set once with flow_cost; barricades' extra on top), so each monster crosses the
	// fields its own way and only the hedges' gates bring them together. Rebuilt with `flow`. spread off (tests that
	// stage things on `flow`'s exact walk): every monster walks `flow`, spawns on its point, no weave, no crowding.
	bool spread = true;
	std::vector<FlowField> lanes;
	std::vector<std::vector<float>> lane_cost;
	int lanes_dirty = 0; // lanes still to rebuild since the last rebuild_flow (one a frame: lanes_step)
	void lanes_step();
	int alive_cap = DEFEND_MAX_ALIVE; // the alive cap (the dev menu's count multiplier raises it)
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
	enum Phase { SETUP, WAVE, CLEAR, LOST, WON } phase = SETUP;
	int wave = 1;
	float timer = -1.0f; // SETUP: seconds left (-1: waits for the flag); WAVE: seconds in; CLEAR: left; LOST, WON: since
	DefendWavePlan plan;
	size_t next_group = 0;
	std::vector<Monster *> alive;
	int spawned = 0, popped = 0, waves_cleared = 0, bonus_paid = 0, early_paid = 0, hall_hits = 0;
	int hits_by_type[int(MonsterType::Count)] = {}; // landed hall hits per monster type
	float hall_hp = DEFEND_HALL_HP, hall_max = DEFEND_HALL_HP;
	bool hit_this_wave = false;
	float hit_flash = 0.0f, bell2 = -1.0f; // (the hall's knock per hit: hall_hit's own 1 s gap in audio.gd)
	// Sound (docs/design/defend-sfx.md): the two loops as last set, the Moonbeams lit this frame, each heavy
	// monster's footfall clock.
	bool alarm_on = false, hum_on = false;
	int beams_on = 0;
	struct Stride {
		const Monster *m = nullptr;
		float walked = 0.0f;
		bool floor = true;
	};
	std::vector<Stride> strides;
	int footfalls = 0;
	// Interact (section 10).
	enum Highlight { HL_NONE, HL_FLAG, HL_DOOR, HL_TRAP_RESET, HL_TURRET, HL_ITEM, HL_UNJAM, HL_HELPER, HL_BELL };
	int highlight = 0; // a Highlight (1: the start flag)
	int hl_item = -1; // the DefendItem id highlighted (traps, turrets, other items)
	int hl_sender = -1; // with a turret highlighted: the follower X would send to man it (-1: the kid mans it)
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
	int menu_tab = 0; // 0 Defenses, 1 Helpers, 2 Hall, 3 Hero, 4 Costumes (the kid's own)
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
	// The turret view (section 14, item 16): where the view looks (yaw as a turret's aim: (sin, 0, cos); pitch up
	// from level), the crosshair's point in the world, the monster under it (or nearly: the aim assist), whether the
	// point is within the turret's reach, and the crosshair state the HUD last got (-1: hidden).
	float view_yaw = 0.0f, view_pitch = -0.12f;
	godot::Vector3 aim_point;
	Monster *aim_monster = nullptr;
	bool aim_in_range = false, aim_on = false;
	int crosshair = -1;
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
	// Phase 5: the other nine's looks and ledgers.
	std::vector<DefendArc> arcs;
	std::vector<DefendFlung> flung;
	godot::Ref<godot::Mesh> arc_mesh[3], beam_mesh, spot_mesh, gumball_mesh[3];
	godot::Ref<godot::StandardMaterial3D> glow_mat, aura_mat;
	int discharges = 0, chain_max = 0, mortar_volleys = 0, mortar_bursts = 0, mortar_last_hits = 0, taffy_roots = 0, taffy_worn = 0;
	int flings = 0, mine_bursts = 0, mine_last_hits = 0, decoy_hits = 0, decoys_down = 0, straw_stuns = 0, boos = 0, scared = 0;
	godot::Vector3 mortar_last, mortar_aim; // the last burst, and the spot its volley aimed at
	float fling_last = 0.0f, fling_gain = 0.0f; // the last fling: metres flown (flat), metres added to its walk
	float items_us = 0.0f; // the last defend_items_step, microseconds
	// The Defend profile (kept between nights, apart from any saved game). best_wave and stars are the best of any
	// difficulty; best_by and stars_by per difficulty (Cozy, Spooky, Nightmare); won: a night has been won (Endless
	// from the menu and Nightmare unlocked).
	godot::String profile_path;
	int waves_total = 0, best_wave = 0, stars = 0;
	int best_by[DEFEND_DIFFICULTIES] = {}, stars_by[DEFEND_DIFFICULTIES] = {};
	bool profile_won = false;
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

	// ---- helpers (phase 4; festival_defend_helpers.cpp)
	std::vector<DefendHelper> helpers; // (never shrinks in a night: the index is the monsters' friend id)
	int bunk = 0; // the Bunk Beds hall upgrade (0..2): room for 2, 4, 6
	int carry_level = 0; // the carry cap hall upgrade (0..3): 20, 35, 50, 80
	bool whistled = false; // the whistle called everyone to Follow; the next press sends them back
	// The hall door's two leaves (they swing out as a hired kid comes through).
	godot::Node3D *door_leaf[2] = {};
	godot::MeshInstance3D *door_mesh[2] = {};
	godot::OmniLight3D *door_glow = nullptr;
	float door_open = 0.0f, door_hold = 0.0f;
	int highlight_helper = -1; // the helper highlighted (highlight 2)
	int radial_helper = -1; // the helper the radial menu is for (the build loop's radial, with the three roles)
	bool helpers_panel = false; // the hall menu is open on its Helpers tab
	godot::String roster_sent; // the HUD roster as last sent
	// Hiring (section 7). why: the reason it was refused (for the HUD and the tests).
	bool hire(const godot::String &costume, godot::String *why = nullptr);
	// The hired kid itself (no checks, no price: hire() and a restored night use it), in the doorway, coming out.
	DefendHelper &add_helper(const HelperCostume &c, const godot::String &costume);
	bool unlock(const godot::String &costume, godot::String *why = nullptr);
	bool unlocked(const godot::String &costume) const { return costumes.has(costume); }
	bool hired(const godot::String &costume) const;
	int room() const { return helper_room(bunk); }
	int hire_price() const { return helper_hire_price(int(helpers.size())); }
	int carry_cap() const { return helper_carry_cap(carry_level); }
	int carry_cap_of(int i) const; // helper i's own cap (the Skeleton's perk: x1.5 of carry_cap)
	// The costume id of the helper on turret `it`'s seat (empty: none, or the kid).
	godot::String crew_costume(const DefendItem &it) const;
	void set_role(int i, int role, bool by_whistle = false);
	// The wallet: the night's own (FestivalGame::wallet_, the build loop's). Every helper price and banked candy, and
	// every hall-menu purchase, goes through these two.
	int wallet() const;
	bool pay(int amount);
	void earn(int amount, const godot::Vector3 &at, bool popup);
	// Crew work (section 7) on the placed defenses: unjam a wrapped turret (2.5 s), reset a sprung Snap Trap (2 s),
	// man the unmanned turret with the most monsters in range (on its seat, x1.75).
	// Job ids are item id x 4 + kind. sking: the helper looking (jobs another helper holds are left out).
	std::vector<CrewJob> crew_jobs(godot::Vector3 near, float radius, int asking = -1);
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
	int shock_springs = 0, wrapped_turrets = 0, flattened = 0, unjams = 0; // (the hooks' tallies, for the tests)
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
	// The boss hooks on the real defenses (festival_defend_monsters.cpp, "hooks").
	void on_boss_shockwave(const godot::Vector3 &pos, float radius); // King Pumpkin landed: spring every trap within radius
	void on_wrap_turrets(const godot::Vector3 &pos, float radius, float secs); // The Wrapped One: wrap every turret within radius
	void on_boss_trample(const godot::Vector3 &pos, float radius); // a boss's footprint: flatten barricades (and decoys) within radius

	// ---- Phase 6 (festival_defend_flow.cpp): the night's flow, its warnings, results, retry and saving.
	int difficulty = DEFEND_SPOOKY;
	bool endless = false; // the night goes on past wave 15 (Endless from the menu, or Keep going after the win)
	bool won = false; // wave 15 cleared tonight
	bool retried = false; // "Try this wave again" used tonight (or Continue after a loss): at most 2 stars
	float min_frac = 1.0f; // the hall's lowest share of its hit points tonight (the third star)
	int candy_base = 0; // candy banked before the last restore (the results' total)
	bool restored = false; // this night came back from a snapshot (retry, Continue)
	godot::Dictionary restore; // that snapshot, until the arena has loaded and the defenses and helpers are back
	godot::Dictionary snapshot; // the night as it stood at the start of the current setup phase
	int snapshots = 0, saves = 0; // (tests)
	// The results screen (after the loss sequence, or the sunrise).
	bool results = false;
	godot::Dictionary results_data;
	int reached = 0; // the night's highest wave reached (the first star)
	// The sunrise when wave 15 falls: the sky warms (sun eases toward sun_want); the sky's and the moon's own
	// colours kept to put back.
	float sun = 0.0f, sun_want = 0.0f;
	bool sky_kept = false;
	godot::Variant sky_orig[4]; // zenith, horizon, cloud_dark, cloud_light as they were set (nil: the shader's own)
	godot::Color sky_base[4], moon_color;
	float moon_energy = 1.0f;
	// Section 9's warnings.
	float since_hit = 99.0f; // seconds since the hall was last hit
	float first_flash = 0.0f; // the first hit of a wave: the bar and the hall's windows flash
	float near_t = 0.0f; // the kid is within 25 m of a hit: the bar shakes
	bool arrow_on = false; // the hall is being hit off screen: the edge arrow points to it
	float arrow_angle = 0.0f; // screen space, radians (0 right, +y down)
	int warn = 0; // 0 fine, 1 below half (orange, loose shutters, smoke), 2 below a quarter (red, flicker), 3 lights out
	float smoke_t = 0.0f, flicker_t = 0.0f, flicker_v = 1.0f;
	// The hall's own lights (its porch lanterns and belfry: the area's OmniLights over the porch, found again on
	// every attach) and the mode's overlay on it: dark panes over the windows (lights out, flicker), bright panes
	// (the first hit's flash), the side windows' shutters.
	std::vector<godot::ObjectID> hall_lights;
	std::vector<float> hall_light_energy;
	godot::Node3D *hall_fx = nullptr;
	godot::MeshInstance3D *dark_panes = nullptr, *flash_panes = nullptr;
	struct Shutter {
		godot::Node3D *pivot = nullptr; // at the leaf's top hinge
		godot::Transform3D rest; // the pivot's transform hanging true
		float side = 1.0f; // the leaf opens toward +x (1) or -x (-1) of its wall frame
		float loose = 0.0f; // 0 hanging true .. 1 hanging loose
		float phase = 0.0f;
		int order = 0; // which go first
	};
	std::vector<Shutter> shutters;
	// (tests) what the warnings did
	int arrow_seen = 0, near_hits = 0, far_hits = 0, smoke_puffs = 0, flickers = 0, first_flashes = 0, loose_most = 0, unlock_toasts = 0;
	int candy_banked() const;

	// ---- Phase 6 (festival_defend_perks.cpp): the Town Hall bell (section 9).
	bool bell = false; // bought on the Hall tab
	float bell_t = DEFEND_BELL_RECHARGE; // seconds since it was last rung (charged at DEFEND_BELL_RECHARGE)
	int bell_rings = 0, bell_stunned = 0, bell_slowed = 0; // (tests: rings; Normals, Bigs and Huge held by the last; bosses slowed by it)
	float bell_swing = -1.0f, bell_pull = -1.0f; // seconds since the last ring (the bell's swing, the rope's tug); -1: at rest
	godot::Vector3 rope; // where the rope hangs, on the porch deck by the door (the interact point)
	godot::Node3D *rope_node = nullptr, *rope_pull = nullptr, *cote_node = nullptr, *bell_node = nullptr;
	std::vector<godot::MeshInstance3D *> bell_meshes; // the rope's, the cote's and the bell's (the rim glow)
	godot::MeshInstance3D *rope_halo = nullptr; // the charged rope's soft glow
	bool bell_ready() const { return bell && bell_t >= DEFEND_BELL_RECHARGE; }
};

// Metres walked from p to the flow field's goal ring, following its waypoints (FlowField::next) as a marcher
// does; a huge value when p is cut off.
float defend_flow_walk(const FlowField &flow, godot::Vector3 p);
// The walk-grid cost layer for the crescent map: a metre on a footpath or an avenue counts this much of one on
// the grass (section 2: monsters prefer the footpaths, so traps placed on them get the most use).
// (Section 14, item 14: 1, the same as the grass. Monsters end up by the footpaths only because the hedges' gates
// funnel them there; the layer stays, so a preference can come back with one number.)
constexpr float DEFEND_PATH_COST = 1.0f;
std::vector<float> defend_flow_cost(const NavGrid &nav, const DefendLayout &layout);
// The march's spread: how many lane fields, and lane k's cost layer (base x a smooth random field, about 9 m across,
// from 0.5 to 2 times; from the night's seed).
constexpr int DEFEND_LANES = 5;
std::vector<float> defend_lane_cost(const NavGrid &nav, const std::vector<float> &base, uint64_t seed, int k);
// How far (metres) a marcher's waypoint swings to the side at the most (its weave), out in the fields.
constexpr float DEFEND_WEAVE = 2.6f;
// Section 2: a turret or device on the porch deck stands about 2 m higher than one on the lawn, which gives it
// this much more range.
constexpr float DEFEND_PORCH_RANGE = 1.15f;
// (Section 12's DEFEND_NIGHT_WAVES, 15: defend_waves.h)
// A defense's reach (turrets' range, from the tier's stats), with the porch bonus when it stands up there, and
// the Pumpkin's perk (x1.2) when a Pumpkin helper mans it.
float defend_range(DefenseKind kind, int tier, bool porch, bool pumpkin = false);
// Section 11's "New at the hall": the defenses that unlock on this wave, by name ("" for none), every kind.
godot::String defend_unlock_names(int wave);

} // namespace tot
