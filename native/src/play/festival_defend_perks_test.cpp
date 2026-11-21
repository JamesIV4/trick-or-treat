// --defend-test=perks and --defend-test=perks_look (festival_defend_test.cpp dispatches here): phase 6's costume
// perks and the Town Hall bell, on the crescent map's north lawn.
//
//   perks       All six kids hired. Each perk against a control of another costume doing the same job: a Blaster the
//               Dragon mans shoots for 1.25 (the Cat's 1.0); a Blaster the Pumpkin mans reaches 16.8 m through
//               defend_range and fires at a target 15.5 m off (the Cat's, 14 m, does not); a Moonbeam, a Spark Coil
//               and a Goop Cauldron the Little Witch mans: the beam's peak, damage per discharge and the puddle's
//               slow 25% over the Skeleton's; the Black Cat resets a sprung trap at once (the Dragon takes its 2 s)
//               and walks back to its post 20% faster; monsters ignore the Bedsheet Ghost and it is never spooked
//               (the Skeleton beside a monster is); the Skeleton's bucket holds 30 (the cap 20). The Helpers tab
//               carries each perk's line. Then the bell: bought on the Hall tab for 200, the rope and the bell go
//               up; with a monster 1.6 m off the kid, X on the charged rope rings it (urgent: no spin), hall_bell
//               plays, a Normal is stunned for 3 s and a boss slowed; on cooldown, X there spins; charged again
//               after 90 s.
//   perks_look  (windowed, tools\godot_bg.ps1, --shots-dir=<dir>) stills of the bell rope and the bell-cote on the
//               hall, the bell ringing, the Helpers tab with the perk lines (all six to hire), and the Costumes
//               tab (worn, wearable, for sale, silhouettes). The kid is pinned.

#include "play/festival_defend.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <string>

#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
float flat_p(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

void key(Key k, bool pressed) {
	Ref<InputEventKey> ev;
	ev.instantiate();
	ev->set_physical_keycode(k);
	ev->set_keycode(k);
	ev->set_pressed(pressed);
	Input::get_singleton()->parse_input_event(ev);
}

// The run's own state (one test per process).
struct PerkState {
	int phase = 0, frames = 0, step = 0;
	float t = 0.0f, wait = 0.0f, mark = 0.0f;
	int a = -1, b = -1; // the two items of an experiment (the perk's, the control's)
	Monster *ta = nullptr, *tb = nullptr, *boss = nullptr;
	float hpa = 0.0f, hpb = 0.0f, va = 0.0f, vb = 0.0f, ring_t = -1.0f, ta_t = -1.0f, tb_t = -1.0f;
	int na = 0, nb = 0, heard0 = 0, rings0 = 0, max_carry = 0;
	bool flag = false;
	std::string shots; // (no godot String in a static: it would be built before the engine is there)
};
PerkState S;
} // namespace

bool FestivalGame::defend_perks_test(const String &name, float dt, const std::function<void(bool, const String &)> &check) {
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
	const bool look = name == "perks_look";
	// The kid is pinned (a gamepad plugged into this machine must not walk it about), except while the bell's X is
	// pressed for real (the spin is the controller's own reading of the key).
	const bool keys = !look && S.phase >= 40 && S.phase < 50;
	player_->set_bot(!keys);
	if (!keys) {
		player_->bot_input(Vector3(), false, false, false);
	}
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
	// A spot on the north lawn: x across (right), z out from the hall's centre toward the fields.
	const auto lawn = [&](float x, float z) { return open_near(D.hall + right * x + D.fwd * z); };
	const auto who = [&](const char *costume) {
		for (size_t i = 0; i < D.helpers.size(); ++i) {
			if (D.helpers[i].costume == costume) {
				return int(i);
			}
		}
		return -1;
	};
	const auto put = [&](DefenseKind k, const Vector3 &p, float yaw) {
		DefendKitItem ki;
		ki.kind = k;
		ki.tier = 1;
		ki.spent = defense_total_cost(k, 1);
		Vector3 at = p;
		at.y = defend_surface(p.x, p.z, p.y);
		DefendItem *it = defend_place(ki, at, yaw);
		return it ? it->id : -1;
	};
	// A target that stays where it is (held, not stunned: the bell's stun is checked on these), with hit points to
	// spare.
	const auto target = [&](MonsterType type, const Vector3 &p, MonsterTier tier = MonsterTier::Normal, DefendBoss boss = DefendBoss::None) {
		Monster *m = defend_spawn_monster(type, tier, p, boss);
		if (m) {
			m->siege_set_hp(1e5f);
			m->siege_hold(true);
		}
		return m;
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
		while (!D.items.empty()) {
			defend_remove(D.items.back().id);
		}
		for (DefendShot &s : D.shots) {
			s.node->queue_free();
		}
		D.shots.clear();
		for (DefendPuddle &p : D.puddles) {
			p.node->queue_free();
		}
		D.puddles.clear();
		S.ta = S.tb = S.boss = nullptr;
	};
	// Helper i sent to man turret `id` (section 7's X on a turret), starting beside it so it hops straight on.
	const auto man = [&](int i, int id) {
		DefendItem *it = D.item(id);
		if (i < 0 || !it) {
			return;
		}
		Vector3 beside = it->pos - D.fwd * (DEFENSE_BASE_R + 0.6f);
		beside.y = defend_surface(beside.x, beside.z, it->pos.y);
		D.helpers[size_t(i)].node->place(beside, 0.0f);
		defend_send_to_turret(i, id);
	};
	const auto seated = [&](int id, int i) {
		const DefendItem *it = D.item(id);
		return it && it->crew == i && i >= 0 && D.helpers[size_t(i)].node->seated();
	};
	const auto park = [&](int i, const Vector3 &p) {
		// Out of the way: crew at a post with nothing to do there.
		D.helpers[size_t(i)].node->place(p, 0.0f);
		D.set_role(i, HELPER_CREW);
		D.helpers[size_t(i)].post = p;
	};
	// Everyone out of the way: following the kid, parked 40 m south of the hall (no crew jobs taken, no candy but
	// what lies by the kid); or, with nothing placed to work on, crew round the back of the hall.
	const auto park_all = [&]() {
		const Vector3 pp = player_->get_global_position();
		for (size_t i = 0; i < D.helpers.size(); ++i) {
			D.helpers[i].node->place(open_near(pp + right * (float(i) - 2.5f) * 1.2f + D.fwd * 2.0f), 0.0f);
			D.set_role(int(i), HELPER_FOLLOW);
		}
	};
	const auto park_back = [&]() {
		for (size_t i = 0; i < D.helpers.size(); ++i) {
			park(int(i), lawn(-16.0f + 6.4f * float(i), -11.0f));
		}
	};
	const auto next = [&](int phase, float wait = 0.0f) {
		S.phase = phase;
		S.step = 0;
		S.wait = wait;
		S.mark = S.t + wait;
	};
	const auto since = [&]() { return S.t - S.mark; };
	const auto heard = [&](const char *n) { return int(defend_sfx_heard_.get(String(n), 0)); };
	const auto shoot = [&](const char *file) {
		Ref<Image> img = get_viewport()->get_texture()->get_image();
		const String path = String(S.shots.c_str()).path_join(file);
		check(img.is_valid() && img->save_png(path) == OK, String("saved ") + path);
	};
	const auto pose = [&](const Vector3 &from, const Vector3 &at, float fov) {
		camera_->set_cinematic(true);
		camera_->set_cinematic_pose(Transform3D(Basis::looking_at((at - from).normalized(), Vector3(0, 1, 0)), from), fov);
	};

	switch (S.phase) {
		case 0: { // the night: every costume open, all six hired
			D.ignore_player = true;
			D.hall_max = D.hall_hp = 1e6f;
			wallet_ = 1000000;
			D.waves_total = look ? 12 : 40; // (helpers need none of it: every costume can be hired from the start)
			D.bunk = 2;
			const Vector3 far = D.hall - D.fwd * 40.0f;
			player_->teleport(Vector3(far.x, streamer_->ground(far.x, far.z) + 0.5f, far.z), 0.0f);
			String why, all;
			int hired = 0;
			for (const HelperCostume &c : HELPER_COSTUME) {
				if (look) {
					continue; // (the stills' Helpers tab: all six still to hire)
				}
				why = String();
				hired += D.hire(c.id, &why) ? 1 : 0;
				all += why;
			}
			check(hired == (look ? 0 : 6), vformat("the kids hired (%d) %s", hired, all));
			if (look) {
				S.shots.clear();
				const PackedStringArray args = OS::get_singleton()->get_cmdline_user_args();
				for (int64_t i = 0; i < args.size(); ++i) {
					if (args[i].begins_with("--shots-dir=")) {
						S.shots = args[i].substr(12).utf8().get_data();
					}
				}
				next(100, 6.0f);
				return false;
			}
			next(1, 6.0f); // (out through the door)
			return false;
		}
		case 1: { // the Helpers tab's perk lines; the numbers
			Array kids, previews;
			Dictionary info;
			defend_helpers_data(kids, previews, info);
			for (int i = 0; i < previews.size(); ++i) {
				if (Node *n = Object::cast_to<Node>(static_cast<Object *>(previews[i]))) {
					memdelete(n); // (never put on a stage)
				}
			}
			bool lines = kids.size() == HELPER_COSTUMES;
			String text;
			for (int i = 0; i < kids.size() && lines; ++i) {
				const Dictionary k = kids[i];
				const String perk = k.get("perk", String());
				lines = lines && perk == String(HELPER_COSTUME[i].perk) && perk.begins_with("Perk: ") && perk.length() <= 44;
				text += vformat(" [%s: %s]", String(k["name"]), perk);
			}
			check(lines, "each costume's tile in the Helpers tab carries its perk, one short line:" + text);
			bool out = true;
			for (const DefendHelper &h : D.helpers) {
				out = out && h.mode != DefendHelper::OUT;
			}
			check(out, "all six came out of the hall door");
			const int sk = who("kid_skeleton"), dr = who("dragon_kid");
			check(D.carry_cap() == 20 && D.carry_cap_of(sk) == 30 && D.carry_cap_of(dr) == 20, vformat("the Skeleton's bucket holds %d (everyone else's %d)", D.carry_cap_of(sk), D.carry_cap_of(dr)));
			D.carry_level = 1;
			check(D.carry_cap_of(sk) == 53 && D.carry_cap_of(dr) == 35, vformat("with bigger buckets, %d (and %d)", D.carry_cap_of(sk), D.carry_cap_of(dr)));
			D.carry_level = 0;
			check(D.helpers[size_t(who("kid_cat"))].node->speed_scale() == PERK_CAT_RUN && D.helpers[size_t(dr)].node->speed_scale() == 1.0f, "the Black Cat's legs are 20% quicker (its speed scale)");
			check(std::abs(defend_range(DefenseKind::Blaster, 1, false, true) - 14.0f * 1.2f) < 1e-4f && std::abs(defend_range(DefenseKind::Blaster, 1, true, true) - 14.0f * 1.15f * 1.2f) < 1e-4f &&
							defend_range(DefenseKind::SnapTrap, 1, false, true) == 0.0f,
					vformat("defend_range with the Pumpkin's perk: %.2f m on the lawn, %.2f on the porch (a trap 0)", defend_range(DefenseKind::Blaster, 1, false, true),
							defend_range(DefenseKind::Blaster, 1, true, true)));
			park_all();
			next(2, 1.0f);
			return false;
		}
		// ---- the Dragon's Blaster (the Cat's for the control)
		case 2: {
			park_all();
			S.a = put(DefenseKind::Blaster, lawn(-15.0f, 13.0f), 0.0f);
			S.b = put(DefenseKind::Blaster, lawn(15.0f, 13.0f), 0.0f);
			S.ta = target(MonsterType::PumpkinHopper, lawn(-6.0f, 13.0f));
			S.tb = target(MonsterType::PumpkinHopper, lawn(6.0f, 13.0f));
			man(who("dragon_kid"), S.a);
			man(who("kid_cat"), S.b);
			S.va = S.vb = -1.0f;
			next(3);
			return false;
		}
		case 3: {
			for (const DefendShot &s : D.shots) { // (the shots in flight, each its Blaster's)
				if (s.owner == S.a) {
					S.va = s.damage;
				} else if (s.owner == S.b) {
					S.vb = s.damage;
				}
			}
			const DefendItem *A = D.item(S.a), *B = D.item(S.b);
			if ((S.va < 0.0f || S.vb < 0.0f || A->shots < 3 || B->shots < 3) && since() < 15.0f) {
				return false;
			}
			check(seated(S.a, who("dragon_kid")) && seated(S.b, who("kid_cat")), "the Dragon and the Cat each on a Blaster's seat");
			check(std::abs(S.va - blaster_stats(1).damage * PERK_DRAGON_DAMAGE) < 1e-4f && std::abs(S.vb - blaster_stats(1).damage) < 1e-4f && A->shots >= 3,
					vformat("a Blaster the Dragon mans shoots for %.2f (25%% more); the Cat's for %.2f (%d and %d shots)", S.va, S.vb, A->shots, B->shots));
			clear_all();
			next(4, 0.3f);
			return false;
		}
		// ---- the Pumpkin's reach (the Cat's for the control)
		case 4: {
			park_all();
			S.a = put(DefenseKind::Blaster, lawn(17.0f, 16.0f), 0.0f); // the Pumpkin's
			S.b = put(DefenseKind::Blaster, lawn(-17.0f, 16.0f), 0.0f); // the Cat's
			const DefendItem *A = D.item(S.a), *B = D.item(S.b);
			// A target 15.5 m from each (past 14, within 16.8), across the lawn from it, along the open walk grid.
			S.ta = target(MonsterType::PumpkinHopper, open_near(A->pos - right * 15.5f));
			S.tb = target(MonsterType::PumpkinHopper, open_near(B->pos + right * 15.5f));
			man(who("kid_pumpkin"), S.a);
			man(who("kid_cat"), S.b);
			next(5, 0.2f);
			return false;
		}
		case 5: {
			const DefendItem *A = D.item(S.a), *B = D.item(S.b);
			if (!(seated(S.a, who("kid_pumpkin")) && seated(S.b, who("kid_cat")))) {
				if (since() > 12.0f) {
					check(false, "the Pumpkin and the Cat each on a Blaster's seat");
					clear_all();
					next(6);
				}
				return false;
			}
			if (S.step == 0) {
				// (measured as they sit down: the shots' knock then nudges a held target back a little)
				S.step = 1;
				S.na = A->shots;
				S.nb = B->shots;
				S.mark = S.t;
				const float da = flat_p(A->pos, S.ta->get_global_position()), db = flat_p(B->pos, S.tb->get_global_position());
				check(da > 14.3f && da < 16.5f && db > 14.3f && db < 16.5f, vformat("each target stands %.1f and %.1f m from its Blaster", da, db));
				check(std::abs(defend_turret_range(*A) - 14.0f * PERK_PUMPKIN_RANGE) < 1e-3f && std::abs(defend_turret_range(*B) - 14.0f) < 1e-3f && defend_turret_can_hit(*A, S.ta) &&
								!defend_turret_can_hit(*B, S.tb),
						vformat("the Pumpkin's Blaster reaches %.1f m (the Cat's %.1f): only it can hit its target", defend_turret_range(*A), defend_turret_range(*B)));
				return false;
			}
			if (since() < 5.0f) {
				return false;
			}
			check(A->shots - S.na >= 4 && B->shots == S.nb, vformat("and it fires at it (%d shots in 5 s); the Cat's never does (%d)", A->shots - S.na, B->shots - S.nb));
			clear_all();
			next(6, 0.3f);
			return false;
		}
		// ---- the Little Witch: a Moonbeam, a Spark Coil, a Goop Cauldron (the Skeleton's for the controls)
		case 6:
		case 8:
		case 10: {
			const DefenseKind k = S.phase == 6 ? DefenseKind::Moonbeam : S.phase == 8 ? DefenseKind::Spark : DefenseKind::Goop;
			const float off = S.phase == 8 ? 7.0f : 8.0f; // (a Spark Coil reaches 9 m)
			park_all();
			S.a = put(k, lawn(-15.0f, 13.0f), 0.0f);
			S.b = put(k, lawn(15.0f, 13.0f), 0.0f);
			S.ta = target(MonsterType::PumpkinHopper, lawn(-15.0f + off, 13.0f));
			S.tb = target(MonsterType::PumpkinHopper, lawn(15.0f - off, 13.0f));
			man(who("kid_witch"), S.a);
			man(who("kid_skeleton"), S.b);
			S.va = S.vb = -1.0f;
			next(S.phase + 1, 0.2f);
			return false;
		}
		case 7:
		case 9:
		case 11: {
			const DefendItem *A = D.item(S.a), *B = D.item(S.b);
			if (!(seated(S.a, who("kid_witch")) && seated(S.b, who("kid_skeleton")))) {
				if (since() > 12.0f) {
					check(false, vformat("the Witch and the Skeleton each on the seat of a %s", defense_def(D.item(S.a)->kind).name));
					clear_all();
					next(S.phase + 1);
				}
				return false;
			}
			if (S.step == 0) {
				S.step = 1;
				S.mark = S.t;
				S.na = A->shots;
				S.nb = B->shots;
				S.hpa = S.ta->siege_hp();
				S.hpb = S.tb->siege_hp();
				return false;
			}
			if (S.phase == 11) {
				// The puddles each lands (their owner's), and what wading in one does.
				for (const DefendPuddle &p : D.puddles) {
					if (p.owner == S.a) {
						S.va = p.slow;
					} else if (p.owner == S.b) {
						S.vb = p.slow;
					}
				}
				if ((S.va < 0.0f || S.vb < 0.0f) && since() < 10.0f) {
					return false;
				}
				const float slow = goop_stats(1).slow;
				check(std::abs(S.va - slow * PERK_WITCH_POWER) < 1e-4f && std::abs(S.vb - slow) < 1e-4f,
						vformat("a Goop Cauldron the Witch mans leaves puddles that take %.0f%% of a monster's speed (the Skeleton's %.0f%%)", S.va * 100.0f, S.vb * 100.0f));
				clear_all();
				next(12, 0.3f);
				return false;
			}
			if (since() < 6.0f) {
				return false;
			}
			if (S.phase == 7) {
				const float want = moon_stats(1).dps_max * MANNED_BOOST;
				check(std::abs(A->beam_peak - want * PERK_WITCH_POWER) < 0.02f && std::abs(B->beam_peak - want) < 0.02f,
						vformat("a Moonbeam the Witch mans peaks at %.2f a second (the Skeleton's %.2f; x%.3f)", A->beam_peak, B->beam_peak, A->beam_peak / Math::max(B->beam_peak, 1e-3f)));
			} else {
				const int za = A->shots - S.na, zb = B->shots - S.nb;
				const float pa = za > 0 ? (S.hpa - S.ta->siege_hp()) / float(za) : 0.0f, pb = zb > 0 ? (S.hpb - S.tb->siege_hp()) / float(zb) : 0.0f;
				check(za >= 3 && zb >= 3 && std::abs(pa - spark_stats(1).damage * PERK_WITCH_POWER) < 0.01f && std::abs(pb - spark_stats(1).damage) < 0.01f,
						vformat("a Spark Coil the Witch mans hits for %.2f a discharge (the Skeleton's %.2f; %d and %d discharges)", pa, pb, za, zb));
			}
			clear_all();
			next(S.phase + 1, 0.3f);
			return false;
		}
		// ---- the Black Cat: a trap reset at once, and quicker legs (the Dragon for the control)
		case 12: {
			const int cat = who("kid_cat"), dr = who("dragon_kid");
			park_all();
			S.a = put(DefenseKind::SnapTrap, lawn(-12.0f, 13.0f), 0.0f);
			S.b = put(DefenseKind::SnapTrap, lawn(12.0f, 13.0f), 0.0f);
			park(cat, D.item(S.a)->pos);
			park(dr, D.item(S.b)->pos);
			for (int id : { S.a, S.b }) {
				DefendItem *it = D.item(id);
				it->trap = DefendItem::SPRUNG;
				it->trap_t = 0.0f;
			}
			S.ta_t = S.tb_t = -1.0f;
			next(13);
			return false;
		}
		case 13: {
			const DefendItem *A = D.item(S.a), *B = D.item(S.b);
			if (A->resets > 0 && S.ta_t < 0.0f) {
				S.ta_t = since();
			}
			if (B->resets > 0 && S.tb_t < 0.0f) {
				S.tb_t = since();
			}
			if ((S.ta_t < 0.0f || S.tb_t < 0.0f) && since() < 10.0f) {
				return false;
			}
			check(S.ta_t >= 0.0f && S.ta_t < 0.9f && S.tb_t >= 1.95f && S.tb_t < 4.0f,
					vformat("a crew Black Cat standing on a sprung trap resets it at once (%.2f s, its crew think included); the Dragon takes its 2 s of work (%.2f s)", S.ta_t, S.tb_t));
			clear_all();
			// The walk back to a post 15 m off across the lawn (crew with nothing to do walk at 4 m/s), the two side by
			// side going opposite ways.
			const Vector3 from_c = lawn(-3.0f, 13.0f), from_d = lawn(3.0f, 13.0f);
			park(who("kid_cat"), from_c);
			park(who("dragon_kid"), from_d);
			D.helpers[size_t(who("kid_cat"))].post = lawn(-18.0f, 13.0f);
			D.helpers[size_t(who("dragon_kid"))].post = lawn(18.0f, 13.0f);
			S.va = S.vb = 0.0f;
			next(14);
			return false;
		}
		case 14: {
			const DefendHelper &C = D.helpers[size_t(who("kid_cat"))], &G = D.helpers[size_t(who("dragon_kid"))];
			S.va = Math::max(S.va, C.node->speed());
			S.vb = Math::max(S.vb, G.node->speed());
			if (since() < 3.0f) {
				return false;
			}
			check(S.vb > 3.5f && std::abs(S.va / S.vb - PERK_CAT_RUN) < 0.04f, vformat("the Cat walks back at %.2f m/s, the Dragon at %.2f (x%.3f)", S.va, S.vb, S.va / Math::max(S.vb, 0.01f)));
			next(15);
			return false;
		}
		// ---- the Bedsheet Ghost: ignored, never spooked (the Skeleton beside a monster is)
		case 15: {
			park_all();
			const int gh = who("kid_ghost"), sk = who("kid_skeleton");
			const Vector3 pg = lawn(-10.0f, 14.0f), pk = lawn(10.0f, 14.0f);
			park(gh, pg);
			park(sk, pk);
			Vector3 tg = D.hall - pg, tk = D.hall - pk;
			tg.y = tk.y = 0.0f;
			S.ta = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, open_near(pg + tg.normalized() * 3.5f));
			S.tb = defend_spawn_monster(MonsterType::PumpkinHopper, MonsterTier::Normal, open_near(pk + tk.normalized() * 3.5f));
			S.va = 1e9f;
			next(16);
			return false;
		}
		case 16: {
			const DefendHelper &G = D.helpers[size_t(who("kid_ghost"))], &K = D.helpers[size_t(who("kid_skeleton"))];
			if (S.ta && S.ta->target_alive()) {
				S.va = Math::min(S.va, flat_p(S.ta->get_global_position(), G.node->get_global_position()));
			}
			if (K.spooks == 0 && since() < 30.0f) {
				return false;
			}
			check(K.spooks > 0, vformat("the Skeleton by its post is gone for by its monster and spooked (%.1f s)", since()));
			check(G.spooks == 0 && G.mode != DefendHelper::SPOOKED, vformat("the Ghost's monster passes it by (as close as %.1f m): never gone for, never spooked", S.va));
			int fid = -1;
			Vector3 fat;
			const bool seen = D.siege.friend_near && D.siege.friend_near(G.node->get_global_position(), 1.0f, fid, fat) && fid == who("kid_ghost");
			defend_helper_hit(who("kid_ghost"), G.node->get_global_position() + right); // (a stray hit all the same)
			check(!seen && G.spooks == 0 && G.mode != DefendHelper::SPOOKED, "monsters never see it as a friend to swing at, and a hit all the same does not spook it");
			clear_all();
			next(17, 0.3f);
			return false;
		}
		// ---- the Skeleton's bucket
		case 17: {
			park_all();
			const int sk = who("kid_skeleton");
			D.helpers[size_t(sk)].node->place(lawn(4.0f, 11.0f), 0.0f);
			D.set_role(sk, HELPER_COLLECT);
			loose_->clear();
			loose_->spill(lawn(9.0f, 13.0f), 45, false);
			S.max_carry = 0;
			S.na = D.helpers[size_t(sk)].banked;
			next(18, 0.5f);
			return false;
		}
		case 18: {
			const DefendHelper &K = D.helpers[size_t(who("kid_skeleton"))];
			S.max_carry = Math::max(S.max_carry, K.carry);
			if (K.banked - S.na < 45 && since() < 60.0f) {
				return false;
			}
			check(S.max_carry == 30 && K.banked - S.na == 45, vformat("the Skeleton carries up to %d at a time (the cap is %d) and banks all 45", S.max_carry, D.carry_cap()));
			loose_->clear();
			park_back();
			next(40, 0.3f);
			return false;
		}
		// ---- the Town Hall bell
		case 40: {
			D.menu_tab = 2;
			defend_open_menu();
			const int w0 = wallet_;
			S.heard0 = heard("hall_bell");
			hud_->emit_signal("purchase", String("hall:bell"));
			check(D.bell && wallet_ == w0 - DEFEND_BELL_PRICE && D.rope_node && D.cote_node && D.bell_node && D.bell_ready(),
					vformat("the Hall tab sells the bell for %d (paid %d): the rope and the bell go up, charged", DEFEND_BELL_PRICE, w0 - wallet_));
			const int w1 = wallet_;
			hud_->emit_signal("purchase", String("hall:bell"));
			check(wallet_ == w1, "it is bought once");
			hud_->call("_close_menu", true);
			Dictionary d;
			defend_bell_hud(d);
			check(float(d["bell"]) == 1.0f, "the HUD's pip shows it charged");
			check(flat_p(D.rope, D.door) > 2.25f && flat_p(D.rope, D.door) < 3.0f && std::abs(D.rope.y - (D.hall.y + D.layout.porch_height)) < 0.01f,
					vformat("the rope hangs on the deck %.2f m from the door (past the interact reach, inside its no-build clearance)", flat_p(D.rope, D.door)));
			// The kid on the deck in front of the rope facing it (clear of the columns), a Normal 1.5 m behind the kid
			// on the steps; a boss out on the lawn.
			const Vector3 kid = D.rope + D.fwd * 1.2f + right * 0.3f;
			const Vector3 look_at = D.rope - kid;
			player_->teleport(kid + Vector3(0, 0.2f, 0), std::atan2(look_at.x, look_at.z));
			camera_->snap();
			Vector3 behind = kid + D.fwd * 1.5f;
			behind.y = defend_surface(behind.x, behind.z, kid.y);
			S.ta = target(MonsterType::PumpkinHopper, behind);
			S.boss = target(boss_stats(DefendBoss::KingPumpkin).type, lawn(0.0f, 15.0f), MonsterTier::Boss, DefendBoss::KingPumpkin);
			next(41, 0.6f);
			return false;
		}
		case 41: {
			const Vector3 pp = player_->get_global_position();
			const float near = S.ta ? S.ta->get_global_position().distance_to(pp) : 99.0f;
			const String prompt = D.prompt ? D.prompt->get_text() : String();
			check(D.highlight == Defend::HL_BELL && prompt.contains("Ring the bell") && near < 2.5f,
					vformat("by the charged rope with a monster %.1f m off, the rope is highlighted (%d; \"%s\")", near, D.highlight, prompt));
			S.rings0 = D.bell_rings;
			key(KEY_E, true);
			S.na = S.frames;
			next(42);
			return false;
		}
		case 42:
			if (S.frames - S.na < 5) {
				return false;
			}
			key(KEY_E, false);
			next(43, 0.1f);
			return false;
		case 43: {
			check(D.bell_rings == S.rings0 + 1 && heard("hall_bell") == S.heard0 + 1 && !player_->is_spinning(),
					vformat("a tap of X rings it (urgent: the kid does not spin); hall_bell plays (%d)", heard("hall_bell") - S.heard0));
			check(S.ta->siege_stunned() && !S.boss->siege_stunned() && S.boss->siege_slowed() && S.boss->siege_slow_factor() < 0.99f && D.bell_stunned >= 1 && D.bell_slowed == 1,
					vformat("the Normal is stunned, the boss slowed instead (to %.2f of its speed; %d stunned, %d slowed)", S.boss->siege_slow_factor(), D.bell_stunned, D.bell_slowed));
			S.ring_t = S.t - 0.1f; // (rung on the release, 0.1 s ago)
			S.rings0 = D.bell_rings;
			S.heard0 = heard("hall_bell");
			check(!D.bell_ready() && D.highlight != Defend::HL_BELL, "rung, it is not highlighted while it recharges");
			key(KEY_E, true);
			S.na = S.frames;
			next(44);
			return false;
		}
		case 44:
			if (S.frames - S.na < 5) {
				return false;
			}
			S.flag = player_->is_spinning();
			key(KEY_E, false);
			next(45, 0.1f);
			return false;
		case 45: {
			check((S.flag || player_->is_spinning()) && D.bell_rings == S.rings0 && heard("hall_bell") == S.heard0,
					"on cooldown, X by the rope with the monster close spins the kid, and rings nothing");
			next(46);
			return false;
		}
		case 46: { // the stun's 3 s
			const float el = S.t - S.ring_t;
			if (S.step == 0 && el >= 2.8f) {
				S.step = 1;
				S.flag = S.ta->siege_stunned();
			}
			if (el < 3.25f) {
				return false;
			}
			check(S.flag && !S.ta->siege_stunned(), vformat("the Normal is still stunned 2.8 s after the ring, free again by 3.25 s"));
			Engine::get_singleton()->set_time_scale(6.0);
			next(47);
			return false;
		}
		case 47: { // the 90 s recharge
			const float el = S.t - S.ring_t;
			if (S.step == 0 && el >= 89.3f) {
				S.step = 1;
				S.flag = D.bell_ready();
				Dictionary d;
				defend_bell_hud(d);
				S.va = float(d["bell"]);
			}
			if (!D.bell_ready() && el < 100.0f) {
				return false;
			}
			Engine::get_singleton()->set_time_scale(1.0);
			check(!S.flag && S.va > 0.98f && S.va < 1.0f && D.bell_ready() && el > 89.6f && el < 90.6f,
					vformat("not charged 89.3 s after the ring (the pip at %.3f); charged again at %.1f s", S.va, el));
			next(48, 0.4f);
			return false;
		}
		case 48:
			check(D.highlight == Defend::HL_BELL, "charged again, the rope is highlighted again");
			clear_all();
			return true;

		// ---- perks_look: the captures
		case 100: {
			park_back();
			defend_buy_bell();
			const Vector3 kid = open_near(D.door + D.fwd * 6.0f + right * 4.5f);
			const Vector3 to = D.rope - kid;
			player_->teleport(Vector3(kid.x, streamer_->ground(kid.x, kid.z) + 0.3f, kid.z), std::atan2(to.x, to.z));
			S.ta = target(MonsterType::Gremlin, lawn(6.0f, 12.0f)); // (something out, so the rope offers itself)
			next(101, 1.0f);
			return false;
		}
		case 101: // the hall from the forecourt: the cote on the portico's ridge, the rope by the door glowing
			// (from the east of the forecourt: the start flag's pole stands between the door and the fields)
			pose(D.hall + D.fwd * 20.0f + right * 10.0f + Vector3(0, 3.2f, 0), D.hall + D.fwd * 5.5f + right * 1.5f + Vector3(0, 5.2f, 0), 52.0f);
			if (since() > 0.6f) {
				shoot("bell_hall.png");
				next(102);
			}
			return false;
		case 102: // the cote close
			pose(D.hall + D.fwd * 12.0f + right * 3.0f + Vector3(0, 8.0f, 0), D.hall + D.fwd * 6.05f + Vector3(0, 9.3f, 0), 40.0f);
			if (since() > 0.5f) {
				shoot("bell_cote.png");
				next(103);
			}
			return false;
		case 103: // the rope close, charged
			pose(D.rope + D.fwd * 3.2f + right * 1.6f + Vector3(0, 1.4f, 0), D.rope + Vector3(0, 1.9f, 0), 50.0f);
			if (since() > 0.5f) {
				shoot("bell_rope.png");
				defend_ring_bell();
				next(104);
			}
			return false;
		case 104: // rung: the bell swinging
			pose(D.hall + D.fwd * 12.0f + right * 3.0f + Vector3(0, 8.0f, 0), D.hall + D.fwd * 6.05f + Vector3(0, 9.3f, 0), 40.0f);
			if (since() > 0.28f) {
				shoot("bell_ring.png");
				next(105);
			}
			return false;
		case 105:
			pose(D.rope + D.fwd * 3.2f + right * 1.6f + Vector3(0, 1.4f, 0), D.rope + Vector3(0, 1.9f, 0), 50.0f);
			if (since() > 1.5f) {
				shoot("bell_rope_spent.png"); // (recharging: no glow)
				camera_->set_cinematic(false);
				defend_open_helpers("kid_cat"); // (every helper open: all six to hire, each with its perk line)
				next(106);
			}
			return false;
		case 106:
			if (since() > 0.8f) {
				shoot("helpers_perks.png");
				// The Costumes tab at 12 waves in total: the Dragon worn, the Cat open, the Bedsheet Ghost unlocked
				// (wearable), the Skeleton for sale, the Little Witch and the Pumpkin still silhouettes.
				D.waves_total = 12;
				wear_costume("dragon_kid");
				D.costumes.push_back("kid_ghost"); // (as unlocked, without the unlock's toast over the still)
				D.menu_tab = 4;
				shop_focus_ = "kid_skeleton";
				defend_open_menu();
				next(107);
			}
			return false;
		case 107:
			if (since() > 0.8f) {
				check(D.menu && D.menu_tab == 4, "the Costumes tab is open");
				shoot("costumes_tab.png");
				return true;
			}
			return false;
	}
	return false;
}

} // namespace tot
