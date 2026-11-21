// Defend Town Hall, phase 5 (docs/design/defend-town-hall.md, section 5): the other nine defenses in the field.
// Another translation unit of FestivalGame next to festival_defend_build.cpp, which places, upgrades and sells
// them and calls in here for what they do:
//
//   - Spark Coil: a discharge every 1.6 s chaining from its target to the nearest monster within 4 m, up to 3 (5);
//     tier 3 stuns Normals 0.4 s. The arcs are pooled jagged ribbons (no lights, no per-frame mesh builds).
//   - Gumball Mortar: a lobbed shell bursting in 3 m (a radius, as the Blaster's "2 m" burst is); never inside
//     10 m or at a flyer (Ghosts walk: they can be shelled); unmanned it lands up to 2.5 m off; tier 3 splits
//     into three bursts in flight.
//   - Moonbeam Lantern: a steady beam on one target, its damage growing from 1 to 5 (7) a second over 4 s, dealt in
//     ticks of 0.25 s; tier 3 slows the target 30%. Manning and a Porch Lantern scale its damage (it has no shots).
//   - Taffy Patch: half speed on its square; it counts the monsters it holds and wears out after 25 (60); tier 3
//     roots hoppers and leapers (1.5 s and sticky: no hops or leaps).
//   - Boing Pad: flings Normal and Big ground monsters 10 (14) m back up the path (the flow field uphill), hurt
//     where they land; recharges. The kid bounces on it through the trampoline code (a body with "bounce" meta
//     that every monster near it is told to ignore).
//   - Pumpkin Mine: a ground monster on it lights the fuse; 0.4 s later 8 damage in 3 m, and it is gone.
//   - Scarecrow Decoy: ground monsters within 8 m (never a boss) walk at it and attack it (MonsterSiege::taunt);
//     40 (80) HP; tier 3 bursts into straw when destroyed, stunning ground monsters within 4 m for 2 s.
//   - Boo Balloon: every 10 (8) s, when a monster is near, BOO!: Normals within 6 (8) m run back up the path for
//     2.5 s, Bigs for 1 s.
//   - Porch Lantern: turrets within 7 m fire 25% (35%, 50%) faster, and from tier 2 reach 10% further. The best
//     lantern in reach counts; they do not stack.

#include "play/festival_defend.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/anim_kit.h"
#include "play/dragon_controller.h"
#include "play/combat.h"
#include "play/festival_camera.h"
#include "play/vfx.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
constexpr float ARC_LIFE = 0.18f;
constexpr int ARC_POOL = 96;
constexpr float FLING_G = 22.0f; // (a monster's gravity: monsters.cpp)
constexpr float BEAM_TICK = 0.25f;

float flat(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

// The traps' rule (role flags): flyers and Ghosts ignore every trap, and a Spider in mid-pounce sails over one.
bool trap_monster(const Monster *m) {
	return m->target_alive() && !m->role().ignores_traps && !m->leaping();
}
bool flyer(const Monster *m) {
	return m->role().role == MonsterRole::Flyer;
}

bool on_square(const DefendItem &it, const Monster *m) {
	const Vector3 l = Basis(Vector3(0, 1, 0), it.yaw).inverse().xform(m->get_global_position() - it.pos);
	return std::abs(l.x) < TRAP_HALF && std::abs(l.z) < TRAP_HALF && std::abs(l.y) < 1.2f;
}

bool seen(const DefendItem &it, const Monster *m) {
	return std::find(it.seen.begin(), it.seen.end(), m) != it.seen.end();
}

// A repeatable 0..1 from two numbers (the unmanned mortar's scatter).
float hash01(uint32_t a, uint32_t b) {
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return float(h & 0xFFFFFFu) / float(0x1000000);
}

float smooth01(float x) {
	x = Math::clamp(x, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

// A rotation whose +Z runs along dir.
Basis along(const Vector3 &dir, float len) {
	const Vector3 z = dir.length() > 1e-4f ? dir.normalized() : Vector3(0, 0, 1);
	Vector3 x = Vector3(0, 1, 0).cross(z);
	x = x.length() > 1e-3f ? x.normalized() : Vector3(1, 0, 0);
	const Vector3 y = z.cross(x);
	return Basis(x, y, z * len);
}

// Vertex-coloured looks for the additive glow material (no lights).
Ref<ArrayMesh> colour_mesh(const PackedVector3Array &v, const PackedColorArray &c) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = v;
	arrays[Mesh::ARRAY_COLOR] = c;
	Ref<ArrayMesh> m;
	m.instantiate();
	m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return m;
}

// A jagged lightning ribbon from z 0 to z 1: crossed strips (an outer blue glow and a white core) through nine
// kinked points. Scaled along z only, so the kinks keep their size whatever the length.
Ref<ArrayMesh> arc_ribbon(uint32_t seed) {
	const int n = 9;
	std::vector<Vector3> p(n);
	for (int i = 0; i < n; ++i) {
		const float t = float(i) / float(n - 1);
		const float j = (i == 0 || i == n - 1) ? 0.0f : 1.0f;
		p[size_t(i)] = Vector3((hash01(seed, uint32_t(i)) - 0.5f) * 0.6f * j, (hash01(seed + 77u, uint32_t(i)) - 0.5f) * 0.6f * j, t); // (kinks big enough to read at play distance)
	}
	PackedVector3Array v;
	PackedColorArray c;
	auto strip = [&](float w, const Vector3 &side, const Color &col) {
		for (int i = 0; i + 1 < n; ++i) {
			const Vector3 a = p[size_t(i)], b = p[size_t(i + 1)];
			const Vector3 a0 = a - side * w, a1 = a + side * w, b0 = b - side * w, b1 = b + side * w;
			for (const Vector3 &q : { a0, b0, b1, a0, b1, a1 }) {
				v.push_back(q);
				c.push_back(col);
			}
		}
	};
	strip(0.08f, Vector3(1, 0, 0), Color(0.25f, 0.5f, 1.0f));
	strip(0.08f, Vector3(0, 1, 0), Color(0.25f, 0.5f, 1.0f));
	strip(0.025f, Vector3(1, 0, 0), Color(0.95f, 1.0f, 1.0f));
	strip(0.025f, Vector3(0, 1, 0), Color(0.95f, 1.0f, 1.0f));
	return colour_mesh(v, c);
}

// The moonbeam: an open tube along +Z (length 1, radius 1) round a bright core of radius 0.35.
Ref<ArrayMesh> beam_tube() {
	PackedVector3Array v;
	PackedColorArray c;
	const int sides = 10;
	auto tube = [&](float r, const Color &col) {
		for (int i = 0; i < sides; ++i) {
			const float a0 = float(i) * Math_TAU / float(sides), a1 = float(i + 1) * Math_TAU / float(sides);
			const Vector3 d0(std::cos(a0) * r, std::sin(a0) * r, 0), d1(std::cos(a1) * r, std::sin(a1) * r, 0);
			for (const Vector3 &q : { d0, d1, d1 + Vector3(0, 0, 1), d0, d1 + Vector3(0, 0, 1), d0 + Vector3(0, 0, 1) }) {
				v.push_back(q);
				c.push_back(col);
			}
		}
	};
	tube(1.0f, Color(0.22f, 0.3f, 0.55f));
	tube(0.35f, Color(0.85f, 0.92f, 1.0f));
	return colour_mesh(v, c);
}

// A soft star of light: three crossed diamonds, bright in the middle and black (nothing, when added) at the tips.
// The three overlap at the middle (and over the beam's core), so each is a dim moonlight blue: added up on the
// target they read as a pale glow, never a white blow-out.
Ref<ArrayMesh> spot_star() {
	PackedVector3Array v;
	PackedColorArray c;
	const Color hot(0.3f, 0.38f, 0.6f), rim(0, 0, 0);
	const Vector3 axes[3][2] = { { Vector3(1, 0, 0), Vector3(0, 1, 0) }, { Vector3(0, 1, 0), Vector3(0, 0, 1) }, { Vector3(1, 0, 0), Vector3(0, 0, 1) } };
	for (const auto &ax : axes) {
		const Vector3 tips[4] = { ax[0], ax[1], -ax[0], -ax[1] };
		for (int k = 0; k < 4; ++k) {
			v.push_back(Vector3());
			c.push_back(hot);
			v.push_back(tips[k]);
			c.push_back(rim);
			v.push_back(tips[(k + 1) % 4]);
			c.push_back(rim);
		}
	}
	return colour_mesh(v, c);
}
} // namespace

// ---------------------------------------------------------------- shared
// Every turret's reach and rate, the one place they are spelled: the tier's listed numbers, the porch deck's height
// (section 2: x1.15 range), a Porch Lantern in reach (faster, and from tier 2 further), someone on it (the kid or a
// crew helper: x1.75), a Slime's goo (half the rate while it lasts).
float FestivalGame::defend_turret_range(const DefendItem &it) const {
	return defend_range(it.kind, it.tier, it.porch, defend_crew_pumpkin(it)) * it.buff_range; // (a Pumpkin helper on it: section 7)
}

float FestivalGame::defend_turret_rate(const DefendItem &it) const {
	return turret_base_rate(it.kind, it.tier) * it.buff_rate * (it.manned || it.crew >= 0 ? MANNED_BOOST : 1.0f) * (it.gum_t > 0.0f ? 0.5f : 1.0f);
}

bool FestivalGame::defend_turret_can_hit(const DefendItem &it, const Monster *m) const {
	if (!m || !m->target_alive()) {
		return false;
	}
	// Role flags (monster_tiers.h): nothing but the flyer-hitters reaches a Bat; goop does nothing to a Ghost either
	// (it floats over traps and puddles), while the mortar can shell one.
	const MonsterRoleInfo &ri = m->role();
	if (!defense_def(it.kind).hits_flyers && (ri.role == MonsterRole::Flyer || (it.kind == DefenseKind::Goop && ri.ignores_traps))) {
		return false;
	}
	const float d = flat(m->get_global_position(), it.pos);
	return d <= defend_turret_range(it) && d >= turret_min_range(it.kind, it.tier);
}

bool FestivalGame::defend_turret_track(DefendItem &it, float dt, bool sticky) {
	Defend &D = *defend_;
	if (!it.manned) {
		// The monster nearest the hall within reach (the flow field's distance); sticky keeps the one it has.
		it.retarget -= dt;
		const bool keep = it.target && D.is_alive(it.target) && defend_turret_can_hit(it, it.target);
		if (!keep || (!sticky && it.retarget <= 0.0f)) {
			it.retarget = 0.25f;
			it.target = nullptr;
			float best = 3e38f; // (off the walk grid counts too, last)
			for (Monster *m : D.alive) {
				if (!defend_turret_can_hit(it, m)) {
					continue;
				}
				const float d = D.flow.distance(m->get_global_position());
				if (d < best) {
					best = d;
					it.target = m;
				}
			}
		}
		if (it.target) {
			const Vector3 to = it.target->get_global_position() - it.pos;
			it.aim += anim::wrap_angle(std::atan2(to.x, to.z) - it.aim) * (1.0f - std::exp(-dt * 9.0f));
		}
	}
	if (it.model.head) {
		it.model.head->set_rotation(Vector3(0, it.aim - it.yaw, 0));
	}
	if (it.manned) {
		return Input::get_singleton()->is_action_pressed("attack") && !menu_open_;
	}
	if (!it.target) {
		return false;
	}
	const Vector3 to = it.target->get_global_position() - it.pos;
	return std::abs(anim::wrap_angle(std::atan2(to.x, to.z) - it.aim)) < 0.3f;
}

Vector3 FestivalGame::defend_up_path(const Vector3 &from, float metres) const {
	const Defend &D = *defend_;
	Vector3 away(from.x - D.hall.x, 0, from.z - D.hall.z);
	away = away.length() > 0.01f ? away.normalized() : Vector3(0, 0, 1);
	Vector3 best = from + away * metres;
	const float d0 = D.flow.distance(from);
	if (d0 < FlowField::UNREACHED * 0.5f && !D.nav.empty()) {
		// The open cell in plain sight about `metres` off that adds the most walking (never across a wall into
		// another lane: no more than 1.6 times the distance flown).
		float best_score = -1e9f;
		bool found = false;
		for (float r : { metres, metres * 0.8f, metres * 0.6f, metres * 0.4f }) {
			for (int k = 0; k < 32; ++k) {
				const float a = float(k) * Math_TAU / 32.0f;
				const Vector3 p = from + Vector3(std::cos(a), 0, std::sin(a)) * r;
				int x, z;
				if (!D.nav.cell_of(p, x, z) || D.nav.blocked(x, z) || !D.nav.line(from, p)) {
					continue;
				}
				const float dp = D.flow.distance(p);
				if (dp >= FlowField::UNREACHED * 0.5f || dp - d0 > r * 1.6f) {
					continue;
				}
				const float score = (dp - d0) - 0.3f * (metres - r);
				if (score > best_score) {
					best_score = score;
					best = p;
					found = true;
				}
			}
			if (found && best_score > r * 0.6f) {
				break;
			}
		}
	}
	best.y = streamer_->ground(best.x, best.z);
	return best;
}

void FestivalGame::defend_arc(const Vector3 &a, const Vector3 &b) {
	Defend &D = *defend_;
	DefendArc *slot = nullptr;
	for (DefendArc &arc : D.arcs) {
		if (arc.life <= 0.0f) {
			slot = &arc;
			break;
		}
	}
	if (!slot) {
		if (int(D.arcs.size()) >= ARC_POOL) {
			return;
		}
		DefendArc arc;
		arc.node = memnew(MeshInstance3D);
		arc.node->set_material_override(D.glow_mat);
		arc.node->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		D.root->add_child(arc.node);
		D.arcs.push_back(arc);
		slot = &D.arcs.back();
	}
	slot->life = ARC_LIFE;
	slot->node->set_mesh(D.arc_mesh[(D.discharges + int(D.arcs.size())) % 3]);
	slot->node->set_global_transform(Transform3D(along(b - a, a.distance_to(b)), a));
	slot->node->set_visible(true);
}

// ---------------------------------------------------------------- placing and upgrading
void FestivalGame::defend_catalogue_init(DefendItem &it, bool quiet) {
	Defend &D = *defend_;
	if (it.kind == DefenseKind::Boing) {
		if (!it.body) {
			// The kid bounces on it through the trampoline code: a body with "bounce" meta on the mat. Monsters walk
			// over the pad, so each one that comes near is told to ignore this body (defend_catalogue_step).
			it.body = memnew(StaticBody3D);
			it.body->set_collision_layer(1);
			it.body->set_collision_mask(0);
			it.body->set_meta("shot_through", true);
			CollisionShape3D *cs = memnew(CollisionShape3D);
			Ref<CylinderShape3D> cyl;
			cyl.instantiate();
			cyl->set_radius(1.15f);
			cyl->set_height(0.4f);
			cs->set_shape(cyl);
			cs->set_position(Vector3(0, 0.2f, 0));
			it.body->add_child(cs);
			it.model.root->add_child(it.body);
			it.seen.clear();
		}
		it.body->set_meta("bounce", boing_stats(it.tier).kid_bounce);
	}
	if (it.kind == DefenseKind::Lantern && !it.aura) {
		if (D.aura_mat.is_null()) {
			D.aura_mat.instantiate();
			D.aura_mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
			D.aura_mat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
			D.aura_mat->set_albedo(Color(1.0f, 0.78f, 0.4f, 0.3f));
			D.aura_mat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		}
		it.aura = memnew(MeshInstance3D);
		it.aura->set_mesh(range_ring_mesh(lantern_stats(it.tier).radius, 0.12f));
		it.aura->set_material_override(D.aura_mat);
		it.aura->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		it.aura->set_position(Vector3(0, 0.05f, 0));
		it.model.root->add_child(it.aura);
	}
	if (it.kind == DefenseKind::Lantern && !quiet) {
		defend_sfx("lantern_aura"); // (placed or upgraded: its ring pulses on)
	}
	if (it.kind == DefenseKind::Boo) {
		it.cd = Math::min(it.cd, 0.5f); // (ready to shout soon after it lands)
	}
}

// Porch Lanterns: the best one in reach of each turret (every frame, and after a restored night is placed).
void FestivalGame::defend_lantern_buffs() {
	Defend &D = *defend_;
	for (DefendItem &t : D.items) {
		if (!t.turret()) {
			continue;
		}
		t.buff_rate = t.buff_range = 1.0f;
		for (const DefendItem &l : D.items) {
			if (l.kind != DefenseKind::Lantern || l.dead) {
				continue;
			}
			const LanternStats ls = lantern_stats(l.tier);
			if (flat(l.pos, t.pos) <= ls.radius) {
				t.buff_rate = Math::max(t.buff_rate, ls.rate);
				t.buff_range = Math::max(t.buff_range, ls.range);
			}
		}
	}
}

// ---------------------------------------------------------------- each frame, before the items
void FestivalGame::defend_catalogue_fx(float dt) {
	Defend &D = *defend_;
	if (D.glow_mat.is_null()) {
		D.glow_mat.instantiate();
		D.glow_mat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
		D.glow_mat->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD);
		D.glow_mat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		D.glow_mat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		D.glow_mat->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
		for (int k = 0; k < 3; ++k) {
			D.arc_mesh[k] = arc_ribbon(uint32_t(101 + k * 37));
		}
		D.beam_mesh = beam_tube();
		D.spot_mesh = spot_star();
		const int gum[3] = { pal::GUMBALL_RED, pal::GUMBALL_BLUE, pal::CANDY_LEMON };
		for (int k = 0; k < 3; ++k) {
			MeshBuilder g;
			g.blob(Vector3(0, 0, 0), Vector3(0.2f, 0.2f, 0.2f), mat_cell(gum[k], mat::VINYL), 1);
			g.blob(Vector3(0.07f, 0.08f, 0.06f), Vector3(0.06f, 0.05f, 0.06f), pal::LOLLY_WHITE, 0); // its shine
			D.gumball_mesh[k] = g.build();
		}
	}
	defend_lantern_buffs();
	if (D.aura_mat.is_valid()) {
		const float s = float(Time::get_singleton()->get_ticks_msec()) * 0.001f;
		D.aura_mat->set_albedo(Color(1.0f, 0.78f, 0.4f, 0.22f + 0.1f * std::sin(s * 2.4f)));
	}
	// Arcs crackle (a different kink every frame) and go out.
	for (DefendArc &a : D.arcs) {
		if (a.life <= 0.0f) {
			continue;
		}
		a.life -= dt;
		if (a.life <= 0.0f) {
			a.node->set_visible(false);
		} else {
			a.node->set_mesh(D.arc_mesh[int(Engine::get_singleton()->get_process_frames() + uint64_t(&a - D.arcs.data())) % 3]);
		}
	}
	// Flung monsters: hurt where they land.
	for (size_t i = 0; i < D.flung.size();) {
		DefendFlung &f = D.flung[i];
		f.t += dt;
		bool done = false;
		if (!D.is_alive(f.m)) {
			done = true;
		} else if ((f.t > 0.2f && !f.m->siege_flung()) || f.t > 4.0f) {
			const Vector3 p = f.m->get_global_position();
			D.fling_last = flat(f.from, p);
			D.fling_gain = D.flow.distance(p) - f.from_walk;
			combat_->puff(p + Vector3(0, 0.15f, 0), Color(0.85f, 0.8f, 0.7f), 18, 3.0f);
			if (f.m->siege_hit(f.damage, p + Vector3(0, 1, 0), 0.0f, false)) {
				D.def_pops++;
				if (DefendItem *o = D.item(f.owner)) {
					o->pops++;
				}
			}
			done = true;
		}
		if (done) {
			D.flung[i] = D.flung.back();
			D.flung.pop_back();
		} else {
			++i;
		}
	}
}

// ---------------------------------------------------------------- the turrets' shots
void FestivalGame::defend_spark_discharge(DefendItem &it) {
	Defend &D = *defend_;
	const SparkStats st = spark_stats(it.tier);
	const Vector3 from = it.model.muzzle ? it.model.muzzle->get_global_position() : it.pos + Vector3(0, 2.0f, 0);
	it.fire_anim = 1.0f;
	it.shots++;
	it.crew_shots += it.crew >= 0 ? 1 : 0;
	D.shots_fired++;
	D.discharges++;
	defend_sfx("spark_zap"); // (once a discharge, not once an arc)
	Monster *cur = it.target && D.is_alive(it.target) && defend_turret_can_hit(it, it.target) ? it.target : nullptr;
	if (!cur) {
		// (manned, nothing in reach: it crackles into the ground ahead, toward the crosshair)
		Vector3 to = it.pos + Vector3(std::sin(it.aim), 0, std::cos(it.aim)) * (it.manned && D.aim_on ? Math::clamp(flat(D.aim_point, it.pos), 1.5f, 3.5f) : 3.0f);
		to.y = streamer_->ground(to.x, to.z);
		defend_arc(from, to);
		it.last_chain = 0;
		return;
	}
	// The chain: the target, then each time the nearest monster within reach of the last one not yet struck.
	std::vector<Monster *> hit;
	while (cur && int(hit.size()) < st.chain) {
		hit.push_back(cur);
		const Vector3 at = cur->target_point();
		Monster *next = nullptr;
		float best = st.hop;
		for (Monster *m : D.alive) {
			if (!m->target_alive() || std::find(hit.begin(), hit.end(), m) != hit.end()) {
				continue;
			}
			const float d = m->target_point().distance_to(at);
			if (d < best) {
				best = d;
				next = m;
			}
		}
		cur = next;
	}
	Vector3 prev = from;
	std::vector<Vector3> points;
	for (Monster *m : hit) {
		points.push_back(m->target_point());
	}
	for (const Vector3 &p : points) {
		defend_arc(prev, p);
		prev = p;
	}
	const float damage = st.damage * defend_crew_power(it); // (section 7: a Little Witch on the seat, x1.25)
	for (size_t i = 0; i < hit.size(); ++i) {
		Monster *m = hit[i];
		if (m->siege_hit(damage, it.pos, TURRET_KNOCK, it.manned)) {
			D.def_pops++;
			it.pops++;
		} else if (st.stun > 0.0f && m->siege_tier() == SiegeTier::Normal) {
			m->siege_stun(st.stun);
		}
		if (Vfx *v = Vfx::get()) {
			v->sparkles(points[i], Color(0.55f, 0.85f, 1.0f), 8, 2.5f, 0.7f, 0.6f);
		}
	}
	it.last_chain = int(hit.size());
	D.chain_max = Math::max(D.chain_max, it.last_chain);
}

void FestivalGame::defend_mortar_fire(DefendItem &it) {
	Defend &D = *defend_;
	const MortarStats st = mortar_stats(it.tier);
	const Vector3 from = it.model.muzzle ? it.model.muzzle->get_global_position() : it.pos + Vector3(0, 1.2f, 0);
	const Vector3 fwd(std::sin(it.aim), 0, std::cos(it.aim));
	Vector3 aim;
	const float est = 1.1f + 0.7f * Math::clamp(defend_turret_range(it) * 0.5f / 30.0f, 0.0f, 1.0f);
	if (it.manned && D.aim_on) {
		aim = D.aim_point; // the turret view (section 14, item 16): on the crosshair's point (clamped to its reach below)
	} else if (it.target && D.is_alive(it.target) && defend_turret_can_hit(it, it.target)) {
		const Vector3 v = it.target->get_velocity();
		aim = it.target->get_global_position() + Vector3(v.x, 0, v.z) * est; // (led by where it is going)
	} else {
		aim = it.pos + fwd * 16.0f;
	}
	D.mortar_aim = aim;
	if (!it.manned && it.crew < 0) {
		// Poor aim unmanned (a crew helper on it aims as the kid does): up to 2.5 m off (repeatable: the item and its
		// shot count).
		const float a = hash01(uint32_t(it.id), uint32_t(it.shots * 2)) * Math_TAU, r = st.scatter * std::sqrt(hash01(uint32_t(it.id), uint32_t(it.shots * 2 + 1)));
		aim += Vector3(std::cos(a), 0, std::sin(a)) * r;
	}
	Vector3 to(aim.x - it.pos.x, 0, aim.z - it.pos.z);
	const float dist = Math::clamp(to.length(), st.min_range, defend_turret_range(it));
	to = to.length() > 0.01f ? to.normalized() : fwd;
	aim = it.pos + to * dist;
	aim.y = defend_surface(aim.x, aim.z, it.pos.y);
	const Vector3 side(-to.z, 0, to.x);
	for (int k = 0; k < st.bursts; ++k) {
		Vector3 land = aim + side * (k == 0 ? 0.0f : (k == 1 ? st.split : -st.split)) + to * (k == 0 ? 0.0f : -0.6f);
		land.y = defend_surface(land.x, land.z, aim.y);
		DefendShot s;
		s.mortar = true;
		s.owner = it.id;
		s.tier = it.tier;
		s.from = from;
		s.pos = from;
		s.land = land;
		s.split = aim;
		s.flight = (1.0f + 0.8f * dist / 30.0f) * (1.0f + 0.07f * float(k)); // (a split pops pop-pop-pop)
		s.peak = 4.0f + dist * 0.2f;
		s.damage = st.damage;
		s.radius = st.radius;
		s.by_player = it.manned;
		s.shown = k == 0;
		MeshInstance3D *node = memnew(MeshInstance3D);
		node->set_mesh(D.gumball_mesh[k % 3]);
		node->set_material_override(gen_->get_toon_material());
		node->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		node->set_instance_shader_parameter("keep_visible", 1.0f);
		node->set_visible(s.shown);
		D.root->add_child(node);
		node->set_global_position(from);
		s.node = node;
		D.shots.push_back(s);
	}
	it.shots++;
	it.crew_shots += it.crew >= 0 ? 1 : 0;
	it.fire_anim = 1.0f;
	D.shots_fired++;
	D.mortar_volleys++;
	combat_->puff(from, Color(1.0f, 0.55f, 0.75f), 10, 2.2f);
	defend_sfx("mortar_thump");
}

bool FestivalGame::defend_mortar_step(DefendShot &s, float dt) {
	Defend &D = *defend_;
	(void)dt;
	const float f = Math::clamp(s.t / s.flight, 0.0f, 1.0f);
	const Vector3 goal = s.split.lerp(s.land, smooth01((f - 0.42f) / 0.25f)); // (a split's side shells peel off the middle one's arc)
	s.pos = s.from.lerp(goal, f) + Vector3(0, std::sin(f * Math_PI) * s.peak, 0);
	if (!s.shown && f > 0.42f) {
		s.shown = true;
		s.node->set_visible(true);
		combat_->puff(s.pos, Color(1.0f, 0.6f, 0.85f), 8, 2.0f); // pop: it splits
	}
	s.node->set_global_position(s.pos);
	s.node->set_rotation(Vector3(s.t * 7.0f, s.t * 4.0f, 0));
	if (f < 1.0f) {
		return false;
	}
	// Burst: everything on the ground within the radius (never a flyer).
	int hits = 0;
	for (Monster *m : std::vector<Monster *>(D.alive)) {
		if (!m->target_alive() || flyer(m)) {
			continue;
		}
		const Vector3 p = m->get_global_position();
		if (flat(p, s.land) > s.radius || std::abs(p.y - s.land.y) > 2.5f) {
			continue;
		}
		hits++;
		if (m->siege_hit(s.damage, s.land, TURRET_KNOCK, s.by_player)) {
			D.def_pops++;
			if (DefendItem *o = D.item(s.owner)) {
				o->pops++;
			}
		}
	}
	D.mortar_bursts++;
	D.mortar_last = s.land;
	D.mortar_last_hits = hits;
	const Vector3 c = s.land + Vector3(0, 0.3f, 0);
	combat_->puff(c, Color(1.0f, 0.45f, 0.7f), 22, 4.5f);
	combat_->puff(c, Color(0.45f, 0.7f, 1.0f), 14, 3.5f);
	if (Vfx *v = Vfx::get()) {
		v->ring(s.land + Vector3(0, 0.1f, 0), Color(1.0f, 0.7f, 0.85f), s.radius, 0.4f);
		v->candy_sparkles(c, Color(1.0f, 0.8f, 0.4f), 18, 4.0f, 1.0f, 1.0f);
	}
	defend_sfx("mortar_burst"); // (a tier-3 split's three: the gap thins them)
	if (flat(s.land, player_->get_global_position()) < 10.0f) {
		camera_->shake(0.15f);
	}
	return true;
}

// ---------------------------------------------------------------- the Scarecrow Decoy
bool FestivalGame::defend_taunt(const Vector3 &pos, int &id, Vector3 &point) {
	Defend &D = *defend_;
	float best = 1e9f;
	for (const DefendItem &it : D.items) {
		if (it.kind != DefenseKind::Decoy || it.dead) {
			continue;
		}
		const float d = flat(pos, it.pos);
		if (d > decoy_stats(it.tier).radius || std::abs(pos.y - it.pos.y) > 3.0f || d >= best) {
			continue;
		}
		Vector3 out(pos.x - it.pos.x, 0, pos.z - it.pos.z);
		out = out.length() > 0.01f ? out.normalized() : Vector3(0, 0, 1);
		// Only in plain sight on the walk grid (a taunted monster walks straight at it: never into a hedge or a
		// wall), tested to just outside its base's stamped disc.
		const Vector3 reach = it.pos + out * (DEFENSE_BASE_R + 0.45f + NavGrid::CELL);
		if (!D.nav.empty() && !D.nav.line(Vector3(pos.x, it.pos.y, pos.z), Vector3(reach.x, it.pos.y, reach.z))) {
			continue;
		}
		best = d;
		id = it.id;
		point = it.pos + out * DEFENSE_BASE_R;
		point.y = pos.y;
	}
	return best < 1e8f;
}

void FestivalGame::defend_decoy_hit(DefendItem &it, float damage, const Vector3 &from) {
	Defend &D = *defend_;
	it.hp -= damage;
	it.hit_flash = 0.25f;
	D.decoy_hits++;
	defend_sfx("barricade_chew");
	combat_->puff(Vector3(from.x, it.pos.y + 1.0f, from.z).lerp(it.pos + Vector3(0, 1.0f, 0), 0.7f), Color(0.95f, 0.85f, 0.45f), 10, 2.0f);
	if (it.hp > 0.0f) {
		return;
	}
	it.dead = true;
	D.decoys_down++;
	const DecoyStats st = decoy_stats(it.tier);
	combat_->puff(it.pos + Vector3(0, 1.0f, 0), Color(0.95f, 0.82f, 0.4f), 44, 4.5f);
	if (st.burst) {
		// Tier 3: it bursts into straw, and ground monsters close by are stunned.
		for (Monster *m : D.alive) {
			if (m->target_alive() && !flyer(m) && !m->is_boss() && flat(m->get_global_position(), it.pos) <= st.burst_r) {
				m->siege_stun(st.burst_stun);
				D.straw_stuns++;
			}
		}
		combat_->puff(it.pos + Vector3(0, 0.6f, 0), Color(1.0f, 0.9f, 0.5f), 60, 7.0f);
		if (Vfx *v = Vfx::get()) {
			v->ring(it.pos + Vector3(0, 0.15f, 0), Color(1.0f, 0.88f, 0.5f), st.burst_r, 0.5f);
			v->sparkles(it.pos + Vector3(0, 1.2f, 0), Color(1.0f, 0.85f, 0.4f), 30, 4.0f, 1.2f, 1.0f);
		}
	}
	defend_sfx("barricade_break");
	popup(it.pos + Vector3(0, 2.4f, 0), st.burst ? String("Straw burst!") : String("Decoy down!"), Color(1.0f, 0.75f, 0.4f), 1.0f, 1.3f);
}

// ---------------------------------------------------------------- each of the nine, each frame
void FestivalGame::defend_catalogue_step(DefendItem &it, float dt) {
	Defend &D = *defend_;
	const float now = float(Time::get_singleton()->get_ticks_msec()) * 0.001f + float(it.id) * 1.3f;
	switch (it.kind) {
		case DefenseKind::Spark: {
			const bool fire = defend_turret_track(it, dt, false);
			it.cd -= dt;
			if (fire && it.cd <= 0.0f) {
				it.cd = 1.0f / defend_turret_rate(it);
				defend_spark_discharge(it);
			}
			it.cd = Math::max(it.cd, -0.1f);
			it.fire_anim = Math::max(0.0f, it.fire_anim - dt * 3.0f);
			if (it.model.spin) {
				it.model.spin->rotate_y(dt * (0.8f + 9.0f * it.fire_anim));
			}
			if (it.model.head) {
				const float k = it.fire_anim;
				it.model.head->set_scale(Vector3(1.0f + 0.06f * k, 1.0f + 0.1f * k, 1.0f + 0.06f * k));
			}
			break;
		}
		case DefenseKind::Mortar: {
			const bool fire = defend_turret_track(it, dt, false);
			it.cd -= dt;
			if (fire && it.cd <= 0.0f) {
				it.cd = 1.0f / defend_turret_rate(it);
				defend_mortar_fire(it);
			}
			it.cd = Math::max(it.cd, -0.1f);
			it.fire_anim = Math::max(0.0f, it.fire_anim - dt * 4.0f);
			if (it.model.head) {
				const float k = it.fire_anim;
				it.model.head->set_scale(Vector3(1.0f + 0.1f * k, 1.0f - 0.12f * k, 1.0f + 0.1f * k)); // the thump
			}
			break;
		}
		case DefenseKind::Moonbeam: {
			const MoonStats st = moon_stats(it.tier);
			const bool fire = defend_turret_track(it, dt, true) && it.target && D.is_alive(it.target) && defend_turret_can_hit(it, it.target);
			float ramp = 0.0f;
			D.beams_on += fire ? 1 : 0; // (the hum loop: while any beam is on)
			if (fire) {
				if (it.beam_of != it.target) {
					it.beam_of = it.target; // a new target: the beam starts small again
					it.beam_t = 0.0f;
					it.beam_acc = 0.0f;
					it.beam_tick = BEAM_TICK;
				}
				it.beam_t += dt;
				ramp = Math::clamp(it.beam_t / st.ramp, 0.0f, 1.0f);
				const float dps = (st.dps_min + (st.dps_max - st.dps_min) * ramp) * defend_turret_rate(it) * defend_crew_power(it); // (a Little Witch on it: x1.25)
				it.beam_peak = Math::max(it.beam_peak, dps);
				it.beam_acc += dps * dt;
				it.beam_tick -= dt;
				if (st.slow > 0.0f) {
					it.target->siege_slow(1.0f - st.slow, 0.3f, false);
				}
				if (it.beam_tick <= 0.0f) {
					it.beam_tick += BEAM_TICK;
					const float dmg = it.beam_acc;
					it.beam_acc = 0.0f;
					it.beam_dealt += dmg;
					if (it.target->siege_hit(dmg, it.pos, 0.0f, it.manned, true)) { // (soft: no white hit flash four times a second)
						D.def_pops++;
						it.pops++;
					}
				}
			} else {
				it.beam_of = nullptr;
				it.beam_t = 0.0f;
				it.beam_acc = 0.0f;
			}
			// The beam's look: a glowing tube from the lens to the target, wider as it grows, a star where it lands.
			if (!it.beam && it.model.root) {
				it.beam = memnew(Node3D);
				it.model.root->add_child(it.beam);
				it.beam_shaft = memnew(MeshInstance3D);
				it.beam_shaft->set_mesh(D.beam_mesh);
				it.beam_shaft->set_material_override(D.glow_mat);
				it.beam_shaft->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
				it.beam->add_child(it.beam_shaft);
				it.beam_spot = memnew(MeshInstance3D);
				it.beam_spot->set_mesh(D.spot_mesh);
				it.beam_spot->set_material_override(D.glow_mat);
				it.beam_spot->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
				it.beam->add_child(it.beam_spot);
			}
			if (it.beam) {
				it.beam->set_visible(fire);
				if (fire && it.model.muzzle) {
					const Vector3 a = it.model.muzzle->get_global_position(), b = it.target->target_point();
					const float w = (0.05f + 0.08f * ramp) * (1.0f + 0.12f * std::sin(now * 23.0f));
					it.beam_shaft->set_global_transform(Transform3D(along(b - a, a.distance_to(b)).scaled_local(Vector3(w, w, 1.0f)), a));
					const float s = 0.22f + 0.26f * ramp + 0.05f * std::sin(now * 17.0f);
					it.beam_spot->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), now * 2.0f).scaled(Vector3(s, s, s)), b));
					if (int(it.beam_t * 5.0f) != int((it.beam_t - dt) * 5.0f)) {
						if (Vfx *v = Vfx::get()) {
							v->sparkles(b, Color(0.7f, 0.85f, 1.0f), 3 + int(ramp * 4.0f), 1.5f, 0.6f, 0.8f);
						}
					}
				}
			}
			break;
		}
		case DefenseKind::Taffy: {
			const TaffyStats st = taffy_stats(it.tier);
			bool trodden = false;
			for (Monster *m : D.alive) {
				if (!trap_monster(m) || !on_square(it, m)) {
					continue;
				}
				trodden = true;
				m->siege_slow(1.0f - st.slow, 0.3f, st.root);
				if (!seen(it, m)) {
					it.seen.push_back(m);
					it.uses++;
					defend_sfx("taffy_squelch"); // (on stepping in, not every frame)
					const MonsterRoleInfo &ri = m->role();
					if (st.root && (ri.hops_barricades || ri.can_leap)) { // (hoppers and leapers)
						m->siege_stun(st.root_t); // stuck fast
						D.taffy_roots++;
						combat_->puff(m->get_global_position() + Vector3(0, 0.2f, 0), Color(1.0f, 0.55f, 0.85f), 10, 1.5f);
					}
				}
			}
			if (trodden) {
				it.fire_anim = 1.0f;
			}
			it.fire_anim = Math::max(0.0f, it.fire_anim - dt * 2.0f);
			if (it.model.bob) {
				const float wear = 1.0f - 0.55f * float(it.uses) / float(Math::max(1, st.uses)); // (thinner and smaller as it wears)
				const float w = 0.06f * it.fire_anim * std::sin(now * 9.0f), xz = 0.8f + 0.2f * wear;
				it.model.bob->set_scale(Vector3(xz * (1.0f + w), wear * (1.0f - w), xz * (1.0f - w)));
			}
			if (it.uses >= st.uses) {
				it.dead = true; // worn out
				D.taffy_worn++;
				combat_->puff(it.pos + Vector3(0, 0.2f, 0), Color(1.0f, 0.6f, 0.85f), 24, 2.5f);
				popup(it.pos + Vector3(0, 1.2f, 0), "Worn out", Color(1.0f, 0.7f, 0.85f), 0.9f, 1.1f);
			}
			break;
		}
		case DefenseKind::Boing: {
			const BoingStats st = boing_stats(it.tier);
			// The kid's bounce body is not for monsters: each one near it is told to ignore it.
			if (it.body) {
				for (Monster *m : D.alive) {
					if (!seen(it, m) && flat(m->get_global_position(), it.pos) < 7.0f) {
						m->add_collision_exception_with(it.body);
						it.seen.push_back(m);
					}
				}
			}
			it.cd -= dt;
			if (it.cd <= 0.0f) {
				int flung = 0;
				for (Monster *m : D.alive) {
					const SiegeTier tier = m->siege_tier();
					if (!trap_monster(m) || (tier != SiegeTier::Normal && tier != SiegeTier::Big) || m->siege_flung() || !on_square(it, m)) {
						continue;
					}
					// Back up the path: a ballistic hop to a spot about `fling` metres further from the hall.
					const Vector3 from = m->get_global_position();
					const Vector3 land = defend_up_path(from, st.fling);
					Vector3 h(land.x - from.x, 0, land.z - from.z);
					const float t = 0.8f + h.length() * 0.03f;
					h /= t;
					m->siege_fling(Vector3(h.x, (land.y - from.y + 0.5f * FLING_G * t * t) / t, h.z));
					DefendFlung f;
					f.m = m;
					f.damage = st.land_damage;
					f.from = from;
					f.from_walk = D.flow.distance(from);
					f.owner = it.id;
					D.flung.push_back(f);
					D.flings++;
					flung++;
				}
				if (flung > 0) {
					it.cd = st.recharge;
					it.fire_anim = 1.0f;
					combat_->puff(it.pos + Vector3(0, 0.5f, 0), Color(0.6f, 1.0f, 0.95f), 16, 3.0f);
					defend_sfx("boing"); // (the kid's own bounce on it keeps play_bounce)
				}
			}
			it.cd = Math::max(it.cd, -0.1f);
			it.fire_anim = Math::max(0.0f, it.fire_anim - dt * 2.2f);
			if (it.model.bob) {
				// Squash, then spring up and wobble out.
				const float k = it.fire_anim, ph = (1.0f - k) * 3.0f * Math_PI;
				const float y = 1.0f - 0.45f * std::sin(ph) * k * k;
				it.model.bob->set_scale(Vector3(1.0f + (1.0f - y) * 0.25f, y, 1.0f + (1.0f - y) * 0.25f));
			}
			if (it.model.ready) {
				it.model.ready->set_visible(it.cd <= 0.0f);
				it.model.ready->set_rotation(Vector3(0, now * 1.5f, 0));
			}
			break;
		}
		case DefenseKind::Mine: {
			const MineStats st = mine_stats(it.tier);
			it.trap_t += dt;
			if (it.trap == DefendItem::ARMED) {
				for (const Monster *m : D.alive) {
					if (trap_monster(m) && on_square(it, m)) {
						it.trap = DefendItem::CLICK; // the fuse is lit
						it.trap_t = 0.0f;
						call_audio("play_fizzle");
						break;
					}
				}
				if (it.model.bob) {
					it.model.bob->set_scale(Vector3(1, 1.0f + 0.03f * std::sin(now * 2.0f), 1));
				}
			} else if (it.trap == DefendItem::CLICK) {
				const float f = Math::clamp(it.trap_t / st.fuse, 0.0f, 1.0f);
				if (it.model.bob) {
					const float s = 1.0f + 0.35f * f;
					it.model.bob->set_scale(Vector3(s, s * (1.0f + 0.1f * std::sin(it.trap_t * 60.0f)), s));
					it.model.bob->set_position(Vector3(0.03f * std::sin(it.trap_t * 71.0f), 0.12f + 0.1f * f, 0.03f * std::cos(it.trap_t * 67.0f)));
				}
				if (it.trap_t >= st.fuse) {
					int hits = 0;
					for (Monster *m : std::vector<Monster *>(D.alive)) {
						if (!trap_monster(m) || flat(m->get_global_position(), it.pos) > st.radius || std::abs(m->get_global_position().y - it.pos.y) > 2.0f) {
							continue;
						}
						hits++;
						if (m->siege_hit(st.damage, it.pos, TURRET_KNOCK, false)) {
							D.def_pops++;
							it.pops++;
						}
					}
					D.mine_bursts++;
					D.mine_last_hits = hits;
					it.dead = true; // one use
					const Vector3 c = it.pos + Vector3(0, 0.4f, 0);
					combat_->puff(c, Color(1.0f, 0.55f, 0.15f), 36, 6.0f);
					combat_->puff(c, Color(0.35f, 0.25f, 0.2f), 18, 3.0f);
					if (Vfx *v = Vfx::get()) {
						v->flash(c, Color(1.0f, 0.7f, 0.3f), 2.2f);
						v->ring(it.pos + Vector3(0, 0.1f, 0), Color(1.0f, 0.6f, 0.2f), st.radius, 0.45f);
						v->flames(c, 10, 1.2f, 1.0f);
					}
					defend_sfx("mine_boom");
					if (flat(it.pos, player_->get_global_position()) < 14.0f) {
						camera_->shake(0.35f);
					}
				}
			}
			break;
		}
		case DefenseKind::Decoy: {
			it.hit_flash = Math::max(0.0f, it.hit_flash - dt);
			bool taunting = false;
			for (const Monster *m : D.alive) {
				if (m->target_alive() && m->siege_taunted() && m->siege_blocker() == it.id) {
					taunting = true;
					break;
				}
			}
			if (it.model.bob) {
				// It sways (more while monsters are on it) and shudders when hit.
				const float sway = (taunting ? 0.09f : 0.035f) * std::sin(now * (taunting ? 3.4f : 1.3f));
				const float shudder = it.hit_flash * 0.5f * std::sin(it.hit_flash * 90.0f);
				it.model.bob->set_rotation(Vector3(shudder * 0.4f, 0, sway + shudder));
			}
			if (it.bar) {
				const float f = Math::clamp(it.hp / Math::max(1.0f, it.hp_max), 0.0f, 1.0f);
				it.bar->set_visible(f < 0.999f);
				if (it.bar_fill) {
					Ref<QuadMesh> q = it.bar_fill->get_mesh();
					if (q.is_valid()) {
						q->set_size(Vector2(1.22f * Math::max(f, 0.01f), 0.1f));
						q->set_center_offset(Vector3(-0.61f * (1.0f - f), 0, 0.001f));
					}
					Ref<StandardMaterial3D> m = it.bar_fill->get_material_override();
					if (m.is_valid()) {
						m->set_albedo(f < 0.25f ? Color(1.0f, 0.32f, 0.3f) : f < 0.5f ? Color(1.0f, 0.6f, 0.2f) : Color(0.45f, 1.0f, 0.7f));
					}
				}
			}
			for (MeshInstance3D *mi : it.model.meshes) {
				if (it.hit_flash > 0.0f || D.hl_item != it.id) {
					mi->set_instance_shader_parameter("rim_color", it.hit_flash > 0.0f ? Color(1.0f, 0.4f, 0.3f) : Color(1.0f, 0.75f, 0.35f));
					mi->set_instance_shader_parameter("rim_strength", it.hit_flash > 0.0f ? 0.6f : (D.hl_item == it.id ? 0.55f : 0.12f));
				}
			}
			break;
		}
		case DefenseKind::Boo: {
			const BooStats st = boo_stats(it.tier);
			it.cd -= dt;
			if (it.cd <= 0.0f) {
				it.cd = 0.0f;
				// BOO! when something is in reach: Normals run back for 2.5 s, Bigs for 1 s (Huge and bosses stand firm).
				std::vector<Monster *> near;
				for (Monster *m : D.alive) {
					const SiegeTier tier = m->siege_tier();
					if (m->target_alive() && (tier == SiegeTier::Normal || tier == SiegeTier::Big) && flat(m->get_global_position(), it.pos) <= st.radius) {
						near.push_back(m);
					}
				}
				if (!near.empty()) {
					for (Monster *m : near) {
						m->siege_fear(defend_up_path(m->get_global_position(), 8.0f), m->siege_tier() == SiegeTier::Normal ? st.normal_t : st.big_t);
					}
					it.cd = st.every;
					it.last_hits = int(near.size());
					it.shots++;
					D.boos++;
					D.scared += int(near.size());
					it.fire_anim = 1.0f;
					const float h = it.tier >= 3 ? 2.3f : it.tier >= 2 ? 2.1f : 1.9f;
					popup(it.pos + Vector3(0, h + 0.7f, 0), "BOO!", Color(0.8f, 0.95f, 1.0f), 1.8f, 1.1f);
					combat_->puff(it.pos + Vector3(0, h * 0.6f, 0), Color(0.9f, 0.95f, 1.0f), 24, 4.0f);
					if (Vfx *v = Vfx::get()) {
						v->ring(it.pos + Vector3(0, 0.2f, 0), Color(0.75f, 0.9f, 1.0f), st.radius, 0.6f);
					}
					defend_sfx("boo_shout");
				}
			}
			it.fire_anim = Math::max(0.0f, it.fire_anim - dt * 1.6f);
			if (it.model.bob) {
				// It bobs on its tethers and puffs up big on a BOO.
				const float k = it.fire_anim, swell = 1.0f + 0.22f * std::sin(Math::min(1.0f, (1.0f - k) * 2.5f) * Math_PI) * (k > 0.0f ? 1.0f : 0.0f);
				it.model.bob->set_scale(Vector3(swell, swell * (1.0f + 0.02f * std::sin(now * 1.7f)), swell));
				it.model.bob->set_rotation(Vector3(0.03f * std::sin(now * 1.1f), 0.05f * std::sin(now * 0.6f), 0.04f * std::sin(now * 1.3f + 0.5f)));
			}
			break;
		}
		case DefenseKind::Lantern:
			if (it.model.spin) {
				it.model.spin->set_rotation(Vector3(0.07f * std::sin(now * 1.4f), 0, 0.05f * std::sin(now * 1.1f + 0.7f)));
			}
			break;
		default: break;
	}
}

} // namespace tot
