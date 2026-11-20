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
//
// The Defend profile goes to user://defend_profile_test.cfg (deleted first), never the player's own.

#include "play/festival_defend.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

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
const char *TEST_PROFILE = "user://defend_profile_test.cfg";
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
		defend_profile_path_ = TEST_PROFILE; // (a later --defend-profile= still wins)
	}
	if (FileAccess::file_exists(TEST_PROFILE)) {
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(TEST_PROFILE));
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
		if (FileAccess::file_exists(TEST_PROFILE)) {
			DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(TEST_PROFILE)); // (leave nothing behind)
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
				// The frame loop's mode branches: N (new night), the shop button, the car button.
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
				check(!menu_open_, "the shop button opens no Save the Town shop");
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
	UtilityFunctions::print("DEFEND_TEST unknown test ", T.name, " (plumbing, siege, map)");
	check(false, "a known test");
	finish();
}

} // namespace tot
