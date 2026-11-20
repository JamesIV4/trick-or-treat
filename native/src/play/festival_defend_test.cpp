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
//   build     the rules (tier prices, refunds, the flinch rule, the overlap rule); the hall menu from the door (the
//             Goop Cauldron locked on wave 1, the tabs); a Snap Trap placed on wave 1's busiest lane with the real keys (B,
//             the teal ghost, E) and a Blaster beside the next; refusals (centres on top of each other; 0.8 m off slides;
//             a barricade may overlap a trap); wave 1: the defenses pop monsters, the trap springs and E resets it (urgent),
//             the wallet adds up; sales (an undo in the same setup, 70% after); wave 2: the cauldron's goop slows, a ring of
//             barricades is chewed through; a ring of turret bases round the hall: the one that would close it is refused.
//   look      (windowed, tools\godot_bg.ps1) stills of build mode and the four defenses to native\defend_look\.
//   catalogue, catalogue_look  phase 5's other nine (festival_defend_catalogue_test.cpp).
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
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <map>

#include "play/defend_waves.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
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
	// build
	int lane = 0, trap_id = -1, blaster_id = -1, picked_before = 0, start_wallet = 0, spent_before = 0;
	Vector3 trap_at, blaster_at, lane_dir;
	float trap_yaw = 0.0f, sprung_at = -1.0f;
	bool bot_on = false, reset_done = false;
	int lane_b = -1, slowed_seen = 0, stunned_seen = 0, hall_hits_before = 0, barricades = 0;
};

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
				auto lane_walk = [&](int s) {
					std::vector<Vector3> out;
					Vector3 p = D.spawns[size_t(Math::max(0, s))];
					for (int i = 0; i < 600 && flat_distance_test(p, D.hall) > 6.0f; ++i) {
						const Vector3 q = D.flow.next(p, D.hall);
						Vector3 step = q - p;
						step.y = 0.0f;
						if (step.length() < 0.05f) {
							break;
						}
						p += step.normalized() * Math::min(0.6f, step.length());
						out.push_back(p);
					}
					return out;
				};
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
						if (!bfound && defend_validate(int(DefenseKind::Blaster), walk_b[i] + side * off, 0.0f, true, at, why, slid) && !slid) {
							T.blaster_at = at;
							bfound = true;
						}
					}
				}
				for (size_t i = walk.size(); i-- > 1 && !found && bfound;) {
					const Vector3 w = walk[i];
					if (flat_distance_test(w, T.blaster_at) < blaster_stats(1).range + 2.0f) {
						continue;
					}
					Vector3 dir = walk[i] - walk[i - 1];
					dir.y = 0.0f;
					dir = dir.normalized();
					const Vector3 side(-dir.z, 0, dir.x);
					for (float off : { 0.0f, 0.6f, -0.6f, 1.1f, -1.1f }) {
						const Vector3 c = w + side * off;
						const float yaw = std::atan2(dir.x, dir.z);
						Vector3 at;
						String why;
						bool slid = false;
						if (defend_validate(int(DefenseKind::SnapTrap), c, yaw, true, at, why, slid) && !slid) {
							const Vector3 l = Basis(Vector3(0, 1, 0), yaw).inverse().xform(w - at);
							if (std::abs(l.x) < 1.2f && std::abs(l.z) < 1.2f) {
								T.trap_at = at;
								T.trap_yaw = yaw;
								T.lane_dir = dir;
								found = true;
								break;
							}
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
				// The hall menu from the door.
				T.start_wallet = wallet_;
				const Vector3 across(-D.fwd.z, 0, D.fwd.x);
				const Vector3 at = D.door + across * 1.8f; // (beside the door, out of the flag's reach)
				player_->teleport(Vector3(at.x, streamer_->ground(at.x, at.z) + 0.3f, at.z), std::atan2(-across.x, -across.z));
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
				const Vector3 stand = T.trap_at - T.lane_dir * 3.0f;
				player_->teleport(Vector3(stand.x, streamer_->ground(stand.x, stand.z) + 0.3f, stand.z), std::atan2(T.lane_dir.x, T.lane_dir.z));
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
					if (!D.build_zone_ok(Vector2(stand.x, stand.z))) {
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
					T.bot_on = true; // (the rest are mopped up by the bot: the stub's 14 m ring keeps the Blaster off the plaza)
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
				// Wave 2: the Goop Cauldron unlocks; it takes the Blaster's spot. A ring of barricades round the hall
				// (no way round: they must be chewed through, and the flow field still reaches every spawn).
				on_purchase("def:2");
				if (hud_ && menu_open_) {
					hud_->call("_close_menu", true);
				}
				const bool goop = D.kit.size() == 1 && D.kit[0].kind == DefenseKind::Goop && defend_place_kit(0, T.blaster_at, 0.0f, &why);
				check(goop, vformat("the Goop Cauldron unlocks on wave 2 and is placed (%s)", why));
				D.zone_any = true;
				const int nb = 20;
				for (int k = 0; k < nb; ++k) {
					const float a = (float(k) + 0.5f) * Math_TAU / float(nb);
					const Vector3 c = D.hall + Vector3(std::cos(a), 0, std::sin(a)) * 9.0f;
					Vector3 at;
					bool slid = false;
					const float yaw = std::atan2(std::cos(a), std::sin(a)); // (+Z outward: its long side along the ring)
					if (defend_validate(int(DefenseKind::Barricade), c, yaw, false, at, why, slid)) {
						DefendKitItem ki;
						ki.kind = DefenseKind::Barricade;
						defend_place(ki, at, yaw);
						T.barricades++;
					}
				}
				D.zone_any = false;
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(T.barricades >= nb - 2 && routed == int(D.spawns.size()), vformat("%d barricades ring the hall; every spawn still routes through them (%d of %d)", T.barricades, routed, int(D.spawns.size())));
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
				// Wall everything in: a ring of solid bases round the hall; the one that would close it is refused.
				D.zone_any = true;
				int placed = 0, refused = 0;
				const int n = 24;
				for (int k = 0; k < n; ++k) {
					const float a = float(k) * Math_TAU / float(n);
					const Vector3 c = D.hall + Vector3(std::cos(a), 0, std::sin(a)) * 7.5f;
					Vector3 at;
					bool slid = false;
					if (defend_validate(int(DefenseKind::Blaster), c, 0.0f, true, at, why, slid)) {
						DefendKitItem ki;
						ki.kind = DefenseKind::Blaster;
						defend_place(ki, at, 0.0f);
						placed++;
					} else if (why == "Blocks every path") {
						refused++;
					}
				}
				int routed = 0;
				for (const Vector3 &s : D.spawns) {
					routed += D.flow.distance(s) < FlowField::UNREACHED ? 1 : 0;
				}
				check(refused >= 1 && routed == int(D.spawns.size()), vformat("a ring of bases round the hall: %d placed, %d refused as \"Blocks every path\"; every spawn still routes (%d of %d)", placed,
																		   refused, routed, int(D.spawns.size())));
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
				D.zone_any = false;
				finish();
				return;
			}
		}
		return;
	}
	if (T.name == "catalogue" || T.name == "catalogue_look") { // (phase 5: festival_defend_catalogue_test.cpp)
		if (defend_catalogue_test(T.name, dt, check)) {
			finish();
		}
		return;
	}
	if (T.name == "look") {
		// A review aid for a windowed run (tools\godot_bg.ps1): stages the build loop and saves stills to
		// native\defend_look\ (build mode's teal and red ghosts, the four defenses at tiers 1 and 3, a sprung trap,
		// a turret firing, the hall menu). Checks nothing but that it got through.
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
		const Vector3 out_dir = D.fwd; // (away from the hall, out across the square)
		const Vector3 side(-out_dir.z, 0, out_dir.x);
		const Vector3 base = D.kid + out_dir * 1.5f;
		auto put = [&](DefenseKind k, int tier, const Vector3 &p, float yaw) {
			DefendKitItem ki;
			ki.kind = k;
			ki.tier = tier;
			Vector3 at = p;
			at.y = defend_surface(p.x, p.z, D.kid.y);
			return defend_place(ki, at, yaw)->id;
		};
		const float face = std::atan2(out_dir.x, out_dir.z);
		auto cam = [&](const Vector3 &from, const Vector3 &look) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis(), from).looking_at(look, Vector3(0, 1, 0)), 50.0f);
		};
		switch (T.phase) {
			case 0: {
				D.ignore_player = true;
				D.zone_any = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 2000;
				player_->set_bot(true); // (a gamepad plugged into this machine must not walk the kid off during the stills)
				put(DefenseKind::Blaster, 1, base + out_dir * 6.0f - side * 3.2f, face);
				put(DefenseKind::Goop, 1, base + out_dir * 6.5f + side * 0.6f, face);
				put(DefenseKind::SnapTrap, 1, base + out_dir * 7.5f + side * 4.6f, face);
				put(DefenseKind::Barricade, 1, base + out_dir * 10.0f - side * 0.8f, face);
				DefendKitItem ki;
				ki.kind = DefenseKind::Blaster;
				D.kit.push_back(ki);
				player_->teleport(base + Vector3(0, 0.3f, 0), face);
				camera_->snap();
				defend_build_enter(true);
				T.phase = 1;
				T.wait = 1.5f;
				return;
			}
			case 1:
				shot("01_build_teal");
				// The ghost over the cauldron: red, with its reason.
				{
					const Vector3 goop = base + out_dir * 6.5f + side * 0.6f;
					const Vector3 to = goop - base;
					player_->set_facing(std::atan2(to.x, to.z));
					D.ghost_dist = Vector2(to.x, to.z).length() - 0.2f;
				}
				T.phase = 2;
				T.wait = 0.8f;
				return;
			case 2:
				shot("02_build_red");
				defend_build_enter(false);
				player_->set_facing(face);
				cam(base + out_dir * 1.0f + side * 1.5f + Vector3(0, 3.2f, 0), base + out_dir * 7.0f + Vector3(0, 0.6f, 0));
				T.phase = 3;
				T.wait = 1.0f;
				return;
			case 3:
				shot("03_four_tier1");
				for (size_t i = 0; i < D.items.size(); ++i) {
					const int id = D.items[i].id;
					defend_upgrade(id); // (two upgrades each, paid from the review's wallet)
					defend_upgrade(id);
				}
				T.phase = 4;
				T.wait = 1.2f;
				return;
			case 4:
				shot("04_four_tier3");
				// Close-ups: the Blaster and the cauldron, the trap set, then sprung.
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::Blaster) {
						cam(it.pos + Vector3(std::sin(face + 2.4f), 0, std::cos(face + 2.4f)) * 3.2f + Vector3(0, 1.8f, 0), it.pos + Vector3(0, 1.0f, 0));
					}
				}
				T.phase = 5;
				T.wait = 0.8f;
				return;
			case 5:
				shot("05_blaster_close");
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::Goop) {
						cam(it.pos + Vector3(std::sin(face + 2.6f), 0, std::cos(face + 2.6f)) * 3.0f + Vector3(0, 2.0f, 0), it.pos + Vector3(0, 0.9f, 0));
					}
				}
				T.phase = 6;
				T.wait = 0.8f;
				return;
			case 6:
				shot("06_goop_close");
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::SnapTrap) {
						cam(it.pos + Vector3(std::sin(face + 2.3f), 0, std::cos(face + 2.3f)) * 4.0f + Vector3(0, 2.6f, 0), it.pos);
					}
				}
				T.phase = 7;
				T.wait = 0.8f;
				return;
			case 7:
				shot("07_trap_set");
				for (DefendItem &it : D.items) {
					if (it.kind == DefenseKind::SnapTrap) {
						it.trap = DefendItem::SPRUNG;
						it.trap_t = 1.0f;
						const Vector3 stand = it.pos - side * (TRAP_HALF + 0.8f);
						player_->teleport(stand + Vector3(0, 0.3f, 0), std::atan2(side.x, side.z));
					}
				}
				T.phase = 8;
				T.wait = 0.8f;
				return;
			case 8:
				shot("08_trap_sprung");
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::Barricade) {
						cam(it.pos + Vector3(std::sin(face + 2.5f), 0, std::cos(face + 2.5f)) * 4.0f + Vector3(0, 2.0f, 0), it.pos + Vector3(0, 0.5f, 0));
					}
				}
				T.phase = 9;
				T.wait = 0.8f;
				return;
			case 9:
				shot("09_barricade_close");
				// A wave against them: the turrets fire (seen from above the Blaster, looking out).
				player_->teleport(base + Vector3(0, 0.3f, 0), face);
				for (const DefendItem &it : D.items) {
					if (it.kind == DefenseKind::Blaster) {
						cam(it.pos + Vector3(0, 6.5f, 0) - out_dir * 5.0f + side * 2.0f, it.pos + out_dir * 7.0f);
					}
				}
				defend_start_wave(true);
				T.wave_t = 0.0f;
				T.phase = 10;
				return;
			case 10: {
				T.wave_t += dt;
				bool firing = false;
				for (const DefendShot &s : D.shots) {
					firing = firing || !s.goop;
				}
				if (int(T.wave_t / 2.0f) != int((T.wave_t - dt) / 2.0f)) {
					UtilityFunctions::print(vformat("DEFEND_TEST look: wave %.0f s, %d live, %d shots in the air, %d puddles", T.wave_t, D.live(), int(D.shots.size()), int(D.puddles.size())));
				}
				if (!firing && T.wave_t < 60.0f) {
					return;
				}
				shot("10_turrets_firing");
				T.phase = 11;
				T.wait = 0.25f;
				return;
			}
			case 11:
				shot("11_field_high");
				camera_->set_cinematic(false);
				defend_open_menu();
				T.phase = 12;
				T.wait = 1.0f;
				return;
			case 12:
				shot("12_hall_menu");
				defend_menu_tab(2);
				T.phase = 13;
				T.wait = 0.6f;
				return;
			case 13:
				shot("13_hall_menu_hall");
				check(true, "the stills were taken");
				finish();
				return;
		}
		return;
	}
	UtilityFunctions::print("DEFEND_TEST unknown test ", T.name, " (plumbing, siege, build, look, catalogue, catalogue_look)");
	check(false, "a known test");
	finish();
}

} // namespace tot
