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
//             +15% range but no trap or barricade, the rebuilt flow field keeps the footpath cost); the lanes follow the
//             footpaths through the gates; the hall menu from the door (the Goop Cauldron locked on wave 1, the tabs); a
//             Snap Trap placed on a footpath of wave 1's busiest lane with the real keys (B, the teal ghost, E), snapped
//             along it though the kid faces 35 degrees off, and a Blaster beside the next; refusals (centres on top of each
//             other; 0.8 m off slides; a barricade may overlap a trap); wave 1: the defenses pop monsters, the trap springs
//             and E resets it (urgent), the wallet adds up; sales (an undo in the same setup, 70% after); wave 2: the
//             cauldron's goop slows, barricades across every gate are chewed through; a wall of turret bases across the
//             gates and the south side: the one that would close the last way to the porch is refused; 40 at most.
//   look      (windowed, tools\godot_bg.ps1) stills of build mode on the map to native\defend_look\.
//
// The Defend profile goes to user://defend_profile_test_<pid>.cfg (deleted first and last), never the player's own.

#include "play/festival_defend.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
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
// (one per process: other worktrees run the same checks against the same user:// folder)
String test_profile() {
	return vformat("user://defend_profile_test_%d.cfg", int64_t(OS::get_singleton()->get_process_id()));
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
	if (defend_profile_path_.is_empty()) {
		defend_profile_path_ = test_profile(); // (a later --defend-profile= still wins)
	}
	if (FileAccess::file_exists(test_profile())) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(test_profile()));
	}
}

// A small defender for the siege check: stands by the hall and fires at the nearest wave monster (the game's
// own auto-aim picks the target), spins when one is right on top of the kid.
void FestivalGame::defend_test_bot(float dt) {
	(void)dt;
	std::vector<Damageable *> targets;
	defend_gather(targets);
	const Vector3 pp = player_->get_global_position();
	Damageable *near = nullptr;
	float best = 1e9f;
	for (Damageable *d : targets) {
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
	const auto finish = [&]() {
		UtilityFunctions::print(vformat("DEFEND_TEST %s done: %d checks, %d failures", T.name, T.checks, T.failures));
		Engine::get_singleton()->set_time_scale(1.0);
		const int code = T.failures == 0 ? 0 : 1;
		if (FileAccess::file_exists(test_profile())) {
			DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(test_profile())); // (leave nothing behind)
		}
		delete defend_test_; // (T is gone after this)
		defend_test_ = nullptr;
		get_tree()->quit(code);
	};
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
				for (MonsterType type : { MonsterType::Gremlin, MonsterType::Bat, MonsterType::Skeleton }) {
					for (int s = 0; s < int(D.spawns.size()); ++s) {
						DefendGroup g;
						g.members.assign(2, type);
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
					// Every rebuild keeps the footpaths' cost (the monsters' preference for them).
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
				check(share_a > 0.6f && share_b > 0.6f && gate_a >= 0 && gate_b >= 0,
						vformat("the lanes follow the footpaths: lane %d %.0f%% on them through gate %d, lane %d %.0f%% through gate %d", T.lane, share_a * 100.0f, gate_a, lane_b,
								share_b * 100.0f, gate_b));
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
	UtilityFunctions::print("DEFEND_TEST unknown test ", T.name, " (plumbing, siege, map, build, look)");
	check(false, "a known test");
	finish();
}

} // namespace tot
