// --defend-test=<name>: headless checks of Defend Town Hall (docs/design/defend-town-hall.md, section 13), in
// the style of --door-test. Run with --seed=N --stream-fps=60 --no-lightning. They drive the real game loop;
// keys and buttons go in through Input (a key press is parsed like the player's, never short-cut). Prints
// "DEFEND_TEST" lines: each check (OK / FAIL) and a summary, then quits.
//
//   plumbing  mode 2; the arena loaded (the crescent map, a Town; every other region woods); the walk grid has
//             cells and the flow field reaches the 12 spawn points; nothing of Save the Town is built (no nests,
//             vines, wild monsters, gate or cart); the frame loop's mode branches (N, shop, car); saving is
//             refused (the save path itself is called) and no save file is written; after 30 s, still no
//             monsters (wave 1 waits for the flag).
//   siege     wave 1 started from the flag with the real key (J still spins there, E starts the wave and does not
//             spin); with no player input (the monsters do not see the kid) every monster reaches the hall
//             within 60 s of appearing, its hit points fall and the loss fires; then a fresh night, where a
//             small defend bot clears wave 1 (candy drops, the clear bonus, the profile's wave total).
//   map       the crescent map (phase 2, section 13's spike): the crescent's two halves meet end to end at the
//             apex and Main Street at both mouths (stock junctions: curb cuts and fillets, asphalt all the way
//             round); 14 shops from the town builder stand on the hand-made lots facing the crescent, boarded up
//             (CLOSED boards, no doorbell in reach); WorldPlan::height and the settlement's ground agree all over
//             the footprint, and a bot walk out to the spawn points never floats or sinks. Then on 20 seeds (the
//             live one and 19 more planned off the tree): every spawn routes to the hall, every gate is reachable,
//             the build zone is level open ground, no shop lots overlap (or reach into a road). Prints the walk
//             from each spawn point to the porch and the time it takes at each monster's speed.
//   build     the rules (tier prices, refunds, the flinch rule, the overlap rule); placement on the map (the crescent
//             road and a hedge refused, a Blaster over a hedge's corner slides clear, the porch deck takes a Blaster with
//             +15% range but no trap or barricade, the rebuilt flow field keeps the footpath cost); the lanes come in
//             through the gates; the hall menu from the door (the Goop Cauldron locked on wave 1, the tabs); a
//             Snap Trap placed on a footpath of wave 1's busiest lane with the real keys (B, the teal ghost, E), snapped
//             along it though the kid faces 35 degrees off, and a Blaster beside the next; refusals (centres on top of each
//             other; 0.8 m off slides; a barricade may overlap a trap); wave 1: the defenses pop monsters, the trap springs
//             and E resets it (urgent), the wallet adds up; sales (an undo in the same setup, 70% after); wave 2: the
//             cauldron's goop slows, barricades across every gate are chewed through; a wall of turret bases across the
//             gates and the south side: the one that would close the last way to the porch is refused; 40 at most.
//   look      (windowed, tools\godot_bg.ps1) stills of build mode on the map to native\defend_look\.
//   tiers     (phase 5) one of each tier marching unseen on a hall that cannot fall: Normal, Big and Huge Gremlins
//             and the three bosses on their avenues. Scale (on the node between body and visual; the body itself
//             x1), capsule, HP, speed (set, and measured along the flow field: x0.75 and x0.55 of the Normal's),
//             health bars (always on for Big, Huge and Boss; a Normal's only while hurt), every one reaches the hall
//             and hits it for its tier's damage (2, 6, 15, 50), and each one's drop is its table value (3, 14, 40,
//             150, 250, 400) of loose candy. The pure numbers too: HP growth, tier costs, boss HP in Endless.
//   roles     (phase 5) the roles that need no defenses, and the hooks for the ones that do, answered by stand-ins:
//             a Toadstool heals a hurt Mummy, a Big Slime splits in two, the Broodmother drops a pack, King Pumpkin's
//             landings ring, The Wrapped One wraps, every boss tramples; a Scarecrow charges down the road; with a
//             stand-in turret, Rattlebones, a Mummy and a Slime each land a role hit on it; with a stand-in trap, a
//             Spider leaps it.
//   night     (phase 5) the frame cost of 40 monsters alive (against none), then waves 1 to 15 at 4x time with the
//             bot and a hall that cannot fall, a stand-in for the defenses popping whatever reaches the hall: one
//             DEFEND_WAVE line per wave (time, spawns by type and tier, leaks, hall, candy). Bosses on 5, 10 and 15
//             only, the right ones; never more than 40 alive; every wave clears. The plans of waves 1 to 30 too.
//   march     (phase 5) every spawn point's route walked unseen: five Hoppers and five Slimes from each, then one of
//             every kind from each (Normal and Big by turns); all reach the hall, or each one that did not is printed.
//   lineup    (phase 5, windowed, for review captures with --defend-shots=<dir>) a Big, a Huge and each boss walk
//             past a cinematic camera with the kid beside them for scale; the next-wave line and the boss beacon.
//   helpers   phase 4: hiring (every costume at a profile total of 0, the prices, once per costume, the room of 2 and
//             Bunk Beds' 4); the kid's own costumes (the user's rule: a locked one can't be worn or cycled to with T;
//             at a profile total of 5 the Bedsheet Ghost unlocks and the Pumpkin is refused; the unlock is written to
//             the profile, survives reloading it and a new night; the Costumes tab's tiles unlock and wear), the kids
//             out through the hall door and following, a
//             collector banking a known amount of spilled candy within its carry cap, a crew helper idle at its post
//             with no jobs, a siege monster hitting a helper (half its candy dropped), the spook (off at least 8 m,
//             back at its post within 20 s; a second hit restarts it), the whistle (V) and back, X by a helper (a tap
//             cycles its job, a hold opens the role radial). Run it with its own --defend-profile=.
//   shots     not a check: a windowed capture script (tools/godot_bg.ps1, --shots-dir=<dir>) saving the helpers
//             coming out of the door, a collector carrying candy, a spooked helper, the Helpers panel.
//   crew      a crew helper on the real defenses: it resets a sprung Snap Trap within 6 s (2 s of work), mans the
//             Blaster on its seat (seated, firing at x1.75: 1 / (1.5 x 1.75) s between shots), and unwinds the turret
//             when it is wrapped; the kid's own fix (X, "Fix turret"); a follower beside the kid sent to man a turret
//             by X on it.
//   hooks     the boss and role hooks on the real defenses: a King Pumpkin landing springs a Snap Trap 4 m off its
//             avenue (the shockwave, not its feet), a Mummy wraps a Blaster, a Spider leaps a Snap Trap on its way
//             (the trap never springs), a Ghost walks straight through a Hay Barricade across its way (never hitting
//             it), and the Ghosts' field runs through the hedges.
//   catalogue, catalogue_look  phase 5's other nine (festival_defend_catalogue_test.cpp), on the crescent map.
//   spread, aim  the user's asks of 2026-11-21 (festival_defend_spread_test.cpp): the march's spread and the dev
//             menu's multipliers; the turret view's crosshair.
//   perks, perks_look  phase 6's costume perks and the Town Hall bell (festival_defend_perks_test.cpp).
//   busy_look (windowed) wave 10 with all thirteen defenses by the boss's avenue and The Wrapped One in among them.
//   sfx       the sounds (docs/design/defend-sfx.md) through the test's recording hook (defend_sfx_heard_): a scripted
//             wave 1 (a Snap Trap and a Blaster on a lane, a helper hired) plays wave_start, trap_slam, blaster_shot,
//             hall_hit, wave_clear, def_place and helper_hire. Every test prints the names it played (DEFEND_SFX).
//
// The Defend profile goes to user://defend_profile_test_<name>_<checkout hash>.cfg (deleted first and after), never
// the player's own, and never a file another test or another worktree's run is using.

#include "play/festival_defend.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <map>

#include "gen/context.h"
#include "gen/defend_map.h"
#include "gen/neighborhood_generator.h"
#include "play/defend_waves.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
#include "world/world_plan.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
// The test profile: one file per test and per checkout (worktrees share user://), so parallel runs never collide.
String test_profile(const String &name) {
	const String tree = ProjectSettings::get_singleton()->globalize_path("res://");
	return vformat("user://defend_profile_test_%s_%x.cfg", name, int64_t(tree.hash()));
}
const char *SAVES_DIR = "user://saves/";
const char *PROBE_SLOT = "defend_test_probe";

// Every file in the saves folder and when it was last written.
std::map<std::string, uint64_t> saves_snapshot() {
	std::map<std::string, uint64_t> out;
	Ref<DirAccess> dir = DirAccess::open(SAVES_DIR);
	if (dir.is_null()) {
		return out;
	}
	const PackedStringArray files = dir->get_files();
	for (int64_t i = 0; i < files.size(); ++i) {
		const String path = String(SAVES_DIR) + files[i];
		out[std::string(files[i].utf8().get_data())] = FileAccess::get_modified_time(path);
	}
	return out;
}

float flat_distance_test(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

float flat_distance_xz(const Vector3 &a, const Vector3 &b) {
	return flat_distance_test(a, b);
}

float anim_wrap_test(float a) {
	return std::atan2(std::sin(a), std::cos(a));
}

// A marcher's walk down the flow field from p to the hall, in 0.6 m steps.
std::vector<Vector3> flow_walk_points(const FlowField &flow, Vector3 p, const Vector3 &hall) {
	std::vector<Vector3> out;
	for (int i = 0; i < 600 && flat_distance_test(p, hall) > 6.0f; ++i) {
		const Vector3 q = flow.next(p, hall);
		Vector3 step = q - p;
		step.y = 0.0f;
		if (step.length() < 0.05f) {
			break;
		}
		p += step.normalized() * Math::min(0.6f, step.length());
		out.push_back(p);
	}
	return out;
}

// The spawn point most of a wave's monsters come from.
int busiest_spawn(int wave, int spawns, uint64_t seed) {
	const DefendWavePlan plan = defend_plan_wave(wave, spawns, seed);
	std::vector<int> per(size_t(Math::max(spawns, 1)), 0);
	for (const DefendGroup &g : plan.groups) {
		per[size_t(g.spawn) % per.size()] += int(g.members.size());
	}
	return int(std::max_element(per.begin(), per.end()) - per.begin());
}

void press_key(Key key, bool pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_physical_keycode(key);
	ev->set_keycode(key);
	ev->set_pressed(pressed);
	Input::get_singleton()->parse_input_event(ev);
}
} // namespace

struct FestivalGame::DefendTest {
	String name;
	int phase = 0, frames = 0, checks = 0, failures = 0;
	float t = 0.0f, wait = 0.0f;
	std::map<std::string, uint64_t> saves_before;
	int64_t seed_before = 0;
	// siege
	bool spun = false, spin_seen = false;
	int wave_monsters = 0, reached = 0;
	float max_travel = 0.0f, wave_t = 0.0f, hp_start = 0.0f, first_drop_t = -1.0f, last_arrival = -1.0f;
	std::map<const Monster *, float> travel;
	std::map<const Monster *, MonsterType> kinds; // the type march's monsters
	int hits_before[int(MonsterType::Count)] = {};
	int loose_max = 0, wallet_before = 0;
	// map: the bot's walk out to the spawn points and back (waypoints), how high or low the kid stood
	std::vector<Vector3> walk;
	size_t walk_i = 0;
	float dev_lo = 1e9f, dev_hi = -1e9f, sink = 1e9f;
	int floor_frames = 0;
	// build
	int lane = 0, trap_id = -1, blaster_id = -1, picked_before = 0, start_wallet = 0, spent_before = 0;
	Vector3 trap_at, blaster_at, lane_dir;
	float trap_yaw = 0.0f, sprung_at = -1.0f;
	bool bot_on = false, reset_done = false;
	int lane_b = -1, slowed_seen = 0, stunned_seen = 0, hall_hits_before = 0, barricades = 0;
	std::vector<float> cost_before; // the map's footpath cost before anything was placed
	float snap_face = 0.0f, snap_path = 0.0f; // the kid's facing (off the path) and the footpath's yaw at the trap
	Vector3 snap_stand;
	// phase 5: tiers, roles, night, lineup
	std::vector<Monster *> subjects;
	std::vector<int> drop_want;
	std::vector<float> d0, rate;
	std::map<std::pair<int, int>, int> hall_dmg; // (type, damage) -> landed hits
	Monster *probe = nullptr, *healee = nullptr, *scarecrow = nullptr, *leaper = nullptr;
	float leaper_d0 = 0.0f, t0 = 0.0f;
	bool charge_seen = false;
	int role_hits[16] = {};
	int base_slimes = 0, base_spiders = 0;
	godot::Vector3 turret, far_spot;
	// night
	double idle_proc = 0.0, idle_phys = 0.0, full_proc = 0.0, full_phys = 0.0, idle_frame = 0.0, full_frame = 0.0;
	int idle_n = 0, full_n = 0, full_live = 0, cap_seen = 0, waves_done = 0, stuck = 0;
	uint64_t last_us = 0;
	float zap_t = 0.0f;
	int last_wave = 0;
	DefendBoss boss_on[64] = {};
	std::vector<std::string> lines;
	// lineup
	godot::String shots;
	int shot = 0;
	godot::Vector3 focus, side;
	int dirty_clears = 0; // night: waves that cleared with a monster alive or a split still to come
	godot::String profile; // this test's own Defend profile (test_profile)
	// helpers
	int expect = 0, max_carry = 0, carry_before = 0, loose_before = 0, frames_mark = 0;
	float hit_t = -1.0f, back_t = -1.0f, phase_t = 0.0f;
	Vector3 post, spot;
	Monster *mon = nullptr;
	String shots_dir; // (the capture script; its frame count is `shot`, shared with lineup)
	// crew, hooks
	int goop_id = -1, barricade_id = -1, shots0 = 0, fixes0 = 0, hits0 = 0, stops0 = 0, bells0 = 0;
	float cd_seen = -1.0f, ghost_min = 1e9f, trap_d0 = 0.0f;
	bool ghost_before = false, ghost_after = false, ghost_through = false;
	Monster *ghost = nullptr, *spider = nullptr, *mummy = nullptr, *dummy = nullptr;
	// flow (phase 6)
	Dictionary snap; // the snapshot a retry or a Continue must bring back
	bool saw_warn1 = false, saw_warn2 = false, lights_out = false, dark_on = false;
	int loose_at1 = 0, loose_at2 = 0, smoke_at1 = 0, flickers_at2 = 0, arrow_far = 0, near0 = 0, unlock_want = -1;
	float hold_t = -1.0f;
	String sky0, moon0; // the sky's and the moon's light before the sunrise (they must come back)
	int kind_ids[DEFENSE_KINDS] = {}; // one of each kind (the 13-kind round trip)
	int dead_mine = -1;
};

namespace {
// What the map check finds on one planned arena (settlement-local plan, the region's origin from r).
struct MapReport {
	int spawns = 0, routed = 0;
	std::vector<float> walks; // metres from each spawn point to the porch
	int gates = 0, gates_ok = 0;
	int zone_samples = 0, zone_sloped = 0, zone_blocked = 0;
	int lots = 0, overlaps = 0, corridor = 0;
	bool seam = false;
	int asphalt_gaps = 0, main_cuts = 0, fillets = 0;
	int shops = 0, facing = 0, doors = 0, closed = 0, bells = 0;
};

MapReport map_report(const GenContext &ctx, const RegionPlan &r) {
	MapReport R;
	const DefendLayout L = defend_layout_at(r.origin);
	NavGrid nav;
	nav.build(ctx, r);
	const std::vector<float> cost = defend_flow_cost(nav, L);
	FlowField flow;
	flow.build(nav, L.hall_center, 0.0f, 2.2f, L.steps_rect.size * 0.5f, &cost);
	// Every spawn routes to the hall; every gate is reachable.
	for (const Vector3 &s : L.spawns) {
		R.spawns++;
		const float w = defend_flow_walk(flow, s);
		if (w > 0.0f && w < 1000.0f) {
			R.routed++;
		}
		R.walks.push_back(w);
	}
	for (const DefendGate &g : L.gates) {
		R.gates++;
		int gx, gz;
		R.gates_ok += flow.distance(g.pos) < FlowField::UNREACHED && nav.cell_of(g.pos, gx, gz) && !nav.blocked(gx, gz) ? 1 : 0;
	}
	// The build zone is level open ground: no slope, no road band, nothing solid standing on it (the porch's deck
	// and treads are buildable: turrets and devices stand there).
	std::vector<Transform3D> inv;
	for (const OBox &b : ctx.boxes) {
		inv.push_back(b.xf.affine_inverse());
	}
	float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
	for (const Vector2 &q : L.build_zone) {
		x0 = Math::min(x0, q.x);
		x1 = Math::max(x1, q.x);
		z0 = Math::min(z0, q.y);
		z1 = Math::max(z1, q.y);
	}
	for (float z = z0 + 0.25f; z < z1; z += 1.5f) {
		for (float x = x0 + 0.25f; x < x1; x += 1.5f) {
			if (!defend_in_build_zone(L, Vector2(x, z))) {
				continue;
			}
			R.zone_samples++;
			const Vector3 lp(x - r.origin.x, 0.0f, z - r.origin.z);
			const float g = ctx.ground(lp.x, lp.z);
			if (std::abs(g) > 0.005f || std::abs(ctx.ground(lp.x + 1.0f, lp.z) - g) > 0.005f || std::abs(ctx.ground(lp.x, lp.z + 1.0f) - g) > 0.005f) {
				R.zone_sloped++;
			}
			bool blocked = ctx.roads.zone(lp) != RoadZone::Off;
			const bool porch = L.steps_rect.has_point(Vector2(x, z));
			for (size_t k = 0; k < ctx.boxes.size() && !blocked && !porch; ++k) {
				const OBox &b = ctx.boxes[k];
				const float bottom = b.xf.origin.y - b.half.y, top = b.xf.origin.y + b.half.y;
				if (top < 0.25f || bottom > 1.5f) {
					continue;
				}
				const Vector3 l = inv[k].xform(Vector3(lp.x, b.xf.origin.y, lp.z));
				const Vector3 sc = b.xf.basis.get_scale();
				blocked = b.cylinder ? Vector2(l.x * sc.x, l.z * sc.z).length() < b.half.x : (std::abs(l.x) * sc.x < b.half.x && std::abs(l.z) * sc.z < b.half.z);
			}
			R.zone_blocked += blocked ? 1 : 0;
		}
	}
	// No shop lots overlap, nor reach into a road.
	R.lots = int(ctx.lots.size());
	for (size_t i = 0; i < ctx.lots.size(); ++i) {
		for (size_t j = i + 1; j < ctx.lots.size(); ++j) {
			R.overlaps += lot_overlap(ctx.lots[i], ctx.lots[j]) > 0.01f ? 1 : 0;
		}
		float own, other;
		lot_corridor_reach(ctx, ctx.lots[i], own, other);
		R.corridor += own > 0.02f || other > -0.3f ? 1 : 0;
	}
	// The crescent: its halves meet end to end at the apex, asphalt all the way round, a stock junction at each mouth.
	const RoadNet &net = ctx.roads;
	if (net.roads.size() == 3) {
		const Road &A = net.roads[1], &B = net.roads[2];
		R.seam = A.pts.back().distance_to(B.pts.back()) < 0.01f && A.tangent_at(A.s_end()).dot(B.tangent_at(B.s_end())) < -0.999f && A.parent == 0 && B.parent == 0 &&
				A.parent_side == 1 && B.parent_side == 1;
		for (const Road *C : { &A, &B }) {
			for (float s = C->s_begin(); s <= C->s_end(); s += 1.0f) {
				R.asphalt_gaps += net.zone(C->at(s)) == RoadZone::Asphalt ? 0 : 1;
			}
		}
		for (const BandCut &c : net.roads[0].cuts) {
			R.main_cuts += c.side == 1 ? 1 : 0;
		}
		for (const RoadFillet &f : net.fillets) {
			R.fillets += f.bulb ? 0 : 1;
		}
	}
	// The shops: the town builder's, facing the crescent, boarded up.
	for (const Lot &lot : ctx.lots) {
		if (lot.shop < 0) {
			continue;
		}
		R.shops++;
		const Vector3 toward = lot.xf.basis.get_column(2);
		const Road &road = net.roads[lot.road];
		const RoadHit h = net.nearest(lot.to_world(0.0f, 0.0f, 2.0f));
		R.facing += lot.road >= 1 && (road.at(lot.s) - lot.xf.origin).dot(toward) > 0.0f && h.road == lot.road ? 1 : 0;
		R.bells += lot.doorbell.y < -10.0f ? 0 : 1;
	}
	for (const DoorSpec &d : ctx.doors) {
		R.doors += d.lot >= 0 ? 1 : 0;
	}
	for (const SignSpec &s : ctx.signs) {
		R.closed += s.text == "CLOSED" ? 1 : 0;
	}
	return R;
}
} // namespace

void FestivalGame::defend_test_start(const String &name) {
	if (defend_test_) {
		return;
	}
	defend_test_ = new DefendTest();
	defend_test_->name = name;
	defend_test_->profile = test_profile(name);
	if (defend_profile_path_.is_empty()) {
		defend_profile_path_ = defend_test_->profile; // (a later --defend-profile= still wins)
	}
	if (FileAccess::file_exists(defend_test_->profile)) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(defend_test_->profile));
	}
	if (defend_night_path().begins_with("user://defend_night_") && FileAccess::file_exists(defend_night_path())) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(defend_night_path())); // (a stale night from an earlier run)
	}
	// The march's spread (section 14, item 14) stays on, but for the checks staged on the main flow field's exact
	// walk from a spawn point (a trap or a turret on that lane, a leap, a Ghost's hedge, speeds measured along it):
	// there every monster walks `flow`, from its spawn point, as before. (spread checks the spread itself.)
	// (hooks, catalogue, sfx and tiers pass with it on as well.) --defend-spread=on / off overrides it.
	if (name == "build" || name == "look") {
		defend_spread_ = false;
	}
	// The dev menu's shipped defaults (count x5, boss health x0.5: section 14, item 21) are the user's play settings; the
	// checks count bodies and hit points as written, so a test starts from x1 (the ratio at its default) unless given
	// --defend-dev=defaults.
	bool dev_defaults = false;
	{
		const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
		for (int64_t i = 0; i < args.size(); ++i) {
			dev_defaults = dev_defaults || args[i] == "--defend-dev=defaults";
		}
	}
	if (!dev_defaults) {
		defend_dev_count_ = defend_dev_hp_ = defend_dev_boss_hp_ = 1.0f;
	}
	{
		const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
		for (int64_t i = 0; i < args.size(); ++i) {
			if (args[i] == "--defend-spread=on" || args[i] == "--defend-spread=off") {
				defend_spread_ = args[i] == "--defend-spread=on";
			}
		}
	}
	if (name == "flow" || name == "flowshots") {
		defend_first_wave_ = 4; // (as --defend-wave=4: a scripted night from wave 4, not a 15-wave playthrough; a later --defend-wave= still wins)
	}
}

// A small defender for the siege check: stands by the hall and fires at the nearest wave monster (the game's
// own auto-aim picks the target), spins when one is right on top of the kid.
void FestivalGame::defend_test_bot(float dt) {
	(void)dt;
	std::vector<Damageable *> targets;
	defend_gather(targets); // (every tier: the flinch rule keeps a Big, a Huge or a boss from being pinned by fireballs)
	const Vector3 pp = player_->get_global_position();
	Damageable *near = nullptr;
	float best = 1e9f;
	for (Damageable *d : targets) {
		// (it defends the hall: monsters out in the streets are left to come in, so it never runs off and jams on a
		// wall while they carry on past it)
		if (defend_ && Vector2(d->target_point().x - defend_->hall.x, d->target_point().z - defend_->hall.z).length() > 20.0f) {
			continue;
		}
		const float dd = d->target_point().distance_to(pp);
		if (dd < best) {
			best = dd;
			near = d;
		}
	}
	const Vector3 guard = defend_spawn_point();
	Vector3 wish;
	bool fire = false, spin = false;
	if (near) {
		// Close in on the nearest one (round the hall if need be: its deck and posts block shots), fire, spin up close.
		const Vector3 to = near->target_point() - pp;
		fire = best < 15.0f;
		spin = best < 1.8f;
		if (best > 4.0f) {
			wish = Vector3(to.x, 0, to.z).normalized();
		}
	} else if (guard.distance_to(pp) > 2.0f) {
		const Vector3 to = guard - pp;
		wish = Vector3(to.x, 0, to.z).normalized();
	}
	player_->bot_input(wish, false, false, spin, fire);
}

// The summary line, nothing left behind (the test's profile and night), and quit.
void FestivalGame::defend_test_done() {
	DefendTest &T = *defend_test_;
	{
		// The sounds this run played (defend_sfx's names, sorted, with their counts): which are exercised where.
		Array names = defend_sfx_heard_.keys();
		names.sort();
		String heard;
		for (int i = 0; i < names.size(); ++i) {
			heard += vformat("%s%s %d", i ? ", " : "", String(names[i]), int(defend_sfx_heard_[names[i]]));
		}
		UtilityFunctions::print(vformat("DEFEND_SFX %s: %d names: %s", T.name, int(names.size()), heard));
	}
	UtilityFunctions::print(vformat("DEFEND_TEST %s done: %d checks, %d failures", T.name, T.checks, T.failures));
	Engine::get_singleton()->set_time_scale(1.0);
	const int code = T.failures == 0 ? 0 : 1;
	if (FileAccess::file_exists(T.profile)) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(T.profile)); // (leave nothing behind)
	}
	// (and the night's own save beside the profile: festival_defend_flow.cpp, defend_night_path)
	if (defend_night_path().begins_with("user://defend_night_") && FileAccess::file_exists(defend_night_path())) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(defend_night_path()));
	}
	// (a test's own --defend-profile=user://defend_profile_<name>.cfg too; never the player's profile)
	if (defend_profile_path_.begins_with("user://defend_profile_") && FileAccess::file_exists(defend_profile_path_)) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(defend_profile_path_));
	}
	delete defend_test_;
	defend_test_ = nullptr;
	get_tree()->quit(code);
}

void FestivalGame::defend_test_step(float dt) {
	DefendTest &T = *defend_test_;
	T.frames++;
	T.t += dt;
	if (T.wait > 0.0f) {
		T.wait -= dt;
		return;
	}
	const auto check = [&](bool ok, const String &what) {
		++T.checks;
		T.failures += ok ? 0 : 1;
		UtilityFunctions::print("DEFEND_TEST check ", ok ? "OK   " : "FAIL ", what);
	};
	const auto finish = [&]() { defend_test_done(); }; // (T is gone after this)
	const auto arena_ready = [&]() { return defend_ && defend_->arena && T.frames > 60; };
	const uint64_t home = WorldStreamer::area_key(0, 0);

	if (T.name == "plumbing") {
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				Area *a = streamer_->area(home);
				check(mode_ == 2 && get_mode() == 2, vformat("game mode is 2 (Defend Town Hall), got %d", mode_));
				check(a != nullptr && a->plan.kind == RegionKind::Town, "the arena (region 0,0) is loaded and is a town");
				int woods = 0, others = 0;
				for (int i = -2; i <= 2; ++i) {
					for (int j = -2; j <= 2; ++j) {
						if (i != 0 || j != 0) {
							others++;
							woods += streamer_->plan().region(i, j).kind == RegionKind::Woods ? 1 : 0;
						}
					}
				}
				check(woods == others, vformat("every other region is woods (%d of %d)", woods, others));
				check(D.map && a != nullptr && a->plan.hood_port == GenContext::DEFEND_MAP, "the arena is the crescent map, its Town Hall at the centre");
				check(D.nav.cell_count() > 0 && D.nav.open_count() > 0, vformat("the walk grid has cells (%dx%d, %d open)", D.nav.width(), D.nav.height(), D.nav.open_count()));
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(D.spawns.size() == 12 && routed == int(D.spawns.size()), vformat("%d spawn points, all routed to the hall by the flow field", int(D.spawns.size())));
				check(infest_.empty(), vformat("no Infestation built (%d)", int(infest_.size())));
				check(freed_.empty(), "no travel gate joined the network");
				check(player_->get_global_position().distance_to(D.kid) < 3.0f, "the kid starts in the forecourt, by the flag");
				check(wallet_ == (defend_candy_ >= 0 ? defend_candy_ : DEFEND_START_CANDY), vformat("the night starts with its own wallet (%d)", wallet_));
				// Saving: refused in the game and through the save path itself; Continue would never load one.
				check(save_state().is_empty(), "save_state is empty in mode 2");
				Dictionary fake;
				fake["version"] = save_version();
				fake["seed"] = seed_;
				fake["mode"] = 2;
				check(!load_state(fake) && mode_ == 2 && defend_ != nullptr, "a mode 2 save is refused by load_state (nothing changed)");
				T.saves_before = saves_snapshot();
				Node *saves = get_node_or_null(NodePath("/root/Saves"));
				const bool slot_ok = saves && bool(saves->call("save_slot", PROBE_SLOT, "Defend probe"));
				const bool can = saves && bool(saves->call("can_save"));
				check(saves && !slot_ok && !FileAccess::file_exists(String(SAVES_DIR) + PROBE_SLOT + ".save"), "Saves.save_slot refuses (no file written)");
				check(saves && !can, "Saves.can_save() is false (the pause menu's Save is disabled)");
				T.seed_before = seed_;
				up_.car = 1; // (owned: otherwise the car button would refuse in any mode)
				// The frame loop's mode branches: N (new night), the shop button (at the foot of the hall's steps, within
				// 6 m of the door), the car button.
				{
					const Vector3 foot(D.door.x - 1.0f, D.hall.y, D.layout.steps_rect.get_end().y + 1.0f);
					player_->teleport(foot + Vector3(0, 0.3f, 0), Math_PI);
				}
				press_key(KEY_N, true);
				press_key(KEY_TAB, true);
				press_key(KEY_V, true);
				T.phase = 1;
				T.wait = 0.2f;
				return;
			}
			case 1:
				press_key(KEY_N, false);
				press_key(KEY_TAB, false);
				press_key(KEY_V, false);
				check(seed_ == T.seed_before && defend_ != nullptr, "N does not throw the night away");
				check(menu_open_ && defend_->menu && defend_->menu_tab == 0, "the shop button by the door opens the hall menu (not Save the Town's shop)");
				if (hud_) {
					hud_->call("_close_menu", true);
				}
				check(!menu_open_ && !defend_->menu, "and it closes");
				check(car_ == nullptr, "the car button summons no car");
				Engine::get_singleton()->set_time_scale(4.0);
				T.t = 0.0f;
				T.phase = 2;
				return;
			case 2: {
				if (T.t < 30.0f) {
					return;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				Defend &D = *defend_;
				int nests = 0;
				for (auto &kv : infest_) {
					nests += kv.second ? kv.second->nests_total() + kv.second->vines_total() + kv.second->hearts_total() : 0;
				}
				check(D.alive.empty() && D.spawned == 0 && wild_.empty(), vformat("after %.0f s: no monsters (wave %d, %d spawned, %d wild)", T.t, D.wave, D.spawned, int(wild_.size())));
				check(D.phase == Defend::SETUP && D.timer < 0.0f, "wave 1 is still waiting for the flag");
				check(nests == 0 && infest_.empty(), "no nests or vines");
				const std::map<std::string, uint64_t> after = saves_snapshot();
				int changed = 0;
				for (const auto &kv : after) {
					auto it = T.saves_before.find(kv.first);
					changed += it == T.saves_before.end() || it->second != kv.second ? 1 : 0;
				}
				check(changed == 0, vformat("no save file written (%d new or changed)", changed));
				finish();
				return;
			}
		}
		return;
	}

	if (T.name == "siege") {
		switch (T.phase) {
			case 0: { // the arena, then the kid at the flag
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				D.ignore_player = true; // "no player input": the monsters march past the kid
				T.hp_start = D.hall_hp;
				const Vector3 at = D.flag + D.fwd * 1.4f;
				const Vector3 look = D.flag - at;
				player_->teleport(Vector3(at.x, streamer_->ground(at.x, at.z) + 0.3f, at.z), std::atan2(look.x, look.z));
				camera_->snap();
				T.phase = 1;
				T.wait = 1.0f;
				return;
			}
			case 1: // J at the flag: always the tail spin
				check(defend_->highlight == 1, "the flag is highlighted with the kid beside it");
				press_key(KEY_J, true);
				T.phase = 2;
				T.wait = 0.1f;
				return;
			case 2:
				press_key(KEY_J, false);
				T.spin_seen = player_->is_spinning();
				T.phase = 3;
				T.wait = 0.5f;
				return;
			case 3:
				check(T.spin_seen && defend_->phase == Defend::SETUP, "J at the flag spins and starts nothing");
				press_key(KEY_E, true); // X / E: interact (on release), the spin held back
				T.spun = false;
				T.phase = 4;
				return;
			case 4:
				T.spun = T.spun || player_->is_spinning();
				if (T.frames % 6 == 0) {
					press_key(KEY_E, false);
					T.phase = 5;
				}
				return;
			case 5:
				T.spun = T.spun || player_->is_spinning();
				if (defend_->phase == Defend::SETUP && T.t < 40.0f) {
					return;
				}
				check(defend_->phase == Defend::WAVE && defend_->wave == 1, "E at the flag starts wave 1");
				check(!T.spun, "and the kid did not spin");
				T.wave_monsters = defend_->plan.monsters;
				check(T.wave_monsters == int(std::floor(defend_wave_budget(1))), vformat("wave 1 is the budget's %d Normal monsters (%d groups)", T.wave_monsters, int(defend_->plan.groups.size())));
				Engine::get_singleton()->set_time_scale(3.0);
				T.wave_t = 0.0f;
				T.phase = 6;
				return;
			case 6: { // the march: every monster reaches the hall, its hit points fall, the loss fires
				Defend &D = *defend_;
				T.wave_t += dt;
				for (const Monster *m : D.alive) {
					if (m->siege_reached_at() >= 0.0f && !T.travel.count(m)) {
						T.travel[m] = m->siege_reached_at();
						T.max_travel = Math::max(T.max_travel, m->siege_reached_at());
						T.last_arrival = T.wave_t;
					}
				}
				if (T.first_drop_t < 0.0f && D.hall_hp < T.hp_start) {
					T.first_drop_t = T.wave_t;
				}
				if (D.phase == Defend::LOST || T.wave_t > 300.0f) {
					check(int(T.travel.size()) == T.wave_monsters && D.spawned == T.wave_monsters,
							vformat("all %d monsters reached the hall (%d did; last at %.1f s into the wave)", T.wave_monsters, int(T.travel.size()), T.last_arrival));
					check(T.max_travel > 0.0f && T.max_travel <= 60.0f, vformat("each within 60 s of appearing (slowest %.1f s)", T.max_travel));
					check(T.first_drop_t >= 0.0f, vformat("the hall's hit points fell (first hit %.1f s into the wave; %d hits)", T.first_drop_t, D.hall_hits));
					check(D.phase == Defend::LOST && D.hall_hp <= 0.0f, vformat("the loss fired (%.1f s into the wave)", T.wave_t));
					check(D.waves_total == 0, "a lost wave adds nothing to the profile");
					// A fresh night (the same world), for the bot.
					Engine::get_singleton()->set_time_scale(1.0);
					start_world(seed_);
					T.t = 0.0f;
					T.frames = 0;
					T.phase = 7;
				}
				return;
			}
			case 7: { // the bot at the flag
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded again");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				check(D.phase == Defend::SETUP && D.wave == 1 && D.hall_hp == DEFEND_HALL_HP && D.alive.empty(), "a fresh night: wave 1 waiting, the hall whole, no monsters");
				T.wallet_before = wallet_;
				player_->set_bot(true);
				defend_start_wave(true); // (the flag's own path was checked above)
				Engine::get_singleton()->set_time_scale(2.0);
				T.wave_t = 0.0f;
				T.phase = 8;
				return;
			}
			case 8: {
				Defend &D = *defend_;
				T.wave_t += dt;
				defend_test_bot(dt);
				T.loose_max = Math::max(T.loose_max, loose_->count());
				if (int(T.wave_t / 10.0f) != int((T.wave_t - dt) / 10.0f)) {
					UtilityFunctions::print(vformat("DEFEND_TEST bot t=%.0f s: popped %d, alive %d, hall %.0f, kid %.1f m from the hall", T.wave_t, D.popped, D.live(), D.hall_hp,
							player_->get_global_position().distance_to(D.hall)));
				}
				if (D.phase == Defend::WAVE && T.wave_t < 240.0f) {
					return;
				}
				player_->set_bot(false);
				check(D.phase == Defend::CLEAR || (D.phase == Defend::SETUP && D.wave == 2), vformat("the bot cleared wave 1 (%.1f s; hall %.0f/%.0f; %d popped)", T.wave_t, D.hall_hp, D.hall_max, D.popped));
				check(D.popped == T.wave_monsters, vformat("every monster popped (%d of %d)", D.popped, T.wave_monsters));
				check(T.loose_max > 0, vformat("kills dropped loose candy (up to %d pieces on the ground)", T.loose_max));
				check(D.bonus_paid == defend_clear_bonus(1), vformat("the clear bonus was paid (%d)", D.bonus_paid));
				Ref<ConfigFile> cfg;
				cfg.instantiate();
				const bool loaded = cfg->load(D.profile_path) == OK;
				const int total = loaded ? int(cfg->get_value("profile", "waves_cleared_total", -1)) : -1;
				check(loaded && total == 1 && D.waves_total == 1, vformat("the Defend profile counts the wave (%s: %d)", D.profile_path, total));
				T.phase = 9;
				return;
			}
			case 9: { // wave 2's setup timer runs; the flag starts it early for the bonus
				Defend &D = *defend_;
				if (!(D.phase == Defend::SETUP && D.wave == 2)) {
					if (T.t > 400.0f) {
						check(false, "wave 2's setup began");
						finish();
					}
					return;
				}
				if (D.timer > DEFEND_SETUP_TIME - 3.0f) {
					return; // (let the timer run a little)
				}
				const float left = D.timer;
				const int before = D.early_paid, wallet = wallet_;
				defend_start_wave(true);
				const int want = defend_early_bonus(2, left);
				check(want > 0 && D.early_paid - before == want && wallet_ - wallet == want,
						vformat("starting wave 2 early with %.1f s left pays %d (paid %d)", left, want, D.early_paid - before));
				// Every type the first waves bring marches too: a group of each from every spawn point, unseen by
				// the kid, the hall made unbreakable so every one of them gets to hit it.
				D.ignore_player = true;
				player_->set_bot(false);
				D.hall_max = D.hall_hp = 1e6f;
				T.travel.clear();
				T.kinds.clear();
				// (one of each from each of the 12 spawn points: 36, under the cap of 40 alive; wave 2's own groups are
				// held back so the cap never turns one of these away)
				D.next_group = D.plan.groups.size();
				for (MonsterType type : { MonsterType::Gremlin, MonsterType::Bat, MonsterType::Skeleton }) {
					for (int s = 0; s < int(D.spawns.size()); ++s) {
						DefendGroup g;
						g.members.assign(1, type);
						g.spawn = s;
						const size_t first = D.alive.size();
						defend_spawn_group(g);
						for (size_t k = first; k < D.alive.size(); ++k) {
							T.kinds[D.alive[k]] = type;
						}
					}
				}
				for (int k = 0; k < int(MonsterType::Count); ++k) {
					T.hits_before[k] = D.hits_by_type[k];
				}
				Engine::get_singleton()->set_time_scale(3.0);
				T.wave_t = 0.0f;
				T.phase = 10;
				return;
			}
			case 10: {
				Defend &D = *defend_;
				T.wave_t += dt;
				for (const Monster *m : D.alive) {
					if (T.kinds.count(m) && m->siege_reached_at() >= 0.0f && !T.travel.count(m)) {
						T.travel[m] = m->siege_reached_at();
					}
				}
				bool all = T.travel.size() == T.kinds.size();
				for (MonsterType type : { MonsterType::Gremlin, MonsterType::Bat, MonsterType::Skeleton }) {
					all = all && D.hits_by_type[int(type)] > T.hits_before[int(type)];
				}
				if (!all && T.wave_t < 120.0f) {
					return;
				}
				for (MonsterType type : { MonsterType::Gremlin, MonsterType::Bat, MonsterType::Skeleton }) {
					int n = 0, got = 0;
					float slow = 0.0f;
					for (const auto &kv : T.kinds) {
						if (kv.second != type) {
							continue;
						}
						n++;
						auto it = T.travel.find(kv.first);
						if (it != T.travel.end()) {
							got++;
							slow = Math::max(slow, it->second);
						}
					}
					check(n > 0 && got == n && slow <= 60.0f && D.hits_by_type[int(type)] > T.hits_before[int(type)],
							vformat("%s: %d of %d reached the hall (slowest %.1f s), %d hits on it", String(monster_name(type)), got, n, slow, D.hits_by_type[int(type)] - T.hits_before[int(type)]));
				}
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "map") {
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				Area *a = streamer_->area(home);
				if (!a) {
					check(false, "the arena is loaded");
					finish();
					return;
				}
				const GenContext &ctx = *a->gen->context();
				const RegionPlan &r = a->plan;
				check(D.map && ctx.defend && r.kind == RegionKind::Town && r.hood_port == GenContext::DEFEND_MAP, "the arena is the crescent map (a Town, its flag in the port side)");
				// The spike (section 13): the crescent meets Main Street cleanly, shops on the hand-made lots, the ground.
				const MapReport M = map_report(ctx, r);
				check(M.seam, "the crescent's two halves branch north off Main Street and meet end to end at the apex (no gap, no overlap)");
				check(M.asphalt_gaps == 0, vformat("asphalt all the way round the crescent (%d gaps in 1 m steps)", M.asphalt_gaps));
				check(M.main_cuts == 2 && M.fillets == 4, vformat("both mouths are stock junctions: Main Street's curb cut twice, 4 rounded corners (%d cuts, %d corners)", M.main_cuts, M.fillets));
				check(M.shops == 14 && M.facing == 14 && M.doors == 14,
						vformat("14 shops by build_shop on the hand-made lots, all facing the crescent (%d shops, %d facing, %d doors)", M.shops, M.facing, M.doors));
				check(M.closed == 14 && M.bells == 0, vformat("every shop boarded up: a CLOSED board on each (%d), no doorbell in reach (%d)", M.closed, M.bells));
				float worst = 0.0f;
				int samples = 0;
				for (float x = r.x0; x <= r.x1; x += 3.0f) {
					for (float z = r.z0; z <= r.z1; z += 3.0f) {
						worst = Math::max(worst, std::abs(streamer_->ground(x, z) - (r.origin.y + ctx.ground(x - r.origin.x, z - r.origin.z))));
						samples++;
					}
				}
				check(worst < 0.01f, vformat("WorldPlan::height and the arena's ground agree over the footprint (%d samples, worst %.4f m)", samples, worst));
				// The live arena's layout is the one the mode uses.
				check(D.layout.spawns.size() == 12 && D.layout.gates.size() == 9 && D.layout.footpaths.size() == 15 && D.layout.avenues.size() == 3 && D.layout.columns.size() == 24,
						vformat("the layout: %d spawn points, %d gates, %d footpaths, %d avenues, %d columns", int(D.layout.spawns.size()), int(D.layout.gates.size()),
								int(D.layout.footpaths.size()), int(D.layout.avenues.size()), int(D.layout.columns.size())));
				// The walks from the spawn points to the porch (section 2: 55 to 65 m), and the time at each monster's speed.
				float lo = 1e9f, hi = 0.0f;
				String each;
				for (float w : M.walks) {
					lo = Math::min(lo, w);
					hi = Math::max(hi, w);
					each += vformat(" %.0f", w);
				}
				UtilityFunctions::print(vformat("DEFEND_TEST walk from the spawn points to the porch: %.0f to %.0f m (each:%s)", lo, hi, each));
				for (int k = 0; k < int(MonsterType::Count); ++k) {
					const float v = tuning(MonsterType(k)).speed;
					UtilityFunctions::print(vformat("DEFEND_TEST   %-20s %.1f m/s: Normal %.0f-%.0f s, Big %.0f-%.0f s, Huge %.0f-%.0f s", String(monster_name(MonsterType(k))), v, lo / v, hi / v,
							lo / (v * 0.75f), hi / (v * 0.75f), lo / (v * 0.55f), hi / (v * 0.55f)));
				}
				// The section 13 map check on 20 seeds: this one, then 19 more arenas planned off the tree (each with its
				// own dressing; the layout is fixed).
				int bad_routes = 0, bad_gates = 0, sloped = 0, blocked = 0, zone_samples = 0, overlaps = 0, corridor = 0, seeds = 0;
				auto add = [&](const MapReport &R, int64_t s) {
					seeds++;
					bad_routes += R.spawns - R.routed;
					bad_gates += R.gates - R.gates_ok;
					sloped += R.zone_sloped;
					blocked += R.zone_blocked;
					zone_samples += R.zone_samples;
					overlaps += R.overlaps;
					corridor += R.corridor;
					if (R.routed < R.spawns || R.gates_ok < R.gates || R.zone_sloped || R.zone_blocked || R.overlaps || R.corridor || R.spawns != 12) {
						UtilityFunctions::print(vformat("DEFEND_TEST   seed %d: routed %d/%d, gates %d/%d, zone %d samples (%d sloped, %d blocked), lots %d (%d overlaps, %d in a road)", s,
								R.routed, R.spawns, R.gates_ok, R.gates, R.zone_samples, R.zone_sloped, R.zone_blocked, R.lots, R.overlaps, R.corridor));
					}
				};
				add(M, seed_);
				const uint64_t t0 = Time::get_singleton()->get_ticks_msec();
				for (int64_t s = seed_ + 1; s < seed_ + 20; ++s) {
					WorldPlan wp;
					wp.reset(uint64_t(s), true);
					const RegionPlan &rr = wp.region(0, 0);
					SettlementPlan sp = plan_settlement(&gen_->assets(), settlement_seed(rr), SettlementKind::Town, true, rr.lane_open, rr.hood_port, false);
					if (!sp.ctx || !sp.ctx->defend) {
						check(false, vformat("seed %d plans the crescent map", s));
						continue;
					}
					add(map_report(*sp.ctx, rr), s);
				}
				UtilityFunctions::print(vformat("DEFEND_TEST (19 arenas planned in %d ms)", int(Time::get_singleton()->get_ticks_msec() - t0)));
				check(seeds == 20 && bad_routes == 0, vformat("%d seeds: every spawn routes to the hall (%d unrouted)", seeds, bad_routes));
				check(bad_gates == 0, vformat("%d seeds: every gate is reachable (%d not)", seeds, bad_gates));
				check(zone_samples > 0 && sloped == 0 && blocked == 0,
						vformat("%d seeds: the build zone is level open ground (%d samples, %d sloped, %d blocked)", seeds, zone_samples, sloped, blocked));
				check(overlaps == 0 && corridor == 0, vformat("%d seeds: no shop lots overlap (%d overlaps, %d reach into a road)", seeds, overlaps, corridor));
				// The walk: out to the west wide alley's spawn point, across to the one by the apex on the east, back to
				// the forecourt (the walk grid's routes), watching the kid's feet against the ground.
				std::vector<Vector3> legs = { D.kid, D.spawns[0], D.spawns[6], D.kid };
				for (size_t k = 0; k + 1 < legs.size(); ++k) {
					std::vector<Vector3> path;
					D.nav.route(legs[k], legs[k + 1], path);
					T.walk.insert(T.walk.end(), path.begin(), path.end());
				}
				player_->set_bot(true);
				Engine::get_singleton()->set_time_scale(3.0);
				T.t = 0.0f;
				T.phase = 1;
				return;
			}
			case 1: {
				const Vector3 pp = player_->get_global_position();
				const float g = streamer_->ground(pp.x, pp.z);
				T.sink = Math::min(T.sink, pp.y - g);
				if (player_->is_on_floor()) {
					T.dev_lo = Math::min(T.dev_lo, pp.y - g);
					T.dev_hi = Math::max(T.dev_hi, pp.y - g);
					T.floor_frames++;
				}
				while (T.walk_i < T.walk.size() && Vector2(T.walk[T.walk_i].x - pp.x, T.walk[T.walk_i].z - pp.z).length() < 1.2f) {
					T.walk_i++;
				}
				if (T.walk_i < T.walk.size() && T.t < 150.0f) {
					const Vector3 to = T.walk[T.walk_i] - pp;
					player_->bot_input(Vector3(to.x, 0.0f, to.z).normalized(), false, false, false, false);
					return;
				}
				player_->bot_input(Vector3(), false, false, false, false);
				player_->set_bot(false);
				Engine::get_singleton()->set_time_scale(1.0);
				check(T.walk_i >= T.walk.size(), vformat("the bot walked out to the spawn points and back (%d of %d waypoints, %.0f s)", int(T.walk_i), int(T.walk.size()), T.t));
				check(T.floor_frames > 0 && T.dev_lo > -0.12f && T.dev_hi < 0.15f && T.sink > -0.3f,
						vformat("the kid never floats or sinks on the way (feet %.3f to %.3f m from the ground over %d frames on the floor; lowest %.3f)", T.dev_lo, T.dev_hi, T.floor_frames, T.sink));
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "build") {
		Defend &D0 = *defend_;
		(void)D0;
		switch (T.phase) {
			case 0: { // the rules on their own, then the lane, then the hall menu
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				D.ignore_player = true; // (the monsters march past the kid: nothing is spilled, the wallet is plain arithmetic)
				D.hall_max = D.hall_hp = 1e6f; // (the hall holds: the wave ends when the defenses and the bot have popped it)
				check(defense_upgrade_cost(DefenseKind::Blaster, 2) == 75 && defense_upgrade_cost(DefenseKind::Blaster, 3) == 150 && defense_total_cost(DefenseKind::Blaster, 3) == 285,
						"tier prices: x1.25 and x2.5 (a Blaster 60 / 75 / 150, 285 in all)");
				check(defense_refund(60, true) == 60 && defense_refund(60, false) == 42 && defense_refund(135, false) == 94, "refunds: all of it in the same setup, else 70% rounded down");
				check(!siege_flinches(SiegeTier::Normal, 1.0f, false, 0.5f) && siege_flinches(SiegeTier::Normal, 1.0f, false, 1.0f) && !siege_flinches(SiegeTier::Big, 1.0f, false, 3.0f) &&
								siege_flinches(SiegeTier::Big, 3.0f, false, 2.0f) && siege_flinches(SiegeTier::Big, 1.0f, true, 2.0f) && !siege_flinches(SiegeTier::Big, 5.0f, true, 1.5f) &&
								!siege_flinches(SiegeTier::Huge, 50.0f, true, 9.0f) && !siege_flinches(SiegeTier::Boss, 50.0f, true, 9.0f),
						"the flinch rule per tier (Normal 1/s; Big from 3+ or the player, 1 per 2 s; Huge and Boss never)");
				{
					std::vector<Footprint> fp = { { Vector2(0, 0), true }, { Vector2(5, 0), false } };
					check(footprint_overlaps(fp, Vector2(0.9f, 0), false) && !footprint_overlaps(fp, Vector2(1.05f, 0), true) && !footprint_overlaps(fp, Vector2(5, 1.1f), false),
							"the overlap rule: only centres within 1 m (or cores touching) clash");
				}
				// Placement on the crescent map (section 2): the road and the hedges are refused, a Blaster straddling a
				// hedge's corner slides clear (or is refused with a reason), the porch deck takes turrets with the range
				// bonus but no traps or barricades.
				const DefendLayout &L = D.layout;
				const Vector3 H = D.hall;
				T.cost_before = D.flow_cost;
				{
					Vector3 at;
					String why, why_b;
					bool slid = false;
					const Vector3 road = H + Vector3(0.0f, 0.0f, 46.0f); // (the crescent's apex, on its centreline)
					const bool rb = defend_validate(int(DefenseKind::Blaster), road, 0.0f, true, at, why_b, slid);
					const bool rt = defend_validate(int(DefenseKind::SnapTrap), road, 0.0f, true, at, why, slid);
					check(!rb && !rt && why_b == "Outside the town grounds" && why == "Outside the town grounds",
							vformat("on the crescent road a Blaster and a trap are refused (%s / %s)", why_b, why));
					const DefendBox &hb = L.hedges[0]; // (the north row's west block)
					const Vector3 in_hedge(hb.c.x, H.y, hb.c.y);
					const bool hbl = defend_validate(int(DefenseKind::Blaster), in_hedge, 0.0f, true, at, why_b, slid);
					const bool htr = defend_validate(int(DefenseKind::SnapTrap), in_hedge, 0.0f, true, at, why, slid);
					const bool hba = defend_validate(int(DefenseKind::Barricade), in_hedge, 0.0f, true, at, why, slid);
					check(!hbl && !htr && !hba, vformat("inside a hedge a Blaster, a trap and a barricade are refused (%s / %s)", why_b, why));
					// The block's outer corner (the field side): the Blaster's core over it.
					const Vector3 corner(hb.c.x + hb.half.x, H.y, hb.c.y + hb.half.y);
					const bool cb = defend_validate(int(DefenseKind::Blaster), corner, 0.0f, true, at, why, slid);
					const float moved = flat_distance_test(at, corner);
					bool clear = true;
					for (const DefendBox &h : L.hedges) {
						clear = clear && !h.contains(Vector2(at.x, at.z), DEFENSE_CORE_R - 0.01f);
					}
					check((cb && slid && clear && moved <= DEFENSE_SLIDE + 0.01f) || (!cb && !why.is_empty()),
							vformat("a Blaster straddling a hedge's corner %s", cb ? vformat("slides %.2f m clear of it (core clear: %s)", moved, clear ? "yes" : "NO") : vformat("is refused (%s)", why)));
					// The porch: a bay of the south colonnade, between two columns.
					const Vector3 bay = H + Vector3(-3.1f, L.porch_height, -6.2f);
					const bool pb_ok = defend_validate(int(DefenseKind::Blaster), bay, 0.0f, true, at, why, slid);
					UtilityFunctions::print(vformat("DEFEND_TEST build: the deck at (%.1f, %.1f): layout height +%.2f m, the walkable surface there +%.2f m", bay.x, bay.z, L.porch_height,
							defend_surface(bay.x, bay.z, H.y) - H.y));
					check(pb_ok && D.on_deck(at) && std::abs(at.y - (H.y + L.porch_height)) < 0.05f,
							vformat("a Blaster fits on the porch deck between two columns (%s; at +%.2f m)", pb_ok ? String("valid") : why, at.y - H.y));
					DefendItem *pb = nullptr;
					if (pb_ok) {
						DefendKitItem ki;
						ki.kind = DefenseKind::Blaster;
						pb = defend_place(ki, at, 0.0f);
					}
					const float lawn = defend_range(DefenseKind::Blaster, 1, false), up = pb ? defend_range(pb->kind, pb->tier, pb->porch) : 0.0f;
					check(pb && pb->porch && std::abs(up - lawn * 1.15f) < 0.01f, vformat("on the porch it gets +15%% range (%.2f m; %.2f on the lawn)", up, lawn));
					const bool ptr = defend_validate(int(DefenseKind::SnapTrap), bay + Vector3(1.4f, 0, 0), 0.0f, true, at, why, slid);
					const bool pba = defend_validate(int(DefenseKind::Barricade), bay + Vector3(1.4f, 0, 0), 0.0f, true, at, why_b, slid);
					check(!ptr && !pba && why == "Not on the porch", vformat("a trap and a barricade are refused on the porch (%s / %s)", why, why_b));
					// Every rebuild keeps the footpaths' cost layer (now the same as the grass: section 14, item 14).
					int path_cells = 0;
					for (float c : D.flow_cost) {
						path_cells += c == DEFEND_PATH_COST ? 1 : 0;
					}
					check(D.flow_builds >= 1 && D.flow_cost == T.cost_before && path_cells > 0, vformat("the flow field rebuilt for the porch Blaster (%d) keeps the footpath cost (%d cells at %.1f)",
																									 D.flow_builds, path_cells, DEFEND_PATH_COST));
					if (pb) {
						defend_remove(pb->id);
					}
				}
				// Lane 0: the busiest spawn point of wave 1, its walk down the flow field.
				const DefendWavePlan plan = defend_plan_wave(1, int(D.spawns.size()), D.seed);
				std::vector<int> per(D.spawns.size(), 0);
				for (const DefendGroup &g : plan.groups) {
					per[size_t(g.spawn) % per.size()] += int(g.members.size());
				}
				T.lane = int(std::max_element(per.begin(), per.end()) - per.begin());
				int &lane_b = T.lane_b; // the next busiest: the Blaster's
				for (int s = 0; s < int(per.size()); ++s) {
					if (s != T.lane && per[size_t(s)] > 0 && (lane_b < 0 || per[size_t(s)] > per[size_t(lane_b)])) {
						lane_b = s;
					}
				}
				auto lane_walk = [&](int s) { return flow_walk_points(D.flow, D.spawns[size_t(Math::max(0, s))], D.hall); };
				const std::vector<Vector3> walk = lane_walk(T.lane), walk_b = lane_walk(lane_b < 0 ? T.lane : lane_b);
				// The Blaster beside the second lane where it is nearest the hall (beside the trap's own lane if there
				// is no other); the trap on the busiest lane, out of the Blaster's reach (so each gets monsters).
				bool bfound = false, found = false;
				for (size_t i = walk_b.size(); i-- > 1 && !bfound;) {
					Vector3 dir = walk_b[i] - walk_b[i - 1];
					dir.y = 0.0f;
					dir = dir.normalized();
					const Vector3 side(-dir.z, 0, dir.x);
					for (float off : { 3.0f, -3.0f, 4.0f, -4.0f, 5.5f, -5.5f }) {
						Vector3 at;
						String why;
						bool slid = false;
						if (!bfound && defend_validate(int(DefenseKind::Blaster), walk_b[i] + side * off, 0.0f, true, at, why, slid) && !slid && !D.layout.plaza.has_point(Vector2(at.x, at.z))) {
							T.blaster_at = at;
							bfound = true;
						}
					}
				}
				// The lanes are the map's own: most of the walk is on the footpaths, and it comes in through a gate.
				// (the share of the walk in the fields: from the crescent's inner curb to the plaza)
				auto on_paths = [&](const std::vector<Vector3> &wk, int &through) {
					int on = 0, field = 0;
					through = -1;
					for (const Vector3 &p : wk) {
						const Vector2 q(p.x, p.z);
						if (defend_in_polygon(L.build_zone, q) && !L.plaza.has_point(q)) {
							field++;
							on += defend_path_dir(L, q, nullptr) ? 1 : 0;
						}
						for (int g = 0; g < int(L.gates.size()); ++g) {
							if (through < 0 && flat_distance_test(p, L.gates[size_t(g)].pos) < L.gates[size_t(g)].width * 0.5f + 0.3f) {
								through = g;
							}
						}
					}
					return field == 0 ? 0.0f : float(on) / float(field);
				};
				int gate_a = -1, gate_b = -1;
				const float share_a = on_paths(walk, gate_a), share_b = on_paths(walk_b, gate_b);
				// (Section 14, item 14: the footpaths no longer pull them in; the hedges' gates do.)
				check(gate_a >= 0 && gate_b >= 0,
						vformat("the lanes come in through the hedges' gates: lane %d through gate %d (%.0f%% of it on a footpath), lane %d through gate %d (%.0f%%)", T.lane, gate_a,
								share_a * 100.0f, lane_b, gate_b, share_b * 100.0f));
				// The trap on a footpath of the busiest lane, out in the field (clear of the hedges, so the kid can stand
				// back from it at an angle), out of the Blaster's reach.
				for (size_t i = walk.size(); i-- > 1 && !found && bfound;) {
					const Vector3 w = walk[i];
					Vector2 pdir;
					if (flat_distance_test(w, T.blaster_at) < blaster_stats(1).range + 2.0f || !defend_path_dir(L, Vector2(w.x, w.z), &pdir) || L.plaza.grow(2.0f).has_point(Vector2(w.x, w.z))) {
						continue;
					}
					bool near_hedge = false;
					for (const DefendBox &h : L.hedges) {
						near_hedge = near_hedge || h.contains(Vector2(w.x, w.z), 4.0f);
					}
					if (near_hedge) {
						continue;
					}
					Vector3 dir = walk[i] - walk[i - 1];
					dir.y = 0.0f;
					dir = dir.normalized();
					const float py = std::atan2(pdir.x, pdir.y);
					Vector3 at;
					String why;
					bool slid = false;
					if (!defend_validate(int(DefenseKind::SnapTrap), w, py, true, at, why, slid) || slid) {
						continue;
					}
					// The kid stands 3 m back, facing 35 degrees off the path (the ghost must snap to the path, not to the kid).
					for (float turn : { 35.0f, -35.0f }) {
						const float fy = py + Math::deg_to_rad(turn) + (dir.dot(Vector3(pdir.x, 0, pdir.y)) < 0.0f ? float(Math_PI) : 0.0f);
						const Vector3 stand = at - Vector3(std::sin(fy), 0, std::cos(fy)) * 3.0f;
						if (!found && defend_in_build_zone(L, Vector2(stand.x, stand.z)) && !L.steps_rect.has_point(Vector2(stand.x, stand.z))) {
							T.trap_at = at;
							T.trap_yaw = py;
							T.lane_dir = dir;
							T.snap_path = py;
							T.snap_face = fy;
							T.snap_stand = stand;
							found = true;
						}
					}
				}
				check(bfound, vformat("a Blaster spot beside lane %d (%d of wave 1's monsters), %.1f m from the hall", lane_b, lane_b >= 0 ? per[size_t(lane_b)] : 0,
									  bfound ? flat_distance_test(T.blaster_at, D.hall) : -1.0f));
				check(found, vformat("a trap spot on lane %d (%d of wave 1's monsters, %d lane points) out of the Blaster's reach, %.1f m from the hall", T.lane, per[size_t(T.lane)],
									 int(walk.size()), found ? flat_distance_test(T.trap_at, D.hall) : -1.0f));
				if (!found || !bfound) {
					finish();
					return;
				}
				// The hall menu from the door: the kid up on the porch in the door's bay, facing it.
				T.start_wallet = wallet_;
				const Vector3 at = D.door + D.fwd * 0.9f;
				player_->teleport(at + Vector3(0, 0.3f, 0), std::atan2(-D.fwd.x, -D.fwd.z));
				camera_->snap();
				T.phase = 1;
				T.wait = 0.6f;
				return;
			}
			case 1:
				check(defend_->highlight == Defend::HL_DOOR, vformat("the hall door is highlighted from the forecourt (%d)", defend_->highlight));
				press_key(KEY_TAB, true);
				T.phase = 2;
				T.wait = 0.1f;
				return;
			case 2: {
				press_key(KEY_TAB, false);
				Defend &D = *defend_;
				check(menu_open_ && D.menu, "the shop button by the door opens the hall menu");
				on_purchase("def:2"); // the Goop Cauldron: wave 2
				check(D.kit.empty() && wallet_ == T.start_wallet, "the Goop Cauldron is locked on wave 1 (nothing bought)");
				on_shop_tab(2);
				on_shop_tab(1);
				check(D.menu_tab == 3, "the tabs cycle (Defenses, Helpers, Hall, Hero)");
				on_shop_tab(-3);
				on_purchase("def:1"); // a Snap Trap
				on_purchase("def:0"); // a Jack-o'-Blaster
				const int cost = defense_def(DefenseKind::SnapTrap).cost + defense_def(DefenseKind::Blaster).cost;
				check(D.kit.size() == 2 && wallet_ == T.start_wallet - cost && D.spent_total == cost, vformat("bought a Snap Trap and a Blaster into the kit: %d -> %d candy", T.start_wallet, wallet_));
				if (hud_) {
					hud_->call("_close_menu", true);
				}
				check(!menu_open_, "the menu closes");
				// The Blaster through the placement call; the trap through build mode with the real keys.
				int bi = -1, ti = -1;
				for (int i = 0; i < int(D.kit.size()); ++i) {
					(D.kit[size_t(i)].kind == DefenseKind::Blaster ? bi : ti) = i;
				}
				String why;
				const bool placed_b = bi >= 0 && defend_place_kit(bi, T.blaster_at, 0.0f, &why);
				check(placed_b, vformat("the Blaster is placed beside lane %d %s", T.lane_b, why));
				for (const DefendItem &it : D.items) {
					T.blaster_id = it.kind == DefenseKind::Blaster ? it.id : T.blaster_id;
				}
				D.kit_sel = 0;
				const Vector3 stand = T.snap_stand;
				player_->teleport(Vector3(stand.x, streamer_->ground(stand.x, stand.z) + 0.3f, stand.z), T.snap_face);
				camera_->snap();
				T.phase = 3;
				T.wait = 0.5f;
				return;
			}
			case 3:
				press_key(KEY_B, true); // a tap: build mode stays on
				T.phase = 4;
				T.wait = 0.05f;
				return;
			case 4:
				press_key(KEY_B, false);
				T.phase = 5;
				T.wait = 0.4f;
				return;
			case 5: {
				Defend &D = *defend_;
				check(D.build && D.ghost_root != nullptr, "B enters build mode with the ghost out");
				check(D.ghost_ok, vformat("the ghost is teal in front of the kid (%s; %.1f m from the spot)", D.ghost_ok ? String("valid") : D.ghost_why, flat_distance_test(D.ghost_pos, T.trap_at)));
				press_key(KEY_E, true);
				T.phase = 6;
				T.wait = 0.05f;
				return;
			}
			case 6: {
				press_key(KEY_E, false);
				Defend &D = *defend_;
				for (const DefendItem &it : D.items) {
					T.trap_id = it.kind == DefenseKind::SnapTrap ? it.id : T.trap_id;
				}
				const DefendItem *trap = D.item(T.trap_id);
				check(trap && flat_distance_test(trap->pos, T.trap_at) < 1.0f && D.kit.empty() && !D.build, vformat("E places the trap on the lane (%.2f m off), the kit is empty and build mode ends",
																								  trap ? flat_distance_test(trap->pos, T.trap_at) : -1.0f));
				if (trap) {
					// (a square trap: lined up with the path either way round)
					auto fold = [](float a) {
						a = std::fmod(std::abs(anim_wrap_test(a)), float(Math_PI));
						return Math::min(a, float(Math_PI) - a);
					};
					const float to_path = fold(trap->yaw - T.snap_path), to_kid = fold(trap->yaw - T.snap_face);
					check(to_path < Math::deg_to_rad(3.0f) && to_kid > Math::deg_to_rad(25.0f),
							vformat("dropped on the footpath it snaps along it (%.1f deg off the path; the kid faced %.1f deg off it)", Math::rad_to_deg(to_path), Math::rad_to_deg(fold(T.snap_face - T.snap_path))));
				}
				if (trap) {
					T.trap_at = trap->pos;
					T.trap_yaw = trap->yaw;
				}
				// Refusals: centres on top of each other; a little off slides to a valid spot.
				Vector3 at;
				String why;
				bool slid = false;
				const bool on_top = defend_validate(int(DefenseKind::Blaster), T.blaster_at + Vector3(0.2f, 0, 0.1f), 0.0f, true, at, why, slid);
				check(!on_top && why == "Overlaps", vformat("a Blaster with its centre 0.22 m from the first is refused (%s)", why));
				bool slides = false;
				float moved = 0.0f, gap = 0.0f;
				for (int k = 0; k < 8 && !slides; ++k) {
					const float a = float(k) * Math_TAU / 8.0f;
					const Vector3 want = T.blaster_at + Vector3(std::cos(a), 0, std::sin(a)) * 0.8f;
					if (defend_validate(int(DefenseKind::Blaster), want, 0.0f, true, at, why, slid) && slid) {
						slides = true;
						moved = flat_distance_test(at, want);
						gap = flat_distance_test(at, T.blaster_at);
					}
				}
				check(slides && moved <= DEFENSE_SLIDE + 0.01f && gap >= DEFENSE_MIN_GAP - 0.01f, vformat("one 0.8 m off slides %.2f m to a valid spot (%.2f m from the first)", moved, gap));
				const bool tuck = defend_validate(int(DefenseKind::Barricade), T.trap_at - T.lane_dir * 1.1f, T.trap_yaw, true, at, why, slid);
				check(tuck, vformat("a barricade may overlap the trap (%s)", why));
				// Wave 1.
				T.wallet_before = wallet_;
				T.picked_before = D.picked;
				T.spent_before = D.spent_total;
				defend_start_wave(true);
				T.wave_monsters = D.plan.monsters;
				Engine::get_singleton()->set_time_scale(3.0);
				T.wave_t = 0.0f;
				T.phase = 7;
				return;
			}
			case 7: { // the wave: the trap springs, the kid resets it, the defenses pop monsters
				Defend &D = *defend_;
				T.wave_t += dt;
				const DefendItem *trap = D.item(T.trap_id);
				if (!T.reset_done && trap && trap->trap == DefendItem::SPRUNG && T.sprung_at < 0.0f) {
					T.sprung_at = T.wave_t;
					Engine::get_singleton()->set_time_scale(1.0);
					// (beside the lane, never on it: the kid's body would stop the monsters behind the trap)
					const Vector3 side(-T.lane_dir.z, 0, T.lane_dir.x);
					Vector3 stand = trap->pos + side * (TRAP_HALF + 0.9f);
					if (!defend_in_build_zone(D.layout, Vector2(stand.x, stand.z))) {
						stand = trap->pos - side * (TRAP_HALF + 0.9f);
					}
					const Vector3 look = trap->pos - stand;
					player_->set_bot(false);
					player_->teleport(Vector3(stand.x, streamer_->ground(stand.x, stand.z) + 0.3f, stand.z), std::atan2(look.x, look.z));
					camera_->snap();
					T.phase = 8;
					T.wait = 0.4f;
					return;
				}
				if (int(T.wave_t / 5.0f) != int((T.wave_t - dt) / 5.0f)) {
					float nearest = 1e9f;
					const DefendItem *bl = D.item(T.blaster_id);
					for (const Monster *m : D.alive) {
						if (bl && m->target_alive()) {
							nearest = Math::min(nearest, flat_distance_test(m->get_global_position(), bl->pos));
						}
					}
					UtilityFunctions::print(vformat("DEFEND_TEST build t=%.0f s: live %d, popped %d (defenses %d), shots %d, nearest monster to the Blaster %.1f m, its target %s", T.wave_t, D.live(), D.popped,
							D.def_pops, D.shots_fired, nearest, bl && bl->target ? "yes" : "no"));
					if (T.wave_t > 60.0f) {
						for (const Monster *m : D.alive) {
							// (where the stragglers are: on the ring, or held up somewhere)
							UtilityFunctions::print(vformat("DEFEND_TEST build   straggler %s at %s, %.1f m to the ring, at the hall since %.1f s, lane %d", monster_short_name(m->type(), false),
									m->get_global_position(), D.flow.distance(m->get_global_position()), m->siege_reached_at(), m->lane()));
						}
					}
				}
				if (T.wave_t > 70.0f && !T.bot_on) {
					T.bot_on = true; // (the rest, on the other lanes, are mopped up by the bot)
					player_->set_bot(true);
				}
				if (T.bot_on) {
					player_->set_bot(true);
					defend_test_bot(dt);
				}
				if (D.phase == Defend::WAVE && T.wave_t < 300.0f) {
					return;
				}
				player_->set_bot(false);
				Engine::get_singleton()->set_time_scale(1.0);
				check(D.phase == Defend::CLEAR || D.phase == Defend::SETUP, vformat("wave 1 cleared (%.0f s; %d popped, %d by the defenses)", T.wave_t, D.popped, D.def_pops));
				check(D.def_pops > 0 && D.shots_fired > 0, vformat("the defenses popped monsters (%d; %d turret shots)", D.def_pops, D.shots_fired));
				check(D.trap_springs >= 1 && T.reset_done && D.trap_resets >= 1, vformat("the trap sprang (%d times) and was reset (%d)", D.trap_springs, D.trap_resets));
				const int want = T.wallet_before + (D.picked - T.picked_before) + defend_clear_bonus(1);
				check(wallet_ == want && D.spent_total == T.spent_before, vformat("the wallet adds up: %d + %d picked up + %d clear bonus = %d (have %d)", T.wallet_before, D.picked - T.picked_before,
																				  defend_clear_bonus(1), want, wallet_));
				check(D.flow_builds >= 1 && D.flow_ms < 100.0f, vformat("the flow field was rebuilt on placing the Blaster (%d times, last %.1f ms)", D.flow_builds, D.flow_ms));
				T.phase = 10;
				return;
			}
			case 8: {
				Defend &D = *defend_;
				check(D.highlight == Defend::HL_TRAP_RESET && D.hl_item == T.trap_id, vformat("the sprung trap is highlighted (urgent) beside the kid (%d)", D.highlight));
				press_key(KEY_E, true);
				T.phase = 9;
				T.wait = 0.05f;
				return;
			}
			case 9:
				press_key(KEY_E, false);
				T.phase = 11;
				T.wait = 0.1f;
				return;
			case 11: {
				Defend &D = *defend_;
				const DefendItem *trap = D.item(T.trap_id);
				T.reset_done = trap && (trap->trap == DefendItem::RESETTING || trap->trap == DefendItem::ARMED) && trap->resets == 1;
				check(T.reset_done, "a tap of E resets it");
				player_->teleport(D.kid + Vector3(0, 0.3f, 0), D.kid_yaw); // (out of the way again)
				Engine::get_singleton()->set_time_scale(3.0);
				T.phase = 7;
				return;
			}
			case 10: { // wave 2's setup: man the Blaster (E on, fire held, Space off)
				Defend &D = *defend_;
				if (D.phase != Defend::SETUP) {
					return;
				}
				const DefendItem *bl = D.item(T.blaster_id);
				if (!bl) {
					check(false, "the Blaster is still there to man");
					T.phase = 14;
					return;
				}
				Vector3 away = bl->pos - D.hall;
				away.y = 0.0f;
				away = away.normalized();
				const Vector3 stand = bl->pos + away * (DEFENSE_BASE_R + 1.0f);
				player_->teleport(Vector3(stand.x, streamer_->ground(stand.x, stand.z) + 0.3f, stand.z), std::atan2(-away.x, -away.z));
				camera_->snap();
				T.phase = 20;
				T.wait = 0.5f;
				return;
			}
			case 20:
				check(defend_->highlight == Defend::HL_TURRET && defend_->hl_item == T.blaster_id, vformat("the Blaster is highlighted beside the kid (%d)", defend_->highlight));
				press_key(KEY_E, true);
				T.phase = 21;
				T.wait = 0.05f;
				return;
			case 21:
				press_key(KEY_E, false);
				T.phase = 22;
				T.wait = 0.2f;
				return;
			case 22: {
				Defend &D = *defend_;
				const DefendItem *bl = D.item(T.blaster_id);
				const float off = bl && bl->model.seat ? flat_distance_test(player_->get_global_position(), bl->model.seat->get_global_position()) : 99.0f;
				check(D.manning == T.blaster_id && player_->is_mounted() && off < 0.3f, vformat("a tap of E mans it: the kid sits on its stool (%.2f m off)", off));
				T.wave_monsters = bl ? bl->shots : 0; // (shots before)
				press_key(KEY_F, true); // fire held
				T.wave_t = 0.0f;
				T.phase = 23;
				return;
			}
			case 23: {
				T.wave_t += dt;
				if (T.wave_t < 3.0f) {
					return;
				}
				press_key(KEY_F, false);
				Defend &D = *defend_;
				const DefendItem *bl = D.item(T.blaster_id);
				const int fired = bl ? bl->shots - T.wave_monsters : 0;
				const float want = blaster_stats(1).rate * MANNED_BOOST * T.wave_t;
				check(fired >= int(want) - 1 && fired <= int(want) + 2, vformat("holding fire on it shoots at the boosted rate: %d shots in %.1f s (%.1f wanted)", fired, T.wave_t, want));
				press_key(KEY_SPACE, true);
				T.phase = 24;
				T.wait = 0.05f;
				return;
			}
			case 24:
				press_key(KEY_SPACE, false);
				T.phase = 25;
				T.wait = 0.4f;
				return;
			case 25: {
				Defend &D = *defend_;
				check(D.manning < 0 && !player_->is_mounted(), "Space gets off, and the kid does not sit straight back down");
				T.phase = 14;
				return;
			}
			case 14: { // sell checks, then wall everything in
				Defend &D = *defend_;
				// An undo: bought and sold in the same setup.
				const int w0 = wallet_;
				on_purchase("def:3");
				String why;
				const bool put = !D.kit.empty() && defend_place_kit(0, T.trap_at - T.lane_dir * 3.5f, T.trap_yaw, &why);
				int bar = -1;
				for (const DefendItem &it : D.items) {
					bar = it.kind == DefenseKind::Barricade ? it.id : bar;
				}
				const int back = put ? defend_sell(bar) : -1;
				check(put && back == defense_def(DefenseKind::Barricade).cost && wallet_ == w0, vformat("a barricade bought and sold in the same setup is a full refund (%d)", back));
				if (hud_ && menu_open_) {
					hud_->call("_close_menu", true);
				}
				const int b = defend_sell(T.blaster_id);
				check(b == defense_refund(defense_def(DefenseKind::Blaster).cost, false) && b == 42, vformat("the Blaster from the last setup sells for 70%% (%d)", b));
				// Wave 2: the Goop Cauldron unlocks; it takes the Blaster's spot. Barricades across every gate in the hedge
				// ring (two side by side in the wide ones): monsters chew through them or go the long way round, and the
				// flow field still reaches every spawn.
				on_purchase("def:2");
				if (hud_ && menu_open_) {
					hud_->call("_close_menu", true);
				}
				// (beside wave 2's busiest lane, in the field just outside the plaza)
				Vector3 goop_at = T.blaster_at;
				{
					const std::vector<Vector3> w2 = flow_walk_points(D.flow, D.spawns[size_t(busiest_spawn(2, int(D.spawns.size()), D.seed))], D.hall);
					bool got = false;
					for (size_t i = w2.size(); i-- > 1 && !got;) {
						Vector3 dir = w2[i] - w2[i - 1];
						dir.y = 0.0f;
						const Vector3 side = Vector3(-dir.z, 0, dir.x).normalized();
						for (float off : { 3.0f, -3.0f, 4.0f, -4.0f }) {
							Vector3 at;
							bool slid = false;
							if (!got && defend_validate(int(DefenseKind::Goop), w2[i] + side * off, 0.0f, true, at, why, slid) && !D.layout.plaza.has_point(Vector2(at.x, at.z))) {
								goop_at = at;
								got = true;
							}
						}
					}
				}
				const bool goop = D.kit.size() == 1 && D.kit[0].kind == DefenseKind::Goop && defend_place_kit(0, goop_at, 0.0f, &why);
				check(goop, vformat("the Goop Cauldron unlocks on wave 2 and is placed beside its busiest lane (%s)", why));
				int nb = 0;
				for (const DefendGate &g : D.layout.gates) {
					const int n = g.width > 3.7f ? 2 : 1;
					const Vector3 across(-g.dir.y, 0, g.dir.x);
					const float yaw = std::atan2(g.dir.x, g.dir.y); // (its long side across the gate)
					for (int k = 0; k < n; ++k) {
						nb++;
						const Vector3 c = g.pos + across * (n == 1 ? 0.0f : (k == 0 ? -0.25f : 0.25f) * g.width);
						Vector3 at;
						bool slid = false;
						if (defend_validate(int(DefenseKind::Barricade), c, yaw, false, at, why, slid)) {
							DefendKitItem ki;
							ki.kind = DefenseKind::Barricade;
							defend_place(ki, at, yaw);
							T.barricades++;
						} else {
							UtilityFunctions::print(vformat("DEFEND_TEST build: no barricade at (%.1f, %.1f): %s", c.x, c.z, why));
						}
					}
				}
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(T.barricades == nb && routed == int(D.spawns.size()) && D.flow_cost == T.cost_before,
						vformat("%d barricades across the %d gates; every spawn still routes (%d of %d), the footpaths still cost less", T.barricades, int(D.layout.gates.size()), routed,
								int(D.spawns.size())));
				T.hall_hits_before = D.hall_hits;
				T.picked_before = D.picked;
				player_->teleport(D.kid + Vector3(0, 0.3f, 0), D.kid_yaw); // (in the square, out of the lanes)
				defend_start_wave(true);
				Engine::get_singleton()->set_time_scale(3.0);
				T.wave_t = 0.0f;
				T.bot_on = false;
				T.phase = 12;
				return;
			}
			case 12: { // wave 2: goop slows, the barricades are chewed through
				Defend &D = *defend_;
				T.wave_t += dt;
				for (const Monster *m : D.alive) {
					T.slowed_seen += m->siege_slowed() ? 1 : 0;
					T.stunned_seen += m->siege_stunned() ? 1 : 0;
				}
				if (T.wave_t > 60.0f && !T.bot_on) {
					T.bot_on = true;
				}
				if (T.bot_on) {
					player_->set_bot(true);
					defend_test_bot(dt);
				}
				if (D.phase == Defend::WAVE && T.wave_t < 240.0f) {
					return;
				}
				player_->set_bot(false);
				Engine::get_singleton()->set_time_scale(1.0);
				int left = 0;
				for (const DefendItem &it : D.items) {
					left += it.kind == DefenseKind::Barricade ? 1 : 0;
				}
				// Whether the bot mops up the last few round the barricade ring is about the bot; what the game owes is that
				// no monster is stuck: each one left is at the hall or chewing a barricade.
				int stuck = 0;
				for (const Monster *m : D.alive) {
					if (m->target_alive() && m->siege_reached_at() < 0.0f && m->siege_blocker() < 0) {
						stuck++;
						const Vector3 p = m->get_global_position();
						UtilityFunctions::print(vformat("DEFEND_TEST build: stuck %s at (%.1f, %.1f) %.1f m from the hall, state %d", String(monster_name(m->type())), p.x, p.z,
								flat_distance_test(p, D.hall), int(m->review_state())));
					}
				}
				check(D.phase != Defend::WAVE || stuck == 0, vformat("wave 2 %s at %.0f s; no monster stuck short of the hall (%d alive, %d stuck)", D.phase != Defend::WAVE ? "cleared" : "still on",
																	 T.wave_t, D.live(), stuck));
				check(D.puddles_made > 0 && T.slowed_seen > 0, vformat("the cauldron's goop made %d puddles that slowed monsters (%d monster-frames)", D.puddles_made, T.slowed_seen));
				check(D.barricade_hits > 0, vformat("monsters chewed the barricades: %d hits, %d of %d still standing", D.barricade_hits, left, T.barricades));
				check(D.hall_hits > T.hall_hits_before, vformat("and still got through to the hall (%d hits)", D.hall_hits - T.hall_hits_before));
				T.phase = 13;
				return;
			}
			case 13: {
				Defend &D = *defend_;
				String why;
				// Wall everything in on the map: the hedge ring is the wall, so solid bases plug its nine gates and run along
				// the open south side by Main Street; the one that would close the last way to the porch is refused.
				// (Everything else goes first: 40 is the most.)
				std::vector<int> ids;
				for (const DefendItem &it : D.items) {
					ids.push_back(it.id);
				}
				for (int id : ids) {
					defend_remove(id);
				}
				const DefendLayout &L = D.layout;
				std::vector<Vector3> wall;
				for (const DefendGate &g : L.gates) {
					const Vector3 across(-g.dir.y, 0, g.dir.x);
					// (a base blocks 2.5 m of the walk grid: one plugs a 3 m gate between the hedges' padding)
					const int n = g.width > 4.5f ? 3 : g.width > 3.3f ? 2 : 1;
					for (int k = 0; k < n; ++k) {
						wall.push_back(g.pos + across * ((float(k) - float(n - 1) * 0.5f) * (n == 3 ? 1.8f : 0.95f * g.width / 2.0f)));
					}
				}
				const float zs = L.hall_center.z - 12.2f; // (the south side: inside the build zone's edge along Main Street)
				for (int k = 0; k < 19; ++k) {
					wall.push_back(Vector3(L.hall_center.x - 19.6f + float(k) * (39.2f / 18.0f), L.hall_center.y, zs));
				}
				int placed = 0, refused = 0, other = 0;
				for (const Vector3 &c : wall) {
					Vector3 at;
					bool slid = false;
					if (defend_validate(int(DefenseKind::Blaster), c, 0.0f, true, at, why, slid)) {
						DefendKitItem ki;
						ki.kind = DefenseKind::Blaster;
						defend_place(ki, at, 0.0f);
						placed++;
					} else if (why == "Blocks every path") {
						refused++;
					} else {
						other++;
						UtilityFunctions::print(vformat("DEFEND_TEST build: no wall base at (%.1f, %.1f): %s", c.x, c.z, why));
					}
				}
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(refused >= 1 && routed == int(D.spawns.size()),
						vformat("a wall of bases across the gates and the south side: %d placed, %d refused as \"Blocks every path\" (%d for other reasons); every spawn still routes (%d of %d)", placed,
								refused, other, routed, int(D.spawns.size())));
				if (refused == 0) {
					// (where the wall leaks: each spawn's walk, the first point of it inside the hedge ring)
					for (size_t s = 0; s < D.spawns.size(); ++s) {
						for (const Vector3 &p : flow_walk_points(D.flow, D.spawns[s], D.hall)) {
							const Vector3 l = p - L.hall_center;
							if (std::abs(l.x) < 20.0f && l.z > -11.0f && l.z < 18.0f) {
								UtilityFunctions::print(vformat("DEFEND_TEST build: spawn %d gets in at (%.1f, %.1f) from the hall", int(s), l.x, l.z));
								break;
							}
						}
					}
				}
				// The limit: 40 placed things.
				while (int(D.items.size()) < DEFEND_MAX_PLACED) {
					DefendKitItem ki;
					ki.kind = DefenseKind::SnapTrap;
					const float a = float(D.items.size()) * 0.7f;
					defend_place(ki, D.hall + Vector3(std::cos(a), 0, std::sin(a)) * 30.0f, 0.0f);
				}
				Vector3 at;
				bool slid = false;
				const bool more = defend_validate(int(DefenseKind::SnapTrap), D.hall + Vector3(0, 0, 36.0f), 0.0f, true, at, why, slid);
				check(!more && why.contains("most"), vformat("a 41st is refused (%s)", why));
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "catalogue" || T.name == "catalogue_look" || T.name == "busy_look") { // (phase 5: festival_defend_catalogue_test.cpp)
		if (defend_catalogue_test(T.name, dt, check)) {
			finish();
		}
		return;
	}
	if (T.name == "spread" || T.name == "aim" || T.name == "aim_look" || T.name == "waves") { // (the user's asks of 2026-11-21: festival_defend_spread_test.cpp)
		if (defend_spread_test(T.name, dt, check)) {
			finish();
		}
		return;
	}
	if (T.name == "perks" || T.name == "perks_look") { // (phase 6: festival_defend_perks_test.cpp)
		if (defend_perks_test(T.name, dt, check)) {
			finish();
		}
		return;
	}
	if (T.name == "look") {
		// A review aid for a windowed run (tools\godot_bg.ps1): stages build mode on the crescent map and saves stills
		// to native\defend_look\ (a trap's ghost snapped to a footpath, a Blaster's ghost on the porch deck with its
		// bigger ring, a red ghost over a hedge, defenses placed on the lawns, the turrets firing). Checks nothing
		// but that it got through.
		const String out = ProjectSettings::get_singleton()->globalize_path("res://").path_join("../native/defend_look");
		auto shot = [&](const char *name) {
			DirAccess::make_dir_recursive_absolute(out);
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			if (img.is_valid()) {
				img->save_png(out.path_join(String(name) + ".png"));
			}
			UtilityFunctions::print("DEFEND_TEST look: ", name);
		};
		if (!arena_ready()) {
			if (T.t > 40.0f) {
				check(false, "the arena loaded");
				finish();
			}
			return;
		}
		Defend &D = *defend_;
		const DefendLayout &L = D.layout;
		const Vector3 H = D.hall;
		auto cam = [&](const Vector3 &from, const Vector3 &look) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis(), from).looking_at(look, Vector3(0, 1, 0)), 50.0f);
		};
		// A valid spot at or near `want` (the placement checks, as a player would find one).
		auto put = [&](DefenseKind k, int tier, const Vector3 &want, float yaw) {
			Vector3 at;
			String why;
			bool slid = false;
			bool ok = defend_validate(int(k), want, yaw, true, at, why, slid);
			for (float r = 1.0f; r <= 5.0f && !ok; r += 1.0f) {
				for (int a = 0; a < 8 && !ok; ++a) {
					ok = defend_validate(int(k), want + Vector3(std::cos(a * 0.785f), 0, std::sin(a * 0.785f)) * r, yaw, true, at, why, slid);
				}
			}
			if (!ok) {
				UtilityFunctions::print(vformat("DEFEND_TEST look: no spot for %s near (%.1f, %.1f): %s", defense_def(k).name, want.x, want.z, why));
				return -1;
			}
			DefendKitItem ki;
			ki.kind = k;
			ki.tier = tier;
			return defend_place(ki, at, yaw)->id;
		};
		auto stand = [&](const Vector3 &p, float yaw) {
			player_->teleport(p + Vector3(0, 0.3f, 0), yaw);
			player_->set_facing(yaw);
			camera_->snap();
		};
		const Vector3 path_pt = H + Vector3(0.0f, 0.0f, 27.0f); // (on the north avenue)
		const float off_path = Math::deg_to_rad(35.0f);
		const Vector3 bay = H + Vector3(-3.1f, L.porch_height, -6.2f); // (a bay of the south colonnade)
		switch (T.phase) {
			case 0: {
				D.ignore_player = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 2000;
				player_->set_bot(true); // (a gamepad plugged into this machine must not walk the kid off during the stills)
				// On the lawns: a Blaster and a cauldron either side of the north avenue, a trap on the avenue, a
				// barricade across the north-left gate.
				put(DefenseKind::Blaster, 1, H + Vector3(-6.5f, 0.0f, 25.0f), 0.0f);
				put(DefenseKind::Goop, 1, H + Vector3(6.5f, 0.0f, 25.5f), Math_PI);
				put(DefenseKind::SnapTrap, 1, H + Vector3(0.0f, 0.0f, 33.0f), 0.0f);
				const DefendGate &g = L.gates[3];
				put(DefenseKind::Barricade, 1, g.pos, std::atan2(g.dir.x, g.dir.y));
				DefendKitItem trap, blaster;
				trap.kind = DefenseKind::SnapTrap;
				blaster.kind = DefenseKind::Blaster;
				D.kit = { trap, blaster };
				D.kit_sel = 0;
				// The trap's ghost on the avenue: the kid stands back facing 35 degrees off it.
				const float fy = off_path;
				stand(path_pt - Vector3(std::sin(fy), 0, std::cos(fy)) * 3.0f, fy);
				defend_build_enter(true);
				T.phase = 1;
				T.wait = 1.5f;
				return;
			}
			case 1:
				UtilityFunctions::print(vformat("DEFEND_TEST look: the trap's ghost %s at yaw %.0f (the kid faces %.0f)", D.ghost_ok ? "teal" : "red", Math::rad_to_deg(D.ghost_at_yaw),
						Math::rad_to_deg(off_path)));
				shot("01_ghost_path");
				// The Blaster's ghost on the porch deck: the kid up on the deck facing the bay.
				D.kit_sel = 1;
				defend_ghost_refresh();
				stand(bay + Vector3(2.8f, 0.0f, 0.0f), -Math_PI * 0.5f);
				D.ghost_dist = 2.8f;
				cam(bay + Vector3(-4.0f, 3.2f, -8.0f), bay + Vector3(0.6f, 0.4f, 0.0f));
				T.phase = 2;
				T.wait = 1.0f;
				return;
			case 2:
				UtilityFunctions::print(vformat("DEFEND_TEST look: the Blaster's ghost %s on the porch (%s), kid at +%.2f m", D.ghost_ok ? "teal" : "red", D.ghost_porch ? "ring x1.15" : "no bonus",
						player_->get_global_position().y - H.y));
				shot("02_ghost_porch");
				camera_->set_cinematic(false);
				// A red ghost: the Blaster over a hedge.
				{
					const DefendBox &hb = L.hedges[0];
					stand(Vector3(hb.c.x, H.y, hb.c.y + 4.0f), Math_PI);
					D.ghost_dist = 4.0f;
				}
				T.phase = 3;
				T.wait = 1.0f;
				return;
			case 3:
				UtilityFunctions::print(vformat("DEFEND_TEST look: over the hedge the ghost is %s (%s)", D.ghost_ok ? "teal" : "red", D.ghost_why));
				shot("03_ghost_red");
				defend_build_enter(false);
				stand(D.kid, D.kid_yaw);
				cam(H + Vector3(-14.0f, 13.0f, 44.0f), H + Vector3(0.0f, 0.0f, 24.0f));
				T.phase = 4;
				T.wait = 1.2f;
				return;
			case 4:
				shot("04_lawn_defenses");
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::Blaster) {
						cam(it.pos + Vector3(-3.5f, 2.4f, 4.5f), it.pos + Vector3(4.0f, 0.6f, -0.5f));
					}
				}
				T.phase = 5;
				T.wait = 0.8f;
				return;
			case 5:
				shot("05_lawn_close");
				cam(H + Vector3(0.0f, 9.0f, 14.0f), H + Vector3(0.0f, 0.0f, 30.0f));
				defend_start_wave(true);
				T.wave_t = 0.0f;
				T.phase = 6;
				return;
			case 6: {
				T.wave_t += dt;
				bool firing = false;
				for (const DefendShot &s : D.shots) {
					firing = firing || !s.goop;
				}
				if (!firing && T.wave_t < 60.0f) {
					return;
				}
				shot("06_turrets_firing");
				camera_->set_cinematic(false);
				check(true, "the stills were taken");
				finish();
				return;
			}
		}
		return;
	}
	// The kid out of the way (40 m behind the hall): the monsters march unseen, and no candy is picked up.
	const auto park_kid = [&]() {
		Defend &D = *defend_;
		const Vector3 far = D.hall - D.fwd * 40.0f;
		T.far_spot = Vector3(far.x, streamer_->ground(far.x, far.z) + 0.5f, far.z);
		player_->teleport(T.far_spot, 0.0f);
		D.ignore_player = true;
	};
	const auto kill = [&](Monster *m) {
		const int before = loose_->value_total();
		m->take_hit(1e6f, m->get_global_position() + Vector3(1.0f, 0, 0));
		return loose_->value_total() - before;
	};
	const auto tier_name = [](MonsterTier t) { return String(t == MonsterTier::Normal ? "Normal" : tier_stats(t).name); };

	if (T.name == "tiers") {
		if (T.phase >= 2) {
			T.wave_t += dt;
		}
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				park_kid();
				D.invulnerable = true;
				const auto prev = D.siege.hit_hall;
				D.siege.hit_hall = [this, prev](const Vector3 &from, float dmg, MonsterType type) {
					if (defend_test_) {
						defend_test_->hall_dmg[{ int(type), int(std::lround(dmg)) }]++;
					}
					if (prev) {
						prev(from, dmg, type);
					}
				};
				const int ns = int(D.spawns.size()), na = Math::max(1, int(D.avenues.size()));
				struct S {
					MonsterType type;
					MonsterTier tier;
					DefendBoss boss;
					int spawn, avenue, drop;
				};
				const S list[] = {
					{ MonsterType::Gremlin, MonsterTier::Normal, DefendBoss::None, 0, -1, 3 },
					{ MonsterType::Gremlin, MonsterTier::Big, DefendBoss::None, 1 % ns, -1, 14 },
					{ MonsterType::Gremlin, MonsterTier::Huge, DefendBoss::None, 2 % ns, -1, 40 },
					{ MonsterType::PumpkinHopper, MonsterTier::Boss, DefendBoss::KingPumpkin, 0, 0, 150 },
					{ MonsterType::Mummy, MonsterTier::Boss, DefendBoss::WrappedOne, 0, 1 % na, 250 },
					{ MonsterType::Spider, MonsterTier::Boss, DefendBoss::Broodmother, 0, 2 % na, 400 },
				};
				for (const S &s : list) {
					const Vector3 at = s.avenue >= 0 && !D.avenues.empty() ? D.avenues[size_t(s.avenue)].front() : D.spawns[size_t(s.spawn)];
					T.subjects.push_back(defend_spawn_monster(s.type, s.tier, at, s.boss, s.avenue));
					T.drop_want.push_back(s.drop);
				}
				T.phase = 1;
				T.wait = 1.5f; // (the rise)
				return;
			}
			case 1: {
				Defend &D = *defend_;
				for (size_t i = 0; i < T.subjects.size(); ++i) {
					Monster *m = T.subjects[i];
					if (!m) {
						check(false, "a subject spawned");
						T.d0.push_back(0.0f);
						continue;
					}
					const MonsterTierStats &ts = tier_stats(m->tier());
					const MonsterArt &art = (*D.world.art)[m->type()];
					const Node3D *sc = Object::cast_to<Node3D>(m->get_node_or_null(NodePath("TierScale")));
					const float s = ts.scale;
					const bool scale_ok = std::abs(m->scale() - s) < 1e-4f && m->get_scale().is_equal_approx(Vector3(1, 1, 1)) &&
							(s == 1.0f ? sc == nullptr : (sc != nullptr && sc->get_scale().is_equal_approx(Vector3(s, s, s))));
					const bool cap_ok = std::abs(m->capsule_radius() - art.radius * 0.8f * s) < 1e-3f;
					const float want_hp = m->is_boss() ? defend_boss_hp(m->boss(), D.wave) : defend_tier_hp(tuning(m->type()).hp, m->tier(), D.wave);
					const float want_speed = m->is_boss() ? boss_stats(m->boss()).speed : tuning(m->type()).speed * ts.speed_mult;
					const bool hp_ok = std::abs(m->max_hp() - want_hp) < 1e-3f && std::abs(m->hp() - want_hp) < 1e-3f;
					const bool speed_ok = std::abs(m->speed() - want_speed) < 1e-3f;
					const bool bar = m->health_bar().attached() && m->health_bar().shown() && m->health_bar().node()->is_visible();
					const bool bar_ok = m->tier() == MonsterTier::Normal ? (m->health_bar().attached() && !m->health_bar().shown()) : bar;
					const bool dmg_ok = std::abs(m->hall_damage() - ts.hall_damage) < 1e-4f && m->drop() == T.drop_want[i];
					check(scale_ok && cap_ok && hp_ok && speed_ok && bar_ok && dmg_ok,
							vformat("%s %s: scale %.1f (body x1, TierScale %s), capsule r %.2f, HP %.0f (want %.0f), %.2f m/s (want %.2f), bar %s, hall damage %.0f, drop %d",
									m->is_boss() ? String(boss_stats(m->boss()).name) : tier_name(m->tier()), String(monster_name(m->type())), m->scale(),
									sc ? vformat("%.1f", sc->get_scale().x) : String("none"), m->capsule_radius(), m->max_hp(), want_hp, m->speed(), want_speed,
									bar ? "shown" : "hidden", m->hall_damage(), m->drop()));
					T.d0.push_back(D.flow.distance(m->get_global_position()));
				}
				// The flinch rule's numbers are on the monster as data (the defenses merge applies them).
				if (T.subjects[1] && T.subjects[2] && T.subjects[3]) {
					check(T.subjects[1]->flinch_min_damage() == 3.0f && T.subjects[1]->flinch_interval() == 2.0f && T.subjects[1]->player_always_flinches() &&
									T.subjects[2]->flinch_min_damage() > 1e6f && T.subjects[3]->slow_resist() == 0.5f && T.subjects[0]->slow_resist() == 0.0f,
							"flinch data: Big flinches from hits of 3+ (or the kid) every 2 s, Huge and Boss never; bosses resist slows by half");
				}
				// A Normal's bar shows only while it is hurt: a Hopper (2 HP).
				T.probe = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, D.spawns[size_t(3 % int(D.spawns.size()))]);
				T.wave_t = 0.0f;
				T.t0 = T.t;
				T.phase = 2;
				T.wait = 0.8f;
				return;
			}
			case 2: {
				Monster *p = T.probe;
				T.spun = p && !p->health_bar().shown() && !p->health_bar().node()->is_visible(); // (whole: hidden)
				if (p) {
					p->take_hit(1.0f, p->get_global_position() + Vector3(1.0f, 0, 0));
				}
				T.phase = 3;
				T.wait = 0.3f;
				return;
			}
			case 3: {
				Monster *p = T.probe;
				const bool vis = p && p->target_alive() && p->health_bar().shown() && p->health_bar().node() && p->health_bar().node()->is_visible();
				check(T.spun && vis, vformat("a Normal's bar: hidden while whole, drawn once hurt (%.0f of %.0f HP)", p ? p->hp() : -1.0f, p ? p->max_hp() : -1.0f));
				const int got = p ? kill(p) : -1;
				check(got == 3 && !p->health_bar().shown(), vformat("... gone when it pops; its drop is %d candy (want 3)", got));
				T.phase = 4;
				return;
			}
			case 4: {
				const float span = T.t - T.t0;
				if (span < 5.0f) {
					return;
				}
				Defend &D = *defend_;
				// Speeds measured along the flow field (the walk to the hall shortening): big ones read heavy, not fast.
				T.rate.clear();
				for (size_t i = 0; i < T.subjects.size(); ++i) {
					T.rate.push_back(T.subjects[i] ? (T.d0[i] - D.flow.distance(T.subjects[i]->get_global_position())) / span : 0.0f);
				}
				const float r0 = Math::max(T.rate[0], 1e-3f);
				check(std::abs(T.rate[1] / r0 - 0.75f) < 0.15f && std::abs(T.rate[2] / r0 - 0.55f) < 0.13f,
						vformat("measured march speeds: Normal %.2f, Big %.2f (x%.2f), Huge %.2f (x%.2f) m/s", T.rate[0], T.rate[1], T.rate[1] / r0, T.rate[2], T.rate[2] / r0));
				bool boss_ok = true;
				String bs;
				for (size_t i = 3; i < T.subjects.size(); ++i) {
					const float want = T.subjects[i] ? T.subjects[i]->speed() : 1.0f;
					boss_ok = boss_ok && T.rate[i] > want * 0.6f && T.rate[i] < want * 1.5f;
					bs += vformat(" %s %.2f (set %.2f)", T.subjects[i] ? String(boss_stats(T.subjects[i]->boss()).name) : String("?"), T.rate[i], want);
				}
				check(boss_ok, "bosses walk their avenues at about their speed:" + bs);
				Engine::get_singleton()->set_time_scale(4.0);
				T.phase = 5;
				return;
			}
			case 5: {
				Defend &D = *defend_;
				const std::pair<int, int> want[] = { { int(MonsterType::Gremlin), 2 }, { int(MonsterType::Gremlin), 6 }, { int(MonsterType::Gremlin), 15 },
					{ int(MonsterType::PumpkinHopper), 50 }, { int(MonsterType::Mummy), 50 }, { int(MonsterType::Spider), 50 } };
				bool all = true;
				for (size_t i = 0; i < T.subjects.size(); ++i) {
					all = all && T.subjects[i] && T.subjects[i]->siege_reached_at() >= 0.0f && T.hall_dmg.count(want[i]);
				}
				if (!all && T.wave_t < 260.0f) {
					return;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				for (size_t i = 0; i < T.subjects.size(); ++i) {
					Monster *m = T.subjects[i];
					const String who = m ? (m->is_boss() ? String(boss_stats(m->boss()).name) : tier_name(m->tier()) + String(" Gremlin")) : String("?");
					const auto it = T.hall_dmg.find(want[i]);
					check(m && m->siege_reached_at() >= 0.0f && it != T.hall_dmg.end(),
							vformat("%s reached the hall (%.1f s after it appeared) and hit it for %d (%d hits)", who, m ? m->siege_reached_at() : -1.0f, want[i].second,
									it != T.hall_dmg.end() ? it->second : 0));
				}
				for (size_t i = 0; i < T.subjects.size(); ++i) {
					Monster *m = T.subjects[i];
					const int got = m ? kill(m) : -1;
					check(got == T.drop_want[i], vformat("%s pops into %d candy (want %d)", m ? (m->is_boss() ? String(boss_stats(m->boss()).name) : tier_name(m->tier()) + String(" Gremlin")) : String("?"), got,
														 T.drop_want[i]));
				}
				check(D.max_live <= DEFEND_MAX_ALIVE, vformat("never more than %d alive (%d)", DEFEND_MAX_ALIVE, D.max_live));
				// The pure numbers.
				check(defend_tier_hp(1.0f, MonsterTier::Normal, 2) == 1.0f && defend_tier_hp(1.0f, MonsterTier::Normal, 13) == 2.0f && defend_tier_hp(2.0f, MonsterTier::Normal, 8) == 3.0f &&
								defend_tier_hp(5.0f, MonsterTier::Big, 10) == std::floor(30.0f * std::pow(1.06f, 9.0f) + 1e-3f),
						vformat("HP grows 6%% a wave in whole fireballs (Gremlin 1 HP to wave 12, 2 from 13; Hopper 3 from wave 8; Big Mummy %.0f on wave 10)", defend_tier_hp(5.0f, MonsterTier::Big, 10)));
				check(tier_stats(MonsterTier::Normal).cost == 1 && tier_stats(MonsterTier::Big).cost == 5 && tier_stats(MonsterTier::Huge).cost == 15, "tier costs 1, 5, 15");
				check(defend_wave_boss(5) == DefendBoss::KingPumpkin && defend_wave_boss(10) == DefendBoss::WrappedOne && defend_wave_boss(15) == DefendBoss::Broodmother &&
								defend_wave_boss(20) == DefendBoss::KingPumpkin && defend_wave_boss(4) == DefendBoss::None && std::abs(defend_boss_hp(DefendBoss::KingPumpkin, 5) - 150.0f) < 0.01f &&
								std::abs(defend_boss_hp(DefendBoss::KingPumpkin, 20) - 240.0f) < 0.01f && std::abs(defend_boss_hp(DefendBoss::Broodmother, 45) - 750.0f * 1.6f * 1.6f) < 0.1f,
						vformat("bosses on 5, 10, 15 (and every fifth wave after), at half the table's HP (section 14, item 17), 1.6x each Endless cycle (King Pumpkin %.0f on 5, %.0f on 20)",
								defend_boss_hp(DefendBoss::KingPumpkin, 5), defend_boss_hp(DefendBoss::KingPumpkin, 20)));
				finish();
				return;
			}
		}
		return;
	}

	if (T.name == "roles") {
		if (T.phase >= 1) {
			T.wave_t += dt;
		}
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				park_kid();
				D.invulnerable = true;
				const int ns = int(D.spawns.size()), na = Math::max(1, int(D.avenues.size()));
				const auto spawn = [&](int i) { return D.spawns[size_t(i % ns)]; };
				// Stand-ins for the defenses (the merge fills these): a turret 4 m down the road from spawn 2, and a trap
				// tile a Spider meets 6 m into its march.
				Vector3 ahead = D.flow.next(spawn(2), D.hall) - spawn(2);
				ahead.y = 0.0f;
				T.turret = spawn(2) + (ahead.length() > 0.1f ? ahead.normalized() : D.fwd) * 4.0f + Vector3(0, 1.0f, 0);
				D.siege.find_turret = [this](const Monster &m, const Vector3 &pos, float range, Vector3 &out) {
					(void)m;
					if (!defend_test_ || Vector2(pos.x - defend_test_->turret.x, pos.z - defend_test_->turret.z).length() > range) {
						return false;
					}
					out = defend_test_->turret;
					return true;
				};
				D.siege.hit_turret = [this](const Monster &m, const Vector3 &at, MonsterRole role) {
					(void)m;
					(void)at;
					if (defend_test_) {
						defend_test_->role_hits[int(role) % 16]++;
					}
				};
				D.siege.leap_over = [this](const Monster &m, const Vector3 &pos, const Vector3 &dir, Vector3 &land) {
					if (!defend_test_ || &m != defend_test_->leaper || m.leaps() > 0 || defend_->flow.distance(pos) > defend_test_->leaper_d0 - 6.0f) {
						return false;
					}
					land = pos + dir * 3.5f;
					land.y = streamer_->ground(land.x, land.z);
					return true;
				};
				T.base_slimes = D.spawned_by[int(MonsterType::Slime)][int(MonsterTier::Normal)];
				T.healee = defend_spawn_monster(MonsterType::Mummy, MonsterTier::Normal, spawn(0));
				defend_spawn_monster(MonsterType::Toadstool, MonsterTier::Normal, spawn(0) + Vector3(1.2f, 0, 0.6f));
				T.scarecrow = defend_spawn_monster(MonsterType::Scarecrow, MonsterTier::Normal, spawn(0) + Vector3(-1.5f, 0, -1.0f));
				T.probe = defend_spawn_monster(MonsterType::Slime, MonsterTier::Big, spawn(1));
				for (MonsterType t : { MonsterType::Skeleton, MonsterType::Mummy, MonsterType::Slime }) {
					defend_spawn_monster(t, MonsterTier::Normal, spawn(2) + Vector3(float(int(t) % 3) - 1.0f, 0, 0));
				}
				T.leaper = defend_spawn_monster(MonsterType::Spider, MonsterTier::Normal, spawn(3));
				T.leaper_d0 = T.leaper ? D.flow.distance(T.leaper->get_global_position()) : 0.0f;
				T.base_spiders = D.spawned_by[int(MonsterType::Spider)][int(MonsterTier::Normal)];
				defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Boss, D.avenues[0].front(), DefendBoss::KingPumpkin, 0);
				defend_spawn_monster(MonsterType::Mummy, MonsterTier::Boss, D.avenues[size_t(1 % na)].front(), DefendBoss::WrappedOne, 1 % na);
				defend_spawn_monster(MonsterType::Spider, MonsterTier::Boss, D.avenues[size_t(2 % na)].front(), DefendBoss::Broodmother, 2 % na);
				T.phase = 1;
				T.wait = 1.5f;
				return;
			}
			case 1: {
				Defend &D = *defend_;
				if (T.healee) {
					T.healee->take_hit(2.0f, T.healee->get_global_position() + Vector3(1.0f, 0, 0)); // 5 -> 3 HP
				}
				const int got = T.probe ? kill(T.probe) : -1;
				check(got == tier_stats(MonsterTier::Big).drop, vformat("a Big Slime pops into %d candy", got));
				T.probe = nullptr;
				(void)D;
				Engine::get_singleton()->set_time_scale(2.0);
				T.phase = 2;
				return;
			}
			case 2: {
				Defend &D = *defend_;
				if (T.scarecrow && T.scarecrow->target_alive() && T.scarecrow->review_state() == MonsterAnimState::Attack && T.scarecrow->siege_on_hall() &&
						flat_distance_xz(T.scarecrow->get_global_position(), D.hall) > 14.0f) {
					T.charge_seen = true; // (attacking with nothing near it: its charge down the road)
				}
				T.cap_seen = Math::max(T.cap_seen, D.live());
				const int slimes = D.spawned_by[int(MonsterType::Slime)][int(MonsterTier::Normal)] - T.base_slimes - 1; // (less the turret Slime)
				const int brood = D.spawned_by[int(MonsterType::Spider)][int(MonsterTier::Normal)] - T.base_spiders;
				const bool healed = T.healee && T.healee->hp() > 3.0f + 1e-3f;
				const bool roles = T.role_hits[int(MonsterRole::Sniper)] > 0 && T.role_hits[int(MonsterRole::Tank)] > 0 && T.role_hits[int(MonsterRole::Gummer)] > 0;
				const bool all = healed && D.heals > 0 && slimes == 2 && D.splits == 1 && D.broods > 0 && brood >= BOSS_BROOD_PACK && D.stomps > 0 && D.wraps > 0 && D.tramples > 0 && roles &&
						T.leaper && T.leaper->leaps() > 0 && T.charge_seen;
				if (!all && T.wave_t < 45.0f) {
					return;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				check(healed && D.heals > 0, vformat("a Toadstool's puff heals a hurt Mummy (%.1f HP of %.0f; %d heals)", T.healee ? T.healee->hp() : -1.0f, T.healee ? T.healee->max_hp() : -1.0f, D.heals));
				check(slimes == 2 && D.splits == 1, vformat("the Big Slime split into two Normal Slimes (%d)", slimes));
				check(D.broods > 0 && brood >= BOSS_BROOD_PACK, vformat("the Broodmother dropped a pack (%d packs, %d spiderlings)", D.broods, brood));
				check(D.stomps > 0, vformat("King Pumpkin's landings ring out (%d; on_boss_shockwave)", D.stomps));
				check(D.wraps > 0, vformat("The Wrapped One wraps every %.0f s (%d; on_wrap_turrets)", BOSS_WRAP_EVERY, D.wraps));
				check(D.tramples > 0, vformat("bosses trample what is underfoot (%d calls; on_boss_trample)", D.tramples));
				check(T.charge_seen, "a Scarecrow charges down the road on its march");
				check(roles, vformat("with a stand-in turret: Rattlebones %d, Mummy %d, Slime %d role hits (find_turret / hit_turret)", T.role_hits[int(MonsterRole::Sniper)],
									 T.role_hits[int(MonsterRole::Tank)], T.role_hits[int(MonsterRole::Gummer)]));
				check(T.leaper && T.leaper->leaps() > 0, vformat("with a stand-in trap: the Spider leaps it (%d; leap_over)", T.leaper ? T.leaper->leaps() : 0));
				check(role_info(MonsterType::Ghost).ignores_barricades && role_info(MonsterType::Ghost).ignores_hedges && role_info(MonsterType::Bat).ignores_traps &&
								role_info(MonsterType::Spider).can_leap && role_info(MonsterType::PumpkinHopper).hops_barricades && role_info(MonsterType::Gremlin).slips_turrets,
						"role flags: Ghost drifts through barricades and hedges, Bat ignores traps, Spider can leap, Hopper hops barricades, Gremlin slips turrets");
				check(T.cap_seen <= DEFEND_MAX_ALIVE, vformat("never more than %d alive (%d)", DEFEND_MAX_ALIVE, T.cap_seen));
				finish();
				return;
			}
		}
		return;
	}

	if (T.name == "night") {
		Defend *Dp = defend_;
		const uint64_t now = Time::get_singleton()->get_ticks_usec();
		const double frame_ms = T.last_us ? double(now - T.last_us) / 1000.0 : 0.0;
		T.last_us = now;
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				// The plans first (pure): waves 1 to 30.
				Defend &D = *Dp;
				bool caps = true, bosses = true, budget = true;
				String odd;
				for (int w = 1; w <= 30; ++w) {
					const DefendWavePlan p = defend_plan_wave(w, int(D.spawns.size()), D.seed, int(D.avenues.size()));
					const bool boss_wave = w % 5 == 0;
					caps = caps && p.peak <= DEFEND_PLAN_ALIVE;
					bosses = bosses && (boss_wave ? p.boss == defend_wave_boss(w) && p.by_tier[3] == 1 : p.boss == DefendBoss::None && p.by_tier[3] == 0);
					const int b = int(std::floor(defend_wave_budget(w)));
					int spent = 0;
					for (const DefendGroup &g : p.groups) {
						for (size_t k = 0; k < g.members.size(); ++k) {
							spent += g.tier(k) == MonsterTier::Boss ? 0 : tier_stats(g.tier(k)).cost;
						}
					}
					budget = budget && spent == (boss_wave ? b / 2 : b);
					if ((w < 4 && p.by_tier[1] > 0) || (w < 8 && p.by_tier[2] > 0)) {
						odd += vformat(" w%d has a tier above its largest;", w);
					}
					if (w <= 16) {
						UtilityFunctions::print(vformat("DEFEND_PLAN %2d  budget %3d  bodies %3d  Normal %3d Big %2d Huge %2d Boss %d  peak %2d  upgrades %2d%s%s  \"%s\"", w, b, p.monsters, p.by_tier[0],
								p.by_tier[1], p.by_tier[2], p.by_tier[3], p.peak, p.upgrades, p.rush ? "  rush" : "", p.double_groups ? "  double" : "", String(defend_wave_summary(p).c_str())));
					}
				}
				const DefendWavePlan w4 = defend_plan_wave(4, int(D.spawns.size()), D.seed), w8 = defend_plan_wave(8, int(D.spawns.size()), D.seed);
				check(caps, vformat("every plan of waves 1 to 30 expects at most %d alive at once", DEFEND_PLAN_ALIVE));
				check(bosses, "a boss on every fifth wave (King Pumpkin, The Wrapped One, The Broodmother, round again), none between");
				check(budget, "every plan spends its budget exactly (a boss wave: half of it on escorts)");
				check(odd.is_empty() && w4.by_tier[1] == 1 && w4.by_tier[2] == 0 && w8.by_tier[2] == 1, vformat("largest tiers: one Big on wave 4, one Huge on wave 8, nothing bigger before%s", odd));
				check(defend_wave_rush(12) && !defend_wave_rush(11) && defend_wave_double(14) && !defend_wave_double(13), "wave 12 rushes, wave 14 sends double groups");
				// Then the frame cost: none alive, then 40.
				D.invulnerable = true;
				park_kid();
				T.phase = 1;
				T.wave_t = 0.0f;
				return;
			}
			case 1:
			case 3: { // (1: none alive; 3: forty) sample the monitors for 4 s
				Defend &D = *Dp;
				T.wave_t += dt;
				if (T.wave_t < 1.0f) {
					return; // (settle)
				}
				Performance *perf = Performance::get_singleton();
				const double proc = perf->get_monitor(Performance::TIME_PROCESS) * 1000.0, phys = perf->get_monitor(Performance::TIME_PHYSICS_PROCESS) * 1000.0;
				if (T.phase == 1) {
					T.idle_proc += proc;
					T.idle_phys += phys;
					T.idle_frame += frame_ms;
					T.idle_n++;
				} else {
					T.full_proc += proc;
					T.full_phys += phys;
					T.full_frame += frame_ms;
					T.full_n++;
					T.full_live = Math::max(T.full_live, D.live());
				}
				if (T.wave_t < 5.0f) {
					return;
				}
				if (T.phase == 1) {
					// Forty Normals of every kind from every spawn point.
					for (int k = 0; k < DEFEND_MAX_ALIVE + 4; ++k) {
						const Vector3 at = D.spawns[size_t(k) % D.spawns.size()] + Vector3(float(k / int(D.spawns.size()) % 4) * 1.6f - 2.4f, 0, float(k / int(D.spawns.size()) / 4) * 1.6f);
						defend_spawn_monster(MonsterType(k % int(MonsterType::Count)), MonsterTier::Normal, at);
					}
					T.phase = 3;
					T.wave_t = 0.0f;
					return;
				}
				const double ip = T.idle_proc / Math::max(1, T.idle_n), iy = T.idle_phys / Math::max(1, T.idle_n), ifr = T.idle_frame / Math::max(1, T.idle_n);
				const double fp = T.full_proc / Math::max(1, T.full_n), fy = T.full_phys / Math::max(1, T.full_n), ffr = T.full_frame / Math::max(1, T.full_n);
				UtilityFunctions::print(vformat("DEFEND_COST alive 0: process %.2f ms, physics tick %.2f ms, frame %.2f ms  |  alive %d: process %.2f ms, physics tick %.2f ms, frame %.2f ms  |  "
												"40 monsters add %.2f ms process + %.2f ms per physics tick (%.3f ms per monster per tick)",
						ip, iy, ifr, T.full_live, fp, fy, ffr, fp - ip, fy - iy, (fy - iy) / Math::max(1, T.full_live)));
				check(T.full_live == DEFEND_MAX_ALIVE, vformat("the alive cap holds: %d asked for, %d alive", DEFEND_MAX_ALIVE + 4, T.full_live));
				for (Monster *m : std::vector<Monster *>(D.alive)) {
					m->vanish();
				}
				T.phase = 4;
				return;
			}
			case 4: { // the night: waves 1 to 15 at 4x, the bot, the hall unbreakable
				Defend &D = *Dp;
				if (!D.alive.empty()) {
					return;
				}
				D.ignore_player = false;
				D.endless = true; // (phase 6: past wave 15 without stopping at the results)
				player_->teleport(D.kid + Vector3(0, 0.4f, 0), D.kid_yaw);
				player_->set_bot(true);
				D.max_live = 0;
				Engine::get_singleton()->set_time_scale(4.0);
				T.phase = 5;
				return;
			}
			case 5: {
				Defend &D = *Dp;
				T.cap_seen = Math::max(T.cap_seen, D.live());
				if (D.phase == Defend::SETUP) {
					if (D.wave > 15) {
						player_->set_bot(false);
						Engine::get_singleton()->set_time_scale(1.0);
						check(T.waves_done == 15, vformat("waves 1 to 15 all cleared (%d)", T.waves_done));
						check(T.dirty_clears == 0, vformat("each wave cleared with nothing alive and no split still to come (%d did not)", T.dirty_clears));
						bool right = true;
						String seen;
						for (int w = 1; w <= 15; ++w) {
							right = right && T.boss_on[w] == defend_wave_boss(w);
							if (T.boss_on[w] != DefendBoss::None) {
								seen += vformat(" %d: %s;", w, boss_stats(T.boss_on[w]).name);
							}
						}
						check(right, "bosses on waves 5, 10 and 15 only, the right ones:" + seen);
						check(T.cap_seen <= DEFEND_MAX_ALIVE && D.max_live <= DEFEND_MAX_ALIVE, vformat("never more than %d alive (most %d)", DEFEND_MAX_ALIVE, Math::max(T.cap_seen, D.max_live)));
						check(T.stuck == 0, vformat("no monster stuck on the way (%d cleared away after 6 minutes)", T.stuck));
						check(D.candy_dropped > 0, vformat("candy dropped over the night: %d", D.candy_dropped));
						finish();
						return;
					}
					defend_start_wave(true); // (skip the setup: the flag's path was checked by siege)
					T.wave_t = 0.0f;
					T.last_wave = D.wave;
					return;
				}
				if (D.phase == Defend::WAVE) {
					T.wave_t += dt;
					defend_test_bot(dt);
					if (D.boss_spawned != DefendBoss::None) {
						T.boss_on[Math::clamp(D.wave, 0, 63)] = D.boss_spawned;
					}
					// A stand-in for the defenses: whatever reaches the hall takes 1 + 10% of its HP every half second.
					T.zap_t -= dt;
					if (T.zap_t <= 0.0f) {
						T.zap_t = 0.5f;
						for (Monster *m : std::vector<Monster *>(D.alive)) {
							if (m->target_alive() && m->siege_reached_at() >= 0.0f) {
								m->take_hit(1.0f + 0.1f * m->max_hp(), D.hall);
							}
						}
					}
					if (T.wave_t > 360.0f) {
						// (never seen, one hopes) whatever is left is stuck somewhere: say where, and clear it away
						for (Monster *m : std::vector<Monster *>(D.alive)) {
							if (m->target_alive()) {
								const Vector3 p = m->get_global_position();
								UtilityFunctions::print(vformat("DEFEND_TEST stuck: %s %s at (%.1f, %.2f, %.1f) (ground %.2f), %.0f m from the hall by the field; state %d, floor %d, wall %d, vel (%.2f, %.2f, %.2f)",
										tier_name(m->tier()), String(monster_name(m->type())), p.x, p.y, p.z, streamer_->ground(p.x, p.z), D.flow.distance(p), int(m->review_state()),
										m->is_on_floor() ? 1 : 0, m->is_on_wall() ? 1 : 0, m->get_velocity().x, m->get_velocity().y, m->get_velocity().z));
								T.stuck++;
								m->take_hit(1e6f, D.hall);
							}
						}
						T.wave_t = 0.0f;
					}
					return;
				}
				if (D.phase == Defend::CLEAR && T.last_wave == D.wave && T.waves_done < D.wave) {
					T.waves_done = D.wave;
					T.dirty_clears += D.live() == 0 && D.pending.empty() ? 0 : 1; // (cleared means nothing left, nothing still to come)
				}
				if (D.phase == Defend::LOST) {
					check(false, "the hall cannot fall in this check");
					finish();
				}
				return;
			}
		}
		return;
	}

	if (T.name == "march") {
		// Every spawn point's route walked by packs: round 1, five Hoppers and five Slimes from each (the hopping
		// kinds); round 2, one of every kind from each, Normal and Big by turns. All must reach the hall (unseen,
		// the hall unbreakable, arrivals popped), or the ones that did not are printed with what they were doing.
		if (T.phase >= 1) {
			T.wave_t += dt;
		}
		switch (T.phase) {
			case 0:
			case 2: {
				if (T.phase == 0 && !arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				if (!D.alive.empty()) {
					return;
				}
				if (T.phase == 0) {
					park_kid();
					D.invulnerable = true;
				}
				T.subjects.clear();
				const int ns = int(D.spawns.size());
				for (int s = 0; s < ns; ++s) {
					for (int k = 0; k < 10; ++k) {
						const MonsterType type = T.phase == 0 ? (k < 5 ? MonsterType::PumpkinHopper : MonsterType::Slime) : MonsterType(k);
						const MonsterTier tier = T.phase == 2 && (k + s) % 2 == 1 ? MonsterTier::Big : MonsterTier::Normal;
						const float a = float(k) * 2.4f, r = k == 0 ? 0.0f : 1.4f * tier_stats(tier).scale;
						if (Monster *m = defend_spawn_monster(type, tier, D.spawns[size_t(s)] + Vector3(std::cos(a) * r, 0, std::sin(a) * r))) {
							T.subjects.push_back(m);
						}
					}
				}
				T.travel.clear();
				Engine::get_singleton()->set_time_scale(4.0);
				T.phase++;
				T.wave_t = 0.0f;
				return;
			}
			case 1:
			case 3: {
				Defend &D = *defend_;
				for (Monster *m : std::vector<Monster *>(D.alive)) {
					if (m->target_alive() && m->siege_reached_at() >= 0.0f) {
						T.travel[m] = m->siege_reached_at();
						m->take_hit(1e6f, D.hall);
					}
				}
				if (D.live() > 0 && T.wave_t < 160.0f) {
					return;
				}
				int left = 0;
				for (Monster *m : std::vector<Monster *>(D.alive)) {
					if (!m->target_alive()) {
						continue;
					}
					left++;
					const Vector3 p = m->get_global_position();
					UtilityFunctions::print(vformat("DEFEND_TEST not there: %s %s at (%.1f, %.2f, %.1f) (ground %.2f), %.0f m by the field; state %d, floor %d, wall %d, vel (%.2f, %.2f, %.2f)",
							tier_name(m->tier()), String(monster_name(m->type())), p.x, p.y, p.z, streamer_->ground(p.x, p.z), D.flow.distance(p), int(m->review_state()), m->is_on_floor() ? 1 : 0,
							m->is_on_wall() ? 1 : 0, m->get_velocity().x, m->get_velocity().y, m->get_velocity().z));
					m->vanish();
				}
				float slow = 0.0f;
				for (const auto &kv : T.travel) {
					slow = Math::max(slow, kv.second);
				}
				check(left == 0, vformat("round %d: %d of %d reached the hall from %d spawn points (slowest %.0f s)", T.phase == 1 ? 1 : 2, int(T.travel.size()), int(T.subjects.size()),
										 int(D.spawns.size()), slow));
				if (T.phase == 3) {
					Engine::get_singleton()->set_time_scale(1.0);
					finish();
					return;
				}
				T.phase = 2;
				return;
			}
		}
		return;
	}

	if (T.name == "lineup") {
		T.wave_t += dt;
		Defend *Dp = defend_;
		const auto snap = [&](const String &name) {
			if (T.shots.is_empty()) {
				return;
			}
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			if (img.is_valid()) {
				img->save_png(T.shots.path_join(name + String(".png")));
				UtilityFunctions::print("DEFEND_TEST shot ", T.shots.path_join(name + String(".png")));
			}
		};
		// The camera down the road from the walkers (the street is open that way; its sides are shopfronts), a
		// little to one side and up, looking back at a point `h` up over `at` (the walkers' midpoint).
		const auto frame = [&](float dist, float h, float upstream) {
			Defend &D = *Dp;
			Vector3 back = D.avenues[0].front() - T.focus;
			back.y = 0.0f;
			back = back.normalized();
			const Vector3 at = T.focus + back * upstream;
			const Vector3 look = at + Vector3(0, h, 0);
			const Vector3 eye = at - back * dist + T.side * (dist * 0.3f) + Vector3(0, h + dist * 0.28f, 0);
			camera_->set_cinematic(true);
			camera_->set_cinematic_cutout(true);
			camera_->set_cinematic_pose(Transform3D(Basis(), eye).looking_at(look, Vector3(0, 1, 0)), 50.0f);
		};
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 40.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *Dp;
				const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
				for (int64_t i = 0; i < args.size(); ++i) {
					if (args[i].begins_with("--defend-shots=")) {
						T.shots = args[i].substr(15);
					}
				}
				D.invulnerable = true;
				D.ignore_player = true;
				// Wave 5's setup: the boss beacon and the "Next:" line (from the kid at the flag).
				D.wave = 5;
				defend_preview();
				defend_hud(true);
				// The focus: 30 m down avenue 0 from the hall, and its side.
				const std::vector<Vector3> &av = D.avenues[0];
				size_t fi = 0;
				for (size_t k = 0; k < av.size(); ++k) {
					if (D.flow.distance(av[k]) > 26.0f) {
						fi = k;
					}
				}
				T.focus = av[fi];
				Vector3 along = av[Math::min(fi + 1, av.size() - 1)] - av[fi];
				along.y = 0.0f;
				along = along.length() > 0.1f ? along.normalized() : D.fwd;
				T.side = Vector3(-along.z, 0, along.x);
				T.phase = 1;
				T.wave_t = 0.0f;
				return;
			}
			case 1: { // the preview: looking from behind the kid at the hall out to the boss beacon
				Defend &D = *Dp;
				if (T.wave_t < 2.0f) {
					const Vector3 at = D.flag + D.fwd * 1.6f;
					player_->teleport(Vector3(at.x, streamer_->ground(at.x, at.z) + 0.2f, at.z), D.kid_yaw);
					return;
				}
				const Vector3 beacon = D.avenues[size_t(Math::max(0, D.next.boss_avenue)) % D.avenues.size()].front();
				Vector3 to = beacon - D.hall;
				to.y = 0.0f;
				to = to.normalized();
				const Vector3 eye = D.hall - to * 9.0f + Vector3(0, 9.0f, 0);
				camera_->set_cinematic(true);
				camera_->set_cinematic_pose(Transform3D(Basis(), eye).looking_at(beacon + Vector3(0, 8.0f, 0), Vector3(0, 1, 0)), 60.0f);
				if (T.wave_t > 3.0f) {
					snap("preview");
					defend_preview_clear();
					T.phase = 2;
					T.wave_t = 0.0f;
				}
				return;
			}
			case 2: { // a Normal, a Big and a Huge walking together, the kid beside the road
				Defend &D = *Dp;
				const std::vector<Vector3> &av = D.avenues[0];
				Vector3 start = T.focus;
				for (size_t k = 0; k + 1 < av.size(); ++k) {
					if (av[k + 1].distance_to(T.focus) < 0.5f) {
						start = av[k];
					}
				}
				Vector3 back = start - T.focus;
				back.y = 0.0f;
				back = back.length() > 0.1f ? back.normalized() : -T.side.cross(Vector3(0, 1, 0));
				const Vector3 p0 = T.focus + back * 9.0f;
				T.subjects.clear();
				T.subjects.push_back(defend_spawn_monster(MonsterType::Mummy, MonsterTier::Big, p0 + T.side * 1.6f));
				T.subjects.push_back(defend_spawn_monster(MonsterType::Scarecrow, MonsterTier::Huge, p0 - T.side * 2.0f - back * 1.0f));
				T.subjects.push_back(defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, p0 + T.side * 0.2f + back * 2.0f));
				T.subjects.push_back(defend_spawn_monster(MonsterType::Skeleton, MonsterTier::Big, p0 - T.side * 0.4f - back * 3.5f));
				const Vector3 kid = T.focus + T.side * 3.4f - back * 1.0f;
				const Vector3 look = p0 - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.2f, kid.z), std::atan2(look.x, look.z));
				T.phase = 3;
				T.wave_t = 0.0f;
				return;
			}
			case 3:
				frame(12.0f, 1.8f, 6.0f);
				if (T.shot == 0 && T.wave_t > 3.2f) {
					snap("tiers_a");
					T.shot = 1;
				} else if (T.shot == 1 && T.wave_t > 5.0f) {
					// a hit on the Big Mummy so its bar shows a chunk
					if (T.subjects[0]) {
						T.subjects[0]->take_hit(9.0f, T.subjects[0]->get_global_position() + T.side);
					}
					T.shot = 2;
				} else if (T.shot == 2 && T.wave_t > 5.4f) {
					snap("tiers_b");
					T.shot = 3;
				} else if (T.shot == 3 && T.wave_t > 6.4f) {
					snap("tiers_c");
					for (Monster *m : std::vector<Monster *>(Dp->alive)) {
						m->vanish();
					}
					T.shot = 0;
					T.phase = 4;
					T.wave_t = 0.0f;
				}
				return;
			case 4:
			case 6:
			case 8: { // each boss in turn, walking its avenue past the camera
				Defend &D = *Dp;
				if (!D.alive.empty()) {
					return;
				}
				const DefendBoss b = T.phase == 4 ? DefendBoss::KingPumpkin : T.phase == 6 ? DefendBoss::WrappedOne : DefendBoss::Broodmother;
				Vector3 back = D.avenues[0].front() - T.focus;
				back.y = 0.0f;
				back = back.normalized();
				const Vector3 p0 = T.focus + back * 8.0f;
				Monster *m = defend_spawn_monster(boss_stats(b).type, MonsterTier::Boss, p0, b, 0);
				T.subjects.assign(1, m);
				const Vector3 kid = T.focus + T.side * 5.5f - back * 2.0f;
				const Vector3 look = p0 - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.2f, kid.z), std::atan2(look.x, look.z));
				defend_hud(true);
				T.phase++;
				T.wave_t = 0.0f;
				T.shot = 0;
				return;
			}
			case 5:
			case 7:
			case 9: {
				frame(19.0f, 3.2f, T.phase == 9 ? 0.5f : T.phase == 7 ? 6.0f : 5.0f);
				const String n = T.phase == 5 ? "king_pumpkin" : T.phase == 7 ? "wrapped_one" : "broodmother";
				const float t1 = T.phase == 9 ? 10.6f : 3.0f, t2 = T.phase == 9 ? 12.0f : 4.4f;
				if (T.shot == 0 && T.wave_t > t1) {
					snap(n + String("_a"));
					T.shot = 1;
				} else if (T.shot == 1 && T.wave_t > t2) {
					snap(n + String("_b"));
					for (Monster *m : std::vector<Monster *>(Dp->alive)) {
						m->vanish();
					}
					T.phase++;
					T.wave_t = 0.0f;
					if (T.phase == 10) {
						finish();
					}
				}
				return;
			}
		}
		return;
	}

	// ---- crew and hooks (the integration): helpers and monsters on the real defenses.
	// A defense placed where the rules let it go (slid to a free spot), or forced there when they do not (a test's own
	// layout); its id (items move in the vector, ids do not).
	const auto put = [&](DefenseKind kind, const Vector3 &want, float yaw) {
		Vector3 at;
		String why;
		bool slid = false;
		if (!defend_validate(int(kind), want, yaw, true, at, why, slid)) {
			at = want;
			at.y = defend_surface(want.x, want.z, want.y);
		}
		DefendKitItem k;
		k.kind = kind;
		k.tier = 1;
		k.spent = defense_def(kind).cost;
		DefendItem *it = defend_place(k, at, yaw);
		return it ? it->id : -1;
	};
	// The nearest open walk-grid spot to p (on the ground).
	const auto open_crew_spot = [&](Vector3 p) {
		Defend &D = *defend_;
		for (int r = 0; r < 14; ++r) {
			for (int k = 0; k < 16; ++k) {
				const float a = float(k) * float(Math_TAU) / 16.0f;
				Vector3 q = p + Vector3(std::cos(a), 0.0f, std::sin(a)) * (float(r) * 0.6f);
				int x, z;
				if (D.nav.cell_of(q, x, z) && !D.nav.blocked(x, z)) {
					q.y = streamer_->ground(q.x, q.z);
					return q;
				}
			}
		}
		return p;
	};
	const auto footprint_in = [&](const DefendItem &it, const Vector3 &p) {
		const Vector3 l = Basis(Vector3(0, 1, 0), it.yaw).inverse().xform(p - it.pos);
		return l;
	};
	if (T.name == "crew") {
		T.phase_t += dt;
		const auto next = [&](int phase, float wait = 0.0f) {
			T.phase = phase;
			T.phase_t = 0.0f;
			T.wait = wait;
		};
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				park_kid();
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 5000;
				// A Blaster and a Snap Trap out on the north lawn either side of the forecourt, a Goop Cauldron behind.
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const Vector3 fc = D.layout.door_pos + D.fwd * 4.2f;
				T.blaster_id = put(DefenseKind::Blaster, fc + D.fwd * 3.0f + right * 6.0f, 0.0f);
				T.trap_id = put(DefenseKind::SnapTrap, fc + D.fwd * 3.0f - right * 6.0f, 0.0f);
				T.goop_id = put(DefenseKind::Goop, fc + D.fwd * 3.0f - right * 12.0f, 0.0f);
				String why;
				check(T.blaster_id > 0 && T.trap_id > 0 && T.goop_id > 0 && D.hire("dragon_kid", &why), "a Blaster, a Snap Trap and a Goop Cauldron placed; the Dragon hired " + why);
				next(1);
				return;
			}
			case 1: { // out of the door, then crew between the two
				Defend &D = *defend_;
				if (D.helpers.empty() || (D.helpers[0].mode == DefendHelper::OUT && T.phase_t < 10.0f)) {
					return;
				}
				DefendItem *bl = D.item(T.blaster_id);
				DefendItem *tr = D.item(T.trap_id);
				const Vector3 mid = open_crew_spot(bl->pos.lerp(tr->pos, 0.5f) + D.fwd * 2.0f);
				D.helpers[0].node->place(mid, 0.0f);
				D.set_role(0, HELPER_CREW);
				// The trap sprung (as a monster's slam would leave it).
				tr->trap = DefendItem::SPRUNG;
				tr->trap_t = 0.0f;
				T.t0 = T.t;
				// A target for the Blaster, held where it stands 9 m out (well clear of the helper): the Blaster is the
				// turret with a monster in range, the one to man once the trap is done.
				T.dummy = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Huge, open_crew_spot(bl->pos + D.fwd * 9.0f));
				next(2);
				return;
			}
			case 2: { // it resets the trap
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(2.0f);
				}
				const DefendItem *tr = D.item(T.trap_id);
				if (tr->trap == DefendItem::SPRUNG && T.phase_t < 12.0f) {
					return;
				}
				check(tr->trap != DefendItem::SPRUNG && tr->resets == 1 && T.t - T.t0 <= 6.0f,
						vformat("a crew helper reset the sprung Snap Trap %.1f s after it sprang (within 6; 2 s of it the work)", T.t - T.t0));
				next(3);
				return;
			}
			case 3: { // ... then mans the Blaster
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(2.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				const DefendHelper &H = D.helpers[0];
				if (!(bl->crew == 0 && H.node->seated()) && T.phase_t < 15.0f) {
					return;
				}
				const float off = bl->model.seat ? H.node->get_global_position().distance_to(bl->model.seat->get_global_position()) : 99.0f;
				check(bl->crew == 0 && H.crew_on == bl->id && H.node->seated() && off < 0.05f,
						vformat("then it mans the Blaster: seated on its seat (%.2f m off) %.1f s later", off, T.phase_t));
				T.shots0 = bl->shots;
				T.cd_seen = -1.0f;
				next(4);
				return;
			}
			case 4: { // the boosted rate, over 4 s
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(2.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				if (bl->shots > T.shots0 && T.cd_seen < 0.0f) {
					T.cd_seen = bl->cd; // (right after a shot: the gap to the next)
				}
				if (T.phase_t < 4.0f) {
					return;
				}
				const float want = 1.0f / (blaster_stats(1).rate * MANNED_BOOST);
				const int shots = bl->shots - T.shots0;
				check(T.cd_seen > 0.0f && std::abs(T.cd_seen - want) < 0.02f && shots >= 9 && bl->crew_shots >= shots,
						vformat("manned by the helper it fires at x1.75: %.3f s between shots (want %.3f), %d shots in 4 s (6 unmanned)", T.cd_seen, want, shots));
				// Wrapped (as a Mummy's grab leaves it): the helper gets down and unwinds it.
				DefendItem *b = D.item(T.blaster_id);
				T.fixes0 = D.unjams;
				defend_wrap(*b, -1.0f);
				T.t0 = T.t;
				next(5);
				return;
			}
			case 5: {
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(2.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				if (bl->wrapped && T.phase_t < 15.0f) {
					return;
				}
				check(!bl->wrapped && D.unjams == T.fixes0 + 1 && bl->fixes == 1 && bl->wrap_node == nullptr,
						vformat("a wrapped Blaster (it stops firing) is unwound by the crew helper %.1f s later", T.t - T.t0));
				next(6);
				return;
			}
			case 6: { // and it goes back on
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(2.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				if (bl->crew != 0 && T.phase_t < 10.0f) {
					return;
				}
				check(bl->crew == 0 && D.helpers[0].node->seated(), "and is back on the seat after");
				if (T.dummy) {
					T.dummy->vanish(); // (nothing left to march on the helper while the kid tries X)
					T.dummy = nullptr;
				}
				// The kid's own fix: the helper sent off to collect, the Blaster wrapped again, the kid beside it.
				D.set_role(0, HELPER_COLLECT);
				DefendItem *b = D.item(T.blaster_id);
				defend_wrap(*b, -1.0f);
				defend_upgrade(T.blaster_id); // (a new model while wrapped: its bandages are fitted again)
				b = D.item(T.blaster_id);
				const Vector3 kid = open_crew_spot(b->pos - D.fwd * 1.7f);
				const Vector3 look = b->pos - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(look.x, look.z));
				camera_->snap();
				next(7, 0.6f);
				return;
			}
			case 7: {
				Defend &D = *defend_;
				const String prompt = D.prompt ? D.prompt->get_text() : String();
				const DefendItem *wb = D.item(T.blaster_id);
				check(wb && wb->tier == 2 && wb->wrapped && wb->wrap_node != nullptr, "upgraded while wrapped, it is still wrapped, its bandages on the new model");
				check(D.highlight == Defend::HL_UNJAM && D.hl_item == T.blaster_id && prompt.contains("Fix turret"),
						vformat("by the wrapped Blaster it is highlighted to fix (%d; \"%s\")", D.highlight, prompt));
				press_key(KEY_E, true);
				T.frames_mark = T.frames;
				next(8);
				return;
			}
			case 8:
				if (T.frames - T.frames_mark < 5) {
					return;
				}
				press_key(KEY_E, false);
				next(9, 0.3f);
				return;
			case 9: {
				Defend &D = *defend_;
				const DefendItem *bl = D.item(T.blaster_id);
				check(!bl->wrapped && bl->wrap_node == nullptr && !player_->is_spinning() && D.manning < 0, "a tap of X fixes it at once, the bandages gone (the kid does not spin, nor sit down)");
				// A follower beside the kid: X on the Goop Cauldron sends it there.
				D.set_role(0, HELPER_FOLLOW);
				const DefendItem *gp = D.item(T.goop_id);
				const Vector3 kid = open_crew_spot(gp->pos - D.fwd * 1.7f);
				const Vector3 look = gp->pos - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(look.x, look.z));
				camera_->snap();
				next(10, 3.0f); // (the follower catches up)
				return;
			}
			case 10: {
				Defend &D = *defend_;
				check(D.highlight == Defend::HL_TURRET && D.hl_item == T.goop_id && D.hl_sender == 0,
						vformat("facing the Goop Cauldron with the Dragon following, X would send it (%d, sender %d)", D.highlight, D.hl_sender));
				press_key(KEY_E, true);
				T.frames_mark = T.frames;
				next(11);
				return;
			}
			case 11:
				if (T.frames - T.frames_mark < 5) {
					return;
				}
				press_key(KEY_E, false);
				next(12);
				return;
			case 12: {
				Defend &D = *defend_;
				const DefendItem *gp = D.item(T.goop_id);
				if (gp->crew != 0 && T.phase_t < 10.0f) {
					return;
				}
				check(gp->crew == 0 && D.helpers[0].role == HELPER_CREW && D.manning < 0 && D.helpers[0].node->seated(),
						vformat("the follower runs to it and mans it (%.1f s), the kid stays on foot", T.phase_t));
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "hooks") {
		T.phase_t += dt;
		const auto next = [&](int phase, float wait = 0.0f) {
			T.phase = phase;
			T.phase_t = 0.0f;
			T.wait = wait;
		};
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				park_kid();
				D.invulnerable = true;
				// King Pumpkin's avenue (north): a Snap Trap 4 m to the side of it, between the crescent and the gate.
				const std::vector<Vector3> &av = D.avenues[0];
				const Vector3 a = av[2], b = av[3];
				Vector3 along = b - a;
				along.y = 0.0f;
				along = along.normalized();
				const Vector3 side(along.z, 0.0f, -along.x);
				T.trap_id = put(DefenseKind::SnapTrap, a.lerp(b, 0.5f) + side * 4.0f, std::atan2(along.x, along.z));
				T.barricade_id = put(DefenseKind::Barricade, a.lerp(b, 0.25f), std::atan2(along.x, along.z)); // (across its way: trampled)
				T.subjects.clear();
				T.subjects.push_back(defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Boss, av.front(), DefendBoss::KingPumpkin, 0));
				check(D.hedge_body != nullptr && !D.hedge_cells.empty(), vformat("the hedges are one shot-through body, %d walk-grid cells a Ghost's field opens", int(D.hedge_cells.size())));
				Engine::get_singleton()->set_time_scale(3.0);
				next(1);
				return;
			}
			case 1: {
				Defend &D = *defend_;
				const DefendItem *tr = D.item(T.trap_id);
				Monster *kp = T.subjects.empty() ? nullptr : T.subjects[0];
				const bool on = kp && tr && std::abs(footprint_in(*tr, kp->get_global_position()).x) < TRAP_HALF && std::abs(footprint_in(*tr, kp->get_global_position()).z) < TRAP_HALF;
				if (on) {
					T.spun = true; // (it stood on the trap: then the spring proves nothing)
				}
				if ((!tr || tr->springs == 0 || D.flattened == 0) && T.phase_t < 120.0f) {
					return;
				}
				check(D.flattened > 0 && D.item(T.barricade_id) == nullptr, vformat("King Pumpkin flattened the Hay Barricade across its avenue (%d flattened)", D.flattened));
				check(tr && tr->springs > 0 && D.shock_springs > 0 && !T.spun,
						vformat("a King Pumpkin landing sprang a Snap Trap 4 m off its avenue (the ring; %d springs, it never stood on it; %.0f s)", D.shock_springs, T.phase_t));
				if (kp) {
					kp->vanish();
				}
				// A Big Mummy 5 m from a Blaster on the west lawn.
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				T.blaster_id = put(DefenseKind::Blaster, D.hall - right * 15.0f + D.fwd * 8.0f, 0.0f);
				const DefendItem *bl = D.item(T.blaster_id);
				T.mummy = defend_spawn_monster(MonsterType::Mummy, MonsterTier::Big, open_crew_spot(bl->pos - right * 5.0f));
				Engine::get_singleton()->set_time_scale(1.0);
				next(2);
				return;
			}
			case 2: {
				Defend &D = *defend_;
				const DefendItem *bl = D.item(T.blaster_id);
				if (!bl->wrapped && T.phase_t < 40.0f) {
					return;
				}
				check(bl->wrapped && bl->wraps > 0 && bl->wrap_t < 0.0f && T.mummy && T.mummy->turret_hits() > 0,
						vformat("a Mummy went for the Blaster and wrapped it (until fixed; %.1f s)", T.phase_t));
				if (T.mummy) {
					T.mummy->vanish();
				}
				// A Spider's way from a spawn point: a Snap Trap across it 9 m along.
				const int s = 4 % int(D.spawns.size());
				const std::vector<Vector3> walk = flow_walk_points(D.flow, D.spawns[size_t(s)], D.hall);
				const size_t k = Math::min(walk.size() - 1, size_t(15));
				Vector3 dir = walk[Math::min(walk.size() - 1, k + 2)] - walk[k - 2];
				dir.y = 0.0f;
				T.trap_id = put(DefenseKind::SnapTrap, walk[k], std::atan2(dir.x, dir.z));
				T.trap_d0 = D.flow.distance(D.item(T.trap_id)->pos);
				T.spider = defend_spawn_monster(MonsterType::Spider, MonsterTier::Normal, D.spawns[size_t(s)]);
				next(3);
				return;
			}
			case 3: {
				Defend &D = *defend_;
				const DefendItem *tr = D.item(T.trap_id);
				const bool past = T.spider && T.spider->target_alive() && D.flow.distance(T.spider->get_global_position()) < T.trap_d0 - 3.0f;
				if (!past && tr->springs == 0 && T.phase_t < 40.0f) {
					return;
				}
				check(past && T.spider->leaps() > 0 && tr->springs == 0,
						vformat("a Spider leapt the Snap Trap on its way (%d leaps; the trap sprang %d times; %.1f s)", T.spider ? T.spider->leaps() : -1, tr->springs, T.phase_t));
				if (T.spider) {
					T.spider->vanish();
				}
				// A Ghost's way (its own field, through the hedges): a Hay Barricade straight across it 10 m along.
				const int s = 7 % int(D.spawns.size());
				const std::vector<Vector3> walk = flow_walk_points(D.ghost_flow, D.spawns[size_t(s)], D.hall);
				const size_t k = Math::min(walk.size() - 3, size_t(17));
				Vector3 dir = walk[k + 2] - walk[k - 2];
				dir.y = 0.0f;
				T.barricade_id = put(DefenseKind::Barricade, walk[k], std::atan2(dir.x, dir.z));
				T.hits0 = D.barricade_hits;
				T.ghost = defend_spawn_monster(MonsterType::Ghost, MonsterTier::Normal, D.spawns[size_t(s)]);
				T.ghost_before = T.ghost_after = T.ghost_through = false;
				next(4);
				return;
			}
			case 4: {
				Defend &D = *defend_;
				const DefendItem *bc = D.item(T.barricade_id);
				if (bc && T.ghost && T.ghost->target_alive()) {
					const Vector3 l = footprint_in(*bc, T.ghost->get_global_position());
					if (l.z < -1.0f) {
						T.ghost_before = true;
					}
					if (T.ghost_before && l.z > 1.0f) {
						T.ghost_after = true;
					}
					if (std::abs(l.z) < BARRICADE_HALF_Z && std::abs(l.x) < BARRICADE_HALF_X) {
						T.ghost_through = true; // (inside its box: through it, not round it)
					}
				}
				if (!T.ghost_after && T.phase_t < 40.0f) {
					return;
				}
				check(T.ghost_after && T.ghost_through && D.barricade_hits == T.hits0 && bc && bc->hp == bc->hp_max,
						vformat("a Ghost walked straight through a Hay Barricade across its way (through it %s, %d hits on it; %.1f s)", T.ghost_through ? "yes" : "no", D.barricade_hits - T.hits0, T.phase_t));
				finish();
				return;
			}
		}
		return;
	}

	if (T.name == "integshots") {
		// Not a check: the integration's capture batch (a windowed run through tools/godot_bg.ps1,
		// --shots-dir=<dir>): The Wrapped One down the north avenue past a Blaster, a Snap Trap, a Goop Cauldron and a
		// barricade (before and after its wrap pulse), and a crew helper on a Blaster's seat, the kid pinned beside.
		T.phase_t += dt;
		const auto shoot = [&](const char *name) {
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			const String path = T.shots_dir.path_join(name);
			check(img.is_valid() && img->save_png(path) == OK, String("saved ") + path);
		};
		const auto pose = [&](const Vector3 &from, const Vector3 &at, float fov) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis::looking_at((at - from).normalized(), Vector3(0, 1, 0)), from), fov);
		};
		const auto pin_kid = [&](const Vector3 &at, const Vector3 &look) {
			const Vector3 k = open_crew_spot(at);
			const Vector3 d = look - k;
			player_->teleport(Vector3(k.x, streamer_->ground(k.x, k.z) + 0.3f, k.z), std::atan2(d.x, d.z));
			player_->set_input_enabled(false);
		};
		Defend *Dp = defend_;
		const std::vector<Vector3> *av = Dp && !Dp->avenues.empty() ? &Dp->avenues[0] : nullptr;
		const auto along = [&]() {
			Vector3 a = (*av)[3] - (*av)[2];
			a.y = 0.0f;
			return a.normalized();
		};
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 40.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
				for (int64_t i = 0; i < args.size(); ++i) {
					if (args[i].begins_with("--shots-dir=")) {
						T.shots_dir = args[i].substr(12);
					}
				}
				Defend &D = *defend_;
				D.ignore_player = true;
				D.invulnerable = true;
				wallet_ = 5000;
				const Vector3 a = (*av)[2], b = (*av)[3], dir = along(), side(dir.z, 0.0f, -dir.x);
				const float yaw = std::atan2(dir.x, dir.z);
				T.blaster_id = put(DefenseKind::Blaster, a.lerp(b, 0.55f) + side * 4.5f, yaw + float(Math_PI));
				T.trap_id = put(DefenseKind::SnapTrap, a.lerp(b, 0.7f) - side * 3.2f, yaw);
				T.goop_id = put(DefenseKind::Goop, a.lerp(b, 0.75f) + side * 5.0f, yaw + float(Math_PI));
				T.barricade_id = put(DefenseKind::Barricade, a.lerp(b, 0.85f) - side * 3.5f, yaw + 0.3f);
				// The boss, starting where the avenue leaves the crescent.
				T.subjects.clear();
				T.subjects.push_back(defend_spawn_monster(MonsterType::Mummy, MonsterTier::Boss, a + dir * 2.0f, DefendBoss::WrappedOne, 0));
				pin_kid(a.lerp(b, 0.62f) + side * 7.0f, a.lerp(b, 0.4f));
				T.phase = 1;
				T.phase_t = 0.0f;
				return;
			}
			case 1: { // it walks in: the shot once it is between the turrets
				Defend &D = *defend_;
				Monster *boss = T.subjects.empty() ? nullptr : T.subjects[0];
				const DefendItem *bl = D.item(T.blaster_id);
				const Vector3 dir = along(), side(dir.z, 0.0f, -dir.x);
				const Vector3 mid = (*av)[2].lerp((*av)[3], 0.62f);
				pose(mid + side * 15.0f + dir * 9.0f + Vector3(0, 6.5f, 0), mid - dir * 2.0f + Vector3(0, 2.0f, 0), 55.0f);
				Engine::get_singleton()->set_time_scale(boss && bl && flat_distance_xz(boss->get_global_position(), bl->pos) > 11.0f ? 4.0f : 1.0f);
				if (boss && bl && flat_distance_xz(boss->get_global_position(), bl->pos) < 9.0f && !bl->wrapped) {
					Engine::get_singleton()->set_time_scale(1.0);
					shoot("integ_boss_avenue.png");
					T.phase = 2;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 150.0f) {
					check(false, "The Wrapped One came down the avenue");
					finish();
				}
				return;
			}
			case 2: { // the wrap pulse: the Blaster in bandages, the cauldron gummed (as a Slime's goo would leave it)
				Defend &D = *defend_;
				const DefendItem *bl = D.item(T.blaster_id);
				const Vector3 dir = along(), side(dir.z, 0.0f, -dir.x);
				const Vector3 mid = (*av)[2].lerp((*av)[3], 0.62f);
				pose(mid + side * 15.0f + dir * 9.0f + Vector3(0, 6.5f, 0), mid - dir * 2.0f + Vector3(0, 2.0f, 0), 55.0f);
				if (DefendItem *gp = D.item(T.goop_id)) {
					if (gp->gum_t <= 0.0f) {
						gp->gum_t = 30.0f;
						defend_jam_looks(*gp);
					}
				}
				Engine::get_singleton()->set_time_scale(bl && bl->wrapped ? 1.0f : 3.0f);
				if (bl && bl->wrapped && T.hit_t < 0.0f) {
					T.hit_t = T.phase_t; // (the pulse: its bandages show from the next frame)
				}
				if (bl && bl->wrapped && T.phase_t > T.hit_t + 0.5f) {
					Engine::get_singleton()->set_time_scale(1.0);
					shoot("integ_boss_wrap.png");
					// Close on the Blaster's bandages.
					pose(bl->pos + side * 3.2f + dir * 2.2f + Vector3(0, 2.2f, 0), bl->pos + Vector3(0, 1.0f, 0), 45.0f);
					T.phase = 3;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 60.0f) {
					check(false, "the wrap pulse");
					finish();
				}
				return;
			}
			case 3:
				if (T.phase_t > 0.3f) {
					shoot("integ_wrap_close.png");
					for (Monster *m : std::vector<Monster *>(defend_->alive)) {
						m->vanish();
					}
					String why;
					defend_->hire("dragon_kid", &why);
					T.phase = 4;
					T.phase_t = 0.0f;
				}
				return;
			case 4: { // a crew helper on a Blaster by the west hedge, a stunned target in its range
				Defend &D = *defend_;
				if (D.helpers.empty() || (D.helpers[0].mode == DefendHelper::OUT && T.phase_t < 10.0f)) {
					return;
				}
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const int id = put(DefenseKind::Blaster, D.hall - right * 14.0f + D.fwd * 9.0f, std::atan2(D.fwd.x, D.fwd.z));
				T.blaster_id = id;
				const DefendItem *bl = D.item(id);
				D.helpers[0].node->place(open_crew_spot(bl->pos + D.fwd * 2.5f), 0.0f);
				D.set_role(0, HELPER_CREW);
				T.dummy = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Huge, open_crew_spot(bl->pos + D.fwd * 10.0f - right * 2.0f));
				pin_kid(bl->pos + right * 2.6f - D.fwd * 0.8f, bl->pos);
				T.phase = 5;
				T.phase_t = 0.0f;
				return;
			}
			case 5: {
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(1.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				pose(bl->pos - D.fwd * 5.5f + right * 3.5f + Vector3(0, 2.6f, 0), bl->pos + D.fwd * 2.0f + Vector3(0, 0.9f, 0), 50.0f);
				if (bl->crew == 0 && T.phase_t > 3.0f && bl->fire_anim > 0.5f) {
					shoot("integ_crew_turret.png");
					T.phase = 6;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 30.0f) {
					check(false, "the crew helper manned the Blaster");
					finish();
				}
				return;
			}
			case 6: {
				Defend &D = *defend_;
				if (T.dummy && T.dummy->target_alive()) {
					T.dummy->siege_stun(1.0f);
				}
				const DefendItem *bl = D.item(T.blaster_id);
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				pose(bl->pos - D.fwd * 2.4f - right * 1.8f + Vector3(0, 1.7f, 0), bl->pos + Vector3(0, 1.1f, 0), 45.0f);
				if (T.phase_t > 0.5f) {
					shoot("integ_crew_close.png");
					camera_->set_cinematic(false);
					player_->set_input_enabled(true);
					finish();
				}
				return;
			}
		}
		return;
	}

	// ---- helpers (phase 4) and the capture script for them.
	const auto open_near = [&](Vector3 p) {
		Defend &D = *defend_;
		for (int r = 0; r < 14; ++r) {
			for (int k = 0; k < 16; ++k) {
				const float a = float(k) * float(Math_TAU) / 16.0f;
				Vector3 q = p + Vector3(std::cos(a), 0.0f, std::sin(a)) * (float(r) * 0.6f);
				int x, z;
				if (D.nav.cell_of(q, x, z) && !D.nav.blocked(x, z)) {
					q.y = streamer_->ground(q.x, q.z);
					return q;
				}
			}
		}
		return p;
	};
	const auto spawn_monster = [&](MonsterType type, const Vector3 &at) {
		// (the one spawn path, defend_spawn_monster; the test also hears when it goes)
		Monster *m = defend_spawn_monster(type, MonsterTier::Normal, at);
		if (m) {
			const auto gone_before = m->on_gone;
			m->on_gone = [this, gone_before](Monster *gone) {
				if (gone_before) {
					gone_before(gone);
				}
				if (defend_test_ && defend_test_->mon == gone) {
					defend_test_->mon = nullptr;
				}
			};
		}
		return m;
	};
	const auto flat = [](const Vector3 &a, const Vector3 &b) { return Vector2(a.x - b.x, a.z - b.z).length(); };
	if (T.name == "helpers") {
		T.phase_t += dt;
		const auto next = [&](int phase, float wait = 0.0f) {
			T.phase = phase;
			T.phase_t = 0.0f;
			T.wait = wait;
		};
		switch (T.phase) {
			case 0: { // hiring, the room, the costume unlocks and the profile
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				// A clean profile (this test's own file): nothing past the two open costumes, no waves.
				if (FileAccess::file_exists(D.profile_path)) {
					DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(D.profile_path));
				}
				D.waves_total = 0;
				defend_load_profile();
				D.ignore_player = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 5000;
				String why;
				check(D.room() == 2 && D.helpers.empty(), "room for 2 helpers to start, none hired");
				// The user's rule: every helper costume can be hired from the start, at the hire price only; the wave and
				// price gate is on the kid's own costumes (the Costumes tab).
				{
					Array kids, previews;
					Dictionary info;
					defend_helpers_data(kids, previews, info);
					bool all = kids.size() == HELPER_COSTUMES;
					for (int i = 0; i < kids.size(); ++i) {
						all = all && String(Dictionary(kids[i])["state"]) == "hire" && bool(Dictionary(kids[i])["enabled"]);
						if (Node *n = Object::cast_to<Node>(static_cast<Object *>(previews[i]))) {
							memdelete(n);
						}
					}
					check(all, "at a profile total of 0 the Helpers tab offers all six to hire (no locks, no silhouettes)");
				}
				int w0 = wallet_;
				// (each call made before its check: the message's `why` must be the call's own)
				bool ok = D.hire("dragon_kid", &why);
				check(ok && wallet_ == w0 - 80 && D.helpers.size() == 1, vformat("the first hire (Dragon) costs 80 (paid %d) %s", w0 - wallet_, why));
				w0 = wallet_;
				ok = D.hire("kid_cat", &why);
				check(ok && wallet_ == w0 - 140 && D.helpers.size() == 2, vformat("the second (Black Cat) costs 140 (paid %d) %s", w0 - wallet_, why));
				w0 = wallet_;
				ok = D.hire("dragon_kid", &why);
				check(!ok && wallet_ == w0 && D.helpers.size() == 2, "each costume is hired once: " + why);
				// The room.
				ok = D.hire("kid_ghost", &why);
				check(!ok && D.helpers.size() == 2 && wallet_ == w0, "a third hire is refused with room for 2: " + why);
				D.bunk = 1;
				why = String();
				ok = D.hire("kid_ghost", &why);
				check(ok && D.room() == 4 && D.helpers.size() == 3 && wallet_ == w0 - 220,
						vformat("with Bunk Beds (room 4) the third hire, the Bedsheet Ghost at a total of 0, goes through for 220 (paid %d) %s", w0 - wallet_, why));
				// The kid's own costumes: Dragon and Black Cat open, the other four locked; a locked one can't be worn
				// or cycled to.
				check(D.unlocked("dragon_kid") && D.unlocked("kid_cat") && !D.unlocked("kid_ghost") && !D.unlocked("kid_skeleton") && !D.unlocked("kid_witch") && !D.unlocked("kid_pumpkin"),
						"the kid's costumes: Dragon and Black Cat are open from the start, the other four locked");
				w0 = wallet_;
				defend_costume_pick("kid_ghost");
				check(worn_costume() == "dragon_kid" && wallet_ == w0 && !D.unlocked("kid_ghost"), "at a total of 0 the Bedsheet Ghost can't be worn (nor unlocked)");
				String seen = worn_costume();
				for (int i = 0; i < 4; ++i) {
					cycle_costume(); // (T / RB)
					seen += " " + worn_costume();
				}
				check(seen == "dragon_kid kid_cat dragon_kid kid_cat dragon_kid", "T cycles only through the unlocked two: " + seen);
				// The unlocks: gated by the profile's total waves cleared across every night.
				D.waves_total = 5;
				defend_save_profile();
				ok = D.unlock("kid_pumpkin", &why);
				check(!ok && wallet_ == w0 && !D.unlocked("kid_pumpkin"), "at 5 waves in total, the Pumpkin costume (35) is refused: " + why);
				defend_costume_pick("kid_ghost");
				check(D.unlocked("kid_ghost") && wallet_ == w0 - 150 && worn_costume() == "kid_ghost",
						vformat("at 5 waves in total, the Bedsheet Ghost costume unlocks for 150 (paid %d) and the kid wears it", w0 - wallet_));
				w0 = wallet_;
				defend_costume_pick("dragon_kid");
				defend_costume_pick("kid_ghost");
				check(wallet_ == w0 && worn_costume() == "kid_ghost", "it is paid for once: changing back and forth is free");
				Ref<ConfigFile> cfg;
				cfg.instantiate();
				const bool loaded = cfg->load(D.profile_path) == OK;
				const PackedStringArray saved = loaded ? PackedStringArray(cfg->get_value("profile", "costumes_unlocked", PackedStringArray())) : PackedStringArray();
				check(loaded && saved.has("kid_ghost") && int(cfg->get_value("profile", "waves_cleared_total", -1)) == 5, vformat("the unlock is written to the profile (%s)", D.profile_path));
				D.costumes = PackedStringArray();
				D.waves_total = 0;
				defend_load_profile();
				check(D.unlocked("kid_ghost") && D.waves_total == 5, "and is still there after reloading the profile");
				seen = worn_costume();
				for (int i = 0; i < 3; ++i) {
					cycle_costume();
					seen += " " + worn_costume();
				}
				check(seen == "kid_ghost kid_cat dragon_kid kid_ghost", "T now cycles through the three: " + seen);
				wear_costume("dragon_kid");
				next(1);
				return;
			}
			case 1: { // out through the door
				Defend &D = *defend_;
				if (T.phase_t > 0.4f && T.phase_t - dt <= 0.4f) {
					int out = 0;
					for (const DefendHelper &h : D.helpers) {
						out += h.mode == DefendHelper::OUT ? 1 : 0;
					}
					check(D.door_open > 0.5f && out > 0, vformat("the hall door swings open (%.2f) as they come out (%d in the doorway)", D.door_open, out));
				}
				bool all = true;
				for (const DefendHelper &h : D.helpers) {
					all = all && h.mode != DefendHelper::OUT;
				}
				if (!all && T.phase_t < 10.0f) {
					return;
				}
				float low = 1e9f, high = -1e9f;
				for (const DefendHelper &h : D.helpers) {
					const Vector3 p = h.node->get_global_position();
					low = Math::min(low, p.y - streamer_->ground(p.x, p.z));
					high = Math::max(high, p.y - streamer_->ground(p.x, p.z));
				}
				check(all && low > -0.1f && high < 0.15f, vformat("every kid came out of the door and down the steps onto the forecourt (%.1f s; feet %.2f to %.2f m off the ground)", T.phase_t, low, high));
				// The bucket fills with what it carries (each costume's bucket_candy heap).
				String heaps;
				bool fills = true;
				for (DefendHelper &h : D.helpers) {
					h.node->set_carry(0, 20, false);
					const float empty = h.node->bucket_heap();
					h.node->set_carry(10, 20, true);
					const float half = h.node->bucket_heap();
					h.node->set_carry(20, 20, true);
					const float full = h.node->bucket_heap();
					fills = fills && empty >= 0.0f && half > empty && full > half;
					heaps += vformat(" %s %.2f/%.2f/%.2f", h.costume, empty, half, full);
					h.shown_carry = -1; // (the game shows its real carry again)
				}
				check(fills, "each kid's bucket heap grows with its candy (empty/half/full):" + heaps);
				next(2);
				return;
			}
			case 2: { // they follow; then the jobs
				if (T.phase_t < 4.0f) {
					return;
				}
				Defend &D = *defend_;
				const Vector3 pp = player_->get_global_position();
				float worst = 0.0f;
				for (const DefendHelper &h : D.helpers) {
					worst = Math::max(worst, flat(h.node->get_global_position(), pp));
				}
				check(worst < 3.5f, vformat("all three follow the kid (furthest %.1f m)", worst));
				Vector3 out = D.spawns[0] - D.hall;
				out.y = 0.0f;
				T.post = open_near(D.hall + out.normalized() * 26.0f);
				D.helpers[1].node->place(T.post, 0.0f);
				D.set_role(1, HELPER_CREW); // the Cat: a crew post out toward the west alleys
				D.set_role(2, HELPER_CREW); // the Ghost: where it stands
				D.set_role(0, HELPER_COLLECT); // the Dragon collects
				loose_->clear();
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				T.spot = open_near(D.layout.door_pos + D.fwd * 4.2f + right * 12.0f);
				loose_->spill(T.spot, 30, false);
				T.expect = loose_->value_total();
				T.wallet_before = wallet_;
				Engine::get_singleton()->set_time_scale(2.0);
				next(3);
				return;
			}
			case 3: { // the collector banks it all
				Defend &D = *defend_;
				const DefendHelper &C = D.helpers[0];
				T.max_carry = Math::max(T.max_carry, C.carry);
				if (C.banked < T.expect && T.phase_t < 90.0f) {
					return;
				}
				check(T.expect == 30 && C.banked == T.expect && wallet_ - T.wallet_before == T.expect,
						vformat("the collector banked all %d candy spilled 12 m from the door (banked %d, the wallet +%d, %.0f s)", T.expect, C.banked, wallet_ - T.wallet_before, T.phase_t));
				check(T.max_carry > 0 && T.max_carry <= D.carry_cap(), vformat("never more than the cap of %d in its bucket (most %d: two trips)", D.carry_cap(), T.max_carry));
				check(loose_->value_total() == 0, "nothing left on the ground");
				DefendHelper &K = D.helpers[1];
				check(K.job < 0 && flat(K.node->get_global_position(), K.post) < 1.5f && flat(K.post, T.post) < 0.5f, "with no crew jobs, a crew helper waits at its post");
				// Home early: candy out there again, a little in the bucket, then a monster close by.
				loose_->spill(T.spot, 10, false);
				Engine::get_singleton()->set_time_scale(1.0);
				next(19, 1.0f); // (the pieces land and can be seen)
				return;
			}
			case 19:
				defend_->helpers[0].carry = 3;
				defend_->helpers[0].banking = false;
				next(20, 0.4f);
				return;
			case 20: {
				Defend &D = *defend_;
				const DefendHelper &C = D.helpers[0];
				check(!C.banking && C.carry >= 3 && C.carry < D.carry_cap(), vformat("a collector with room left heads for the candy (carrying %d)", C.carry));
				const Vector3 p = C.node->get_global_position();
				T.mon = spawn_monster(MonsterType::Gremlin, open_near(p + D.fwd * 4.0f));
				next(21, 0.25f);
				return;
			}
			case 21: {
				Defend &D = *defend_;
				const DefendHelper &C = D.helpers[0];
				check(C.banking && C.spooks == 0, vformat("a monster comes within 6 m: it heads home to bank early (carrying %d)", C.carry));
				if (T.mon) {
					T.mon->vanish();
				}
				loose_->clear();
				next(22, 1.0f);
				return;
			}
			case 22: {
				// The spook: a Pumpkin Hopper by the crew helper's post (a Gremlin, a Runner, only turns on someone right on it).
				Defend &D = *defend_;
				DefendHelper &K = D.helpers[1];
				K.carry = 10;
				T.loose_before = loose_->value_total();
				Vector3 toward = D.hall - T.post;
				toward.y = 0.0f;
				T.mon = spawn_monster(MonsterType::PumpkinHopper, open_near(T.post + toward.normalized() * 3.5f));
				Engine::get_singleton()->set_time_scale(1.0);
				next(4);
				return;
			}
			case 4: { // a siege monster hits it
				Defend &D = *defend_;
				const DefendHelper &K = D.helpers[1];
				if (K.spooks == 0 && T.phase_t < 30.0f) {
					return;
				}
				check(K.spooks > 0, vformat("a siege monster went for the helper by its post and hit it (%.1f s)", T.phase_t));
				check(K.carry == 5 && loose_->value_total() - T.loose_before == 5, vformat("it dropped half its candy (10 -> %d; %d on the ground)", K.carry, loose_->value_total() - T.loose_before));
				check(K.mode == DefendHelper::SPOOKED && D.helpers.size() == 3, "spooked, never hurt, still hired");
				if (T.mon) {
					T.mon->vanish(); // (the run and the walk back, with nothing chasing)
				}
				next(5);
				return;
			}
			case 5: { // runs off, comes back
				Defend &D = *defend_;
				const DefendHelper &K = D.helpers[1];
				// The arms: the elbows' height over the feet while it runs off (thrown up) and once it is back.
				const auto elbows = [&]() {
					float y = 1e9f;
					for (int j : { int(KidRig::J_FOREARM_L), int(KidRig::J_FOREARM_R) }) {
						if (Node3D *n = K.node->rig().joint(j)) {
							y = Math::min(y, n->get_global_position().y - K.node->get_global_position().y);
						}
					}
					return y;
				};
				if (K.mode == DefendHelper::SPOOKED && K.t > 1.0f) {
					T.dev_hi = Math::max(T.dev_hi, elbows());
				}
				const bool back = K.mode == DefendHelper::WORK && flat(K.node->get_global_position(), K.post) < 1.5f;
				if (!back && T.phase_t < 30.0f) {
					return;
				}
				check(K.spooked_far >= 8.0f, vformat("it ran off %.1f m from its post (at least 8)", K.spooked_far));
				check(back && T.phase_t <= 20.0f, vformat("and was back at its post %.1f s after the hit (within 20)", T.phase_t));
				const float standing = elbows();
				check(T.dev_hi < 1e8f && T.dev_hi > standing + 0.15f, vformat("it ran with its arms up (elbows %.2f m over its feet; %.2f standing)", T.dev_hi, standing));
				// A new hit while spooked starts the run again (by hand, on the Dragon: the Bedsheet Ghost's perk is that it
				// is never spooked).
				DefendHelper &G = D.helpers[0];
				defend_helper_hit(0, G.node->get_global_position() + Vector3(1, 0, 0));
				G.spook_t = 3.0f; // (as if five seconds in)
				defend_helper_hit(0, G.node->get_global_position() + Vector3(0, 0, 1));
				check(G.mode == DefendHelper::SPOOKED && G.spook_t > 7.99f && G.spooks == 2, "a second hit while spooked restarts the 8 s");
				next(6);
				return;
			}
			case 6: { // the whistle
				Defend &D = *defend_;
				if (D.helpers[2].mode != DefendHelper::WORK && T.phase_t < 25.0f) {
					return;
				}
				T.post = D.helpers[1].post;
				press_key(KEY_V, true);
				next(7, 0.1f);
				return;
			}
			case 7: {
				Defend &D = *defend_;
				press_key(KEY_V, false);
				bool all = D.whistled;
				for (const DefendHelper &h : D.helpers) {
					all = all && h.role == HELPER_FOLLOW;
				}
				check(all, "the whistle (V) calls every helper to Follow");
				next(8, 2.0f);
				return;
			}
			case 8:
				press_key(KEY_V, true);
				next(9, 0.1f);
				return;
			case 9: {
				Defend &D = *defend_;
				press_key(KEY_V, false);
				check(!D.whistled && D.helpers[0].role == HELPER_COLLECT && D.helpers[1].role == HELPER_CREW && D.helpers[2].role == HELPER_CREW && flat(D.helpers[1].post, T.post) < 0.01f,
						"pressing it again sends each back to the job it had (the crew post kept)");
				// Interact: the Ghost on crew at a spot of its own, the kid right in front of it.
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const Vector3 at = open_near(D.layout.door_pos + D.fwd * 6.0f - right * 11.0f);
				D.helpers[2].node->place(at, 0.0f);
				D.set_role(2, HELPER_CREW);
				T.spot = at;
				const Vector3 kid = open_near(at + D.fwd * 1.4f);
				const Vector3 look = at - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(look.x, look.z));
				camera_->snap();
				next(10, 0.6f);
				return;
			}
			case 10:
				check(defend_->highlight == Defend::HL_HELPER && defend_->highlight_helper == 2, vformat("the helper in front of the kid is highlighted (%d, %d)", defend_->highlight, defend_->highlight_helper));
				press_key(KEY_E, true);
				T.frames_mark = T.frames;
				next(11);
				return;
			case 11:
				if (T.frames - T.frames_mark < 6) {
					return;
				}
				press_key(KEY_E, false);
				next(12, 0.3f);
				return;
			case 12: {
				Defend &D = *defend_;
				check(D.helpers[2].role == HELPER_COLLECT && !player_->is_spinning(), "a tap of X cycles its job (Crew to Collect), and the kid does not spin");
				D.helpers[2].node->place(T.spot, 0.0f);
				D.set_role(2, HELPER_CREW);
				next(13, 0.4f);
				return;
			}
			case 13:
				check(defend_->highlight == Defend::HL_HELPER && defend_->highlight_helper == 2, "highlighted again");
				press_key(KEY_E, true);
				next(14);
				return;
			case 14: {
				if (T.phase_t < 0.6f) {
					return;
				}
				check(defend_->radial && defend_->radial_helper == 2 && defend_->radial_item < 0, "holding X on a helper opens the role radial (the build loop's, over the helper)");
				defend_->radial_sel = 0; // (pointing at Follow: up)
				press_key(KEY_E, false);
				next(15, 0.3f);
				return;
			}
			case 15: {
				Defend &D = *defend_;
				check(!D.radial && D.helpers[2].role == HELPER_FOLLOW, "letting go of X picks the job pointed at (Follow)");
				// The player's own way to hire: X at the hall door, the Helpers panel, a kid's button.
				const Vector3 at = D.layout.door_pos + D.fwd * 0.9f;
				player_->teleport(at + Vector3(0, 0.3f, 0), std::atan2(-D.fwd.x, -D.fwd.z));
				camera_->snap();
				next(30, 0.6f);
				return;
			}
			case 30:
				check(defend_->highlight == Defend::HL_DOOR, vformat("on the porch facing the door, the hall door is highlighted (%d)", defend_->highlight));
				press_key(KEY_E, true);
				T.frames_mark = T.frames;
				next(31);
				return;
			case 31:
				if (T.frames - T.frames_mark < 6) {
					return;
				}
				press_key(KEY_E, false);
				next(32, 0.3f);
				return;
			case 32: {
				Defend &D = *defend_;
				check(menu_open_ && D.menu, "a tap of X at the door opens the hall menu");
				D.menu_tab = 0;
				hud_->emit_signal("shop_tab", 1); // (the next tab: Helpers)
				check(menu_open_ && D.menu && D.menu_tab == 1 && D.helpers_panel, vformat("its next tab is the Helpers panel (tab %d)", D.menu_tab));
				// The Hall tab's helper upgrades, bought through the menu's own signal: the second Bunk Beds, bigger buckets.
				T.wallet_before = wallet_;
				hud_->emit_signal("purchase", String("hall:bunk"));
				hud_->emit_signal("purchase", String("hall:carry"));
				check(D.bunk == 2 && D.room() == 6 && D.carry_level == 1 && D.carry_cap() == 35 && wallet_ == T.wallet_before - 350 - 100 && D.menu_tab == 1,
						vformat("Bunk Beds (room 6) for 350 and bigger buckets (35) for 100 (paid %d), the Helpers tab kept", T.wallet_before - wallet_));
				T.wallet_before = wallet_;
				hud_->emit_signal("helper_pick", String("kid_skeleton"));
				check(D.hired("kid_skeleton") && D.helpers.size() == 4 && wallet_ == T.wallet_before - 320 && menu_open_ && !D.unlocked("kid_skeleton"),
						vformat("the panel's button hires the Skeleton: the fourth hire costs 320 (paid %d), the panel stays open", T.wallet_before - wallet_));
				// The Costumes tab (the last): the kid's own Skeleton costume unlocks at 12 waves, from its tile.
				D.waves_total = 12;
				hud_->emit_signal("shop_tab", -2); // (Helpers, back past Defenses, round to Costumes)
				check(menu_open_ && D.menu && D.menu_tab == 4 && !D.helpers_panel, vformat("two tabs back from Helpers is the Costumes tab (tab %d)", D.menu_tab));
				T.wallet_before = wallet_;
				hud_->emit_signal("helper_pick", String("kid_pumpkin"));
				check(!D.unlocked("kid_pumpkin") && worn_costume() != "kid_pumpkin" && wallet_ == T.wallet_before, "the Pumpkin's tile (35 waves) does nothing at 12");
				hud_->emit_signal("helper_pick", String("kid_skeleton"));
				check(D.unlocked("kid_skeleton") && worn_costume() == "kid_skeleton" && wallet_ == T.wallet_before - 250 && D.menu_tab == 4,
						vformat("the Skeleton's tile unlocks it at 12 waves (paid %d) and the kid wears it", T.wallet_before - wallet_));
				press_key(KEY_ESCAPE, true);
				next(33, 0.2f);
				return;
			}
			case 33:
				press_key(KEY_ESCAPE, false);
				check(!menu_open_ && !defend_->helpers_panel, "the panel closes");
				start_world(seed_); // a new night: the profile again
				T.t = 0.0f;
				T.frames = 0;
				next(16);
				return;
			case 16: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded again");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				check(D.unlocked("kid_ghost") && D.unlocked("kid_skeleton") && D.waves_total == 12 && D.helpers.empty() && !D.unlocked("kid_pumpkin") && worn_costume() == "kid_skeleton",
						"a new night: the Ghost and Skeleton costumes and the wave total are still in the profile (the Skeleton still worn), no helpers hired yet");
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "shots") {
		// The capture script (a windowed run through tools/godot_bg.ps1, --shots-dir=<dir>): helpers out of the door,
		// a collector carrying candy, a spooked helper, the Helpers panel.
		T.phase_t += dt;
		const auto shoot = [&](const char *name) {
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			const String path = T.shots_dir.path_join(name);
			check(img.is_valid() && img->save_png(path) == OK, String("saved ") + path);
		};
		const auto pose = [&](const Vector3 &from, const Vector3 &at, float fov) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis::looking_at((at - from).normalized(), Vector3(0, 1, 0)), from), fov);
		};
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 40.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
				for (int64_t i = 0; i < args.size(); ++i) {
					if (args[i].begins_with("--shots-dir=")) {
						T.shots_dir = args[i].substr(12);
					}
				}
				Defend &D = *defend_;
				D.ignore_player = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 5000;
				D.waves_total = 12;
				D.bunk = 2;
				D.unlock("kid_ghost");
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const Vector3 kid = open_near(D.layout.door_pos + D.fwd * 6.5f + right * 3.2f);
				const Vector3 look = D.layout.door_pos - kid;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(look.x, look.z));
				D.hire("dragon_kid");
				T.phase = 1;
				T.phase_t = 0.0f;
				return;
			}
			case 1: {
				Defend &D = *defend_;
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				pose(D.layout.door_pos + D.fwd * 9.5f - right * 2.6f + Vector3(0, 2.1f, 0), D.layout.door_pos + D.fwd * 2.0f + Vector3(0, 0.9f, 0), 50.0f);
				if (T.phase_t > 0.45f && D.helpers.size() == 1) {
					D.hire("kid_cat");
				}
				if (T.phase_t > 0.9f && D.helpers.size() == 2) {
					D.hire("kid_ghost");
				}
				if (T.phase_t > 1.3f) {
					shoot("helpers_door.png");
					T.phase = 2;
					T.phase_t = 0.0f;
				}
				return;
			}
			case 2: {
				Defend &D = *defend_;
				if (T.phase_t < 3.0f) {
					return;
				}
				camera_->set_cinematic(false);
				D.set_role(0, HELPER_COLLECT);
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				T.spot = open_near(D.layout.door_pos + D.fwd * 5.0f + right * 10.0f);
				loose_->spill(T.spot, 60, false);
				loose_->spill(T.spot + right * 3.0f, 40, false);
				T.phase = 3;
				T.phase_t = 0.0f;
				return;
			}
			case 3: {
				Defend &D = *defend_;
				const DefendHelper &C = D.helpers[0];
				const Vector3 p = C.node->get_global_position();
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				pose(p + D.fwd * 3.6f + right * 1.2f + Vector3(0, 1.7f, 0), p + Vector3(0, 0.6f, 0), 45.0f);
				if ((C.carry >= 14 && C.node->speed() > 3.0f) || T.phase_t > 25.0f) {
					shoot("helpers_collector.png");
					// The spook: the Cat on crew out on the lawn, a Gremlin beside it.
					Vector3 post = open_near(D.layout.door_pos + D.fwd * 8.0f - right * 9.0f);
					D.helpers[1].node->place(post, 0.0f);
					D.set_role(1, HELPER_CREW);
					T.post = post;
					T.mon = spawn_monster(MonsterType::Gremlin, open_near(post - right * 3.0f));
					T.phase = 4;
					T.phase_t = 0.0f;
				}
				return;
			}
			case 4: {
				Defend &D = *defend_;
				const DefendHelper &K = D.helpers[1];
				const Vector3 p = K.node->get_global_position();
				pose(T.post + D.fwd * 7.0f + Vector3(0, 2.4f, 0), p + Vector3(0, 0.7f, 0), 50.0f);
				if (K.mode == DefendHelper::SPOOKED && K.t > 0.9f) {
					shoot("helpers_spook.png");
					if (T.mon) {
						T.mon->vanish();
					}
					camera_->set_cinematic(false);
					D.waves_total = 12; // (Skeleton unlockable; Little Witch and Pumpkin still silhouettes)
					defend_open_helpers("kid_witch");
					T.phase = 5;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 30.0f) {
					check(false, "the Cat got spooked for its shot");
					T.phase = 5;
					T.phase_t = 0.0f;
				}
				return;
			}
			case 5:
				if (T.phase_t > 0.8f) {
					shoot("helpers_panel.png");
					finish();
				}
				return;
		}
		return;
	}
	if (T.name == "sfx") {
		// The sounds (docs/design/defend-sfx.md) through the recording hook (defend_sfx_heard_ counts every name
		// defend_sfx plays under a test): a scripted wave 1 on the real map. A Blaster and a Snap Trap placed on a
		// lane, a helper hired, the wave started; a held target for the Blaster and a Gremlin on the trap; the wave's
		// own monsters hit the hall (it cannot fall) and are popped once they have, so the wave clears.
		Engine::get_singleton()->set_time_scale(T.phase == 2 ? 3.0 : 1.0);
		player_->set_bot(true);
		player_->bot_input(Vector3(), false, false, false);
		const auto heard = [&](const char *n) { return int(defend_sfx_heard_.get(String(n), 0)); };
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					if (T.t > 30.0f) {
						check(false, "the arena loaded");
						finish();
					}
					return;
				}
				Defend &D = *defend_;
				D.ignore_player = true;
				D.invulnerable = true;
				wallet_ = 5000;
				defend_sfx_heard_.clear();
				player_->teleport(D.kid + Vector3(0, 0.3f, 0), D.kid_yaw);
				// A lane: the flow field's walk in from the first spawn point; the trap 14 m (of walking) out from the hall.
				Vector3 p = D.spawns[0], prev = p;
				for (int i = 0; i < 2000 && D.flow.distance(p) > 14.0f; ++i) {
					const Vector3 q = D.flow.next(p, D.hall);
					Vector3 st = q - p;
					st.y = 0.0f;
					if (st.length() < 0.05f) {
						break;
					}
					prev = p;
					p += st.normalized() * Math::min(0.5f, st.length());
				}
				Vector3 dir = p - prev;
				dir.y = 0.0f;
				dir = dir.length() > 0.01f ? dir.normalized() : D.fwd;
				const Vector3 side(-dir.z, 0.0f, dir.x);
				const float yaw = std::atan2(dir.x, dir.z);
				DefendKitItem trap;
				trap.kind = DefenseKind::SnapTrap;
				trap.spent = defense_def(trap.kind).cost;
				DefendItem *tr = defend_place(trap, Vector3(p.x, defend_surface(p.x, p.z, p.y), p.z), yaw);
				T.trap_id = tr ? tr->id : -1;
				T.trap_at = p;
				// The Blaster beside the lane, on the first spot the placement rules take.
				T.blaster_id = -1;
				for (float off : { 5.0f, -5.0f, 7.0f, -7.0f, 9.0f, -9.0f }) {
					Vector3 at;
					String why;
					bool slid = false;
					if (T.blaster_id < 0 && defend_validate(int(DefenseKind::Blaster), p + side * off, yaw, true, at, why, slid)) {
						DefendKitItem b;
						b.kind = DefenseKind::Blaster;
						b.spent = defense_def(b.kind).cost;
						if (DefendItem *bl = defend_place(b, at, yaw)) {
							T.blaster_id = bl->id;
							T.blaster_at = at;
						}
					}
				}
				String why;
				const bool hired = D.hire("dragon_kid", &why);
				check(T.trap_id > 0 && T.blaster_id > 0 && hired, vformat("a Snap Trap on the lane %.1f m from the hall, a Blaster beside it, a helper hired %s", flat_distance_xz(p, D.hall), why));
				defend_start_wave(false);
				// A held target for the Blaster (sturdy), and a Gremlin right on the trap.
				T.dummy = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Huge, T.blaster_at + dir * 6.0f);
				if (T.dummy) {
					T.dummy->siege_set_hp(1e6f);
					T.dummy->siege_hold(true);
				}
				if (Monster *g = defend_spawn_monster(MonsterType::Gremlin, MonsterTier::Normal, p)) {
					g->siege_hold(true);
				}
				T.hits0 = D.hall_hits;
				T.t0 = T.t;
				T.phase = 1;
				return;
			}
			case 1:
			case 2: {
				Defend &D = *defend_;
				T.phase = 2; // (3x time from here)
				if (T.dummy && heard("blaster_shot") > 0 && T.t - T.t0 > 3.0f) {
					T.dummy->vanish(); // (it has done its job)
					T.dummy = nullptr;
				}
				// The wave's monsters that reached the hall are popped once one has landed a hit (it cannot fall).
				if (D.hall_hits > T.hits0) {
					for (Monster *m : std::vector<Monster *>(D.alive)) {
						if (m->target_alive() && m != T.dummy && m->siege_reached_at() >= 0.0f) {
							m->vanish();
						}
					}
				}
				if (D.phase == Defend::WAVE && T.t - T.t0 < 240.0f) {
					return;
				}
				check(D.phase == Defend::CLEAR || D.phase == Defend::SETUP, vformat("the scripted wave cleared (phase %d, %.0f s)", int(D.phase), T.t - T.t0));
				static const char *WANT[] = { "wave_start", "trap_slam", "blaster_shot", "hall_hit", "wave_clear", "def_place", "helper_hire" };
				String missing;
				for (const char *n : WANT) {
					missing += heard(n) > 0 ? String() : String(" ") + n;
				}
				check(missing.is_empty(), vformat("these sounds fired: wave_start %d, trap_slam %d, blaster_shot %d, hall_hit %d, wave_clear %d, def_place %d, helper_hire %d%s",
												heard("wave_start"), heard("trap_slam"), heard("blaster_shot"), heard("hall_hit"), heard("wave_clear"), heard("def_place"), heard("helper_hire"),
												missing.is_empty() ? String() : String(" (missing:") + missing + ")"));
				check(heard("hall_door") > 0 && heard("trap_click") > 0 && heard("night_bell") >= 2,
						vformat("with them: the hall door (%d), the trap's click (%d), the first hit's two bells (%d)", heard("hall_door"), heard("trap_click"), heard("night_bell")));
				// The alarm loop: the hall under 25% (it starts), repaired (it stops; only the start is counted).
				D.invulnerable = false;
				D.hall_hp = 0.2f * D.hall_max;
				T.phase = 3;
				T.t0 = T.t;
				return;
			}
			case 3: {
				Defend &D = *defend_;
				if (T.t - T.t0 < 0.5f) {
					return;
				}
				const bool quiet = !D.alarm_on && heard("hall_alarm") == 0 && D.warn == 2;
				D.hall_hp = D.hall_max;
				T.hits0 = heard("hall_alarm");
				check(quiet, vformat("the hall at 20%%: the bar warns (%d) but no alarm loop rings (section 14, item 18: heard %d)", D.warn, heard("hall_alarm")));
				// A refused placement: a Blaster in the kit, build mode, the ghost pushed into the hall's own body.
				wallet_ = 5000;
				on_purchase("def:0");
				if (hud_ && menu_open_) {
					hud_->call("_close_menu", true);
				}
				const Vector3 stand = D.layout.door_pos + D.fwd * 1.2f;
				player_->teleport(Vector3(stand.x, D.layout.hall_center.y + D.layout.porch_height + 0.3f, stand.z), std::atan2(-D.fwd.x, -D.fwd.z));
				defend_build_enter(true);
				T.phase = 4;
				T.t0 = T.t;
				return;
			}
			case 4: {
				Defend &D = *defend_;
				if (T.t - T.t0 < 1.0f) {
					return;
				}
				check(!D.alarm_on && heard("hall_alarm") == T.hits0 && D.warn == 0, "repaired, the warning clears (and still no alarm)");
				check(D.build && !D.ghost_ok && heard("def_invalid") > 0, vformat("a red ghost (%s) plays def_invalid (%d)", D.ghost_why, heard("def_invalid")));
				defend_build_enter(false);
				// The loss: the hall under a quarter again (the alarm on), then it falls.
				D.hall_hp = 0.2f * D.hall_max;
				T.phase = 5;
				T.t0 = T.t;
				return;
			}
			case 5: {
				Defend &D = *defend_;
				if (T.t - T.t0 < 0.5f) {
					return;
				}
				const bool alarm_before = D.alarm_on;
				T.hits0 = heard("hall_alarm");
				T.stops0 = heard("stop_loops");
				T.bells0 = heard("night_lost");
				defend_hall_hit(D.hall, D.hall_max, MonsterType::Gremlin); // (it falls)
				check(!alarm_before && D.phase == Defend::LOST && heard("night_lost") == T.bells0 + 1 && heard("stop_loops") > T.stops0 && !D.alarm_on,
						vformat("the hall falls: night_lost (%d) and stop_loops (%d, was %d), no alarm before (%s) or after", heard("night_lost"), heard("stop_loops"), T.stops0,
								alarm_before ? "ringing" : "quiet"));
				T.stops0 = heard("stop_loops");
				T.phase = 6;
				T.t0 = T.t;
				return;
			}
			case 6: {
				Defend &D = *defend_;
				if (!D.results && T.t - T.t0 < 20.0f) {
					return;
				}
				check(D.results && !D.alarm_on && heard("hall_alarm") == T.hits0 && heard("stop_loops") > T.stops0,
						vformat("the results fade up with no alarm (started %d more times) and stop_loops again (%d, was %d)", heard("hall_alarm") - T.hits0, heard("stop_loops"), T.stops0));
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "flow" || T.name == "flowshots") {
		defend_test_flow(dt);
		return;
	}
	UtilityFunctions::print("DEFEND_TEST unknown test ", T.name,
			" (plumbing, siege, map, build, look, tiers, roles, night, march, lineup, crew, hooks, helpers, catalogue, catalogue_look, busy_look, sfx, flow)");
	check(false, "a known test");
	finish();
}

// flowshots' last shot: the title screen with the Defend card's night setup open.
void FestivalGame::defend_test_card_shot() {
	if (!defend_test_) {
		return;
	}
	DefendTest &T = *defend_test_;
	Ref<Image> img = get_viewport()->get_texture()->get_image();
	const String path = T.shots_dir.path_join("flow_menu_card.png");
	const bool ok = img.is_valid() && img->save_png(path) == OK;
	++T.checks;
	T.failures += ok ? 0 : 1;
	UtilityFunctions::print("DEFEND_TEST check ", ok ? "OK   " : "FAIL ", "saved ", path);
	defend_test_done();
}

// ---------------------------------------------------------------- flow (phase 6)
//   flow       a scripted night from wave 4 (as --defend-wave=4): the difficulty multipliers and the stars rules as
//              numbers; a build (three defenses, one at tier 3, one in the kit, two helpers with roles, Reinforce,
//              Bunk Beds, a Hero upgrade, a hurt hall); wave 4 cleared and wave 5's setup snapshot and save (the file
//              equal to the snapshot); the warnings on wave 5 (the first hit's flash, the edge arrow with the hall
//              behind the camera, far and near hits, below half: loose shutters and smoke, below a quarter: the
//              lights flicker); the loss sequence (lights out, the party) reaching the results (1 star: wave 5 was
//              reached); Try this wave again restoring the snapshot exactly; wave 15 won from there (the sunrise,
//              the results with Keep going, 2 stars at most after the retry, the save gone, the profile's best
//              wave and first win written and read back), Keep going to wave 16 (Endless) and its save; Continue
//              bringing that back exactly; new nights on Cozy (hall x2, budget x0.75) and Nightmare (x1.3, open
//              after the win) with the "New at the hall" toast.
//   flowshots  not a check: the capture batch (windowed, tools/godot_bg.ps1, --shots-dir=<dir>): the hall at low
//              HP, the loss's results screen, the menu card's night setup with its difficulty.
void FestivalGame::defend_test_flow(float dt) {
	DefendTest &T = *defend_test_;
	const auto check = [&](bool ok, const String &what) {
		++T.checks;
		T.failures += ok ? 0 : 1;
		UtilityFunctions::print("DEFEND_TEST check ", ok ? "OK   " : "FAIL ", what);
	};
	const auto arena_ready = [&]() { return defend_ && defend_->arena && T.frames > 60; };
	const auto put = [&](DefenseKind kind, const Vector3 &want, float yaw) {
		Vector3 at;
		String why;
		bool slid = false;
		if (!defend_validate(int(kind), want, yaw, true, at, why, slid)) {
			at = want;
			at.y = defend_surface(want.x, want.z, want.y);
		}
		DefendKitItem k;
		k.kind = kind;
		k.tier = 1;
		k.spent = defense_def(kind).cost;
		DefendItem *it = defend_place(k, at, yaw);
		return it ? it->id : -1;
	};
	// Every monster out popped at once (the waves go by quickly; a split's halves next frame).
	const auto pop_all = [&]() {
		for (Monster *m : std::vector<Monster *>(defend_->alive)) {
			if (m->target_alive()) {
				m->take_hit(1e6f, defend_->hall);
			}
		}
	};
	// Two night states the same, key by key (what differs is printed).
	const auto same = [&](const Dictionary &want, const Dictionary &got, const String &what) {
		const String a = UtilityFunctions::var_to_str(want), b = UtilityFunctions::var_to_str(got);
		if (a != b) {
			const Array keys = want.keys();
			for (int64_t i = 0; i < keys.size(); ++i) {
				const String wa = UtilityFunctions::var_to_str(want[keys[i]]), ga = UtilityFunctions::var_to_str(got.get(keys[i], Variant()));
				if (wa != ga) {
					UtilityFunctions::print("DEFEND_TEST   differs: ", keys[i], " want ", wa, " got ", ga);
				}
			}
		}
		check(a == b, what);
	};
	const auto hud_text = [&](const char *node) {
		Object *o = hud_ ? Object::cast_to<Object>(hud_->get(node)) : nullptr;
		return o ? String(o->get("text")) : String();
	};
	const auto menu_kind = [&]() { return hud_ ? String(hud_->get("_menu_kind")) : String(); };
	// The sky's four colours and the moon's light, as text.
	const auto sky_now = [&]() {
		String s;
		const Ref<ShaderMaterial> sky = env_ && env_->get_environment().is_valid() && env_->get_environment()->get_sky().is_valid() ? Ref<ShaderMaterial>(env_->get_environment()->get_sky()->get_material())
																										: Ref<ShaderMaterial>();
		for (const char *p : { "zenith", "horizon", "cloud_dark", "cloud_light" }) {
			s += UtilityFunctions::var_to_str(sky.is_valid() ? sky->get_shader_parameter(p) : Variant()) + " ";
		}
		return s;
	};
	const auto moon_now = [&]() { return moon_ ? vformat("%s %.4f", Variant(moon_->get_color()), float(moon_->get_param(Light3D::PARAM_ENERGY))) : String(); };
	// A button on the HUD's open menu, by its text.
	const auto hud_button = [&](const String &text) -> Object * {
		Node *menu = hud_ ? Object::cast_to<Node>(Object::cast_to<Object>(hud_->get("_menu"))) : nullptr;
		if (!menu) {
			return nullptr;
		}
		const TypedArray<Node> all = menu->find_children("*", "Button", true, false);
		for (int64_t i = 0; i < all.size(); ++i) {
			Object *b = all[i];
			if (String(b->get("text")) == text) {
				return b;
			}
		}
		return nullptr;
	};
	const auto profile = [&]() {
		Ref<ConfigFile> cfg;
		cfg.instantiate();
		cfg->load(defend_profile_file());
		return cfg;
	};
	T.phase_t += dt;
	const bool shots = T.name == "flowshots";
	const auto shoot = [&](const char *name) {
		Ref<Image> img = get_viewport()->get_texture()->get_image();
		const String path = T.shots_dir.path_join(name);
		check(img.is_valid() && img->save_png(path) == OK, String("saved ") + path);
	};

	if (shots) {
		// ---- the capture batch: the hall at low HP (orange going red, shutters loose, smoke), the results, the card.
		switch (T.phase) {
			case 0: {
				if (!arena_ready()) {
					return;
				}
				const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
				for (int64_t i = 0; i < args.size(); ++i) {
					if (args[i].begins_with("--shots-dir=")) {
						T.shots_dir = args[i].substr(12);
					}
				}
				Defend &D = *defend_;
				D.ignore_player = true;
				D.hall_hp = D.hall_max * 0.2f; // below a quarter: red, every shutter loose, smoke, the flicker
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				// The kid pinned in the forecourt, off to the east side, looking back at the hall's east end.
				const Vector3 k = D.hall + D.fwd * 21.0f + right * 19.0f;
				const Vector3 to = D.hall - k;
				player_->teleport(Vector3(k.x, streamer_->ground(k.x, k.z) + 0.3f, k.z), std::atan2(to.x, to.z));
				player_->set_input_enabled(false);
				camera_->face_direction(Vector3(to.x, 0, to.z).normalized());
				camera_->snap();
				defend_start_wave(true);
				T.phase = 1;
				T.phase_t = 0.0f;
				return;
			}
			case 1: {
				Defend &D = *defend_;
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const Vector3 k = D.hall + D.fwd * 21.0f + right * 19.0f;
				camera_->face_direction(Vector3(D.hall.x - k.x, 0, D.hall.z - k.z).normalized());
				D.invulnerable = true;
				Engine::get_singleton()->set_time_scale(D.since_hit < 3.0f ? 1.0f : 3.0f); // (quickly until they reach it)
				if (T.phase_t > 3.0f && D.since_hit < 1.0f && D.flicker_v > 0.5f && D.smoke_puffs > 6) {
					shoot("flow_low_hp_hall.png");
					Engine::get_singleton()->set_time_scale(1.0);
					D.invulnerable = false;
					D.hall_hp = 2.0f;
					T.phase = 2;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 120.0f) {
					check(false, "the monsters reached the hall for the low-HP shot");
					defend_test_done();
				}
				return;
			}
			case 2: {
				Defend &D = *defend_;
				if (D.results && D.timer > 6.8f) { // (the panel faded up, the stars popped in)
					shoot("flow_results_lost.png");
					// The card: back to the title screen, the Defend card's night setup open (a win on the profile, so
					// Nightmare and Endless show unlocked, and a saved night to continue).
					D.profile_won = true;
					D.best_by[1] = 12;
					D.stars_by[1] = 2;
					defend_save_profile();
					on_defend_choice("main_menu");
					// (the frame loop does not step tests under the title screen: timers open the card and shoot it)
					get_tree()->create_timer(1.5)->connect("timeout", Callable(hud_, "_defend_menu"));
					get_tree()->create_timer(3.0)->connect("timeout", callable_mp(this, &FestivalGame::defend_test_card_shot));
					T.phase = 3;
					T.phase_t = 0.0f;
				} else if (T.phase_t > 60.0f) {
					check(false, "the results came up");
					defend_test_done();
				}
				return;
			}
			case 3:
				return; // (defend_test_card_shot)
		}
		return;
	}

	switch (T.phase) {
		case 0: { // the numbers, then the build in wave 4's setup
			if (!arena_ready()) {
				if (T.t > 40.0f) {
					check(false, "the arena loaded");
					defend_test_done();
				}
				return;
			}
			Defend &D = *defend_;
			check(defend_difficulty_hall(0) == 2.0f && defend_difficulty_hall(1) == 1.0f && defend_difficulty_hall(2) == 1.0f, "the hall's hit points: Cozy x2, Spooky and Nightmare x1");
			check(defend_difficulty_budget(0) == 0.75f && defend_difficulty_budget(1) == 1.0f && defend_difficulty_budget(2) == 1.3f, "the budget: Cozy x0.75, Spooky x1, Nightmare x1.3");
			bool budgets = true;
			String line;
			for (int w : { 2, 4, 8, 12, 15 }) {
				const DefendWavePlan c = defend_plan_wave(w, 12, D.seed, 3, 0.75f), s = defend_plan_wave(w, 12, D.seed, 3, 1.0f), n = defend_plan_wave(w, 12, D.seed, 3, 1.3f),
									 plain = defend_plan_wave(w, 12, D.seed, 3);
				budgets = budgets && c.budget == int(std::floor(defend_wave_budget(w) * 0.75f)) && n.budget == int(std::floor(defend_wave_budget(w) * 1.3f)) &&
						s.budget == plain.budget && s.monsters == plain.monsters && s.groups.size() == plain.groups.size() && c.monsters < s.monsters && n.monsters > s.monsters;
				line += vformat(" %d: %d/%d/%d", w, c.budget, s.budget, n.budget);
			}
			check(budgets, "the wave plans follow the budget (Cozy / Spooky / Nightmare):" + line);
			// Section 12's stars.
			check(defend_stars(4, false, 1.0f, false) == 0 && defend_stars(5, false, 0.1f, false) == 1 && defend_stars(14, false, 1.0f, false) == 1, "1 star for reaching wave 5 (none before)");
			check(defend_stars(15, true, 0.3f, false) == 2 && defend_stars(15, true, 0.5f, false) == 3 && defend_stars(15, true, 0.49f, false) == 2, "2 for clearing wave 15, 3 with the hall never below half");
			check(defend_stars(15, true, 0.9f, true) == 2 && defend_stars(15, true, 0.2f, true) == 2 && defend_stars(7, false, 1.0f, true) == 1, "a retry caps the night at 2 stars");
			check(D.wave == 4 && D.difficulty == 1 && D.hall_max == DEFEND_HALL_HP && D.hall_hp == DEFEND_HALL_HP, vformat("Spooky by default: wave %d, hall %.0f/%.0f", D.wave, D.hall_hp, D.hall_max));
			check(D.next_ok && D.next.budget == int(std::floor(defend_wave_budget(4))), vformat("wave 4's preview has the written budget (%d)", D.next.budget));
			Dictionary saved;
			check(D.snapshots == 1 && defend_load_night(saved) && int(saved.get("wave", 0)) == 4, vformat("wave 4's setup: snapshot and save (%s)", defend_night_path()));
			check(!defend_night_path().contains("/saves/") && save_state().is_empty(), "the night's save is its own file, never a game slot (save_state still empty)");
			const String hint = hud_text("_hint"), shop = hud_text("_shop_hint");
			check(hint.contains("Interact") && hint.contains("Build") && hint.contains("Whistle") && hint.contains("Hall menu") && !hint.contains("Car ") && !hint.contains("Shop "),
					"the controls line: Interact, Build, Whistle, Hall menu (no car, no shop): \"" + hint + "\"");
			check(shop.begins_with("Hall menu"), "the candy counter's hint names the hall menu: \"" + shop + "\"");
			check(hud_text("_defend_wave") == "Wave 4 of 15", "the HUD: \"" + hud_text("_defend_wave") + "\"");
			check(hud_text("_defend_left").begins_with("Monsters left: ") && hud_text("_defend_left") == vformat("Monsters left: %d", D.next.monsters),
					"monsters left (setup: the wave's count): \"" + hud_text("_defend_left") + "\"");
			check(!D.hall_lights.empty(), vformat("the hall's own lights found (%d)", int(D.hall_lights.size())));
			check(D.shutters.size() == 16 && D.dark_panes && D.flash_panes, vformat("the hall's overlay: %d shutters, the dark and bright panes", int(D.shutters.size())));
			T.sky0 = sky_now();
			T.moon0 = moon_now();
			// The build: three defenses (the Blaster to tier III, the trap to II), one more in the kit, two helpers.
			wallet_ = 5000;
			const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
			const float face = std::atan2(D.fwd.x, D.fwd.z);
			T.blaster_id = put(DefenseKind::Blaster, D.hall + D.fwd * 13.0f + right * 5.0f, face);
			T.trap_id = put(DefenseKind::SnapTrap, D.hall + D.fwd * 15.0f - right * 4.0f, face);
			T.barricade_id = put(DefenseKind::Barricade, D.hall + D.fwd * 17.0f + right * 9.0f, face + 0.4f);
			defend_upgrade(T.blaster_id);
			defend_upgrade(T.blaster_id);
			defend_upgrade(T.trap_id);
			defend_purchase(vformat("def:%d", int(DefenseKind::Blaster)));
			defend_purchase("hall:reinforce");
			defend_purchase("hall:bunk");
			defend_purchase("hero:fire");
			defend_purchase("hall:bell"); // (phase 6: the Town Hall bell)
			if (hud_) {
				hud_->call("_close_menu", false); // (each purchase refreshes the menu: shut it again)
			}
			menu_open_ = false;
			D.menu = false;
			player_->set_input_enabled(true);
			String why;
			check(D.hire("dragon_kid", &why) && D.hire("kid_cat", &why), "two helpers hired " + why);
			check(D.hire("kid_skeleton", &why) && D.bell, "and a Skeleton (its perk: a bigger bucket); the bell bought " + why);
			wear_costume("kid_cat"); // (the kid's own costume: open from the start)
			D.hall_hp = 333.0f;
			const DefendItem *bl = D.item(T.blaster_id);
			check(bl && bl->tier == 3 && D.item(T.trap_id) && D.item(T.trap_id)->tier == 2 && D.item(T.barricade_id) && D.kit.size() == 1 && D.hall_max == DEFEND_HALL_HP + 100.0f &&
							D.bunk == 1 && up_.fire == 1,
					"the build: Blaster III, Snap Trap II, a barricade, a Blaster in the kit, Reinforce, Bunk Beds, Hotter Flames");
			T.phase = 1;
			T.phase_t = 0.0f;
			return;
		}
		case 1: { // the helpers out of the door and at work; then wave 4
			Defend &D = *defend_;
			bool out = D.helpers.size() == 3;
			for (const DefendHelper &H : D.helpers) {
				out = out && H.mode != DefendHelper::OUT;
			}
			if (!out && T.phase_t < 15.0f) {
				return;
			}
			D.set_role(0, HELPER_CREW);
			D.set_role(1, HELPER_COLLECT);
			D.set_role(2, HELPER_COLLECT);
			defend_start_wave(true);
			Engine::get_singleton()->set_time_scale(4.0);
			T.phase = 2;
			T.phase_t = 0.0f;
			return;
		}
		case 2: { // wave 4 popped as it comes; wave 5's setup: the snapshot and the save
			Defend &D = *defend_;
			pop_all();
			if (!(D.phase == Defend::SETUP && D.wave == 5)) {
				if (T.phase_t > 200.0f) {
					check(false, "wave 4 cleared");
					defend_test_done();
				}
				return;
			}
			Engine::get_singleton()->set_time_scale(1.0);
			check(D.snapshots == 2 && int(D.snapshot.get("wave", 0)) == 5 && int(D.snapshot.get("wallet", -1)) == wallet_, vformat("wave 5's setup took a snapshot (%d so far)", D.snapshots));
			Dictionary saved;
			check(defend_load_night(saved), "and saved the night");
			same(D.snapshot, saved, "the saved night is the snapshot, exactly");
			const Array items = D.snapshot.get("items", Array()), helpers = D.snapshot.get("helpers", Array());
			check(items.size() == 3 && helpers.size() == 3 && int(Dictionary(helpers[0]).get("role", -1)) == HELPER_CREW && int(Dictionary(helpers[1]).get("role", -1)) == HELPER_COLLECT,
					vformat("it holds the defenses (%d) and the helpers with their roles (%d)", int(items.size()), int(helpers.size())));
			const Ref<ConfigFile> cfg = profile();
			check(int(cfg->get_value("profile", "waves_cleared_total", -1)) == 1 && int(cfg->get_value("profile", "best_wave_spooky", -1)) == 4 && D.waves_total == 1,
					"the profile counts the cleared wave and the best wave on Spooky (4)");
			// (one toast for each of waves 4 and 5 that unlocks something: the night began at 4's setup)
			int want_toasts = 0, unlocks5 = 0;
			for (int w : { 4, 5 }) {
				int n = 0;
				for (int k = 0; k < DEFENSE_KINDS; ++k) {
					n += defense_def(DefenseKind(k)).unlock == w ? 1 : 0;
				}
				want_toasts += n > 0 ? 1 : 0;
				unlocks5 = w == 5 ? n : unlocks5;
			}
			check(D.unlock_toasts == want_toasts, vformat("\"New at the hall\" when a wave unlocks a defense (%d unlock on wave 5; %d toasts)", unlocks5, D.unlock_toasts));
			{
				// Phase 6's perks through the snapshot: the bell bought and part way through its recharge, the kid's
				// costume, the Skeleton's load over the plain cap of 20 (its own is 30). Taken again with them so.
				D.bell_t = 37.5f;
				D.helpers[2].carry = 27;
				D.snapshot = defend_state();
				defend_save_night(D.snapshot);
				const Array hs = D.snapshot.get("helpers", Array());
				check(bool(D.snapshot.get("bell", false)) && float(D.snapshot.get("bell_t", 0.0f)) == 37.5f && String(D.snapshot.get("costume", "")) == "kid_cat" && hs.size() == 3 &&
								String(Dictionary(hs[2]).get("costume", "")) == "kid_skeleton" && int(Dictionary(hs[2]).get("carry", 0)) == 27,
						"the snapshot holds the bell (bought, 37.5 s into its 90 s recharge), the kid's costume (Black Cat), the Skeleton's 27 candy");
				// T / RB in the setup: the look follows the kid into the snapshot and the save (the next unlocked one
				// after the Cat is the Dragon, and back).
				defend_cycle_costume();
				Dictionary saved1;
				defend_load_night(saved1);
				const bool to_dragon = worn_costume() == "dragon_kid" && String(D.snapshot.get("costume", "")) == "dragon_kid" && String(saved1.get("costume", "")) == "dragon_kid";
				defend_cycle_costume();
				Dictionary saved2;
				defend_load_night(saved2);
				check(to_dragon && worn_costume() == "kid_cat" && String(D.snapshot.get("costume", "")) == "kid_cat" && String(saved2.get("costume", "")) == "kid_cat" && !bool(saved2.get("retried", false)),
						"T / RB cycles the unlocked costumes (Cat, Dragon, Cat) and the snapshot and the save follow it");
			}
			T.snap = D.snapshot.duplicate(true);
			// Things change after the snapshot (a sale, candy spent), then wave 5 marches on a hurt hall, unseen.
			defend_sell(T.barricade_id);
			wallet_ -= 100;
			D.ignore_player = true;
			D.hall_hp = D.hall_max * 0.3f; // below half
			player_->teleport(D.hall + D.fwd * 34.0f + Vector3(0, 0.6f, 0), std::atan2(D.fwd.x, D.fwd.z)); // far out, facing away
			camera_->face_direction(D.fwd);
			camera_->snap();
			defend_start_wave(true);
			{
				// A costume of the kid's own unlocked mid-wave (the profile at 5 waves for it): paid for good. The
				// snapshot's wallet pays too (a retry hands nothing back), the save stays a retry's, and a second
				// unlock is refused without a charge.
				const int w0 = wallet_, s0 = int(D.snapshot.get("wallet", 0));
				D.waves_total += 4;
				String why;
				const bool ok = D.unlock("kid_ghost", &why);
				const bool again = D.unlock("kid_ghost", &why);
				D.waves_total -= 4;
				defend_save_profile();
				Dictionary saved;
				const bool loaded = defend_load_night(saved);
				check(ok && !again && D.unlocked("kid_ghost") && wallet_ == w0 - 150 && int(D.snapshot.get("wallet", -1)) == s0 - 150 && loaded && int(saved.get("wallet", -1)) == s0 - 150 &&
								bool(saved.get("retried", false)),
						vformat("the Bedsheet Ghost unlocked mid-wave: 150 paid once (wallet %d to %d), the snapshot and the save pay it too (%d), the save still a retry's", w0, wallet_,
								int(saved.get("wallet", -1))));
				T.snap["wallet"] = s0 - 150;
			}
			Engine::get_singleton()->set_time_scale(4.0);
			T.phase = 3;
			T.phase_t = 0.0f;
			return;
		}
		case 3: { // the warnings, down to the loss
			Defend &D = *defend_;
			if (D.far_hits < 3) {
				camera_->face_direction(D.fwd); // (the hall behind the camera: the edge arrow)
			}
			if (D.far_hits >= 3 && T.near0 == 0) {
				T.arrow_far = D.arrow_seen;
				T.near0 = 1;
				player_->teleport(D.hall + D.fwd * 12.0f + Vector3(0, 0.6f, 0), std::atan2(-D.fwd.x, -D.fwd.z)); // close, facing the hall
				camera_->face_direction(-D.fwd);
				camera_->snap();
			}
			if (D.warn == 1 && D.phase == Defend::WAVE) {
				T.saw_warn1 = true;
				T.loose_at1 = Math::max(T.loose_at1, D.loose_most);
				T.smoke_at1 = D.smoke_puffs;
			}
			if (D.warn == 2 && D.phase == Defend::WAVE) {
				if (!T.saw_warn2) {
					T.saw_warn2 = true;
					T.hold_t = 8.0f; // (held below a quarter a while: the flicker's dips are random)
				}
				D.invulnerable = T.hold_t > 0.0f;
				T.hold_t -= dt;
				T.loose_at2 = Math::max(T.loose_at2, D.loose_most);
				T.flickers_at2 = D.flickers;
				T.dark_on = T.dark_on || (D.dark_panes && D.dark_panes->is_visible());
			}
			if (D.phase == Defend::LOST) {
				Engine::get_singleton()->set_time_scale(1.0);
				check(D.first_flashes >= 1, vformat("the first hit of the wave flashed the bar and the windows (%d)", D.first_flashes));
				check(T.arrow_far > 0 && D.far_hits >= 3, vformat("hit with the hall behind the camera: the edge arrow (%d frames, %d far hits)", T.arrow_far, D.far_hits));
				check(D.near_hits > 0, vformat("hit with the kid within 25 m: the bar shakes (%d near hits)", D.near_hits));
				check(T.saw_warn1 && T.loose_at1 >= 8 && T.smoke_at1 > 0, vformat("below half: orange, %d shutters loose, %d smoke puffs", T.loose_at1, T.smoke_at1));
				check(T.saw_warn2 && T.loose_at2 == 16 && T.flickers_at2 > 0 && T.dark_on, vformat("below a quarter: red, every shutter loose, the lights flicker (%d dips)", T.flickers_at2));
				check(D.siege.party, "the hall fell: the monsters party");
				T.phase = 4;
				T.phase_t = 0.0f;
			} else if (T.phase_t > 240.0f) {
				check(false, "the hall fell on wave 5");
				defend_test_done();
			}
			return;
		}
		case 4: { // the loss sequence: lights out, then the results
			Defend &D = *defend_;
			if (T.phase_t > 1.0f && !T.lights_out) {
				T.lights_out = true;
				float energy = 0.0f;
				for (const ObjectID &id : D.hall_lights) {
					if (OmniLight3D *o = Object::cast_to<OmniLight3D>(ObjectDB::get_instance(id))) {
						energy += float(o->get_param(Light3D::PARAM_ENERGY));
					}
				}
				check(D.warn == 3 && energy == 0.0f && D.dark_panes->is_visible() && !D.results, "the hall's lights are out (and the results are not up yet)");
			}
			if (!D.results) {
				if (T.phase_t > 15.0f) {
					check(false, "the loss reached the results");
					defend_test_done();
				}
				return;
			}
			const Dictionary r = D.results_data;
			check(menu_kind() == "results" && menu_open_, vformat("the loss sequence reached the results screen after %.1f s", D.timer));
			check(String(r.get("title", "")) == "The monsters are throwing a party in Town Hall.", "\"" + String(r.get("title", "")) + "\"");
			const Array opts = r.get("options", Array());
			String ids;
			for (int64_t i = 0; i < opts.size(); ++i) {
				ids += String(Array(opts[i])[0]) + " ";
			}
			check(ids == "retry_wave new_night main_menu ", "its choices: Try this wave again, New night, Main menu (" + ids + ")");
			check(int(r.get("stars", -1)) == 1 && int(r.get("waves", -1)) == 1 && int(r.get("hall", -1)) == 0 && int(r.get("popped", 0)) > 0 && int(r.get("candy", 0)) > 0,
					vformat("results: %d waves cleared, hall %d, candy %d, %d popped, %d stars (wave 5 reached)", int(r.get("waves", 0)), int(r.get("hall", 0)), int(r.get("candy", 0)), int(r.get("popped", 0)), int(r.get("stars", 0))));
			const Ref<ConfigFile> cfg = profile();
			check(int(cfg->get_value("profile", "stars_spooky", -1)) == 1 && int(cfg->get_value("profile", "waves_cleared_total", -1)) == 1, "the profile keeps the night's star, and the wave total");
			Dictionary saved;
			check(defend_load_night(saved) && bool(saved.get("retried", false)) && int(saved.get("wave", 0)) == 5, "the save is still there (Continue), marked as a retry");
			{
				// The bell is never rung over the results (the party still going on behind them).
				D.bell_t = DEFEND_BELL_RECHARGE;
				const int rings = D.bell_rings;
				check(!defend_ring_bell() && D.bell_rings == rings && D.highlight != Defend::HL_BELL, vformat("the charged bell does not ring over the loss's results (%d monsters still out)", D.live()));
			}
			wear_costume("dragon_kid"); // (the plain look call, not T or the Costumes tab: the snapshot keeps the Black Cat for the retry)
			// The player's own way: the results panel's button (hud.gd's defend_choice signal to the game).
			Object *retry = hud_button("Try this wave again");
			check(retry != nullptr, "the results panel has its Try this wave again button");
			if (retry) {
				retry->emit_signal("pressed");
			} else {
				on_defend_choice("retry_wave");
			}
			check(defend_restart_ && !menu_open_ && menu_kind() != "results", "pressing it closes the results and starts the retry");
			T.frames = 0;
			T.phase = 5;
			T.phase_t = 0.0f;
			return;
		}
		case 5: { // Try this wave again: the snapshot back, exactly
			if (!arena_ready() || !defend_->restored) {
				if (T.phase_t > 40.0f) {
					check(false, "the retry's arena loaded");
					defend_test_done();
				}
				return;
			}
			Defend &D = *defend_;
			Dictionary want = T.snap.duplicate(true);
			want["retried"] = true;
			same(want, D.snapshot, "Try this wave again restores wave 5's snapshot exactly");
			const DefendItem *bl = D.item(T.blaster_id);
			check(D.wave == 5 && D.phase == Defend::SETUP && wallet_ == int(T.snap["wallet"]) && D.hall_hp == float(T.snap["hall_hp"]) && D.hall_max == DEFEND_HALL_HP + 100.0f,
					vformat("wave 5's setup, wallet %d, hall %.0f/%.0f", wallet_, D.hall_hp, D.hall_max));
			check(D.items.size() == 3 && bl && bl->tier == 3 && D.item(T.trap_id) && D.item(T.trap_id)->tier == 2 && D.item(T.barricade_id) && D.kit.size() == 1,
					"the defenses at their tiers (the sold barricade back), the kit");
			check(D.helpers.size() == 3 && D.helpers[0].costume == "dragon_kid" && D.helpers[0].role == HELPER_CREW && D.helpers[1].costume == "kid_cat" && D.helpers[1].role == HELPER_COLLECT,
					"the helpers and their roles");
			check(up_.fire == 1 && D.reinforce == 1 && D.bunk == 1 && D.retried && D.waves_total == 1, "the upgrades; the retry noted; the profile's total not rolled back");
			// Phase 6's perks back with them.
			check(worn_costume() == "kid_cat", "the kid wears the snapshot's costume again (the Black Cat; the Dragon was worn at the loss): " + worn_costume());
			check(D.bell && D.bell_t >= 37.5f && D.bell_t < 60.0f && !D.bell_ready() && D.rope_node && D.cote_node && D.bell_node && !D.bell_meshes.empty(),
					vformat("the bell back, bought and still recharging (%.1f s of 90), its rope and bell-cote up again", D.bell_t));
			{
				const Array hs = D.snapshot.get("helpers", Array());
				const bool cat = D.helpers[1].node && D.helpers[1].node->speed_scale() == PERK_CAT_RUN && D.helpers[0].node && D.helpers[0].node->speed_scale() == 1.0f;
				check(cat && D.helpers[2].costume == "kid_skeleton" && D.carry_cap_of(2) == 30 && D.carry_cap_of(0) == 20 && hs.size() == 3 && int(Dictionary(hs[2]).get("carry", 0)) == 27,
						vformat("the restored Black Cat runs x%.2f (the Dragon x%.2f); the Skeleton's bucket holds %d and came back with 27 (not cut to 20)",
								D.helpers[1].node ? D.helpers[1].node->speed_scale() : 0.0f, D.helpers[0].node ? D.helpers[0].node->speed_scale() : 0.0f, D.carry_cap_of(2)));
			}
			check(D.unlocked("kid_ghost") && wallet_ == int(T.snap["wallet"]), vformat("the Bedsheet Ghost stays unlocked and stays paid for: no refund, no second charge (wallet %d)", wallet_));
			// Win from here: wave 15, popped as it comes.
			D.wave = 15;
			D.ignore_player = true;
			defend_start_wave(true);
			Engine::get_singleton()->set_time_scale(4.0);
			T.phase = 6;
			T.phase_t = 0.0f;
			return;
		}
		case 6: { // the win: the sunrise, then the results
			Defend &D = *defend_;
			pop_all();
			if (!D.results) {
				if (T.phase_t > 300.0f) {
					check(false, "wave 15 won the night");
					defend_test_done();
				}
				return;
			}
			Engine::get_singleton()->set_time_scale(1.0);
			const Dictionary r = D.results_data;
			check(D.phase == Defend::WON && D.won && bool(r.get("won", false)) && menu_kind() == "results", "wave 15 cleared: the night is won, the results");
			const Ref<ShaderMaterial> sky = env_ && env_->get_environment().is_valid() && env_->get_environment()->get_sky().is_valid() ? Ref<ShaderMaterial>(env_->get_environment()->get_sky()->get_material())
																											: Ref<ShaderMaterial>();
			check(D.sun > 0.9f && sky.is_valid() && sky->get_shader_parameter("horizon").get_type() != Variant::NIL, vformat("the sunrise (the sky warmed: %.2f)", D.sun));
			const Array opts = r.get("options", Array());
			String ids;
			for (int64_t i = 0; i < opts.size(); ++i) {
				ids += String(Array(opts[i])[0]) + " ";
			}
			check(ids == "endless retry_night main_menu ", "its choices: Keep going, Retry night, Main menu (" + ids + ")");
			check(int(r.get("stars", -1)) == 2, vformat("2 stars: won, but a wave was tried again (%d)", int(r.get("stars", -1))));
			{
				D.bell_t = DEFEND_BELL_RECHARGE;
				const int rings = D.bell_rings;
				check(!defend_ring_bell() && D.bell_rings == rings, "nor over the sunrise's results");
			}
			Dictionary saved;
			check(!defend_load_night(saved), "the night is over: no save to continue");
			const Ref<ConfigFile> cfg = profile();
			check(bool(cfg->get_value("profile", "won", false)) && int(cfg->get_value("profile", "best_wave_spooky", 0)) == 15 && int(cfg->get_value("profile", "stars_spooky", 0)) == 2 &&
							int(cfg->get_value("profile", "best_wave", 0)) == 15 && int(cfg->get_value("profile", "waves_cleared_total", 0)) == 2,
					"the profile: the first win, best wave 15 and 2 stars on Spooky, every cleared wave counted");
			const Dictionary info = defend_menu_info();
			check(bool(info.get("won", false)) && int(Array(info.get("best", Array()))[1]) == 15, "the menu card reads it back: Endless and Nightmare open");
			on_defend_choice("endless");
			T.phase = 7;
			T.phase_t = 0.0f;
			return;
		}
		case 7: { // Keep going: wave 16, Endless, saved
			Defend &D = *defend_;
			if (T.phase_t < 0.3f) {
				return;
			}
			check(D.phase == Defend::SETUP && D.wave == 16 && D.endless && !menu_open_, "Keep going: wave 16's setup, Endless");
			check(hud_text("_defend_wave") == "Wave 16 (Endless)", "the HUD: \"" + hud_text("_defend_wave") + "\"");
			Dictionary saved;
			check(defend_load_night(saved) && int(saved.get("wave", 0)) == 16 && bool(saved.get("endless", false)), "wave 16's setup saved the night again");
			T.snap = D.snapshot.duplicate(true);
			{
				// A save whose costume is not unlocked in this profile (the Pumpkin wants 35 waves): the kid keeps the
				// unlocked one it wears instead.
				wear_costume("dragon_kid");
				Dictionary alt = T.snap.duplicate(true);
				alt["costume"] = "kid_pumpkin";
				defend_save_night(alt);
				T.snap["costume"] = "dragon_kid";
				check(!D.unlocked("kid_pumpkin"), "(the Pumpkin costume is locked in this profile)");
			}
			on_defend_start("continue", 1);
			T.frames = 0;
			T.phase = 8;
			T.phase_t = 0.0f;
			return;
		}
		case 8: { // Continue: the saved night back, exactly
			if (!arena_ready()) {
				return;
			}
			Defend &D = *defend_;
			same(T.snap, D.snapshot, "Continue brings the saved night back exactly (wave 16, Endless)");
			check(D.restored && D.wave == 16 && D.endless && D.items.size() == 3 && D.helpers.size() == 3, "wave 16, the defenses and the helpers");
			check(worn_costume() == "dragon_kid" && D.bell && D.rope_node, "a saved costume no longer unlocked falls back to the one worn (the Dragon); the bell still up: " + worn_costume());
			// The bell not bought: taken down in place (what a restore of a night without it does), and saved so.
			defend_clear_bell();
			D.bell = false;
			D.bell_t = DEFEND_BELL_RECHARGE;
			check(!D.rope_node && !D.cote_node && !D.bell_node && !D.rope_halo && D.bell_meshes.empty(), "the bell taken down: its rope, cote and looks gone");
			// A sprung trap and a wrapped turret stay that way through a save and a Continue (no free fixes).
			if (DefendItem *trap = D.item(T.trap_id)) {
				trap->trap = DefendItem::SPRUNG;
				trap->trap_t = 1.0f;
			}
			if (DefendItem *bl = D.item(T.blaster_id)) {
				defend_wrap(*bl, -1.0f);
			}
			// The other ten kinds beside them (one of each of the 13 in all), each with the state it can carry: a
			// worn Taffy Patch, a burning Pumpkin Mine (and a used one, gone), a chewed Scarecrow Decoy, a Boing Pad
			// recharging, a Boo Balloon between shouts, a gummed Mortar, a Moonbeam under a boss's timed wrap, and a
			// Porch Lantern beside the Spark Coil (its buff is worked out again, never saved).
			{
				const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
				const float face = std::atan2(D.fwd.x, D.fwd.z);
				const auto at = [&](float f, float r) { return D.hall + D.fwd * f + right * r; };
				for (int &k : T.kind_ids) {
					k = -1;
				}
				T.kind_ids[int(DefenseKind::Blaster)] = T.blaster_id;
				T.kind_ids[int(DefenseKind::SnapTrap)] = T.trap_id;
				T.kind_ids[int(DefenseKind::Barricade)] = T.barricade_id;
				const struct {
					DefenseKind kind;
					float f, r;
				} more[] = { { DefenseKind::Goop, 21.0f, 11.0f }, { DefenseKind::Spark, 22.0f, -9.0f }, { DefenseKind::Lantern, 22.0f, -5.0f }, { DefenseKind::Mortar, 26.0f, 9.0f },
					{ DefenseKind::Moonbeam, 27.0f, -13.0f }, { DefenseKind::Taffy, 19.0f, 1.0f }, { DefenseKind::Boing, 24.0f, 2.5f }, { DefenseKind::Mine, 28.0f, -2.0f },
					{ DefenseKind::Decoy, 31.0f, 8.0f }, { DefenseKind::Boo, 31.0f, -8.0f } };
				for (const auto &m : more) {
					T.kind_ids[int(m.kind)] = put(m.kind, at(m.f, m.r), face);
				}
				T.dead_mine = put(DefenseKind::Mine, at(28.0f, 4.0f), face);
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Taffy)])) {
					it->uses = 5;
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Mine)])) {
					it->trap = DefendItem::CLICK; // (lit)
					it->trap_t = 0.3f;
				}
				if (DefendItem *it = D.item(T.dead_mine)) {
					it->dead = true; // (used: gone at the next step, never saved)
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Decoy)])) {
					it->hp = 17.0f;
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Boing)])) {
					it->cd = boing_stats(1).recharge * 0.5f;
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Boo)])) {
					it->cd = 4.0f;
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Mortar)])) {
					it->gum_t = 6.0f;
				}
				if (DefendItem *it = D.item(T.kind_ids[int(DefenseKind::Moonbeam)])) {
					defend_wrap(*it, 50.0f);
				}
			}
			T.snap = defend_state();
			{
				// Every kind written down with what it carries.
				const Array items = T.snap.get("items", Array());
				std::map<int, Dictionary> by_id;
				bool kinds[DEFENSE_KINDS] = {};
				for (int64_t i = 0; i < items.size(); ++i) {
					const Dictionary e = items[i];
					by_id[int(e.get("id", -1))] = e;
					const int k = int(e.get("kind", -1));
					if (k >= 0 && k < DEFENSE_KINDS) {
						kinds[k] = true;
					}
				}
				int distinct = 0, placed = 0;
				for (int k = 0; k < DEFENSE_KINDS; ++k) {
					distinct += kinds[k] ? 1 : 0;
					placed += T.kind_ids[k] > 0 ? 1 : 0;
				}
				const auto entry = [&](DefenseKind k) { return by_id.count(T.kind_ids[int(k)]) ? by_id[T.kind_ids[int(k)]] : Dictionary(); };
				check(placed == DEFENSE_KINDS && distinct == DEFENSE_KINDS && items.size() == DEFENSE_KINDS && !by_id.count(T.dead_mine),
						vformat("the snapshot holds one of each of the %d kinds (%d items, %d kinds; the used mine left out)", DEFENSE_KINDS, int(items.size()), distinct));
				check(int(entry(DefenseKind::Taffy).get("uses", -1)) == 5 && entry(DefenseKind::Mine).has("fuse") && float(entry(DefenseKind::Decoy).get("hp", -1.0f)) == 17.0f &&
								entry(DefenseKind::Boing).has("cd") && entry(DefenseKind::Boo).has("cd") && entry(DefenseKind::Mortar).has("gum") &&
								float(entry(DefenseKind::Moonbeam).get("wrap", 0.0f)) == 50.0f && bool(entry(DefenseKind::SnapTrap).get("sprung", false)) &&
								float(entry(DefenseKind::Blaster).get("wrap", 0.0f)) == -1.0f && entry(DefenseKind::Barricade).has("hp"),
						"and what each carries: taffy wear, a lit fuse, the decoy's HP, the Boing and Boo timers, goo, both wraps, the sprung trap, the barricade's HP");
			}
			// A save from another format is refused (no Continue on the card), and the night's own save is kept.
			{
				Dictionary other = T.snap.duplicate(true);
				other["version"] = int(T.snap.get("version", 0)) + 1;
				defend_save_night(other);
				Dictionary got;
				check(!defend_load_night(got) && !defend_menu_info().has("save"), "a night saved in another format is refused (no Continue)");
			}
			defend_save_night(T.snap);
			on_defend_start("continue", 1);
			T.frames = 0;
			T.phase = 11;
			T.phase_t = 0.0f;
			return;
		}
		case 11: {
			if (!arena_ready()) {
				return;
			}
			Defend &D = *defend_;
			same(T.snap, D.snapshot, "all 13 kinds come back as they were (a sprung trap, wraps, goo, wear, a lit fuse, the timers, the decoy's HP)");
			check(D.item(T.trap_id) && D.item(T.trap_id)->trap == DefendItem::SPRUNG && D.item(T.blaster_id) && D.item(T.blaster_id)->wrapped, "(the trap still sprung, the Blaster still wrapped)");
			check(!D.bell && !bool(T.snap.get("bell", true)) && !D.rope_node && !D.cote_node && D.bell_meshes.empty(), "a night saved with no bell comes back with none: no rope, no bell-cote");
			{
				// The ones that stand still (the timers have run on since: compared through the snapshot above).
				const DefendItem *taffy = D.item(T.kind_ids[int(DefenseKind::Taffy)]), *decoy = D.item(T.kind_ids[int(DefenseKind::Decoy)]);
				const DefendItem *spark = D.item(T.kind_ids[int(DefenseKind::Spark)]), *lantern = D.item(T.kind_ids[int(DefenseKind::Lantern)]);
				const DefendItem *moon = D.item(T.kind_ids[int(DefenseKind::Moonbeam)]);
				const float reach = spark && lantern ? flat_distance_xz(spark->pos, lantern->pos) : -1.0f;
				check(taffy && taffy->uses == 5 && decoy && decoy->hp == 17.0f && moon && moon->wrapped && !D.item(T.dead_mine),
						"(the taffy still worn, the decoy still chewed, the Moonbeam still wrapped, the used mine still gone)");
				check(spark && lantern && reach <= lantern_stats(lantern->tier).radius && spark->buff_rate == lantern_stats(lantern->tier).rate,
						vformat("the Porch Lantern %.1f m off buffs the Spark Coil again (x%.2f)", reach, spark ? spark->buff_rate : 0.0f));
			}
			{
				// Section 11's "New at the hall": every later defense named once, on its own wave.
				int named[DEFENSE_KINDS] = {};
				for (int w = 2; w <= DEFEND_NIGHT_WAVES; ++w) {
					const String names = defend_unlock_names(w);
					for (int k = 0; k < DEFENSE_KINDS; ++k) {
						const DefenseDef &def = defense_def(DefenseKind(k));
						named[k] += names.contains(def.name) ? 1 : 0;
						if (names.contains(def.name) && def.unlock != w) {
							named[k] += 100; // (named on the wrong wave)
						}
					}
				}
				int later = 0, once = 0;
				for (int k = 0; k < DEFENSE_KINDS; ++k) {
					if (defense_def(DefenseKind(k)).unlock > 1) {
						later++;
						once += named[k] == 1 ? 1 : 0;
					}
				}
				check(later == DEFENSE_KINDS - 3 && once == later,
						vformat("\"New at the hall\" names each of the %d later defenses once, on its unlock wave (%d)", later, once));
			}
			// A new night on Cozy, chosen on the card (hud.gd's defend_start signal to the game).
			if (hud_) {
				hud_->set("_defend_diff", 0);
				hud_->call("_defend_go", "new");
			}
			T.frames = 0;
			T.phase = 9;
			T.phase_t = 0.0f;
			return;
		}
		case 9: {
			if (!arena_ready()) {
				return;
			}
			Defend &D = *defend_;
			check(sky_now() == T.sky0 && moon_now() == T.moon0, "after the sunrise, a new night's sky and moonlight are the night's own again");
			check(D.difficulty == 0 && !D.restored && D.hall_max == 2.0f * DEFEND_HALL_HP && D.hall_hp == D.hall_max && wallet_ == DEFEND_START_CANDY && D.items.empty(),
					vformat("a new night on Cozy: the hall %.0f/%.0f, a fresh wallet", D.hall_hp, D.hall_max));
			check(D.next.budget == int(std::floor(defend_wave_budget(D.wave) * 0.75f)), vformat("Cozy's waves: budget %d for wave %d", D.next.budget, D.wave));
			// Nightmare (open now), started on the wave the last defense unlocks: its "New at the hall".
			int last = 0;
			for (int k = 0; k < DEFENSE_KINDS; ++k) {
				last = Math::max(last, defense_def(DefenseKind(k)).unlock);
			}
			defend_first_wave_ = Math::max(2, last);
			T.unlock_want = 0;
			for (int k = 0; k < DEFENSE_KINDS; ++k) {
				T.unlock_want += defense_def(DefenseKind(k)).unlock == defend_first_wave_ ? 1 : 0;
			}
			on_defend_start("new", 2);
			T.frames = 0;
			T.phase = 10;
			T.phase_t = 0.0f;
			return;
		}
		case 10: {
			if (!arena_ready()) {
				return;
			}
			Defend &D = *defend_;
			check(D.difficulty == 2 && D.hall_max == DEFEND_HALL_HP && D.next.budget == int(std::floor(defend_wave_budget(D.wave) * 1.3f)),
					vformat("Nightmare after the win: hall %.0f, budget %d for wave %d", D.hall_max, D.next.budget, D.wave));
			check(D.unlock_toasts == (T.unlock_want > 0 ? 1 : 0), vformat("\"New at the hall\" on wave %d (%d unlocks then)", D.wave, T.unlock_want));
			const Ref<ConfigFile> cfg = profile();
			check(int(cfg->get_value("profile", "difficulty", -1)) == 2 && int(defend_menu_info().get("difficulty", -1)) == 2, "the card remembers the difficulty");
			// The card's night setup itself (hud.gd): Continue for the saved night, the three difficulties, Endless.
			if (hud_) {
				hud_->set("_defend_diff", -1);
				hud_->call("_defend_menu");
			}
			Object *menu = hud_ ? Object::cast_to<Object>(hud_->get("_menu")) : nullptr;
			Node *menu_node = Object::cast_to<Node>(menu);
			int buttons = 0;
			String texts;
			if (menu_node) {
				const TypedArray<Node> all = menu_node->find_children("*", "Button", true, false);
				for (int64_t i = 0; i < all.size(); ++i) {
					Object *b = all[i];
					buttons++;
					texts += String(b->get("text")) + " | ";
				}
			}
			check(menu_kind() == "sub" && texts.contains("Continue: wave") && texts.contains("> Nightmare <") && texts.contains("Cozy") && texts.contains("Endless | ") &&
							int(hud_->get("_defend_diff")) == 2,
					vformat("the Defend card's night setup: %d buttons (%s)", buttons, texts));
			if (hud_) {
				hud_->call("_close_menu", false);
			}
			defend_test_done();
			return;
		}
	}
}

} // namespace tot
