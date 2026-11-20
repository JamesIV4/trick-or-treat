// --defend-test=<name>: headless checks of Defend Town Hall (docs/design/defend-town-hall.md, section 13), in
// the style of --door-test. Run with --seed=N --stream-fps=60 --no-lightning. They drive the real game loop;
// keys and buttons go in through Input (a key press is parsed like the player's, never short-cut). Prints
// "DEFEND_TEST" lines: each check (OK / FAIL) and a summary, then quits.
//
//   plumbing  mode 2; the arena loaded (a town, its square's gazebo the hall, every other region woods); the walk
//             grid has cells and the flow field reaches the spawn points; nothing of Save the Town is built (no
//             nests, vines, wild monsters, gate or cart); the frame loop's mode branches (N, shop, car); saving is
//             refused (the save path itself is called) and no save file is written; after 30 s, still no
//             monsters (wave 1 waits for the flag).
//   siege     wave 1 started from the flag with the real key (J still spins there, E starts the wave and does not
//             spin); with no player input (the monsters do not see the kid) every monster reaches the hall
//             within 60 s of appearing, its hit points fall and the loss fires; then a fresh night, where a
//             small defend bot clears wave 1 (candy drops, the clear bonus, the profile's wave total).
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
//
// The Defend profile goes to user://defend_profile_test_<name>_<checkout hash>.cfg (deleted first and after), never
// the player's own, and never a file another test or another worktree's run is using.

#include "play/festival_defend.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <map>
#include <string>

#include "play/defend_waves.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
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

float flat_distance_xz(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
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
};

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
}

// A small defender for the siege check: stands by the hall and fires at the nearest wave monster (the game's
// own auto-aim picks the target), spins when one is right on top of the kid.
void FestivalGame::defend_test_bot(float dt) {
	(void)dt;
	std::vector<Damageable *> targets;
	if (defend_) {
		for (Monster *m : defend_->alive) {
			// Normal monsters only: until the defenses merge brings the per-tier flinch rule, every fireball stuns and
			// knocks back a Big, a Huge or a boss, so a bot firing at one pins it in the street for good.
			if (m->target_alive() && m->tier() == MonsterTier::Normal) {
				targets.push_back(m);
			}
		}
	}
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
		if (FileAccess::file_exists(T.profile)) {
			DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(T.profile)); // (leave nothing behind)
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
				check(D.square, "the hall stands on the town square's gazebo");
				check(D.nav.cell_count() > 0 && D.nav.open_count() > 0, vformat("the walk grid has cells (%dx%d, %d open)", D.nav.width(), D.nav.height(), D.nav.open_count()));
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(D.spawns.size() >= 2 && routed == int(D.spawns.size()), vformat("%d spawn points, all routed to the hall by the flow field", int(D.spawns.size())));
				check(infest_.empty(), vformat("no Infestation built (%d)", int(infest_.size())));
				check(freed_.empty(), "no travel gate joined the network");
				check(player_->get_global_position().distance_to(D.kid) < 3.0f, "the kid starts in the square, by the hall");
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
								defend_wave_boss(20) == DefendBoss::KingPumpkin && defend_wave_boss(4) == DefendBoss::None && std::abs(defend_boss_hp(DefendBoss::KingPumpkin, 20) - 480.0f) < 0.01f &&
								std::abs(defend_boss_hp(DefendBoss::Broodmother, 45) - 1500.0f * 1.6f * 1.6f) < 0.1f,
						vformat("bosses on 5, 10, 15 (and every fifth wave after), 1.6x HP each Endless cycle (King Pumpkin %.0f on 20)", defend_boss_hp(DefendBoss::KingPumpkin, 20)));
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

	UtilityFunctions::print("DEFEND_TEST unknown test ", T.name, " (plumbing, siege, tiers, roles, night, lineup)");
	check(false, "a known test");
	finish();
}

} // namespace tot
