// --defend-test=spread and --defend-test=aim (festival_defend_test.cpp dispatches here): the user's asks of
// 2026-11-21 (docs/design/defend-town-hall.md, section 14, items 14 to 16), on the crescent map.
//
//   spread  The footpaths cost what the grass does. The lane fields: DEFEND_LANES of them, every spawn point routed on
//           each, and from one spawn point they cross the fields well apart (and through more than one gate from
//           some). Groups come out scattered round their spawn point: never on a blocked cell or in the build zone, a
//           body's room apart, not all on the point. The same 4 groups of 4 Hoppers marched unseen twice, once with
//           the spread off (the old single file) and once with it on: on, every one reaches the hall, and out in the
//           fields they walk wider (the spread across the way they go) and stack less. Then the dev menu: count x3
//           makes a group of 4 into 12 and a whole wave 3 times the bodies, which still clears (a stand-in pops
//           whatever reaches the hall); health x2.5 and boss health x0.5 on new spawns; the alive cap grows with
//           the count. The panel itself: the real Ctrl+Alt+D opens it (the game told, so the mouse stays free), its
//           + on Enemy count steps x1 to x1.5, and the chord again closes it.
//   aim     The turret view. The kid on a Blaster: the camera goes over the shoulder (the blend reaches 1), the
//           crosshair shows; the view turned onto a held Hopper off to the side: it is under the crosshair, the
//           turret's target, the crosshair red, and holding fire pops hit points off it; turned onto open ground:
//           the point is on the ground, the crosshair plain, and the next ember flies at that point. Off the seat:
//           the usual camera, the crosshair hidden. A Goop Cauldron's glob lands on the crosshair's point, and a
//           Gumball Mortar's volley aims at it.
//   waves   The wave editor (item 20), on its own --defend-waves file: an unwritten wave 1 shows the director's plan
//           (Gremlins only: item 19); written in words and numbers (an unknown kind dropped) it becomes the preview,
//           its groups those kinds only and marked exact; the file has it in words and reads back the same; Cozy
//           scales the counts; the ratio leaves written groups be; the wave spawns exactly what was written and
//           clears; Back to the director's undoes it. Then hud.gd's editor from the dev panel: it opens on the coming
//           wave with a row per entry, + Add enemy and a row's count write the wave, Back undoes it, and Ctrl+Alt+D
//           closes the lot.

#include "play/festival_defend.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/spin_box.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <set>

#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/monster_tiers.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
float flat_s(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

void key_s(Key k, bool pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_physical_keycode(k);
	ev->set_keycode(k);
	ev->set_pressed(pressed);
	Input::get_singleton()->parse_input_event(ev);
}

// Ctrl+Alt+D, pressed and let go, as the keyboard sends it (the modifiers set on the D).
void dev_chord() {
	for (bool down : { true, false }) {
		Ref<InputEventKey> ev;
		ev.instantiate();
		ev->set_physical_keycode(KEY_D);
		ev->set_keycode(KEY_D);
		ev->set_ctrl_pressed(true);
		ev->set_alt_pressed(true);
		ev->set_pressed(down);
		Input::get_singleton()->parse_input_event(ev);
	}
}

// One run's marching numbers: how wide the marchers walk out in the fields, how often one is stacked on another.
struct March {
	double width = 0.0; // the mean, over the samples, of the spread (standard deviation, metres) across the way they go
	int width_n = 0;
	int stacked = 0, samples = 0; // marchers with another within 0.6 m, of those sampled
	int reached = 0, total = 0;
	float t = 0.0f, sample_t = 0.0f;
};

struct SpreadState {
	int phase = 0, frames = 0, step = 0;
	float t = 0.0f, wait = 0.0f;
	March runs[2];
	int run = 0;
	std::vector<Monster *> marchers;
	int a = -1, b = -1, c = -1; // the aim test's turrets: Blaster, Goop, Mortar
	Monster *target = nullptr;
	float hp0 = 0.0f;
	int shots0 = 0, puddles0 = 0, volleys0 = 0, spawned0 = 0, want = 0;
	Vector3 spot;
	std::string shots; // aim_look's --shots-dir (no godot String in a static: it would be built before the engine)
};
SpreadState S;
} // namespace

bool FestivalGame::defend_spread_test(const String &name, float dt, const std::function<void(bool, const String &)> &check) {
	S.frames++;
	S.t += dt;
	if (!defend_ || !defend_->arena || S.frames < 60) {
		if (S.t > 40.0f) {
			check(false, "the arena loaded");
			return true;
		}
		return false;
	}
	Defend &D = *defend_;
	player_->set_bot(true); // (a gamepad plugged into this machine must not walk the kid about)
	player_->bot_input(Vector3(), false, false, false);
	if (S.wait > 0.0f) {
		S.wait -= dt;
		return false;
	}
	const Vector3 right(D.fwd.z, 0.0f, -D.fwd.x);
	const auto open_near = [&](Vector3 p) {
		for (int r = 0; r < 14; ++r) {
			for (int k = 0; k < 16; ++k) {
				const float ang = float(k) * float(Math_TAU) / 16.0f;
				Vector3 q = p + Vector3(std::cos(ang), 0.0f, std::sin(ang)) * (float(r) * 0.6f);
				int x, z;
				if (D.nav.cell_of(q, x, z) && !D.nav.blocked(x, z)) {
					q.y = streamer_->ground(q.x, q.z);
					return q;
				}
			}
		}
		return p;
	};
	const auto clear_all = [&]() {
		for (Monster *m : std::vector<Monster *>(D.alive)) {
			m->on_gone = nullptr;
			m->set_siege(nullptr);
			m->set_physics_process(false);
			m->set_process(false);
			defend_forget(m);
			if (D.boss == m) {
				D.boss = nullptr;
			}
			m->queue_free();
		}
		D.alive.clear();
		D.leaked.clear();
		D.pending.clear();
	};
	const auto group_of = [&](int spawn, int n) {
		DefendGroup g;
		g.spawn = spawn;
		for (int k = 0; k < n; ++k) {
			g.members.push_back(MonsterType::PumpkinHopper);
		}
		return g;
	};

	if (name == "spread") {
		switch (S.phase) {
			case 0: {
				D.ignore_player = true;
				D.invulnerable = true;
				defend_dev_set("ratio", 0.0f); // (the groups below are counted as written; the ratio has its own checks, phase 3)
				// The footpaths cost what the grass does.
				bool flat_cost = !D.flow_cost.empty();
				for (float c : D.flow_cost) {
					flat_cost = flat_cost && c == 1.0f;
				}
				check(flat_cost && DEFEND_PATH_COST == 1.0f, "the footpaths cost what the grass does (no preference: the hedges' gates funnel the monsters)");
				// The lanes: every spawn routed on each; from each spawn point they cross the fields apart.
				int routed = 0, total = 0;
				for (const FlowField &f : D.lanes) {
					for (const Vector3 &s : D.spawns) {
						total++;
						routed += f.distance(s) < FlowField::UNREACHED ? 1 : 0;
					}
				}
				check(int(D.lanes.size()) == DEFEND_LANES && routed == total, vformat("%d lane fields, every spawn point routed on each (%d of %d)", int(D.lanes.size()), routed, total));
				// Each lane's walk from each spawn: where it crosses the middle of the fields (half-way in, by walk), and
				// the gate it comes through.
				double apart = 0.0;
				int apart_n = 0, multi_gate = 0;
				for (size_t s = 0; s < D.spawns.size(); ++s) {
					std::vector<Vector3> mids;
					std::set<int> gates;
					for (const FlowField &f : D.lanes) {
						Vector3 p = D.spawns[s];
						std::vector<Vector3> walk;
						for (int i = 0; i < 600 && flat_s(p, D.hall) > 6.0f; ++i) {
							Vector3 st = f.next(p, D.hall) - p;
							st.y = 0.0f;
							if (st.length() < 0.05f) {
								break;
							}
							p += st.normalized() * Math::min(0.6f, st.length());
							walk.push_back(p);
						}
						if (walk.empty()) {
							continue;
						}
						mids.push_back(walk[walk.size() / 2]);
						int gate = -1;
						for (const Vector3 &q : walk) {
							for (int g = 0; g < int(D.layout.gates.size()) && gate < 0; ++g) {
								if (flat_s(q, D.layout.gates[size_t(g)].pos) < D.layout.gates[size_t(g)].width * 0.5f + 0.3f) {
									gate = g;
								}
							}
						}
						gates.insert(gate);
					}
					for (size_t i = 0; i < mids.size(); ++i) {
						for (size_t j = i + 1; j < mids.size(); ++j) {
							apart += flat_s(mids[i], mids[j]);
							apart_n++;
						}
					}
					multi_gate += gates.size() > 1 ? 1 : 0;
				}
				const float mean_apart = apart_n ? float(apart / apart_n) : 0.0f;
				check(mean_apart > 3.0f, vformat("half-way in, the lanes from one spawn point are %.1f m apart on average", mean_apart));
				check(multi_gate >= 2, vformat("from %d of %d spawn points the lanes come through more than one gate", multi_gate, int(D.spawns.size())));
				// Groups scattered round their spawn points.
				int bad_cell = 0, in_zone = 0, crowded = 0, bodies = 0, off_point = 0;
				float widest = 0.0f;
				for (int k = 0; k < 8; ++k) {
					D.next_group = size_t(k);
					const int before = int(D.alive.size());
					const int s = (k * 5) % int(D.spawns.size());
					defend_spawn_group(group_of(s, 4));
					std::vector<Vector3> ps;
					for (size_t i = size_t(before); i < D.alive.size(); ++i) {
						ps.push_back(D.alive[i]->get_global_position());
					}
					Vector3 mid;
					for (const Vector3 &p : ps) {
						int x, z;
						bad_cell += D.nav.cell_of(p, x, z) && !D.nav.blocked(x, z) ? 0 : 1;
						in_zone += defend_in_build_zone(D.layout, Vector2(p.x, p.z)) ? 1 : 0;
						mid += p / float(Math::max(1, int(ps.size())));
						bodies++;
					}
					for (size_t i = 0; i < ps.size(); ++i) {
						for (size_t j = i + 1; j < ps.size(); ++j) {
							const float d = flat_s(ps[i], ps[j]);
							crowded += d < 1.0f ? 1 : 0;
							widest = Math::max(widest, d);
						}
					}
					off_point += flat_s(mid, D.spawns[size_t(s)]) > 1.5f ? 1 : 0;
				}
				check(bodies == 32 && bad_cell == 0 && in_zone == 0, vformat("8 groups of 4 (%d bodies): none on a blocked cell (%d), none in the build zone (%d)", bodies, bad_cell, in_zone));
				check(crowded == 0 && widest > 2.5f, vformat("a body's room apart (%d pairs closer than 1 m), up to %.1f m between two of a group", crowded, widest));
				check(off_point >= 4, vformat("%d of 8 groups came out away from the spawn point itself (scattered round it)", off_point));
				clear_all();
				D.next_group = 0;
				S.run = 0;
				S.phase = 1;
				return false;
			}
			case 1: {
				// The march, run twice: 0 the spread off (everyone on `flow`, on the point, no weave), 1 on.
				D.spread = S.run == 1;
				S.marchers.clear();
				S.runs[S.run] = March();
				for (int k = 0; k < 4; ++k) {
					D.next_group = size_t(k);
					const int before = int(D.alive.size());
					defend_spawn_group(group_of(2 + k * 2, 4));
					for (size_t i = size_t(before); i < D.alive.size(); ++i) {
						S.marchers.push_back(D.alive[i]);
					}
				}
				S.runs[S.run].total = int(S.marchers.size());
				Engine::get_singleton()->set_time_scale(4.0);
				S.phase = 2;
				return false;
			}
			case 2: {
				March &R = S.runs[S.run];
				R.t += dt;
				R.sample_t -= dt;
				if (R.sample_t <= 0.0f) {
					R.sample_t = 0.5f;
					// Per group (its 4), the spread across its way to the hall, for the ones out in the fields.
					for (int g = 0; g < 4; ++g) {
						std::vector<Vector3> ps;
						for (int k = 0; k < 4; ++k) {
							const size_t i = size_t(g * 4 + k);
							Monster *m = i < S.marchers.size() && D.is_alive(S.marchers[i]) ? S.marchers[i] : nullptr;
							if (m && m->siege_reached_at() < 0.0f) {
								const float left = D.flow.distance(m->get_global_position());
								if (left > 14.0f && left < 50.0f) {
									ps.push_back(m->get_global_position());
								}
							}
						}
						if (ps.size() < 3) {
							continue;
						}
						Vector3 mid;
						for (const Vector3 &p : ps) {
							mid += p / float(ps.size());
						}
						Vector3 way = D.hall - mid;
						way.y = 0.0f;
						way = way.normalized();
						const Vector3 across(-way.z, 0.0f, way.x);
						double var = 0.0;
						for (const Vector3 &p : ps) {
							const float x = (p - mid).dot(across);
							var += x * x / double(ps.size());
						}
						R.width += std::sqrt(var);
						R.width_n++;
						for (size_t i = 0; i < ps.size(); ++i) {
							bool near = false;
							for (size_t j = 0; j < ps.size(); ++j) {
								near = near || (i != j && flat_s(ps[i], ps[j]) < 0.6f);
							}
							R.stacked += near ? 1 : 0;
							R.samples++;
						}
					}
				}
				int reached = 0;
				for (Monster *m : S.marchers) {
					reached += D.is_alive(m) && m->siege_reached_at() >= 0.0f ? 1 : 0;
				}
				R.reached = reached;
				if (reached < R.total && R.t < 120.0f) {
					return false;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				const float w = R.width_n ? float(R.width / R.width_n) : 0.0f;
				UtilityFunctions::print(vformat("DEFEND_TEST spread run %s: %d of %d reached in %.0f s; across the way %.2f m (%d samples), stacked %d of %d", S.run ? "on" : "off", reached,
						R.total, R.t, w, R.width_n, R.stacked, R.samples));
				if (S.run == 1) {
					check(reached == R.total, vformat("with the spread on, every marcher reaches the hall (%d of %d, %.0f s)", reached, R.total, R.t));
				}
				clear_all();
				if (S.run == 0) {
					S.run = 1;
					S.phase = 1;
					return false;
				}
				const March &off = S.runs[0], &on = S.runs[1];
				const float w_off = off.width_n ? float(off.width / off.width_n) : 0.0f, w_on = on.width_n ? float(on.width / on.width_n) : 0.0f;
				const float st_off = off.samples ? float(off.stacked) / float(off.samples) : 0.0f, st_on = on.samples ? float(on.stacked) / float(on.samples) : 0.0f;
				check(on.width_n > 0 && w_on > 1.0f && w_on > w_off * 1.5f, vformat("out in the fields a group walks %.2f m wide across its way (%.2f m with the spread off)", w_on, w_off));
				check(st_on < 0.15f && st_on <= st_off, vformat("and stacks less: %.0f%% within 0.6 m of another (%.0f%% off)", st_on * 100.0f, st_off * 100.0f));
				D.spread = true;
				S.phase = 3;
				return false;
			}
			case 3: {
				// The dev menu: count x3 on a group, the cap, health on new spawns.
				defend_dev_set("count", 3.0f);
				check(defend_dev_cap() == 120 && int(defend_dev_get().get("cap", 0)) == 120, vformat("count x3 raises the alive cap to %d", defend_dev_cap()));
				D.next_group = 0;
				defend_spawn_group(group_of(4, 4));
				check(D.live() == 12, vformat("a group of 4 at count x3 is %d bodies", D.live()));
				clear_all();
				defend_dev_set("count", 1.0f);
				defend_dev_set("hp", 2.5f);
				defend_dev_set("boss_hp", 0.5f);
				Monster *m = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, open_near(D.spawns[0]));
				const float want = defend_tier_hp(tuning(MonsterType::PumpkinHopper).hp, MonsterTier::Normal, D.wave) * 2.5f;
				check(m && std::abs(m->max_hp() - want) < 0.01f, vformat("health x2.5: a Hopper spawns with %.1f HP (%.1f wanted)", m ? m->max_hp() : 0.0f, want));
				Monster *b = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Boss, D.avenues.empty() ? D.spawns[1] : D.avenues[0].front(), DefendBoss::KingPumpkin, 0);
				const float bwant = defend_boss_hp(DefendBoss::KingPumpkin, D.wave) * 0.5f;
				check(b && std::abs(b->max_hp() - bwant) < 0.5f, vformat("boss health x0.5: King Pumpkin spawns with %.0f HP (%.0f wanted)", b ? b->max_hp() : 0.0f, bwant));
				clear_all();
				D.boss = nullptr;
				defend_dev_set("hp", 1.0f);
				defend_dev_set("boss_hp", 1.0f);
				// The spawns-to-health ratio (section 14, item 17), at 1 on wave 6 (Hoppers 2, Gremlins 1, Bats 1,
				// Rattlebones 3, Spiders 2, Mummies 5 HP: a mean of 2.33).
				check(std::abs(float(defend_dev_get().get("ratio_default", 0.0f)) - 0.25f) < 1e-4f && std::abs(float(defend_dev_get().get("count_default", 0.0f)) - 5.0f) < 1e-4f &&
								std::abs(float(defend_dev_get().get("boss_hp_default", 0.0f)) - 0.5f) < 1e-4f && std::abs(defend_dev_count_ - 1.0f) < 1e-4f,
						"the shipped defaults are count x5, boss health x0.5 and ratio 0.25 (item 21), and a test starts from count x1");
				defend_dev_set("ratio", 1.0f);
				D.wave = 6;
				const auto pack = [&](MonsterType t, int n) {
					DefendGroup g = group_of(4, n);
					std::fill(g.members.begin(), g.members.end(), t);
					return g;
				};
				const auto bodies = [&](const DefendGroup &g) {
					clear_all();
					D.next_group = 0;
					defend_spawn_group(g);
					const int got = D.live();
					clear_all();
					return got;
				};
				const int gremlins = bodies(pack(MonsterType::Gremlin, 4)), hoppers = bodies(pack(MonsterType::PumpkinHopper, 4)), mummies = bodies(pack(MonsterType::Mummy, 4));
				check(std::abs(defend_dev_ratio_ - 1.0f) < 1e-4f && gremlins >= 9 && gremlins <= 10 && hoppers >= 4 && hoppers <= 5 && mummies >= 1 && mummies <= 2,
						vformat("ratio 1 on wave 6: a pack of 4 Gremlins (1 HP) comes as %d, Hoppers (2 HP) %d, Mummies (5 HP) %d", gremlins, hoppers, mummies));
				DefendGroup big = pack(MonsterType::Gremlin, 1);
				big.tiers.push_back(MonsterTier::Big);
				check(bodies(big) == 1 && bodies(pack(MonsterType::Mummy, 1)) == 1, "a Big stays one body, and the ratio never takes a pack of one below one");
				defend_dev_set("hp", 0.5f);
				const int half = bodies(pack(MonsterType::PumpkinHopper, 4));
				check(half >= 9 && half <= 10 && defend_dev_cap() == 80, vformat("health x0.5 at ratio 1: the Hopper pack comes as %d (twice), the alive cap %d", half, defend_dev_cap()));
				defend_dev_set("hp", 1.0f);
				defend_dev_set("ratio", 0.0f);
				const int flat = bodies(pack(MonsterType::Gremlin, 4));
				defend_dev_set("ratio", 2.0f);
				const int steep = bodies(pack(MonsterType::Gremlin, 4));
				check(flat == 4 && steep == 16, vformat("the ratio is a setting: 0 leaves the Gremlins' pack at %d, 2 makes it %d (x4, the clamp)", flat, steep));
				defend_dev_set("ratio", float(defend_dev_get().get("ratio_default", 0.0f)));
				// A whole wave at count x3 (wave 3: no boss), a stand-in popping whatever reaches the hall.
				defend_dev_set("count", 3.0f);
				D.wave = 3;
				D.next_ok = false;
				S.spawned0 = D.spawned;
				defend_start_wave(false);
				float n = 0.0f;
				for (const DefendGroup &g : D.plan.groups) {
					n += defend_group_bodies(g, D.wave);
				}
				S.want = int(std::lround(n));
				Engine::get_singleton()->set_time_scale(4.0);
				S.t = 0.0f;
				S.phase = 4;
				return false;
			}
			case 4: {
				for (Monster *m : std::vector<Monster *>(D.alive)) {
					if (m->target_alive() && m->siege_reached_at() >= 0.0f) {
						m->siege_hit(1e6f, m->get_global_position(), 0.0f, false);
					}
				}
				if (D.phase == Defend::WAVE && S.t < 240.0f) {
					return false;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				const int got = D.spawned - S.spawned0;
				check(D.phase != Defend::WAVE && got >= S.want - 3 && got <= S.want + 3,
						vformat("a whole wave 3 at count x3 spawns %d bodies (%d wanted: 3 x its plan, with the ratio) and clears (%.0f s)", got, S.want, S.t));
				check(D.max_live <= D.alive_cap, vformat("never more alive than the raised cap (most %d, cap %d)", D.max_live, D.alive_cap));
				defend_dev_set("count", 1.0f);
				dev_chord();
				S.phase = 5;
				S.wait = 0.2f;
				return false;
			}
			case 5: {
				// The panel itself (hud.gd), opened by the real chord: one step up on the count, then the chord again.
				Control *panel = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_dev_panel"))) : nullptr;
				check(panel && panel->is_visible() && defend_dev_panel_, "Ctrl+Alt+D opens the dev panel (and the game knows: the mouse stays free)");
				if (hud_) {
					Array steps;
					for (float v : { 0.25f, 0.5f, 1.0f, 1.5f, 2.0f }) {
						steps.push_back(v);
					}
					hud_->call("_dev_step", "count", steps, 1);
				}
				check(std::abs(defend_dev_count_ - 1.5f) < 1e-4f, vformat("its + on Enemy count steps x1 to x%.2f", defend_dev_count_));
				dev_chord();
				S.phase = 6;
				S.wait = 0.2f;
				return false;
			}
			case 6: {
				Control *panel = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_dev_panel"))) : nullptr;
				check(panel && !panel->is_visible() && !defend_dev_panel_, "Ctrl+Alt+D again closes it");
				defend_dev_set("count", 1.0f);
				return true;
			}
		}
		return false;
	}

	// ---------------------------------------------------------------- waves (the wave editor: section 14, item 20)
	if (name == "waves") {
		const String path = "user://defend_waves_test.json";
		const auto file_wave = [&](int wave) {
			const Variant v = JSON::parse_string(FileAccess::get_file_as_string(path));
			const Dictionary waves = v.get_type() == Variant::DICTIONARY ? Dictionary(Dictionary(v).get("waves", Dictionary())) : Dictionary();
			return Dictionary(waves.get(String::num_int64(wave), Dictionary()));
		};
		switch (S.phase) {
			case 0: {
				D.ignore_player = true;
				D.invulnerable = true;
				defend_waves_path_ = path;
				if (FileAccess::file_exists(path)) {
					DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(path));
				}
				defend_waves_loaded_ = false;
				// Wave 1 unwritten: the director's plan (Gremlins only since item 19), its entries adding up to its bodies.
				Dictionary g1 = defend_waves_get(1);
				const Array gen = g1.get("generated_entries", Array());
				int sum = 0;
				bool gremlins = !gen.is_empty();
				for (int64_t i = 0; i < gen.size(); ++i) {
					const Dictionary e = gen[i];
					sum += int(e.get("count", 0));
					gremlins = gremlins && int(e.get("type", -1)) == int(MonsterType::Gremlin);
				}
				check(!bool(g1.get("custom", true)) && sum == int(g1.get("generated_bodies", -1)) && sum == D.next.monsters && !D.next.custom,
						vformat("an unwritten wave 1 shows the director's plan: %d bodies in %d entries (the preview's %d)", sum, int(gen.size()), D.next.monsters));
				check(gremlins, "wave 1 is Gremlins (item 19: the pumpkins moved to wave 2)");
				// Written, in words and numbers alike (a kind it does not know is left out).
				Dictionary w;
				w["boss"] = "King Pumpkin";
				Array entries;
				for (int k = 0; k < 3; ++k) {
					Dictionary e;
					e["type"] = k == 0 ? Variant("Hopper") : k == 1 ? Variant(int(MonsterType::Skeleton)) : Variant("Nonsense");
					e["tier"] = k == 1 ? "Big" : "Normal";
					e["count"] = k == 0 ? 6 : 2;
					entries.push_back(e);
				}
				w["entries"] = entries;
				defend_waves_set(1, w);
				check(D.next.custom && D.next.by_tier[0] == 6 && D.next.by_tier[1] == 2 && D.next.by_tier[2] == 0 && D.next.by_tier[3] == 1 && D.next.boss == DefendBoss::KingPumpkin &&
								D.next_line.contains("King Pumpkin"),
						vformat("wave 1 written as 6 Hoppers, 2 Big Rattlebones and King Pumpkin: the preview has Normal %d, Big %d, boss %d (\"%s\")", D.next.by_tier[0], D.next.by_tier[1],
								D.next.by_tier[3], D.next_line));
				bool kinds = true;
				for (const DefendGroup &g : D.next.groups) {
					for (size_t k = 0; k < g.members.size(); ++k) {
						const MonsterTier t = g.tier(k);
						kinds = kinds && (t == MonsterTier::Boss || (g.members[k] == (t == MonsterTier::Big ? MonsterType::Skeleton : MonsterType::PumpkinHopper)));
					}
					kinds = kinds && g.exact == (g.boss == DefendBoss::None);
				}
				check(kinds, vformat("its %d groups are those kinds only, each marked as written", int(D.next.groups.size())));
				// The file: words, so it reads (and edits) by hand.
				const Dictionary f1 = file_wave(1);
				const Array fe = f1.get("entries", Array());
				check(FileAccess::file_exists(path) && String(f1.get("boss", "")) == "King Pumpkin" && fe.size() == 2 &&
								String(Dictionary(fe[1]).get("type", "")) == String(monster_name(MonsterType::Skeleton)) && String(Dictionary(fe[1]).get("tier", "")) == "Big",
						vformat("saved at once to %s in words: %s", path, JSON::stringify(f1)));
				// Read back from the file alone.
				defend_waves_.clear();
				defend_waves_loaded_ = false;
				const Dictionary back = defend_waves_get(1);
				const Array be = back.get("entries", Array());
				check(bool(back.get("custom", false)) && int(back.get("boss", 0)) == int(DefendBoss::KingPumpkin) && be.size() == 2 && int(Dictionary(be[0]).get("count", 0)) == 6 &&
								int(Dictionary(be[1]).get("type", -1)) == int(MonsterType::Skeleton),
						"read back from the file, wave 1 is the same");
				// Cozy scales the written counts (never below one), and the spawns-to-health ratio leaves them be.
				const DefendWavePlan cozy = defend_plan_custom(DefendWaveCustom{ DefendBoss::None, { { MonsterType::Gremlin, MonsterTier::Normal, 6 }, { MonsterType::Bat, MonsterTier::Huge, 1 } } }, 1,
						12, D.seed, 3, defend_difficulty_budget(0));
				check(cozy.by_tier[0] == 5 && cozy.by_tier[2] == 1 && cozy.boss == DefendBoss::None, vformat("on Cozy (x0.75) 6 Gremlins come as %d, 1 Huge Bat as %d", cozy.by_tier[0], cozy.by_tier[2]));
				defend_dev_set("ratio", 1.0f);
				bool exact = true;
				for (const DefendGroup &g : D.next.groups) {
					exact = exact && std::abs(defend_group_bodies(g, 1) - float(g.members.size())) < 1e-4f;
				}
				check(exact, "at ratio 1 every written group comes at its written size");
				// The wave itself: everything popped as soon as it is out.
				S.spawned0 = D.spawned;
				defend_start_wave(false);
				Engine::get_singleton()->set_time_scale(4.0);
				S.t = 0.0f;
				S.phase = 1;
				return false;
			}
			case 1: {
				for (Monster *m : std::vector<Monster *>(D.alive)) {
					if (m->target_alive()) {
						m->siege_hit(1e6f, m->get_global_position(), 0.0f, false);
					}
				}
				if (D.phase != Defend::SETUP && S.t < 120.0f) { // (on to wave 2's setup: the editor below opens on it)
					return false;
				}
				Engine::get_singleton()->set_time_scale(1.0);
				const int hoppers = D.spawned_by[int(MonsterType::PumpkinHopper)][int(MonsterTier::Normal)];
				const int bigs = D.spawned_by[int(MonsterType::Skeleton)][int(MonsterTier::Big)];
				const int boss = D.spawned_by[int(MonsterType::PumpkinHopper)][int(MonsterTier::Boss)];
				check(D.phase == Defend::SETUP && D.wave == 2 && hoppers == 6 && bigs == 2 && boss == 1 && D.spawned - S.spawned0 == 9,
						vformat("the written wave 1 spawned %d Hoppers, %d Big Rattlebones and %d boss (%d in all) and cleared (%.0f s)", hoppers, bigs, boss, D.spawned - S.spawned0, S.t));
				// Back to the director's: gone from the file, unwritten again.
				defend_waves_reset(1);
				const Dictionary g1 = defend_waves_get(1);
				check(!bool(g1.get("custom", true)) && file_wave(1).is_empty() && !defend_plan(1).custom, "back to the director's plan, wave 1 is unwritten (and gone from the file)");
				// The editor itself (hud.gd), from the dev panel.
				dev_chord();
				S.phase = 2;
				S.wait = 0.2f;
				return false;
			}
			case 2: {
				Control *panel = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_dev_panel"))) : nullptr;
				Control *button = panel ? Object::cast_to<Control>(panel->find_child("WaveEditorButton", true, false)) : nullptr;
				check(button != nullptr, "the dev panel has a Wave editor button");
				if (button) {
					button->emit_signal("pressed");
				}
				S.phase = 3;
				S.wait = 0.2f;
				return false;
			}
			case 3: {
				Control *editor = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_wave_panel"))) : nullptr;
				Control *rows = editor ? Object::cast_to<Control>(editor->find_child("WaveRows", true, false)) : nullptr;
				const int wave = hud_ ? int(hud_->get("_wave_n")) : 0;
				const Dictionary d = defend_waves_get(wave);
				check(editor && editor->is_visible() && defend_dev_panel_ && wave == D.wave && rows && rows->get_child_count() == Array(d.get("entries", Array())).size(),
						vformat("it opens on the coming wave (%d) with a row for each of its %d entries (%d rows), the mouse free", wave, int(Array(d.get("entries", Array())).size()),
								rows ? int(rows->get_child_count()) : -1));
				Control *add = editor ? Object::cast_to<Control>(editor->find_child("WaveAdd", true, false)) : nullptr;
				const int before = int(Array(d.get("entries", Array())).size());
				if (add) {
					add->emit_signal("pressed");
				}
				const Dictionary after = defend_waves_get(wave);
				check(bool(after.get("custom", false)) && int(Array(after.get("entries", Array())).size()) == before + 1 && D.next.custom && !file_wave(wave).is_empty(),
						vformat("+ Add enemy writes wave %d with %d entries (the preview and the file follow)", wave, int(Array(after.get("entries", Array())).size())));
				// One row's count, through its SpinBox.
				SpinBox *count = nullptr;
				if (rows && rows->get_child_count() > 0) {
					count = Object::cast_to<SpinBox>(rows->get_child(0)->find_child("Count", false, false));
				}
				if (count) {
					count->set_value(count->get_value() + 3.0);
				}
				const Dictionary bumped = defend_waves_get(wave);
				const Array be = bumped.get("entries", Array());
				check(count && be.size() > 0 && int(Dictionary(be[0]).get("count", 0)) == int(count->get_value()), vformat("its first row's count, set to %d, is the game's", count ? int(count->get_value()) : -1));
				Control *revert = editor ? Object::cast_to<Control>(editor->find_child("WaveRevert", true, false)) : nullptr;
				if (revert) {
					revert->emit_signal("pressed");
				}
				check(!bool(defend_waves_get(wave).get("custom", true)) && !D.next.custom, "Back to the director's plan undoes it");
				dev_chord();
				S.phase = 4;
				S.wait = 0.2f;
				return false;
			}
			case 4: {
				Control *editor = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_wave_panel"))) : nullptr;
				Control *panel = hud_ ? Object::cast_to<Control>(Object::cast_to<Object>(hud_->get("_dev_panel"))) : nullptr;
				check(editor && !editor->is_visible() && panel && !panel->is_visible() && !defend_dev_panel_, "Ctrl+Alt+D closes the dev panel and the wave editor with it");
				if (FileAccess::file_exists(path)) {
					DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(path));
				}
				return true;
			}
		}
		return false;
	}

	// ---------------------------------------------------------------- aim (and aim_look: the same, with stills)
	const bool look = name == "aim_look";
	if (look && S.shots.empty()) {
		const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
		for (int64_t i = 0; i < args.size(); ++i) {
			if (args[i].begins_with("--shots-dir=")) {
				S.shots = args[i].substr(12).utf8().get_data();
			}
		}
	}
	const auto shoot = [&](const char *file) {
		if (!look || S.shots.empty()) {
			return;
		}
		Ref<Image> img = get_viewport()->get_texture()->get_image();
		const String path = String(S.shots.c_str()).path_join(file);
		check(img.is_valid() && img->save_png(path) == OK, String("saved ") + path);
	};
	DefendItem *bl = D.item(S.a);
	const auto put = [&](DefenseKind k, const Vector3 &p) {
		DefendKitItem ki;
		ki.kind = k;
		ki.tier = 1;
		ki.spent = defense_total_cost(k, 1);
		Vector3 at = p;
		at.y = defend_surface(p.x, p.z, p.y);
		DefendItem *it = defend_place(ki, at, 0.0f);
		return it ? it->id : -1;
	};
	// The view turned so the crosshair's ray (from the turret view's camera) runs through `p`.
	const auto look_at_pt = [&](const DefendItem &it, const Vector3 &p) {
		Camera3D *cam = camera_->camera();
		const Vector3 from = cam ? cam->get_global_position() : it.pos + Vector3(0, 2.5f, 0);
		const Vector3 to = p - from;
		// (halfway each frame: the camera itself moves as the view turns, so a full step can overshoot back and forth)
		const float yaw = std::atan2(to.x, to.z), pitch = std::atan2(to.y, Vector2(to.x, to.z).length());
		D.view_yaw += 0.5f * std::atan2(std::sin(yaw - D.view_yaw), std::cos(yaw - D.view_yaw));
		D.view_pitch += 0.5f * (pitch - D.view_pitch);
	};
	switch (S.phase) {
		case 0: {
			D.ignore_player = true;
			D.invulnerable = true;
			const Vector3 base = open_near(D.hall + D.fwd * 16.0f);
			S.a = put(DefenseKind::Blaster, base);
			S.b = put(DefenseKind::Goop, open_near(base + right * 7.0f));
			S.c = put(DefenseKind::Mortar, open_near(base - right * 7.0f));
			check(S.a >= 0 && S.b >= 0 && S.c >= 0, "a Blaster, a Goop Cauldron and a Gumball Mortar on the north lawn");
			defend_man(S.a, true);
			S.wait = 0.8f;
			S.phase = 1;
			return false;
		}
		case 1: {
			check(D.manning == S.a && camera_->aim_view() && camera_->aim_blend() >= 0.999f, vformat("on the Blaster the camera is over the shoulder (blend %.2f)", camera_->aim_blend()));
			check(D.aim_on && D.crosshair >= 0, vformat("the crosshair shows (state %d)", D.crosshair));
			// A held Hopper 12 m off, well to the side of where the turret faces.
			const Vector3 side = Vector3(std::sin(bl->aim + 1.1f), 0.0f, std::cos(bl->aim + 1.1f));
			S.target = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, open_near(bl->pos + side * 12.0f));
			if (S.target) {
				S.target->siege_set_hp(1e4f);
				S.target->siege_hold(true);
			}
			S.phase = 2;
			S.wait = 0.4f; // (it rises)
			return false;
		}
		case 2:
			if (S.target && D.is_alive(S.target)) {
				look_at_pt(*bl, S.target->target_point());
			}
			S.step++;
			if (S.step < 20) {
				return false; // (a few frames for the camera to follow the view)
			}
			check(S.target && D.aim_monster == S.target && bl->target == S.target && D.crosshair == 1,
					vformat("turned onto a Hopper off to the side: it is under the crosshair and the turret's target, the crosshair red (state %d; under it: %s, target: %s, point %.2f m from it)",
							D.crosshair, D.aim_monster == S.target ? "yes" : "no", bl->target == S.target ? "yes" : "no",
							S.target ? D.aim_point.distance_to(S.target->target_point()) : -1.0f));
			shoot("aim_on_hopper.png");
			if (S.target && D.aim_monster != S.target) {
				Camera3D *cam = camera_->camera();
				UtilityFunctions::print(vformat("DEFEND_TEST aim debug: blaster %s, hopper %s (tp %s), point %s, camera %s, view %.2f / %.2f, cam fwd %s", bl->pos, S.target->get_global_position(),
						S.target->target_point(), D.aim_point, cam ? cam->get_global_position() : Vector3(), D.view_yaw, D.view_pitch,
						cam ? -cam->get_global_transform().basis.get_column(2) : Vector3()));
			}
			S.hp0 = S.target ? S.target->hp() : 0.0f;
			S.shots0 = bl->shots;
			key_s(KEY_F, true);
			S.step = 0;
			S.t = 0.0f;
			S.phase = 3;
			return false;
		case 3:
			if (S.target && D.is_alive(S.target)) {
				look_at_pt(*bl, S.target->target_point());
			}
			if (S.t < 2.0f) {
				if (S.t >= 1.0f && S.t - dt < 1.0f) {
					shoot("aim_firing.png");
				}
				return false;
			}
			key_s(KEY_F, false);
			check(S.target && bl->shots > S.shots0 && S.target->hp() < S.hp0,
					vformat("holding fire: %d shots, its hit points %.0f -> %.0f", bl->shots - S.shots0, S.hp0, S.target ? S.target->hp() : 0.0f));
			clear_all(); // (nothing left for the cauldron and the mortar to shoot at on their own)
			S.target = nullptr;
			// Onto open ground the other way.
			S.spot = open_near(bl->pos + Vector3(std::sin(bl->aim - 2.2f), 0.0f, std::cos(bl->aim - 2.2f)) * 9.0f);
			S.phase = 4;
			S.step = 0;
			return false;
		case 4: {
			look_at_pt(*bl, S.spot + Vector3(0, 0.02f, 0));
			S.step++;
			if (S.step < 25) {
				return false;
			}
			const float off = flat_s(D.aim_point, S.spot), up = D.aim_point.y - streamer_->ground(D.aim_point.x, D.aim_point.z);
			check(!D.aim_monster && D.crosshair == 0 && off < 0.8f && std::abs(up) < 0.35f,
					vformat("turned onto open ground: the point is on the ground (%.2f m from the spot, %.2f m above the ground), the crosshair plain (%d)", off, up, D.crosshair));
			shoot("aim_ground.png");
			S.shots0 = bl->shots;
			key_s(KEY_F, true);
			S.phase = 5;
			S.t = 0.0f;
			return false;
		}
		case 5: {
			look_at_pt(*bl, S.spot + Vector3(0, 0.02f, 0));
			if (bl->shots == S.shots0 && S.t < 2.0f) {
				return false; // (until it fires)
			}
			key_s(KEY_F, false);
			const DefendShot *s = nullptr;
			for (const DefendShot &q : D.shots) {
				if (q.owner == S.a && (!s || q.t < s->t)) {
					s = &q;
				}
			}
			const float lined = s ? s->vel.normalized().dot((D.aim_point - s->from).normalized()) : 0.0f;
			check(s && lined > 0.995f, vformat("the next ember flies at the crosshair's point (%.4f)", lined));
			defend_man(S.a, false);
			S.wait = 0.6f;
			S.phase = 6;
			return false;
		}
		case 6: {
			check(D.manning < 0 && !camera_->aim_view() && camera_->aim_blend() <= 0.001f && D.crosshair < 0, "off the seat: the usual camera, the crosshair hidden");
			defend_man(S.b, true);
			S.wait = 0.6f;
			S.phase = 7;
			S.step = 0;
			return false;
		}
		case 7: {
			DefendItem *g = D.item(S.b);
			if (S.step == 0) {
				S.spot = open_near(g->pos + Vector3(std::sin(g->aim + 0.9f), 0.0f, std::cos(g->aim + 0.9f)) * 6.5f); // (once: the aim turns)
			}
			look_at_pt(*g, S.spot + Vector3(0, 0.02f, 0));
			S.step++;
			if (S.step < 25) {
				return false;
			}
			S.puddles0 = D.puddles_made;
			S.shots0 = g->shots;
			key_s(KEY_F, true);
			S.phase = 8;
			S.t = 0.0f;
			return false;
		}
		case 8: {
			DefendItem *g = D.item(S.b);
			look_at_pt(*g, S.spot + Vector3(0, 0.02f, 0));
			if (g->shots > S.shots0) {
				key_s(KEY_F, false); // (one glob)
			}
			if (D.puddles_made == S.puddles0 && S.t < 3.0f) {
				return false;
			}
			float best = 1e9f;
			for (const DefendPuddle &p : D.puddles) {
				best = Math::min(best, flat_s(p.pos, S.spot));
			}
			check(D.puddles_made > S.puddles0 && best < 1.0f, vformat("the Goop Cauldron's glob lands on the crosshair's point (%.2f m off)", best));
			defend_man(S.b, false);
			S.wait = 0.5f;
			S.phase = 9;
			return false;
		}
		case 9:
			defend_man(S.c, true);
			S.wait = 0.6f;
			S.phase = 10;
			S.step = 0;
			return false;
		case 10: {
			DefendItem *mo = D.item(S.c);
			const float r = Math::max(turret_min_range(mo->kind, mo->tier) + 3.0f, 12.0f);
			if (S.step == 0) {
				S.spot = open_near(mo->pos + Vector3(std::sin(mo->aim - 0.6f), 0.0f, std::cos(mo->aim - 0.6f)) * r); // (once: the aim turns)
			}
			look_at_pt(*mo, S.spot + Vector3(0, 0.02f, 0));
			S.step++;
			if (S.step < 25 || (flat_s(D.aim_point, S.spot) > 0.3f && S.step < 300)) {
				return false; // (until the view has settled on it: the camera's arm eases out after the switch)
			}
			S.volleys0 = D.mortar_volleys;
			key_s(KEY_F, true);
			S.phase = 11;
			S.t = 0.0f;
			return false;
		}
		case 11: {
			look_at_pt(*D.item(S.c), S.spot + Vector3(0, 0.02f, 0));
			if (D.mortar_volleys == S.volleys0 && S.t < 4.0f) {
				return false;
			}
			key_s(KEY_F, false);
			if (flat_s(D.mortar_aim, S.spot) >= 1.0f) {
				Camera3D *cam = camera_->camera();
				UtilityFunctions::print(vformat("DEFEND_TEST aim debug: mortar %s, spot %s, point %s, camera %s, cam fwd %s", D.item(S.c)->pos, S.spot, D.aim_point,
						cam ? cam->get_global_position() : Vector3(), cam ? -cam->get_global_transform().basis.get_column(2) : Vector3()));
			}
			check(D.mortar_volleys > S.volleys0 && flat_s(D.mortar_aim, S.spot) < 1.0f, vformat("the Gumball Mortar's volley aims at the crosshair's point (%.2f m off)", flat_s(D.mortar_aim, S.spot)));
			defend_man(S.c, false);
			if (!look) {
				return true;
			}
			// aim_look: a wave at count x3 marching in, seen from high over the north fields and from the usual camera.
			while (!D.items.empty()) {
				defend_remove(D.items.back().id);
			}
			defend_dev_set("count", 3.0f);
			D.wave = 2;
			D.next_ok = false;
			defend_start_wave(false);
			S.t = 0.0f;
			S.phase = 12;
			return false;
		}
		case 12: {
			if (S.t < 24.0f) {
				return false;
			}
			const Vector3 over = D.hall + D.fwd * 30.0f;
			camera_->set_cinematic(true);
			const Vector3 eye = over + Vector3(0, 55.0f, 0) - D.fwd * 18.0f;
			camera_->set_cinematic_pose(Transform3D(Basis::looking_at((over - eye).normalized(), Vector3(0, 1, 0)), eye), 60.0f);
			S.phase = 13;
			S.wait = 0.3f;
			return false;
		}
		case 13:
			shoot("spread_wave_x3_overhead.png");
			camera_->set_cinematic(false);
			S.phase = 14;
			S.wait = 0.5f;
			return false;
		case 14:
			shoot("spread_wave_x3_play.png");
			dev_chord(); // (the dev panel, still showing x3)
			S.phase = 15;
			S.wait = 0.3f;
			return false;
		case 15:
			shoot("dev_panel.png");
			dev_chord();
			defend_dev_set("count", 1.0f);
			return true;
	}
	return false;
}

} // namespace tot
