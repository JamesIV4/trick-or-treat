// --defend-test=catalogue and --defend-test=catalogue_look (festival_defend_test.cpp dispatches here): phase 5's
// other nine defenses against scripted monsters (through the mode's own spawn path, so tiers and bosses are real,
// most held where they stand), on the crescent map: the stage is a point on one of its footpaths, on a lane, out
// in the open field (the traps lie on the path).
//
//   catalogue      Each of the nine, its core effect, and again at tier 3: the Spark Coil's chain (3, then 5, a
//                  tier-3 stun, flyers); the Gumball Mortar's minimum range, never a flyer, its 3 m burst and
//                  aim, 7 damage, the tier-3 split; the Moonbeam's ramp (1 to 5 a second over 4 s, 7 at tier 2,
//                  the tier-3 slow); the Taffy Patch's slow, its wear (25 / 60), flyers ignored, the tier-3 root;
//                  the Boing Pad's fling (10 / 14 m back up the path), landing damage, recharge, Huge not flung,
//                  the kid's bounce; the Pumpkin Mine (used up, 8 in 3 m, flyers ignored, 16 at tier 3); the
//                  Scarecrow Decoy's taunt (not flyers, not bosses), its HP, the tier-3 straw stun; the Boo
//                  Balloon's pushback (Normals 2.5 s, Bigs 1 s, Huge never), every 8 s at tier 2, 8 m at tier 3;
//                  the Porch Lantern's fire-rate and range buffs. Then 8 Spark Coils and 8 Moonbeams firing at once:
//                  the items step's cost, and no lights anywhere in the shots. With the integrated systems: a Ghost
//                  on a Pumpkin Mine never sets it off, a slowed Spider cannot leap, a boss on a Taffy Patch is
//                  slowed at half strength, a crew helper mans a Spark Coil at x1.75, a Mummy's wrap jams a Moonbeam
//                  (its beam out until fixed), a Slime's goo halves a Spark Coil's rate.
//   catalogue_look (windowed, tools\godot_bg.ps1) stills of the nine at tiers 1 and 3 and their effects, to
//                  native\defend_look\cat_*.png.

#include "play/festival_defend.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
float flat_d(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

// Lights under n (monsters' own looks aside: the check is about the defenses and their shots).
int count_lights(Node *n) {
	if (Object::cast_to<Monster>(n)) {
		return 0;
	}
	int c = Object::cast_to<Light3D>(n) ? 1 : 0;
	for (int i = 0; i < n->get_child_count(); ++i) {
		c += count_lights(n->get_child(i));
	}
	return c;
}

// The catalogue run's own state (one test per process).
struct CatState {
	int phase = 0, frames = 0, step = 0;
	float t = 0.0f, wait = 0.0f, mark = 0.0f;
	Vector3 lane, dir, side; // a point on a lane ~22 m walk out, the way to the hall from it, across it
	int item = -1, item2 = -1;
	std::vector<Monster *> mons;
	std::vector<float> hp0;
	int count0 = 0, count1 = 0, lights0 = 0;
	int pop0 = 0, defpop0 = 0, itpop0 = 0; // the crew pop's ledgers
	float val0 = 0.0f, val1 = 0.0f;
	bool flag0 = false, flag1 = false, flag2 = false;
	std::vector<Vector3> bursts;
	float us_sum = 0.0f, us_max = 0.0f;
	int us_n = 0;
};
CatState S;
} // namespace

bool FestivalGame::defend_catalogue_test(const String &name, float dt, const std::function<void(bool, const String &)> &check) {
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
	// The kid is pinned (a gamepad plugged into this machine must not walk it about).
	player_->set_bot(true);
	player_->bot_input(Vector3(), false, false, false);
	if (S.wait > 0.0f) {
		S.wait -= dt;
		return false;
	}
	// Monsters come through the mode's own spawn path (their tier's scale, capsule and stats, a boss's spec, the
	// Ghost's pass through hedges), then get the test's hit points and are held or let walk.
	auto spawn = [&](MonsterType type, Vector3 p, SiegeTier tier, bool hold, float hp, DefendBoss boss = DefendBoss::None) {
		Monster *m = defend_spawn_monster(type, tier, p, boss);
		if (!m) {
			check(false, "a monster spawned (under the cap of 40 alive)");
			return m;
		}
		if (hp > 0.0f) {
			m->siege_set_hp(hp);
		}
		m->siege_hold(hold);
		return m;
	};
	auto clear_monsters = [&]() {
		for (Monster *m : std::vector<Monster *>(D.alive)) {
			m->on_gone = nullptr;
			m->set_siege(nullptr);
			m->set_physics_process(false);
			m->set_process(false);
			defend_forget(m);
			if (D.boss == m) {
				D.boss = nullptr; // (the HUD's boss bar)
			}
			m->queue_free();
		}
		D.alive.clear();
		D.leaked.clear();
		S.mons.clear();
		S.hp0.clear();
	};
	auto clear_all = [&]() {
		clear_monsters();
		while (!D.items.empty()) {
			defend_remove(D.items.back().id);
		}
		for (DefendShot &s : D.shots) {
			s.node->queue_free();
		}
		D.shots.clear();
	};
	auto put = [&](DefenseKind k, int tier, const Vector3 &p, float yaw) {
		DefendKitItem ki;
		ki.kind = k;
		ki.tier = tier;
		ki.spent = defense_total_cost(k, tier);
		Vector3 at = p;
		at.y = defend_surface(p.x, p.z, p.y);
		return defend_place(ki, at, yaw)->id;
	};
	auto it_of = [&](int id) { return D.item(id); };
	auto on_mine = [&](const Monster *m) { return m && flat_d(m->get_global_position(), S.lane) < TRAP_HALF; }; // (on the stage's trap square)
	auto next = [&](float wait) {
		S.phase++;
		S.step = 0;
		S.wait = wait;
		S.mark = S.t + wait;
	};
	auto since = [&]() { return S.t - S.mark; };
	const float lane_yaw = std::atan2(S.dir.x, S.dir.z);

	if (name == "catalogue") {
		switch (S.phase) {
			case 0: { // the stage: a point on one of the crescent map's footpaths, on a lane, out in the open field
				D.ignore_player = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 1000000;
				S.lights0 = count_lights(D.root);
				// Every spawn point's walk in along the flow field; of its points on a footpath 18 to 40 m (of walking)
				// from the hall, outside the plaza, the one with the most open ground round it (sight lines on the walk
				// grid out to 12 m: the stage reaches 11 m to the side and 18 m back up the lane).
				const DefendLayout &L = D.layout;
				float best_open = -1.0f;
				int best_s = -1;
				for (int s = 0; s < int(D.spawns.size()); ++s) {
					Vector3 p = D.spawns[size_t(s)];
					for (int i = 0; i < 2000 && D.flow.distance(p) > 18.0f; ++i) {
						const Vector3 q = D.flow.next(p, D.hall);
						Vector3 st = q - p;
						st.y = 0.0f;
						if (st.length() < 0.05f) {
							break;
						}
						p += st.normalized() * Math::min(0.5f, st.length());
						const float walk = D.flow.distance(p);
						Vector2 pdir;
						if (walk > 40.0f || i % 4 != 0 || !defend_path_dir(L, Vector2(p.x, p.z), &pdir) || L.plaza.grow(3.0f).has_point(Vector2(p.x, p.z)) ||
								!defend_in_build_zone(L, Vector2(p.x, p.z))) {
							continue;
						}
						float open = 0.0f;
						for (int k = 0; k < 16; ++k) {
							const float a = float(k) * Math_TAU / 16.0f;
							for (float r : { 3.0f, 6.0f, 9.0f, 12.0f }) {
								int cx, cz;
								const Vector3 e = p + Vector3(std::cos(a), 0, std::sin(a)) * r;
								open += D.nav.cell_of(e, cx, cz) && !D.nav.blocked(cx, cz) && D.nav.line(p, e) ? 1.0f : 0.0f;
							}
						}
						open -= 0.05f * std::abs(walk - 26.0f); // (a little closer to the middle of the range)
						if (open > best_open) {
							best_open = open;
							best_s = s;
							S.lane = p;
							Vector3 q2 = D.flow.next(p, D.hall) - p;
							q2.y = 0.0f;
							S.dir = q2.length() > 0.01f ? q2.normalized() : Vector3(D.hall.x - p.x, 0, D.hall.z - p.z).normalized();
						}
					}
				}
				S.side = Vector3(-S.dir.z, 0, S.dir.x);
				player_->teleport(D.kid + Vector3(0, 0.3f, 0), D.kid_yaw);
				check(best_s >= 0 && D.flow.distance(S.lane) < 40.0f && defend_path_dir(L, Vector2(S.lane.x, S.lane.z), nullptr),
						vformat("the stage: on a footpath at (%.1f, %.1f), %.1f m walk from the hall (spawn %d's lane), %.0f of 64 sight lines open", S.lane.x, S.lane.z,
								D.flow.distance(S.lane), best_s, best_open));
				// The catalogue: prices, unlock waves, families.
				const int costs[9] = { 140, 180, 220, 30, 60, 25, 70, 120, 150 }, unlocks[9] = { 4, 6, 10, 2, 4, 6, 6, 8, 8 };
				bool ok = DEFENSE_KINDS == 13;
				for (int k = 0; k < 9; ++k) {
					const DefenseDef &d = defense_def(DefenseKind(int(DefenseKind::Spark) + k));
					ok = ok && d.cost == costs[k] && d.unlock == unlocks[k] && d.name && d.blurb && d.tier_blurb[2];
				}
				check(ok, "the nine are in the catalogue with section 5's prices and unlock waves");
				check(defense_def(DefenseKind::Spark).hits_flyers && !defense_def(DefenseKind::Mortar).hits_flyers && defense_def(DefenseKind::Moonbeam).hits_flyers &&
								defense_def(DefenseKind::Decoy).solid && !defense_def(DefenseKind::Boing).solid,
						"families: the coil and the beam hit flyers, the mortar does not; devices stand on bases, traps lie flat");
				D.wave = 4;
				const int w0 = wallet_;
				on_purchase("def:9"); // a Pumpkin Mine: wave 6
				const bool mine_locked = D.kit.empty() && wallet_ == w0;
				on_purchase("def:4"); // a Spark Coil: wave 4
				check(mine_locked && D.kit.size() == 1 && D.kit[0].kind == DefenseKind::Spark && wallet_ == w0 - 140, "the hall menu unlocks by wave (wave 4: the Spark Coil yes, the Pumpkin Mine not yet)");
				D.kit.clear();
				D.wave = 1;
				if (hud_ && menu_open_) {
					hud_->call("_close_menu", true);
				}
				next(0.3f);
				return false;
			}

			// ---- Spark Coil
			case 1: {
				clear_all();
				S.item = put(DefenseKind::Spark, 1, S.lane + S.side * 4.0f, lane_yaw);
				for (int k = 0; k < 6; ++k) {
					S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.dir * ((float(k) - 2.5f) * 1.5f), SiegeTier::Normal, true, 60.0f));
				}
				S.count0 = D.discharges;
				next(0.0f);
				return false;
			}
			case 2: {
				DefendItem *it = it_of(S.item);
				if (D.discharges == S.count0 && since() < 6.0f) {
					return false;
				}
				int hit = 0;
				for (Monster *m : S.mons) {
					hit += m->siege_hp() < 59.5f ? 1 : 0;
				}
				check(it && it->last_chain == 3 && hit == 3, vformat("Spark Coil tier 1: a discharge chains across %d monsters (3 wanted), %d took 2 damage", it ? it->last_chain : -1, hit));
				check(D.arcs.size() >= 3 && count_lights(D.root) == S.lights0, vformat("its arcs are pooled ribbons (%d), no lights", int(D.arcs.size())));
				defend_upgrade(S.item);
				S.count0 = D.discharges;
				next(0.0f);
				return false;
			}
			case 3: {
				DefendItem *it = it_of(S.item);
				if (D.discharges == S.count0 && since() < 4.0f) {
					return false;
				}
				check(it && it->last_chain == 5, vformat("tier 2: it arcs to %d monsters (5 wanted)", it ? it->last_chain : -1));
				defend_upgrade(S.item);
				S.hp0.clear();
				for (Monster *m : S.mons) {
					S.hp0.push_back(m->siege_hp());
				}
				S.count0 = D.discharges;
				next(0.0f);
				return false;
			}
			case 4: {
				DefendItem *it = it_of(S.item);
				if (D.discharges == S.count0 && since() < 4.0f) {
					return false;
				}
				int three = 0, stunned = 0;
				for (size_t i = 0; i < S.mons.size(); ++i) {
					three += std::abs((S.hp0[i] - S.mons[i]->siege_hp()) - 3.0f) < 0.01f ? 1 : 0;
					stunned += S.mons[i]->siege_stunned() ? 1 : 0;
				}
				check(it && it->last_chain == 5 && three == 5 && stunned >= 5, vformat("tier 3: %d monsters take 3 damage, %d stunned (0.4 s on Normals)", three, stunned));
				clear_monsters();
				S.mons.push_back(spawn(MonsterType::Bat, S.lane + S.side * 4.0f + S.dir * 5.0f, SiegeTier::Normal, true, 50.0f));
				S.count0 = D.discharges;
				next(0.0f);
				return false;
			}
			case 5: {
				DefendItem *it = it_of(S.item);
				if ((D.discharges == S.count0 || since() < 1.0f) && since() < 5.0f) {
					return false;
				}
				check(it && it->last_chain == 1 && S.mons[0]->siege_hp() < 50.0f, vformat("it zaps a Bat (flyers): chain %d, its HP %.0f", it ? it->last_chain : -1, S.mons[0]->siege_hp()));
				next(0.1f);
				return false;
			}

			// ---- Gumball Mortar
			case 6: {
				clear_all();
				const Vector3 m0 = S.lane + S.side * 6.0f;
				S.item = put(DefenseKind::Mortar, 1, m0, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, m0 + S.dir * 6.0f, SiegeTier::Normal, true, 100.0f)); // inside 10 m
				S.mons.push_back(spawn(MonsterType::Bat, m0 - S.dir * 15.0f, SiegeTier::Normal, true, 100.0f)); // a flyer at 15 m
				next(5.0f);
				return false;
			}
			case 7: {
				DefendItem *it = it_of(S.item);
				check(it && it->shots == 0, vformat("Gumball Mortar: no shell at a monster 6 m off or at a flyer 15 m off (%d fired)", it ? it->shots : -1));
				clear_monsters();
				// A spread of sturdy targets round a spot 18 m off (a Bat in the middle of them).
				const Vector3 c = S.lane + S.side * 6.0f - S.dir * 18.0f;
				const float offs[10][2] = { { 0, 0 }, { 1.5f, 0 }, { -1.2f, 1.0f }, { 2.6f, 0.4f }, { 0, -2.4f }, { 3.8f, 0 }, { -4.2f, 0.5f }, { 0.5f, 4.6f }, { -2.0f, -3.4f }, { 5.5f, 2.0f } };
				for (const auto &o : offs) {
					S.mons.push_back(spawn(MonsterType::Mummy, c + S.side * o[0] + S.dir * o[1], SiegeTier::Normal, true, 100.0f));
				}
				S.mons.push_back(spawn(MonsterType::Bat, c + S.side * 0.6f, SiegeTier::Normal, true, 100.0f));
				S.hp0.assign(S.mons.size(), 100.0f);
				S.count0 = D.mortar_bursts;
				next(0.0f);
				return false;
			}
			case 8: {
				if (D.mortar_bursts == S.count0 && since() < 9.0f) {
					return false;
				}
				int inside = 0, outside = 0, wrong = 0;
				for (size_t i = 0; i + 1 < S.mons.size(); ++i) {
					const float d = flat_d(S.mons[i]->get_global_position(), D.mortar_last);
					const float lost = S.hp0[i] - S.mons[i]->siege_hp();
					if (d <= 2.9f) {
						inside++;
						wrong += std::abs(lost - 5.0f) < 0.01f ? 0 : 1;
					} else if (d >= 3.1f) {
						outside++;
						wrong += lost < 0.01f ? 0 : 1;
					}
				}
				const float off = flat_d(D.mortar_last, D.mortar_aim);
				check(D.mortar_bursts > S.count0 && inside >= 1 && outside >= 1 && wrong == 0,
						vformat("its shell bursts in 3 m: %d inside took 5, %d outside took nothing (%d wrong)", inside, outside, wrong));
				check(S.mons.back()->siege_hp() >= 99.99f, "the Bat among them is untouched (never airborne targets)");
				check(off <= mortar_stats(1).scatter + 0.05f, vformat("unmanned it lands %.2f m off its mark (up to 2.5 m: poor aim)", off));
				for (size_t i = 0; i < S.mons.size(); ++i) {
					S.hp0[i] = S.mons[i]->siege_hp();
				}
				defend_upgrade(S.item);
				S.count0 = D.mortar_bursts;
				next(0.0f);
				return false;
			}
			case 9: {
				if (D.mortar_bursts == S.count0 && since() < 6.0f) {
					return false;
				}
				int seven = 0;
				for (size_t i = 0; i + 1 < S.mons.size(); ++i) {
					seven += std::abs((S.hp0[i] - S.mons[i]->siege_hp()) - 7.0f) < 0.01f ? 1 : 0;
				}
				check(seven >= 1, vformat("tier 2: 7 damage a burst (%d hit)", seven));
				defend_upgrade(S.item);
				S.count0 = D.mortar_bursts;
				S.count1 = D.mortar_volleys;
				S.bursts.clear();
				next(0.0f);
				return false;
			}
			case 10: {
				if (D.mortar_bursts != S.count0 + int(S.bursts.size())) {
					S.bursts.push_back(D.mortar_last);
				}
				if (int(S.bursts.size()) < 3 && since() < 8.0f) {
					return false;
				}
				float gap = 1e9f;
				for (size_t a = 0; a < S.bursts.size(); ++a) {
					for (size_t b = a + 1; b < S.bursts.size(); ++b) {
						gap = Math::min(gap, flat_d(S.bursts[a], S.bursts[b]));
					}
				}
				check(S.bursts.size() >= 3 && D.mortar_volleys == S.count1 + 1 && gap >= 2.0f,
						vformat("tier 3: one shell splits into %d bursts at least %.1f m apart", int(S.bursts.size()), S.bursts.size() >= 2 ? gap : 0.0f));
				next(0.1f);
				return false;
			}

			// ---- Moonbeam Lantern
			case 11: {
				clear_all();
				S.item = put(DefenseKind::Moonbeam, 1, S.lane + S.side * 5.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 5.0f + S.dir * 9.0f, SiegeTier::Normal, true, 500.0f));
				next(0.0f);
				return false;
			}
			case 12: {
				DefendItem *it = it_of(S.item);
				if (!it || it->beam_t < 1.0f) {
					if (since() > 6.0f) {
						check(false, "Moonbeam: the beam starts on its target");
						next(0.0f);
					}
					return false;
				}
				S.val0 = it->beam_dealt;
				check(S.val0 > 0.9f && S.val0 < 1.9f && std::abs((500.0f - S.mons[0]->siege_hp()) - it->beam_dealt) < 0.01f,
						vformat("Moonbeam: %.2f damage in its first second (1 growing toward 5 a second: about 1.5)", S.val0));
				next(0.0f);
				return false;
			}
			case 13: {
				DefendItem *it = it_of(S.item);
				if (!it || it->beam_t < 4.6f) {
					return false;
				}
				check(it->beam_peak > 4.9f && it->beam_peak < 5.02f && it->beam_dealt > 13.0f && it->beam_dealt < 15.6f,
						vformat("after 4 s it burns at %.2f a second (5 wanted); %.1f dealt in %.1f s", it->beam_peak, it->beam_dealt, it->beam_t));
				check(it->beam && it->beam->is_visible() && count_lights(D.root) == S.lights0, "the beam shows (a glowing tube, no lights)");
				defend_upgrade(S.item);
				if ((it = it_of(S.item))) {
					it->beam_peak = 0.0f;
				}
				next(0.6f);
				return false;
			}
			case 14: {
				DefendItem *it = it_of(S.item);
				check(it && it->beam_peak > 6.9f && it->beam_peak < 7.02f, vformat("tier 2: it grows to %.2f a second (7)", it ? it->beam_peak : -1.0f));
				check(it && it->beam && it->beam->is_visible(), "the upgraded lantern's beam is rebuilt and shows");
				check(S.mons[0]->siege_slow_factor() > 0.99f, "no slow before tier 3");
				defend_upgrade(S.item);
				next(0.5f);
				return false;
			}
			case 15: {
				check(S.mons[0]->siege_slowed() && std::abs(S.mons[0]->siege_slow_factor() - 0.7f) < 0.01f, vformat("tier 3: its target is slowed to %.2f of its speed (30%%)", S.mons[0]->siege_slow_factor()));
				next(0.1f);
				return false;
			}

			// ---- Taffy Patch
			case 16: {
				clear_all();
				S.item = put(DefenseKind::Taffy, 1, S.lane, lane_yaw);
				const Basis b(Vector3(0, 1, 0), lane_yaw);
				for (int k = 0; k < 24; ++k) {
					const Vector3 o((float(k % 5) - 2.0f) * 0.55f, 0, (float(k / 5) - 2.0f) * 0.55f);
					S.mons.push_back(spawn(k == 0 ? MonsterType::PumpkinHopper : MonsterType::Gremlin, S.lane + b.xform(o), SiegeTier::Normal, true, 50.0f));
				}
				S.mons.push_back(spawn(MonsterType::Bat, S.lane, SiegeTier::Normal, true, 50.0f)); // over it, flying
				next(1.0f);
				return false;
			}
			case 17: {
				DefendItem *it = it_of(S.item);
				int slowed = 0;
				for (size_t i = 0; i + 1 < S.mons.size(); ++i) {
					slowed += std::abs(S.mons[i]->siege_slow_factor() - 0.5f) < 0.01f ? 1 : 0;
				}
				check(it && it->uses == 24 && slowed == 24, vformat("Taffy Patch: 24 monsters on it, %d at half speed, %d counted", slowed, it ? it->uses : -1));
				check(!S.mons.back()->siege_slowed(), "the Bat over it is neither slowed nor counted (flyers ignore traps)");
				check(!S.mons[0]->siege_stunned(), "tier 1 does not root a hopper");
				S.mons.push_back(spawn(MonsterType::Gremlin, S.lane, SiegeTier::Normal, true, 50.0f));
				next(0.4f);
				return false;
			}
			case 18: {
				check(!it_of(S.item) && D.taffy_worn == 1, "the 25th wears it out: it is gone");
				clear_all();
				S.item = put(DefenseKind::Taffy, 2, S.lane, lane_yaw);
				const Basis b(Vector3(0, 1, 0), lane_yaw);
				for (int k = 0; k < 26; ++k) {
					const Vector3 o((float(k % 6) - 2.5f) * 0.45f, 0, (float(k / 6) - 2.0f) * 0.5f);
					S.mons.push_back(spawn(MonsterType::Gremlin, S.lane + b.xform(o), SiegeTier::Normal, true, 50.0f));
				}
				next(1.0f);
				return false;
			}
			case 19: {
				DefendItem *it = it_of(S.item);
				check(it && it->uses == 26, vformat("tier 2 holds on past 25 (%d counted, lasts 60)", it ? it->uses : -1));
				clear_all();
				S.item = put(DefenseKind::Taffy, 3, S.lane, lane_yaw);
				S.mons.push_back(spawn(MonsterType::PumpkinHopper, S.lane + S.side * 0.6f, SiegeTier::Normal, true, 50.0f));
				S.mons.push_back(spawn(MonsterType::Spider, S.lane - S.side * 0.6f, SiegeTier::Normal, true, 50.0f));
				S.mons.push_back(spawn(MonsterType::Gremlin, S.lane + S.dir * 0.6f, SiegeTier::Normal, true, 50.0f));
				next(0.5f);
				return false;
			}
			case 20: {
				if (S.step == 0) {
					check(S.mons[0]->siege_stunned() && S.mons[1]->siege_stunned() && !S.mons[2]->siege_stunned() && S.mons[2]->siege_slowed(),
							"tier 3 roots the hopper and the spider (the gremlin is only slowed)");
					check(S.mons[1]->siege_slowed() && !S.mons[1]->can_leap(), "the Spider on the taffy cannot leap (slowed)");
					// A boss on a tier-1 patch: section 3, slows work on it at half strength (50% becomes 25%).
					clear_all();
					S.item = put(DefenseKind::Taffy, 1, S.lane, lane_yaw);
					S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Boss, true, 5000.0f, DefendBoss::WrappedOne));
					S.step = 1;
					S.wait = 0.6f;
					return false;
				}
				check(S.mons[0]->is_boss() && S.mons[0]->siege_slowed() && std::abs(S.mons[0]->siege_slow_factor() - 0.75f) < 0.01f,
						vformat("a boss on a Taffy Patch is slowed at half strength: %.2f of its speed (0.75; a Normal: 0.5)", S.mons[0]->siege_slow_factor()));
				next(0.1f);
				return false;
			}

			// ---- Boing Pad
			case 21: {
				clear_all();
				S.item = put(DefenseKind::Boing, 1, S.lane, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f));
				S.count0 = D.flings;
				S.val0 = -1.0f;
				next(0.0f);
				return false;
			}
			case 22: {
				if (D.flings > S.count0 && S.val0 < 0.0f) {
					S.val0 = S.t; // (when it was flung)
				}
				if ((D.flings == S.count0 || !D.flung.empty()) && since() < 5.0f) {
					return false;
				}
				check(D.flings == S.count0 + 1 && D.fling_last >= 7.0f && D.fling_last <= 13.0f && D.fling_gain >= 6.0f,
						vformat("Boing Pad: flung %.1f m (10 wanted), %.1f m further to walk to the hall", D.fling_last, D.fling_gain));
				check(std::abs(S.mons[0]->siege_hp() - 99.0f) < 0.01f, vformat("1 damage on landing (HP %.0f)", S.mons[0]->siege_hp()));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f)); // straight onto the recharging pad
				S.count0 = D.flings;
				next(0.0f);
				return false;
			}
			case 23: {
				if (S.t - S.val0 < 3.5f) {
					return false;
				}
				check(D.flings == S.count0, "it is recharging: the next monster on it is not flung at once");
				next(0.0f);
				return false;
			}
			case 24: {
				if (D.flings == S.count0 && since() < 3.0f) {
					return false;
				}
				const float gap = S.t - S.val0;
				check(D.flings == S.count0 + 1 && gap > 3.85f && gap < 4.3f, vformat("then flung once it recharges (%.2f s after the first; 4 s)", gap));
				clear_monsters();
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Huge, true, 100.0f));
				S.count0 = D.flings;
				next(0.0f);
				return false;
			}
			case 25: {
				if (since() < 4.6f) {
					return false;
				}
				check(D.flings == S.count0, "a Huge monster is not flung (Normal and Big only)");
				clear_monsters();
				// The kid drops onto it from 2.5 m up and bounces.
				player_->teleport(S.lane + Vector3(0, 2.8f, 0), lane_yaw);
				S.val1 = 0.0f;
				next(0.0f);
				return false;
			}
			case 26: {
				S.val1 = Math::max(S.val1, player_->get_velocity().y);
				if (since() < 1.6f) {
					return false;
				}
				check(S.val1 > 10.0f, vformat("the kid bounces on it (up at %.1f m/s)", S.val1));
				player_->teleport(D.kid + Vector3(0, 0.3f, 0), D.kid_yaw);
				defend_upgrade(S.item);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Big, true, 100.0f));
				S.count0 = D.flings;
				next(0.3f);
				return false;
			}
			case 27: {
				if ((D.flings == S.count0 || !D.flung.empty()) && since() < 5.0f) {
					return false;
				}
				check(D.flings == S.count0 + 1 && D.fling_last >= 10.0f && D.fling_last <= 17.0f, vformat("tier 2 flings a Big one %.1f m (14 wanted)", D.fling_last));
				defend_upgrade(S.item);
				clear_monsters();
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f));
				S.count0 = D.flings;
				next(0.0f);
				return false;
			}
			case 28: {
				if ((D.flings == S.count0 || !D.flung.empty()) && since() < 5.0f) {
					return false;
				}
				check(D.flings == S.count0 + 1 && std::abs(S.mons[0]->siege_hp() - 97.0f) < 0.01f, vformat("tier 3: 3 damage on landing (HP %.0f)", S.mons[0]->siege_hp()));
				next(0.1f);
				return false;
			}

			// ---- Pumpkin Mine
			case 29: {
				clear_all();
				S.item = put(DefenseKind::Mine, 1, S.lane, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Bat, S.lane, SiegeTier::Normal, true, 100.0f));
				S.mons.push_back(spawn(MonsterType::Ghost, S.lane + S.side * 0.5f, SiegeTier::Normal, true, 100.0f)); // (floats over traps)
				next(1.0f);
				return false;
			}
			case 30: {
				DefendItem *it = it_of(S.item);
				check(it && it->trap == DefendItem::ARMED && S.mons[1]->role().ignores_traps && on_mine(S.mons[1]),
						"Pumpkin Mine: neither a Bat over it nor a Ghost on it sets it off (role flags: they ignore traps)");
				S.mons[1]->vanish(); // (out of the burst check below)
				S.mons.erase(S.mons.begin() + 1);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 2.5f, SiegeTier::Normal, true, 100.0f));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 4.0f, SiegeTier::Normal, true, 100.0f));
				S.count0 = D.mine_bursts;
				next(1.2f);
				return false;
			}
			case 31: {
				check(!it_of(S.item) && D.mine_bursts == S.count0 + 1, "a monster steps on it: it goes off and is used up");
				check(std::abs(S.mons[1]->siege_hp() - 92.0f) < 0.01f && std::abs(S.mons[2]->siege_hp() - 92.0f) < 0.01f && S.mons[3]->siege_hp() > 99.99f && S.mons[0]->siege_hp() > 99.99f,
						vformat("8 damage within 3 m (on it %.0f, 2.5 m off %.0f), none at 4 m (%.0f) or to the Bat (%.0f)", S.mons[1]->siege_hp(), S.mons[2]->siege_hp(), S.mons[3]->siege_hp(),
								S.mons[0]->siege_hp()));
				clear_all();
				S.item = put(DefenseKind::Mine, 3, S.lane, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f));
				next(1.2f);
				return false;
			}
			case 32: {
				check(!it_of(S.item) && std::abs(S.mons[0]->siege_hp() - 84.0f) < 0.01f, vformat("tier 3: 16 damage (HP %.0f)", S.mons[0]->siege_hp()));
				next(0.1f);
				return false;
			}

			// ---- Scarecrow Decoy
			case 33: {
				clear_all();
				S.item = put(DefenseKind::Decoy, 1, S.lane + S.side * 4.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane - S.dir * 3.0f, SiegeTier::Normal, false, 100.0f));
				S.mons.push_back(spawn(MonsterType::Bat, S.lane + S.side * 2.0f, SiegeTier::Normal, false, 100.0f));
				// A real boss (The Wrapped One: its spec set before init), 6.5 m from the decoy, within its 8 m: held, so its
				// feet (which flatten decoys) stay clear of it while the taunt is asked.
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 4.0f - S.dir * 6.5f, SiegeTier::Boss, true, 1000.0f, DefendBoss::WrappedOne));
				S.flag0 = S.flag1 = S.flag2 = false;
				S.count0 = D.decoy_hits;
				next(0.0f);
				return false;
			}
			case 34: {
				S.flag0 = S.flag0 || (S.mons[0]->siege_taunted() && S.mons[0]->siege_blocker() == S.item);
				S.flag1 = S.flag1 || S.mons[1]->siege_taunted();
				S.flag2 = S.flag2 || S.mons[2]->siege_taunted();
				DefendItem *it = it_of(S.item);
				if ((D.decoy_hits < S.count0 + 2) && since() < 14.0f) {
					return false;
				}
				const float d = flat_d(S.mons[0]->get_global_position(), it ? it->pos : Vector3());
				check(S.flag0 && D.decoy_hits >= S.count0 + 2 && it && it->hp < 40.0f, vformat("Scarecrow Decoy: a mummy 5 m off is taunted, walks over (%.1f m from it) and hits it (%d hits, %.0f / 40 HP)",
																							 d, D.decoy_hits - S.count0, it ? it->hp : -1.0f));
				check(!S.flag1 && !S.flag2 && S.mons[2]->is_boss() && flat_d(S.mons[2]->get_global_position(), it ? it->pos : Vector3()) < decoy_stats(1).radius,
						vformat("neither the Bat nor the boss %.1f m off it is taunted", flat_d(S.mons[2]->get_global_position(), it ? it->pos : Vector3())));
				defend_upgrade(S.item);
				check(it_of(S.item) && it_of(S.item)->hp_max >= 79.9f, "tier 2: 80 HP");
				next(0.1f);
				return false;
			}
			case 35: {
				// Only in plain sight: a wall of solid bases between a monster and the decoy and it is not taunted.
				clear_all();
				S.item = put(DefenseKind::Decoy, 1, S.lane + S.side * 4.0f, lane_yaw);
				const Vector3 probe = S.lane - S.side * 2.0f;
				int tid = -1;
				Vector3 tpt;
				const bool open = defend_taunt(probe, tid, tpt);
				std::vector<int> wall;
				for (float o : { -1.5f, 0.0f, 1.5f }) {
					wall.push_back(put(DefenseKind::Lantern, 1, S.lane + S.side * 1.0f + S.dir * o, lane_yaw));
				}
				const bool walled = defend_taunt(probe, tid, tpt);
				for (int w : wall) {
					defend_remove(w);
				}
				check(open && !walled, vformat("the decoy taunts only in plain sight (open: %s; behind a wall of bases: %s)", open ? "yes" : "no", walled ? "yes" : "no"));
				clear_all();
				S.item = put(DefenseKind::Decoy, 3, S.lane + S.side * 4.0f, lane_yaw);
				if (DefendItem *it = it_of(S.item)) {
					it->hp = 3.0f; // (nearly down)
				}
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 1.5f, SiegeTier::Normal, false, 100.0f));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 1.5f - S.dir * 1.5f, SiegeTier::Normal, false, 100.0f));
				S.count0 = D.decoys_down;
				next(0.0f);
				return false;
			}
			case 36: {
				if (D.decoys_down == S.count0 && since() < 14.0f) {
					return false;
				}
				int stunned = 0;
				for (Monster *m : S.mons) {
					stunned += m->siege_stunned() ? 1 : 0;
				}
				check(D.decoys_down == S.count0 + 1 && D.straw_stuns >= 2 && stunned >= 2, vformat("tier 3: torn down, it bursts into straw: %d monsters stunned", stunned));
				next(1.6f);
				return false;
			}
			case 37: {
				int stunned = 0;
				for (Monster *m : S.mons) {
					stunned += m->siege_stunned() ? 1 : 0;
				}
				check(stunned >= 2, vformat("still stunned 1.6 s later (2 s): %d", stunned));
				next(0.6f);
				return false;
			}

			// ---- Boo Balloon
			case 38: {
				clear_all();
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, false, 100.0f));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane - S.dir * 2.5f, SiegeTier::Big, false, 100.0f));
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.dir * 3.0f, SiegeTier::Huge, false, 100.0f)); // (room for its x2.4 body)
				next(1.0f); // (risen, walking)
				return false;
			}
			case 39: {
				S.item = put(DefenseKind::Boo, 1, S.mons[0]->get_global_position() + S.side * 3.0f, lane_yaw);
				S.count0 = D.boos;
				next(0.0f);
				return false;
			}
			case 40: {
				if (D.boos == S.count0) {
					if (since() > 3.0f) {
						check(false, "Boo Balloon: it shouts");
						next(0.0f);
					}
					return false;
				}
				S.val0 = D.flow.distance(S.mons[0]->get_global_position());
				S.val1 = S.t;
				next(0.0f);
				return false;
			}
			case 41: {
				if (S.step == 0 && S.t - S.val1 >= 0.6f) {
					check(S.mons[0]->siege_afraid() && S.mons[1]->siege_afraid() && !S.mons[2]->siege_afraid(), "Boo Balloon: BOO! The Normal and the Big run back, the Huge stands firm");
					S.step = 1;
				}
				if (S.step == 1 && S.t - S.val1 >= 1.4f) {
					check(!S.mons[1]->siege_afraid() && S.mons[0]->siege_afraid(), "the Big stops after 1 s, the Normal keeps running");
					S.step = 2;
				}
				if (S.step == 2 && S.t - S.val1 >= 2.3f) {
					const float d = D.flow.distance(S.mons[0]->get_global_position());
					check(d > S.val0 + 1.0f, vformat("the Normal ran back up the path (%.1f -> %.1f m from the hall)", S.val0, d));
					S.step = 3;
				}
				if (S.step == 3 && S.t - S.val1 >= 2.8f) {
					check(!S.mons[0]->siege_afraid(), "and stops after 2.5 s");
					next(0.0f);
				}
				return false;
			}
			case 42: { // tier 2: every 8 s (held targets so they stay in reach)
				clear_all();
				S.item = put(DefenseKind::Boo, 2, S.lane + S.side * 3.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f));
				S.count0 = D.boos;
				S.val0 = -1.0f;
				next(0.0f);
				return false;
			}
			case 43: {
				if (D.boos == S.count0 + 1 && S.val0 < 0.0f) {
					S.val0 = S.t;
				}
				if (D.boos < S.count0 + 2 && since() < 12.0f) {
					return false;
				}
				const float gap = S.t - S.val0;
				check(D.boos == S.count0 + 2 && std::abs(gap - 8.0f) < 0.15f, vformat("tier 2: BOO! every %.2f s (8)", gap));
				clear_all();
				S.item = put(DefenseKind::Boo, 1, S.lane + S.side * 7.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane, SiegeTier::Normal, true, 100.0f)); // 7 m off
				S.count0 = D.boos;
				next(1.5f);
				return false;
			}
			case 44: {
				check(D.boos == S.count0, "tier 1 does not reach 7 m");
				defend_upgrade(S.item);
				defend_upgrade(S.item);
				next(0.4f);
				return false;
			}
			case 45: {
				const DefendItem *it = it_of(S.item);
				check(D.boos == S.count0 + 1 && it && it->last_hits == 1 && S.mons[0]->siege_afraid(), "tier 3 reaches 8 m: the monster 7 m off is scared");
				next(0.1f);
				return false;
			}

			// ---- Porch Lantern
			case 46: {
				clear_all();
				const Vector3 b0 = S.lane + S.side * 5.0f;
				S.item = put(DefenseKind::Blaster, 1, b0, lane_yaw);
				S.item2 = put(DefenseKind::Blaster, 1, b0 + S.side * 11.0f, lane_yaw); // out of the lantern's reach
				S.mons.push_back(spawn(MonsterType::Mummy, b0 + S.dir * 8.0f, SiegeTier::Normal, true, 100000.0f));
				next(1.5f);
				return false;
			}
			case 47: {
				if (S.step == 0) {
					S.count0 = it_of(S.item) ? it_of(S.item)->shots : 0;
					S.val0 = S.t;
					S.step = 1;
				}
				if (S.t - S.val0 < 4.0f) {
					return false;
				}
				S.count1 = (it_of(S.item) ? it_of(S.item)->shots : 0) - S.count0; // shots in 4 s without
				put(DefenseKind::Lantern, 1, it_of(S.item)->pos + S.side * 2.5f, lane_yaw);
				next(0.5f);
				return false;
			}
			case 48: {
				if (S.step == 0) {
					S.count0 = it_of(S.item) ? it_of(S.item)->shots : 0;
					S.val0 = S.t;
					S.step = 1;
				}
				if (S.t - S.val0 < 4.0f) {
					return false;
				}
				const DefendItem *b = it_of(S.item), *far = it_of(S.item2);
				const int with = (b ? b->shots : 0) - S.count0;
				check(S.count1 >= 5 && S.count1 <= 7 && with >= 7 && with <= 9, vformat("Porch Lantern: a Blaster fires %d shots in 4 s, %d beside the lantern (1.5 a second; 25%% faster: 1.875)", S.count1, with));
				check(b && std::abs(defend_turret_rate(*b) - 1.875f) < 0.001f && std::abs(defend_turret_range(*b) - 14.0f) < 0.001f && far && std::abs(defend_turret_rate(*far) - 1.5f) < 0.001f,
						"its rate is 1.875 (range unchanged); a Blaster 11 m off is not boosted");
				for (DefendItem &l : D.items) {
					if (l.kind == DefenseKind::Lantern) {
						defend_upgrade(l.id);
					}
				}
				next(0.2f);
				return false;
			}
			case 49: {
				const DefendItem *b = it_of(S.item);
				check(b && std::abs(defend_turret_rate(*b) - 2.025f) < 0.001f && std::abs(defend_turret_range(*b) - 15.4f) < 0.001f, "tier 2: 35% faster and 10% more range (2.025 a second, 15.4 m)");
				if (DefendItem *bb = it_of(S.item)) {
					// The bonuses together (the one formula, defend_turret_range / _rate): the same Blaster up on the porch deck
					// (x1.15 range) with a crew helper on it (x1.75 rate) beside the tier-2 lantern. (Set for the sums only.)
					bb->porch = true;
					bb->crew = 0;
					const float r = defend_turret_range(*bb), f = defend_turret_rate(*bb);
					bb->porch = false;
					bb->crew = -1;
					check(std::abs(r - 14.0f * DEFEND_PORCH_RANGE * 1.1f) < 0.001f && std::abs(f - 1.5f * 1.35f * MANNED_BOOST) < 0.001f,
							vformat("with the porch and a crew helper too: %.2f m (14 x 1.15 x 1.1) and %.3f a second (1.5 x 1.35 x 1.75)", r, f));
				}
				for (DefendItem &l : D.items) {
					if (l.kind == DefenseKind::Lantern) {
						defend_upgrade(l.id);
					}
				}
				next(0.5f);
				return false;
			}
			case 50: {
				if (S.step == 0) {
					S.count0 = it_of(S.item) ? it_of(S.item)->shots : 0;
					S.val0 = S.t;
					S.step = 1;
				}
				if (S.t - S.val0 < 4.0f) {
					return false;
				}
				const DefendItem *b = it_of(S.item);
				const int with = (b ? b->shots : 0) - S.count0;
				check(b && std::abs(defend_turret_rate(*b) - 2.25f) < 0.001f && with >= 8 && with <= 10, vformat("tier 3: 50%% faster (%d shots in 4 s; 9 wanted)", with));
				next(0.1f);
				return false;
			}

			// ---- the frame cost: 8 Spark Coils and 8 Moonbeams firing at once
			case 51: {
				clear_all();
				const Vector3 c = S.lane + S.side * 6.0f;
				for (int k = 0; k < 16; ++k) {
					const float a = float(k) * Math_TAU / 16.0f;
					const Vector3 p = c + Vector3(std::cos(a), 0, std::sin(a)) * 7.0f;
					put(k % 2 ? DefenseKind::Moonbeam : DefenseKind::Spark, 3, p, a + Math_PI);
				}
				for (int k = 0; k < 16; ++k) {
					const float a = float(k) * Math_TAU / 16.0f + 0.2f;
					S.mons.push_back(spawn(k % 4 == 0 ? MonsterType::Bat : MonsterType::Mummy, c + Vector3(std::cos(a), 0, std::sin(a)) * (1.2f + float(k % 3) * 1.3f), SiegeTier::Big, true,
							1e6f));
				}
				S.us_sum = S.us_max = 0.0f;
				S.us_n = 0;
				S.count0 = D.discharges;
				next(1.5f);
				return false;
			}
			case 52: {
				S.us_sum += D.items_us;
				S.us_max = Math::max(S.us_max, D.items_us);
				S.us_n++;
				if (since() < 4.0f) {
					return false;
				}
				int beams = 0;
				for (const DefendItem &it : D.items) {
					beams += it.kind == DefenseKind::Moonbeam && it.beam && it.beam->is_visible() ? 1 : 0;
				}
				const float avg = S.us_sum / float(Math::max(1, S.us_n));
				check(beams == 8 && D.discharges - S.count0 >= 16, vformat("8 Spark Coils and 8 Moonbeams firing at once (%d beams on, %d discharges in 4 s)", beams, D.discharges - S.count0));
				check(avg < 1500.0f, vformat("the defenses' step costs %.0f us a frame on average (max %.0f) with all 16 firing", avg, S.us_max));
				check(count_lights(D.root) == S.lights0, vformat("no lights in any shot, arc or beam (%d, as before: the flag's own)", count_lights(D.root)));
				UtilityFunctions::print(vformat("DEFEND_TEST catalogue: frame cost avg %.0f us, max %.0f us over %d frames; %d arcs pooled", avg, S.us_max, S.us_n, int(D.arcs.size())));
				clear_all();
				next(0.1f);
				return false;
			}

			// ---- the crew (section 7) on a Spark Coil: a hired helper mans it from its stool, at x1.75
			case 53: {
				S.item = put(DefenseKind::Spark, 1, S.lane + S.side * 4.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::PumpkinHopper, S.lane + S.side * 4.0f + S.dir * 5.0f, SiegeTier::Huge, true, 1e6f)); // (never flinches)
				String why;
				const bool hired = D.helpers.empty() ? D.hire("dragon_kid", &why) : true;
				check(hired && !D.helpers.empty(), "a helper hired for the crew check " + why);
				next(0.0f);
				return false;
			}
			case 54: {
				if (D.helpers.empty() || (D.helpers[0].mode == DefendHelper::OUT && since() < 12.0f)) {
					return false;
				}
				const DefendItem *it = it_of(S.item);
				Vector3 post = it->pos - S.side * 2.5f;
				post.y = defend_surface(post.x, post.z, it->pos.y);
				D.helpers[0].node->place(post, lane_yaw);
				D.set_role(0, HELPER_CREW);
				next(0.0f);
				return false;
			}
			case 55: {
				const DefendItem *it = it_of(S.item);
				const DefendHelper &H = D.helpers[0];
				if (!(it->crew == 0 && H.node->seated()) && since() < 15.0f) {
					return false;
				}
				const float off = it->model.seat ? H.node->get_global_position().distance_to(it->model.seat->get_global_position()) : 99.0f;
				check(it->crew == 0 && H.crew_on == it->id && H.node->seated() && off < 0.05f,
						vformat("a crew helper mans the Spark Coil: seated on its stool (%.2f m off) %.1f s after being set to Crew", off, since()));
				S.count0 = it->shots;
				S.val0 = -1.0f;
				next(0.0f);
				return false;
			}
			case 56: {
				const DefendItem *it = it_of(S.item);
				if (S.step == 1) {
					// A crew-manned pop counts like any other: the night's popped (the results, the score) and the
					// defenses' own ledger, credited to this coil.
					if (D.popped == S.pop0 && since() < 6.0f) {
						return false;
					}
					check(it && it->crew == 0 && D.popped == S.pop0 + 1 && D.def_pops == S.defpop0 + 1 && it->pops == S.itpop0 + 1,
							vformat("a pop by the crew-manned coil counts in the night's popped (%d, was %d) and to the coil (%d)", D.popped, S.pop0, it ? it->pops : -1));
					D.set_role(0, HELPER_FOLLOW); // (off the seat: it follows the kid by the hall)
					clear_all();
					next(0.5f);
					return false;
				}
				if (it->shots > S.count0 && S.val0 < 0.0f) {
					S.val0 = it->cd; // (right after a discharge: the gap to the next)
				}
				if (since() < 4.0f) {
					return false;
				}
				const float want = 1.0f / (turret_base_rate(DefenseKind::Spark, 1) * MANNED_BOOST);
				check(S.val0 > 0.0f && std::abs(S.val0 - want) < 0.03f && it->crew_shots >= it->shots - S.count0 && it->crew_shots > 0 &&
								std::abs(defend_turret_rate(*it) - turret_base_rate(DefenseKind::Spark, 1) * MANNED_BOOST) < 1e-4f,
						vformat("manned by the helper it discharges at x1.75: %.3f s apart (want %.3f; 1.6 unmanned), %d crew shots", S.val0, want, it->crew_shots));
				// A frail Gremlin beside the held hopper: the next discharge's chain pops it.
				S.pop0 = D.popped;
				S.defpop0 = D.def_pops;
				S.itpop0 = it->pops;
				S.mons.push_back(spawn(MonsterType::Gremlin, S.lane + S.side * 4.0f + S.dir * 4.0f, SiegeTier::Normal, true, 1.0f));
				S.step = 1;
				S.mark = S.t;
				return false;
			}

			// ---- the hooks on the new turrets: a Mummy's wrap jams a Moonbeam (its beam goes out), goo halves a rate
			case 57: {
				S.item = put(DefenseKind::Moonbeam, 1, S.lane + S.side * 5.0f, lane_yaw);
				S.mons.push_back(spawn(MonsterType::Mummy, S.lane + S.side * 5.0f + S.dir * 9.0f, SiegeTier::Normal, true, 500.0f));
				next(0.0f);
				return false;
			}
			case 58: {
				DefendItem *it = it_of(S.item);
				if ((!it || it->beam_t < 1.0f) && since() < 6.0f) {
					return false;
				}
				check(it && it->beam && it->beam->is_visible() && D.beams_on == 1, "the Moonbeam's beam is on (the hum's count: 1)");
				// The Tank's landed grab, through the role hook (as a Mummy at the turret would land it).
				S.count0 = D.wrapped_turrets;
				D.siege.hit_turret(*S.mons[0], it->pos + Vector3(0, 1.0f, 0), MonsterRole::Tank);
				S.val0 = it->beam_dealt;
				next(1.2f);
				return false;
			}
			case 59: {
				DefendItem *it = it_of(S.item);
				check(it && it->wrapped && D.wrapped_turrets == S.count0 + 1 && it->wrap_node && !it->beam->is_visible() && D.beams_on == 0 && std::abs(it->beam_dealt - S.val0) < 1e-4f,
						vformat("a Mummy's wrap jams the Moonbeam: bandaged, its beam out, %.2f dealt since (0)", it ? it->beam_dealt - S.val0 : -1.0f));
				defend_unjam(S.item, true);
				// A Slime's goo on a Spark Coil: half its rate while it lasts.
				S.item2 = put(DefenseKind::Spark, 1, S.lane + S.side * 9.0f, lane_yaw);
				D.siege.hit_turret(*S.mons[0], it_of(S.item2)->pos, MonsterRole::Gummer);
				const DefendItem *sp = it_of(S.item2);
				check(sp && sp->gum_t > 7.9f && std::abs(defend_turret_rate(*sp) - 0.5f * turret_base_rate(DefenseKind::Spark, 1)) < 1e-4f,
						vformat("a Slime's goo on a Spark Coil halves its rate (%.3f a second)", sp ? defend_turret_rate(*sp) : -1.0f));
				S.val0 = it ? it->beam_dealt : 0.0f;
				next(1.5f);
				return false;
			}
			case 60: {
				const DefendItem *it = it_of(S.item);
				check(it && !it->wrapped && it->beam && it->beam->is_visible() && it->beam_dealt > S.val0 + 0.5f,
						vformat("fixed, its beam comes back on (%.2f dealt since)", it ? it->beam_dealt - S.val0 : -1.0f));
				clear_all();
				next(0.1f);
				return false;
			}
			// ---- the boss hooks on the new traps and devices: King Pumpkin's ring, a boss's feet
			case 61: {
				const int decoy = put(DefenseKind::Decoy, 1, S.lane + S.side * 4.0f, lane_yaw);
				S.item = put(DefenseKind::Mine, 1, S.lane, lane_yaw);
				S.item2 = put(DefenseKind::Boing, 1, S.lane - S.dir * 4.0f, lane_yaw);
				const int taffy = put(DefenseKind::Taffy, 1, S.lane + S.dir * 4.0f, lane_yaw);
				S.count0 = D.shock_springs;
				S.count1 = D.mine_bursts;
				D.on_boss_shockwave(S.lane, BOSS_SHOCKWAVE_RADIUS); // (a landing on the path)
				const DefendItem *mine = it_of(S.item), *pad = it_of(S.item2), *tf = it_of(taffy);
				check(mine && mine->trap == DefendItem::CLICK && pad && pad->cd > 0.0f && tf && D.shock_springs == S.count0 + 2,
						"King Pumpkin's ring lights the Pumpkin Mine's fuse and empties the Boing Pad (it recharges); the Taffy Patch stays");
				const int flat0 = D.flattened;
				D.on_boss_trample(it_of(decoy)->pos + S.dir * 1.0f, 1.0f); // (a boss's foot at its base)
				check(D.flattened == flat0 + 1 && (!it_of(decoy) || it_of(decoy)->dead), "a boss's feet flatten a Scarecrow Decoy");
				next(0.8f);
				return false;
			}
			case 62: {
				check(!it_of(S.item) && D.mine_bursts == S.count1 + 1, "the lit mine goes off and is gone");
				clear_all();
				return true;
			}
		}
		return false;
	}

	// ---------------------------------------------------------------- catalogue_look (windowed)
	if (name == "catalogue_look") {
		const String out = ProjectSettings::get_singleton()->globalize_path("res://").path_join("../native/defend_look");
		auto shot = [&](const String &file) {
			DirAccess::make_dir_recursive_absolute(out);
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			if (img.is_valid()) {
				img->save_png(out.path_join("cat_" + file + ".png"));
			}
			UtilityFunctions::print("DEFEND_TEST catalogue_look: ", file);
		};
		auto cam = [&](const Vector3 &from, const Vector3 &look) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis(), from).looking_at(look, Vector3(0, 1, 0)), 50.0f);
		};
		const Vector3 fwd = D.fwd, sd(-D.fwd.z, 0, D.fwd.x);
		const Vector3 base = D.kid + fwd * 3.0f;
		const float face = std::atan2(fwd.x, fwd.z);
		// The grid: row 0 (nearest) the traps, row 1 the devices, row 2 the turrets; 5 m apart.
		static const DefenseKind KINDS[9] = { DefenseKind::Taffy, DefenseKind::Boing, DefenseKind::Mine, DefenseKind::Decoy, DefenseKind::Boo, DefenseKind::Lantern,
			DefenseKind::Spark, DefenseKind::Mortar, DefenseKind::Moonbeam };
		static const char *NAMES[9] = { "taffy", "boing", "mine", "decoy", "boo", "lantern", "spark", "mortar", "moonbeam" };
		auto cell = [&](int i) { return base + fwd * (4.0f + float(i / 3) * 5.0f) + sd * (float(i % 3) - 1.0f) * 5.0f; };
		static int ids[9];
		auto item_at = [&](int i) { return D.item(ids[i]); };
		auto close = [&](int i) {
			const DefendItem *it = item_at(i);
			const Vector3 p = it ? it->pos : cell(i);
			const bool flat_one = i < 3;
			const float a = face + Math_PI + 0.65f;
			cam(p + Vector3(std::sin(a), 0, std::cos(a)) * (flat_one ? 4.2f : 3.6f) + Vector3(0, flat_one ? 2.8f : 1.9f, 0), p + Vector3(0, flat_one ? 0.2f : 1.0f, 0));
		};
		const int tier_phase_close = 2, n_close = 9;
		switch (S.phase) {
			case 0: {
				D.ignore_player = true;
				D.hall_max = D.hall_hp = 1e6f;
				wallet_ = 100000;
				for (int i = 0; i < 9; ++i) {
					ids[i] = put(KINDS[i], 1, cell(i), face);
				}
				player_->teleport(base - sd * 9.0f + Vector3(0, 0.3f, 0), face);
				cam(base - fwd * 6.0f + Vector3(0, 9.0f, 0), base + fwd * 9.0f);
				next(1.5f);
				return false;
			}
			case 1:
				shot("01_nine_tier1");
				S.step = 0;
				next(0.0f);
				return false;
			case 2: // close-ups at tier 1 (and later tier 3)
			case 5: {
				const int tier = S.phase == 2 ? 1 : 3;
				if (S.step > 0) {
					shot(vformat("%02d_%s_t%d", (S.phase == 2 ? 2 : 12) + S.step - 1, NAMES[S.step - 1], tier));
				}
				if (S.step < n_close) {
					close(S.step);
					S.step++;
					S.wait = 0.7f;
					return false;
				}
				if (S.phase == 2) {
					for (int i = 0; i < 9; ++i) {
						defend_upgrade(ids[i]);
						defend_upgrade(ids[i]);
					}
					cam(base - fwd * 6.0f + Vector3(0, 9.0f, 0), base + fwd * 9.0f);
					next(1.4f);
				} else {
					next(0.0f);
				}
				return false;
			}
			case 3:
				shot("11_nine_tier3");
				next(0.0f);
				return false;
			case 4:
				S.step = 0;
				S.phase = 5;
				return false;
			case 6: {
				// Effects: targets for the turrets out beyond the grid, held; the coil, the beam and the mortar fire.
				const Vector3 far = cell(7) + fwd * 7.0f;
				for (int k = 0; k < 4; ++k) {
					S.mons.push_back(spawn(MonsterType::Mummy, far + sd * (float(k) - 1.5f) * 1.6f - sd * 3.5f, SiegeTier::Huge, true, 1e6f));
				}
				for (int k = 0; k < 3; ++k) {
					S.mons.push_back(spawn(MonsterType::Mummy, cell(7) + fwd * 13.0f + sd * (float(k) - 1.0f) * 2.0f, SiegeTier::Huge, true, 1e6f));
				}
				cam(cell(6) - fwd * 3.0f + sd * 3.0f + Vector3(0, 3.5f, 0), cell(6) + fwd * 5.0f + Vector3(0, 0.8f, 0));
				next(1.0f);
				return false;
			}
			case 7: {
				bool arc = false;
				for (const DefendArc &a : D.arcs) {
					arc = arc || a.life > 0.08f;
				}
				if (!arc && since() < 6.0f) {
					return false;
				}
				shot("21_coil_and_beam_firing");
				cam(cell(7) - sd * 6.0f + Vector3(0, 4.0f, 0), cell(7) + fwd * 6.0f + Vector3(0, 1.5f, 0));
				next(0.0f);
				return false;
			}
			case 8: {
				bool air = false;
				for (const DefendShot &s : D.shots) {
					air = air || (s.mortar && s.t > s.flight * 0.35f && s.t < s.flight * 0.7f);
				}
				if (!air && since() < 8.0f) {
					return false;
				}
				shot("22_mortar_split");
				next(0.0f);
				return false;
			}
			case 9: {
				if (S.step == 0) {
					S.count0 = D.mortar_bursts;
					S.step = 1;
				}
				if (D.mortar_bursts == S.count0 && since() < 6.0f) {
					return false;
				}
				shot("23_mortar_burst");
				// The traps and devices in action: monsters onto the taffy, the pad and near the balloon.
				clear_monsters();
				for (int k = 0; k < 3; ++k) {
					S.mons.push_back(spawn(MonsterType::Gremlin, cell(0) + sd * (float(k) - 1.0f) * 0.8f, SiegeTier::Normal, true, 1e6f));
				}
				S.mons.push_back(spawn(MonsterType::PumpkinHopper, cell(4) + sd * 2.5f - fwd * 1.0f, SiegeTier::Normal, false, 1e6f));
				cam(cell(4) - fwd * 6.0f + Vector3(0, 3.0f, 0), cell(4) + Vector3(0, 1.2f, 0));
				S.count0 = D.boos;
				next(0.0f);
				return false;
			}
			case 10: {
				if (D.boos == S.count0 && since() < 12.0f) {
					return false;
				}
				S.wait = 0.25f;
				S.phase = 11;
				return false;
			}
			case 11:
				shot("24_boo");
				close(0);
				next(0.5f);
				return false;
			case 12:
				shot("25_taffy_trodden");
				S.mons.push_back(spawn(MonsterType::Mummy, cell(1), SiegeTier::Normal, true, 1e6f));
				cam(cell(1) + sd * 7.0f + Vector3(0, 3.0f, 0), cell(1) - fwd * 4.0f + Vector3(0, 1.5f, 0));
				S.count0 = D.flings;
				S.val0 = -1.0f;
				next(0.0f);
				return false;
			case 13: {
				if (D.flings > S.count0 && S.val0 < 0.0f) {
					S.val0 = S.t;
				}
				if ((S.val0 < 0.0f || S.t - S.val0 < 0.4f) && since() < 6.0f) {
					return false;
				}
				shot("26_boing_fling");
				S.mons.push_back(spawn(MonsterType::Mummy, cell(2), SiegeTier::Normal, true, 1e6f));
				cam(cell(2) + sd * 5.0f - fwd * 2.0f + Vector3(0, 2.5f, 0), cell(2) + Vector3(0, 0.4f, 0));
				next(0.0f);
				return false;
			}
			case 14: {
				const DefendItem *mine = item_at(2);
				if (mine && mine->trap == DefendItem::ARMED && since() < 4.0f) {
					return false;
				}
				if (mine && mine->trap_t < 0.25f) {
					return false;
				}
				shot("27_mine_fuse");
				next(0.35f);
				return false;
			}
			case 15:
				shot("28_mine_burst");
				// The decoy taunting: walking monsters near it.
				clear_monsters();
				for (int k = 0; k < 3; ++k) {
					S.mons.push_back(spawn(MonsterType::Mummy, cell(3) - sd * 4.0f + fwd * (float(k) - 1.0f) * 1.5f, SiegeTier::Normal, false, 1e6f));
				}
				cam(cell(3) - sd * 3.0f - fwd * 5.0f + Vector3(0, 2.8f, 0), cell(3) + Vector3(0, 1.0f, 0));
				next(4.0f);
				return false;
			case 16:
				shot("29_decoy_taunt");
				check(true, "the stills were taken");
				camera_->set_cinematic(false);
				clear_all();
				return true;
		}
		(void)tier_phase_close;
		return false;
	}
	// ---------------------------------------------------------------- busy_look (windowed)
	// A review aid: wave 10 on the crescent map with all thirteen defenses (a mix of tiers) along the boss's avenue
	// and The Wrapped One walking into them; the kid pinned by the porch. Stills to native\defend_look\busy_*.png.
	if (name == "busy_look") {
		const String out = ProjectSettings::get_singleton()->globalize_path("res://").path_join("../native/defend_look");
		auto shot = [&](const String &file) {
			DirAccess::make_dir_recursive_absolute(out);
			Ref<Image> img = get_viewport()->get_texture()->get_image();
			if (img.is_valid()) {
				img->save_png(out.path_join("busy_" + file + ".png"));
			}
			UtilityFunctions::print("DEFEND_TEST busy_look: ", file);
		};
		auto cam = [&](const Vector3 &from, const Vector3 &look, float fov = 50.0f) {
			camera_->set_cinematic(true);
			camera_->set_cinematic_pose(Transform3D(Basis(), from).looking_at(look, Vector3(0, 1, 0)), fov);
		};
		static int ids[DEFENSE_KINDS];
		static Monster *boss = nullptr;
		static Vector3 at0, along, across;
		auto item_of = [&](DefenseKind k) { return D.item(ids[int(k)]); };
		auto spot = [&](DefenseKind k) {
			const DefendItem *it = item_of(k);
			return it ? it->pos : at0;
		};
		switch (S.phase) {
			case 0: {
				D.ignore_player = true;
				D.invulnerable = true;
				wallet_ = 100000;
				D.wave = 10;
				defend_preview(); // (wave 10's plan: The Wrapped One and its avenue)
				const int av = D.next.boss_avenue >= 0 && D.next.boss_avenue < int(D.avenues.size()) ? D.next.boss_avenue : 0;
				const std::vector<Vector3> &A = D.avenues[size_t(av)];
				// The avenue's point about 18 m from the hall, its heading toward the hall there.
				size_t k = A.size() - 1;
				while (k > 0 && flat_d(A[k], D.hall) < 18.0f) {
					k--;
				}
				at0 = A[k];
				along = A[Math::min(k + 1, A.size() - 1)] - A[k];
				along.y = 0.0f;
				along = along.length() > 0.01f ? along.normalized() : (D.hall - at0).normalized();
				across = Vector3(-along.z, 0, along.x);
				const float yaw = std::atan2(along.x, along.z);
				// Traps on the avenue (the boss's own way in), the rest beside it; each spot checked by the placement rules
				// (and nudged out along the side when refused).
				struct Want {
					DefenseKind k;
					int tier;
					float a, s; // metres along (toward the hall) and across
				};
				const Want W[13] = {
					{ DefenseKind::SnapTrap, 3, 2.0f, 0.0f }, { DefenseKind::Taffy, 2, -2.0f, 0.0f }, { DefenseKind::Boing, 1, 6.0f, 1.2f }, { DefenseKind::Mine, 1, -6.0f, 0.0f },
					{ DefenseKind::Barricade, 1, -9.0f, -2.5f }, { DefenseKind::Blaster, 3, 1.0f, 5.5f }, { DefenseKind::Goop, 2, -3.0f, 5.5f }, { DefenseKind::Spark, 2, 4.0f, -5.5f },
					{ DefenseKind::Mortar, 3, 12.0f, 7.0f }, { DefenseKind::Moonbeam, 3, -1.0f, -5.5f }, { DefenseKind::Decoy, 1, -5.0f, -6.0f }, { DefenseKind::Boo, 2, 8.0f, -5.0f },
					{ DefenseKind::Lantern, 2, 3.5f, 8.5f },
				};
				int placed = 0;
				for (const Want &w : W) {
					ids[int(w.k)] = -1;
					const bool solid = defense_def(w.k).solid;
					for (float push : { 0.0f, 1.0f, 2.0f, 3.0f, -1.0f, 4.0f }) {
						const float s = w.s + (w.s >= 0.0f ? push : -push);
						Vector3 at;
						String why;
						bool slid = false;
						if (ids[int(w.k)] < 0 && defend_validate(int(w.k), at0 + along * w.a + across * s, yaw, solid, at, why, slid)) {
							ids[int(w.k)] = put(w.k, w.tier, at, yaw);
						}
					}
					placed += ids[int(w.k)] >= 0 ? 1 : 0;
				}
				check(placed == 13, vformat("all thirteen defenses placed by the boss's avenue (%d)", placed));
				// The kid by the porch steps, pinned (no input), facing out.
				const Vector3 kid = D.layout.door_pos + D.fwd * 3.5f + across * 2.0f;
				player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(-along.x, -along.z));
				defend_start_wave(false);
				// The boss 14 m up its avenue from the defenses (its own avenue walk from there), and a few of the
				// wave's monsters already on the way in.
				boss = spawn(MonsterType::Mummy, at0 - along * 14.0f, SiegeTier::Boss, false, 0.0f, DefendBoss::WrappedOne);
				if (boss) {
					boss->set_avenue(A);
				}
				for (int j = 0; j < 6; ++j) {
					spawn(j % 3 == 0 ? MonsterType::Gremlin : j % 3 == 1 ? MonsterType::PumpkinHopper : MonsterType::Bat, at0 - along * (9.0f + 2.5f * float(j)) + across * (float(j % 2) * 2.0f - 1.0f),
							j == 4 ? SiegeTier::Big : SiegeTier::Normal, false, 0.0f);
				}
				cam(at0 - along * 6.0f + across * 15.0f + Vector3(0, 11.0f, 0), at0 + along * 2.0f + Vector3(0, 0.5f, 0));
				next(5.0f);
				return false;
			}
			case 1:
				shot("01_wave_overview");
				cam(at0 + along * 9.0f - across * 12.0f + Vector3(0, 6.0f, 0), at0 - along * 3.0f + Vector3(0, 1.0f, 0)); // (low, from the hall's side)
				next(5.0f);
				return false;
			case 2:
				shot("02_from_the_hall");
				next(0.0f);
				return false;
			case 3: { // the boss in among them (its wrap pulse; its feet on the barricade and decoy)
				const bool close = boss && boss->target_alive() && flat_d(boss->get_global_position(), at0) < 9.0f;
				if (!close && since() < 40.0f) {
					return false;
				}
				const Vector3 bp = boss && boss->target_alive() ? boss->get_global_position() : at0;
				cam(bp + across * 13.0f + along * 6.0f + Vector3(0, 8.0f, 0), bp + Vector3(0, 2.0f, 0));
				next(0.5f);
				return false;
			}
			case 4:
				shot("03_boss_in_the_defenses");
				next(0.0f);
				return false;
			case 5: { // a wrapped turret (the boss's pulse), close up
				const DefendItem *w = nullptr;
				for (const DefendItem &it : D.items) {
					if (it.wrapped && it.kind != DefenseKind::Blaster && it.kind != DefenseKind::Goop) {
						w = &it;
					}
				}
				if (!w && since() < 20.0f) {
					return false;
				}
				const Vector3 p = w ? w->pos : spot(DefenseKind::Spark);
				cam(p + across * 3.2f * (p.distance_to(at0 + across * 8.0f) < p.distance_to(at0 - across * 8.0f) ? 1.0f : -1.0f) + along * 1.5f + Vector3(0, 2.4f, 0),
						p + Vector3(0, 1.3f, 0), 45.0f);
				UtilityFunctions::print(vformat("DEFEND_TEST busy_look: wrapped %s", w ? defense_def(w->kind).name : "(none)"));
				next(0.4f);
				return false;
			}
			case 6:
				shot("04_wrapped_turret");
				{ // the Boo Balloon from its front (the blower box on the lawn by it)
					const Vector3 p = spot(DefenseKind::Boo);
					cam(p + along * 4.2f - across * 1.0f + Vector3(0, 1.8f, 0), p + Vector3(0, 1.0f, 0), 45.0f);
				}
				next(0.5f);
				return false;
			case 7:
				shot("05_boo_balloon");
				next(0.0f);
				return false;
			case 8: { // the Moonbeam on a target (its impact glow)
				const DefendItem *mb = item_of(DefenseKind::Moonbeam);
				const bool on = mb && mb->beam && mb->beam->is_visible() && mb->target;
				if (!on && since() < 25.0f) {
					if (mb && mb->wrapped) {
						defend_unjam(mb->id, true); // (unwound for the look)
					}
					return false;
				}
				const Vector3 a = mb ? mb->pos : at0, b = on ? mb->target->get_global_position() : at0;
				cam(a.lerp(b, 0.5f) + (b - a).cross(Vector3(0, 1, 0)).normalized() * 6.0f + Vector3(0, 3.0f, 0), a.lerp(b, 0.6f) + Vector3(0, 1.2f, 0), 50.0f);
				next(0.3f);
				return false;
			}
			case 9:
				shot("06_moonbeam_on_target");
				cam(at0 - along * 2.0f + across * 18.0f + Vector3(0, 13.0f, 0), at0 + Vector3(0, 0.5f, 0));
				next(4.0f);
				return false;
			case 10:
				shot("07_later");
				check(true, "the stills were taken");
				camera_->set_cinematic(false);
				return true;
		}
		return false;
	}
	check(false, "a known catalogue test");
	return true;
}

} // namespace tot
