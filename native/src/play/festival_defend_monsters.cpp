// Defend Town Hall, phase 5's monster half (docs/design/defend-town-hall.md, sections 3, 4 and 12). Another
// translation unit of FestivalGame, beside festival_defend.cpp:
//
//   - one spawn path for every monster of a night (wave groups, bosses, slime splits, brood packs) that gives
//     each its tier (monster_tiers.h: scale, HP with the wave's growth, speed, hall damage, drop), its health bar
//     and its siege, and holds the alive cap of 40;
//   - the siege's role and boss hooks that need no defenses (the Toadstool's healing puff, the Slime's split,
//     the Broodmother's packs, King Pumpkin's landing ring, The Wrapped One's wrap pulse, every boss's trample);
//   - the boss avenues (on the stock town: three road routes from spread-out spawn points, pushed off the walls);
//   - the next-wave preview (beacons on the spawn points the wave will use, a tall one on the boss's avenue, the
//     HUD's "Next:" line) and the HUD's boss bar;
//   - the per-wave tally line (DEFEND_WAVE) the night check prints and balance is tuned from.
//
// The hooks a defense must answer are stubs on Defend at the bottom of this file ("hooks"), and the role hooks
// on MonsterSiege (find_turret, hit_turret, leap_over) are left empty: the defenses merge fills both.

#include "play/festival_defend.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "play/combat.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/health_bar.h"
#include "play/monster_tiers.h"
#include "play/vfx.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
float flat_distance(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}
float wrap_angle_rad(float a) {
	return Math::fmod(a + float(Math_PI) * 3.0f, float(Math_TAU)) - float(Math_PI);
}
const Color BOSS_BEACON(0.82f, 0.4f, 1.0f);
const Color HEAL_GREEN(0.55f, 1.0f, 0.55f);
const Color BANDAGE(1.0f, 0.94f, 0.78f);
} // namespace

// ---------------------------------------------------------------- hooks (defenses)
// No-op stubs until the defenses exist; the defenses merge fills them in. Each is called from the boss's physics
// tick; the effects that need no defense (the ring on the ground, the swirl, the shake) are already played.
void FestivalGame::Defend::on_boss_shockwave(const Vector3 &pos, float radius) {
	(void)pos; // spring every trap (Snap Trap, Pumpkin Mine, ...) whose footprint is within `radius` of pos
	(void)radius;
}

void FestivalGame::Defend::on_wrap_turrets(const Vector3 &pos, float radius, float secs) {
	(void)pos; // wrap every turret within `radius` (as a Mummy's grab does): jammed until unwrapped, or `secs`
	(void)radius;
	(void)secs;
}

void FestivalGame::Defend::on_boss_trample(const Vector3 &pos, float radius) {
	(void)pos; // destroy (flatten, no refund) every barricade and decoy whose footprint is within `radius`
	(void)radius;
}

// ---------------------------------------------------------------- setup
void FestivalGame::defend_monsters_begin() {
	Defend &D = *defend_;
	D.bar_mat = HealthBar::make_material();
	D.siege.hurt_ally_near = [this](const Monster &healer, const Vector3 &pos, float r) {
		if (!defend_) {
			return false;
		}
		for (const Monster *m : defend_->alive) {
			if (m != &healer && m->target_alive() && m->hp() < m->max_hp() - 1e-3f && flat_distance(m->get_global_position(), pos) < r) {
				return true;
			}
		}
		return false;
	};
	D.siege.heal_near = [this](Monster &healer, const Vector3 &pos, float r) {
		if (!defend_) {
			return;
		}
		Vfx *fx = Vfx::get();
		if (fx) {
			fx->ring(pos + Vector3(0, 0.15f, 0), HEAL_GREEN, r, 0.6f);
		}
		for (Monster *m : defend_->alive) {
			if (m == &healer || !m->target_alive() || flat_distance(m->get_global_position(), pos) >= r) {
				continue;
			}
			const float healed = m->heal(m->max_hp() * HEAL_FRACTION * (m->is_boss() ? 0.2f : 1.0f));
			if (healed > 0.0f) {
				defend_->heals++;
				if (fx) {
					fx->sparkles(m->target_point(), HEAL_GREEN, 14, 2.0f, 0.8f, 1.4f);
				}
			}
		}
	};
	D.siege.split = [this](Monster &popped, const Vector3 &pos) {
		if (!defend_) {
			return;
		}
		const MonsterTier down = popped.tier() == MonsterTier::Huge ? MonsterTier::Big : MonsterTier::Normal;
		const float r = 0.9f * popped.scale();
		for (int k = 0; k < 2; ++k) {
			const float a = float(k) * Math_PI + float(popped.get_instance_id() % 7u);
			defend_->pending.push_back({ popped.type(), down, pos + Vector3(std::cos(a) * r, 0, std::sin(a) * r) });
		}
		defend_->splits++;
	};
	D.siege.brood = [this](Monster &boss, const Vector3 &pos, int count) {
		if (!defend_) {
			return;
		}
		// Behind her (away from the hall), out of the way of her own feet.
		Vector3 fwd = defend_->hall - pos;
		fwd.y = 0.0f;
		fwd = fwd.length() > 0.01f ? fwd.normalized() : Vector3(0, 0, 1);
		const Vector3 side(-fwd.z, 0, fwd.x);
		for (int k = 0; k < count; ++k) {
			const float s = float(k) - float(count - 1) * 0.5f;
			defend_->pending.push_back({ MonsterType::Spider, MonsterTier::Normal, pos - fwd * (boss.capsule_radius() + 1.2f) + side * s * 1.5f });
		}
		defend_->broods++;
		combat_->puff(pos + Vector3(0, 1.0f, 0), tuning(MonsterType::Spider).color, 30, 3.0f);
		popup(pos + Vector3(0, boss.capsule_height() + 1.0f, 0), "Spiderlings!", Color(0.85f, 0.55f, 1.0f), 1.3f, 1.4f);
	};
	D.siege.stomp = [this](Monster &boss, const Vector3 &pos, float r) {
		if (!defend_) {
			return;
		}
		defend_->stomps++;
		// King Pumpkin's landing: a ring rolls out over the ground (it springs every trap it passes), and it
		// knocks the kid's candy loose if they stand right under it.
		if (Vfx *fx = Vfx::get()) {
			fx->ring(pos + Vector3(0, 0.2f, 0), Color(1.0f, 0.62f, 0.25f), r, 0.55f);
			fx->smoke(pos + Vector3(0, 0.3f, 0), Color(0.75f, 0.7f, 0.62f), 2.2f, 7);
		}
		combat_->puff(pos + Vector3(0, 0.2f, 0), Color(0.85f, 0.8f, 0.7f), 34, 5.0f);
		const Vector3 pp = player_->get_global_position();
		if (!defend_->ignore_player && flat_distance(pp, pos) < boss.capsule_radius() + 1.8f && pp.y - pos.y < 1.0f && defend_->world.hurt_player) {
			defend_->world.hurt_player(pos);
		}
		defend_->on_boss_shockwave(pos, r);
	};
	D.siege.wrap = [this](Monster &boss, const Vector3 &pos, float r, float secs) {
		if (!defend_) {
			return;
		}
		defend_->wraps++;
		if (Vfx *fx = Vfx::get()) {
			fx->swirl(pos + Vector3(0, boss.capsule_height() * 0.5f, 0), BANDAGE, 3.5f);
			fx->ring(pos + Vector3(0, 0.25f, 0), BANDAGE, r, 0.8f);
		}
		call_audio("play_telegraph");
		defend_->on_wrap_turrets(pos, r, secs);
	};
	D.siege.trample = [this](Monster &boss, const Vector3 &pos, float r) {
		(void)boss;
		if (defend_) {
			defend_->tramples++;
			defend_->on_boss_trample(pos, r);
		}
	};
	// find_turret, hit_turret and leap_over stay empty: they need defenses (the merge).
}

// ---------------------------------------------------------------- spawning
Monster *FestivalGame::defend_spawn_monster(MonsterType type, MonsterTier tier, const Vector3 &at, DefendBoss boss, int avenue) {
	Defend &D = *defend_;
	if (D.live() >= DEFEND_MAX_ALIVE) {
		return nullptr; // (the night is full: section 4's cap of 40 alive)
	}
	if (boss != DefendBoss::None) {
		tier = MonsterTier::Boss;
		type = boss_stats(boss).type;
	}
	MonsterSpec spec;
	spec.tier = tier;
	spec.boss = boss;
	spec.hp = boss != DefendBoss::None ? defend_boss_hp(boss, D.wave) : defend_tier_hp(tuning(type).hp, tier, D.wave);
	spec.bar = D.bar_mat;
	const float s = tier_stats(tier).scale;
	Vector3 p = at;
	p.y = streamer_->ground(p.x, p.z) + (tuning(type).flying ? 1.3f : 0.3f);
	Monster *m = memnew(Monster);
	m->set_spec(spec);
	D.root->add_child(m);
	m->set_global_position(p);
	m->init(type, &D.world, nullptr, sub_seed(D.seed, 0x51E6E, uint64_t(D.wave), uint64_t(D.spawned)), Rect2(-1e5f, -1e5f, 2e5f, 2e5f));
	m->set_siege(&D.siege);
	if (boss != DefendBoss::None && avenue >= 0 && avenue < int(D.avenues.size())) {
		m->set_avenue(D.avenues[size_t(avenue)]);
	}
	m->on_gone = [this](Monster *gone) {
		if (defend_) {
			defend_->alive.erase(std::remove(defend_->alive.begin(), defend_->alive.end(), gone), defend_->alive.end());
			defend_->leaked.erase(std::remove(defend_->leaked.begin(), defend_->leaked.end(), gone), defend_->leaked.end());
			if (defend_->boss == gone) {
				defend_->boss = nullptr;
			}
		}
	};
	D.alive.push_back(m);
	D.spawned++;
	D.spawned_by[int(type) % int(MonsterType::Count)][int(tier) % 4]++;
	D.max_live = Math::max(D.max_live, D.live());
	combat_->puff(p, tuning(type).color, int(16 * Math::min(s, 3.0f)), 2.5f * std::sqrt(s));
	if (boss != DefendBoss::None) {
		D.boss = m;
		D.boss_spawned = boss;
		D.boss_name = boss_stats(boss).name;
		Array c;
		c.push_back(vformat("%s!", D.boss_name));
		c.push_back(2);
		call_ui("callout", c);
		call_audio("play_bell");
		camera_->shake(0.3f);
		UtilityFunctions::print(vformat("DEFEND boss %s on avenue %d: %.0f HP, %.2f m/s, scale %.1f, capsule r %.2f h %.2f", D.boss_name, avenue, m->max_hp(), m->speed(), m->scale(),
				m->capsule_radius(), m->capsule_height()));
	}
	return m;
}

// ---------------------------------------------------------------- boss avenues
// Section 2's three avenues. On the stock town: from three spawn points as far apart round the hall as there are,
// down the flow field's route to the hall, each point pushed away from walls so a boss's wide body keeps to the
// middle of the road.
void FestivalGame::defend_avenues() {
	Defend &D = *defend_;
	D.avenues.clear();
	D.avenue_spawn.clear();
	if (D.spawns.empty()) {
		return;
	}
	const auto angle = [&](int i) {
		const Vector3 d = D.spawns[size_t(i)] - D.hall;
		return std::atan2(d.x, d.z);
	};
	// First the longest walk (the grandest entrance), then each next as far round from the others as it can be.
	int first = 0;
	for (int i = 1; i < int(D.spawns.size()); ++i) {
		first = D.spawn_walk[size_t(i)] > D.spawn_walk[size_t(first)] ? i : first;
	}
	D.avenue_spawn.push_back(first);
	while (D.avenue_spawn.size() < 3 && D.avenue_spawn.size() < D.spawns.size()) {
		int best = -1;
		float best_gap = -1.0f;
		for (int i = 0; i < int(D.spawns.size()); ++i) {
			if (std::find(D.avenue_spawn.begin(), D.avenue_spawn.end(), i) != D.avenue_spawn.end()) {
				continue;
			}
			float gap = 1e9f;
			for (int j : D.avenue_spawn) {
				gap = Math::min(gap, std::abs(float(wrap_angle_rad(angle(i) - angle(j)))));
			}
			if (gap > best_gap) {
				best_gap = gap;
				best = i;
			}
		}
		D.avenue_spawn.push_back(best);
	}
	String info;
	for (int si : D.avenue_spawn) {
		std::vector<Vector3> pts;
		Vector3 p = D.spawns[size_t(si)];
		pts.push_back(p);
		for (int guard = 0; guard < 300; ++guard) {
			const Vector3 n = D.flow.next(p, D.hall);
			if (flat_distance(n, p) < 0.3f || D.flow.distance(n) >= D.flow.distance(p)) {
				break;
			}
			p = n;
			pts.push_back(p);
			if (D.flow.distance(p) < 1.5f) {
				break;
			}
		}
		// Off the walls: each inner point drifts away from the blocked cells within 3 m (a few small steps, never
		// onto a blocked cell).
		for (int it = 0; it < 6; ++it) {
			for (size_t k = 1; k + 1 < pts.size(); ++k) {
				int cx = 0, cz = 0;
				if (!D.nav.cell_of(pts[k], cx, cz)) {
					continue;
				}
				Vector3 push;
				const int R = int(std::ceil(3.0f / NavGrid::CELL));
				for (int dz = -R; dz <= R; ++dz) {
					for (int dx = -R; dx <= R; ++dx) {
						if (!D.nav.blocked(cx + dx, cz + dz)) {
							continue;
						}
						Vector3 away = pts[k] - D.nav.centre(cx + dx, cz + dz, pts[k].y);
						away.y = 0.0f;
						const float d = away.length();
						if (d > 0.01f && d < 3.0f) {
							push += away / d * (3.0f - d);
						}
					}
				}
				if (push.length() < 0.01f) {
					continue;
				}
				const Vector3 q = pts[k] + push.normalized() * Math::min(0.4f, push.length() * 0.05f);
				int qx = 0, qz = 0;
				if (D.nav.cell_of(q, qx, qz) && !D.nav.blocked(qx, qz)) {
					pts[k] = q;
				}
			}
		}
		for (Vector3 &q : pts) {
			q.y = streamer_->ground(q.x, q.z);
		}
		D.avenues.push_back(pts);
		info += vformat(" [spawn %d: %d points, %.0f m]", si, int(pts.size()), D.spawn_walk[size_t(si)]);
	}
	UtilityFunctions::print(vformat("DEFEND avenues %d:%s", int(D.avenues.size()), info));
}

// ---------------------------------------------------------------- the preview (section 4)
void FestivalGame::defend_preview_clear() {
	Defend &D = *defend_;
	for (MeshInstance3D *b : D.beacons) {
		b->queue_free(); // (only ever freed here, or with the night's root together with Defend itself)
	}
	D.beacons.clear();
}

void FestivalGame::defend_preview() {
	Defend &D = *defend_;
	defend_preview_clear();
	if (!D.arena || D.spawns.empty()) {
		return;
	}
	D.next = defend_plan_wave(D.wave, int(D.spawns.size()), D.seed, int(D.avenues.size()));
	D.next_ok = true;
	// A beacon on each spawn point the wave uses, in the colour of the first pack to come out of it (the nest
	// beacon: a soft column of light seen from across the town).
	std::vector<int> lit;
	for (const DefendGroup &g : D.next.groups) {
		if (g.boss != DefendBoss::None || std::find(lit.begin(), lit.end(), g.spawn) != lit.end()) {
			continue;
		}
		lit.push_back(g.spawn);
		const Color c = g.members.empty() ? Color(1.0f, 0.7f, 0.3f) : tuning(g.members[0]).color;
		MeshInstance3D *b = monster_beacon(c, 9.0f);
		b->set_name("SpawnBeacon");
		D.root->add_child(b);
		Vector3 at = D.spawns[size_t(g.spawn) % D.spawns.size()];
		at.y = streamer_->ground(at.x, at.z);
		b->set_global_position(at + Vector3(0, 9.0f, 0));
		D.beacons.push_back(b);
	}
	if (D.next.boss != DefendBoss::None && D.next.boss_avenue >= 0 && D.next.boss_avenue < int(D.avenues.size())) {
		// The boss's avenue: a tall, wide column (three times the height of a spawn beacon).
		MeshInstance3D *b = monster_beacon(BOSS_BEACON, 0.0f);
		b->set_name("BossBeacon");
		D.root->add_child(b);
		Vector3 at = D.avenues[size_t(D.next.boss_avenue)].front();
		at.y = streamer_->ground(at.x, at.z);
		b->set_scale(Vector3(4.0f, 3.0f, 4.0f));
		b->set_global_position(at + Vector3(0, 27.0f, 0));
		D.beacons.push_back(b);
	}
	D.next_line = String("Next: ") + String(defend_wave_summary(D.next).c_str());
	UtilityFunctions::print(vformat("DEFEND preview wave %d: %d beacons; %s", D.wave, int(D.beacons.size()), D.next_line));
}

// ---------------------------------------------------------------- frame
void FestivalGame::defend_monsters_step(float dt) {
	(void)dt;
	Defend &D = *defend_;
	// Monsters out of other monsters (slime splits, brood packs), while there is room.
	if (!D.pending.empty()) {
		std::vector<Defend::Pending> now;
		now.swap(D.pending);
		for (const Defend::Pending &p : now) {
			if (Monster *m = defend_spawn_monster(p.type, p.tier, p.at)) {
				combat_->puff(m->target_point(), tuning(p.type).color, 14, 2.0f);
			}
		}
	}
	for (const Monster *m : D.alive) {
		if (m->siege_reached_at() >= 0.0f && std::find(D.leaked.begin(), D.leaked.end(), m) == D.leaked.end()) {
			D.leaked.push_back(m);
			D.leaks++;
		}
	}
	D.max_live = Math::max(D.max_live, D.live());
}

void FestivalGame::defend_hud_extra(Dictionary &d) {
	Defend &D = *defend_;
	if (D.phase == Defend::SETUP && D.next_ok) {
		d["next"] = D.next_line;
	}
	if (D.boss && D.boss->target_alive()) {
		Dictionary b;
		b["name"] = D.boss_name;
		b["hp"] = D.boss->hp();
		b["max"] = D.boss->max_hp();
		d["boss"] = b;
	}
}

// One line per cleared wave: the night check prints them, and balance is tuned from them (section 13).
void FestivalGame::defend_tally(float took) {
	Defend &D = *defend_;
	String by;
	int total = 0;
	for (int t = 0; t < int(MonsterType::Count); ++t) {
		for (int tier = 0; tier < 4; ++tier) {
			const int n = D.spawned_by[t][tier];
			if (n > 0) {
				total += n;
				by += vformat("%s%s%s %d", by.is_empty() ? "" : ", ", tier == 0 ? "" : String(tier_stats(MonsterTier(tier)).name) + " ", monster_short_name(MonsterType(t), true), n);
			}
		}
	}
	UtilityFunctions::print(vformat("DEFEND_WAVE %2d  %6.1f s  spawned %3d (%s)  boss %s  leaks %d  hall %.0f/%.0f (took %.0f)  candy %d  splits %d brood %d heals %d stomps %d wraps %d  max alive %d",
			D.wave, took, total, by, D.boss_spawned == DefendBoss::None ? "-" : boss_stats(D.boss_spawned).name, D.leaks, D.hall_hp, D.hall_max, D.hall_damage_taken, D.wave_candy, D.splits,
			D.broods, D.heals, D.stomps, D.wraps, D.max_live));
}

} // namespace tot
