// Defend Town Hall, phase 5's monster half (docs/design/defend-town-hall.md, sections 3, 4 and 12). Another
// translation unit of FestivalGame, beside festival_defend.cpp:
//
//   - one spawn path for every monster of a night (wave groups, bosses, slime splits, brood packs) that gives
//     each its tier (monster_tiers.h: scale, HP with the wave's growth, speed, hall damage, drop), its health bar
//     and its siege, and holds the alive cap of 40;
//   - the siege's role and boss hooks that need no defenses (the Toadstool's healing puff, the Slime's split,
//     the Broodmother's packs, King Pumpkin's landing ring, The Wrapped One's wrap pulse, every boss's trample);
//   - the boss avenues (the crescent map's three, N, W, E: from behind the shops down the avenues to the porch);
//   - the next-wave preview (beacons on the spawn points the wave will use, a tall one on the boss's avenue, the
//     HUD's "Next:" line) and the HUD's boss bar;
//   - the per-wave tally line (DEFEND_WAVE) the night check prints and balance is tuned from.
//
// The boss hooks act on the real defenses (Defend::items, "hooks" below), as do the role hooks on MonsterSiege
// (find_turret, hit_turret, leap_over: set in defend_monsters_begin). Jams and unjams are here too.

#include "play/festival_defend.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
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
const Color BOSS_BEACON(0.82f, 0.4f, 1.0f);
const Color HEAL_GREEN(0.55f, 1.0f, 0.55f);
const Color BANDAGE(1.0f, 0.94f, 0.78f);
} // namespace

// ---------------------------------------------------------------- hooks (defenses)
// The boss abilities on the real defenses (Defend::items). Each is called from the boss's physics tick; the
// effects that need no defense (the ring on the ground, the swirl, the shake) are already played.
namespace {
// Flat distance from p to an item's footprint (0 on it): a trap's 3 m square, a barricade's 3 x 1 m, a base's disc.
float footprint_distance(const DefendItem &it, const Vector3 &p) {
	if (it.solid()) {
		return Math::max(0.0f, flat_distance(it.pos, p) - DEFENSE_BASE_R);
	}
	const Vector3 l = Basis(Vector3(0, 1, 0), it.yaw).inverse().xform(p - it.pos);
	const bool bar = it.kind == DefenseKind::Barricade; // (every other flat one is a trap's 3 m square)
	const float hx = bar ? BARRICADE_HALF_X : TRAP_HALF, hz = bar ? BARRICADE_HALF_Z : TRAP_HALF;
	return Vector2(Math::max(0.0f, std::abs(l.x) - hx), Math::max(0.0f, std::abs(l.z) - hz)).length();
}
} // namespace

void FestivalGame::Defend::on_boss_shockwave(const Vector3 &pos, float radius) {
	// King Pumpkin's landing ring springs every trap it reaches that can be sprung:
	//   - an armed Snap Trap: the click is cut short, it slams on its next step (on whatever stands on it then, the
	//     boss included);
	//   - an armed Pumpkin Mine: its fuse is lit (it goes off 0.4 s later, wherever the boss is by then);
	//   - a charged Boing Pad: it bounces empty and has to recharge (a boss is never flung by one).
	// A Taffy Patch has nothing to spring: it stays.
	for (DefendItem &it : items) {
		if (it.dead || footprint_distance(it, pos) > radius) {
			continue;
		}
		if (it.kind == DefenseKind::SnapTrap && it.trap == DefendItem::ARMED) {
			it.trap = DefendItem::CLICK;
			it.trap_t = 0.22f;
			shock_springs++;
		} else if (it.kind == DefenseKind::Mine && it.trap == DefendItem::ARMED) {
			it.trap = DefendItem::CLICK;
			it.trap_t = 0.0f;
			shock_springs++;
		} else if (it.kind == DefenseKind::Boing && it.cd <= 0.0f) {
			it.cd = boing_stats(it.tier).recharge;
			it.fire_anim = 1.0f;
			shock_springs++;
			game->defend_sfx("boing", 0.9f);
		}
	}
}

void FestivalGame::Defend::on_wrap_turrets(const Vector3 &pos, float radius, float secs) {
	// The Wrapped One wraps every turret within `radius`, as a Mummy's grab does: jammed until someone fixes it (X,
	// the urgent rule; a crew helper) or until `secs` run out.
	for (DefendItem &it : items) {
		if (!it.dead && it.turret() && footprint_distance(it, pos) <= radius) {
			game->defend_wrap(it, secs);
		}
	}
}

void FestivalGame::Defend::on_boss_trample(const Vector3 &pos, float radius) {
	// A boss's footprint flattens every barricade and Scarecrow Decoy it walks into (no refund, and a tier-3 decoy's
	// straw burst does not go off under it); traps, turrets and the other devices are never destroyed.
	for (DefendItem &it : items) {
		if (!it.dead && (it.kind == DefenseKind::Barricade || it.kind == DefenseKind::Decoy) && footprint_distance(it, pos) <= radius) {
			it.hp = 0.0f;
			it.dead = true; // (removed at the next step, the flow field rebuilt)
			flattened++;
			game->combat_->puff(it.pos + Vector3(0, 0.5f, 0), Color(0.95f, 0.8f, 0.4f), 46, 4.5f);
			game->popup(it.pos + Vector3(0, 1.8f, 0), "Flattened!", Color(1.0f, 0.6f, 0.4f), 1.0f, 1.3f);
			game->defend_sfx("barricade_break");
		}
	}
}

// A wrap (a Mummy's grab, The Wrapped One's pulse): the kid on it is thrown off, a crew helper on it gets down to
// unwind it. secs < 0: until fixed.
void FestivalGame::defend_wrap(DefendItem &it, float secs) {
	Defend &D = *defend_;
	if (!it.turret()) {
		return;
	}
	const bool fresh = !it.wrapped;
	it.wrapped = true;
	if (secs < 0.0f) {
		it.wrap_t = -1.0f; // (a Mummy's own wrap lasts until someone fixes it)
	} else if (fresh) {
		it.wrap_t = secs;
	} else if (it.wrap_t >= 0.0f) {
		it.wrap_t = Math::max(it.wrap_t, secs);
	}
	it.wraps++;
	D.wrapped_turrets += fresh ? 1 : 0;
	it.target = nullptr;
	if (D.manning == it.id) {
		defend_man(it.id, false);
		Array t;
		t.push_back(String("Your turret is wrapped up! Press {interact} by it to fix it."));
		call_ui("toast", t);
	}
	if (fresh) {
		combat_->puff(it.pos + Vector3(0, 1.2f, 0), Color(1.0f, 0.94f, 0.78f), 24, 2.4f);
		popup(it.pos + Vector3(0, 2.4f, 0), "Wrapped!", Color(1.0f, 0.94f, 0.78f), 1.0f, 1.2f);
		defend_sfx("turret_jam");
	}
	defend_jam_looks(it);
}

void FestivalGame::defend_unjam(int id, bool by_player) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it || !it->wrapped) {
		return;
	}
	it->wrapped = false;
	it->wrap_t = -1.0f;
	it->fixes++;
	D.unjams++;
	if (it->claimed_kind == 0) {
		it->claimed = -1; // (the crew job is done)
		it->claimed_kind = -1;
		it->work_t = 0.0f;
	}
	combat_->puff(it->pos + Vector3(0, 1.2f, 0), Color(1.0f, 0.94f, 0.78f), 30, 3.2f); // (the bandages fly off)
	if (Vfx *v = Vfx::get()) {
		v->sparkles(it->pos + Vector3(0, 1.2f, 0), Color(0.5f, 1.0f, 0.85f), 16, 2.2f, 0.8f, 1.0f);
	}
	(void)by_player;
	defend_sfx("turret_unjam");
	popup(it->pos + Vector3(0, 2.4f, 0), "Fixed!", Color(0.6f, 1.0f, 0.85f), 1.0f, 1.2f);
	defend_jam_looks(*it);
	D.highlight = -1; // (the prompt changes from "Fix turret")
}

// The jams' looks, fitted to the part they cover (its meshes' box): cream bandages wound round the turret's head
// (they turn with it), bands hugging its shape at a slant with a loose end hanging; green goo heaped over the
// cauldron's goo (or the head) and dripping down its sides. Built once when a jam starts, gone when it ends.
namespace {
// The box (in to_local's space) of the meshes under n whose middles stand at least min_y up (a turret head's own
// shape, not the gunner's stool that swings round with it), the jam looks themselves left out.
void jam_box(Node *n, const Transform3D &to_local, AABB &box, bool &any, float min_y = -1e9f) {
	if (n->get_name() == StringName("Bandages") || n->get_name() == StringName("Goo")) {
		return;
	}
	if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n)) {
		if (mi->get_mesh().is_valid()) {
			const AABB b = (to_local * mi->get_global_transform()).xform(mi->get_aabb());
			if (b.get_center().y >= min_y) {
				box = any ? box.merge(b) : b;
				any = true;
			}
		}
	}
	for (int i = 0; i < n->get_child_count(); ++i) {
		jam_box(n->get_child(i), to_local, box, any, min_y);
	}
}
} // namespace

void FestivalGame::defend_jam_looks(DefendItem &it) {
	Node3D *at = it.model.head ? it.model.head : it.model.root;
	if (!at || !at->is_inside_tree()) {
		return;
	}
	const Ref<Material> toon = gen_->get_toon_material();
	if (it.wrapped && !it.wrap_node) {
		// The Blaster's pumpkin head (it turns with the aim); the cauldron's own belly under its goo (it stays put).
		Node3D *wrap_on = at;
		AABB box;
		bool any = false;
		if (it.model.goo) {
			wrap_on = it.model.root;
			jam_box(it.model.goo, wrap_on->get_global_transform().affine_inverse(), box, any);
			if (any) {
				const float belly = box.size.x * 0.5f;
				box.position.y -= belly;
				box.size.y += belly;
			}
		} else {
			jam_box(at, at->get_global_transform().affine_inverse(), box, any, -0.3f);
		}
		if (!any) {
			box = AABB(Vector3(-0.35f, -0.35f, -0.35f), Vector3(0.7f, 0.7f, 0.7f));
		}
		const Vector3 c = box.get_center(), h = box.size * 0.5f;
		const float R = Math::max(h.x, h.z) * 1.03f + 0.015f, band = Math::max(0.05f, h.y * 0.2f);
		MeshBuilder m;
		const int linen = mat_cell(pal::LINEN, mat::FABRIC), shade = mat_cell(pal::LINEN_SHADE, mat::FABRIC);
		const float rows[5] = { -0.62f, -0.3f, 0.02f, 0.34f, 0.62f };
		for (int k = 0; k < 5; ++k) {
			// Each band round the shape at its height (a sphere's profile, never thinner than a third), a little
			// slanted one way and the next the other, light and shade by turns.
			const float t = rows[k];
			const float r = R * Math::max(0.38f, std::sqrt(Math::max(0.0f, 1.0f - t * t)));
			const Basis tilt = Basis(Vector3(1, 0, 0), (k % 2 ? 0.2f : -0.16f)).rotated(Vector3(0, 1, 0), 0.9f * float(k));
			m.set_transform(Transform3D(tilt, Vector3(c.x, c.y + t * h.y, c.z)));
			m.cylinder(Vector3(0, -band * 0.5f, 0), r, band, 14, k % 2 ? shade : linen, r * 0.97f);
		}
		// One band across the top, over the stem, and the loose end hanging off the side.
		m.set_transform(Transform3D(Basis(Vector3(0, 0, 1), float(Math_PI) * 0.5f).rotated(Vector3(0, 1, 0), 0.5f), c));
		m.cylinder(Vector3(0, -band * 0.45f, 0), R * 0.98f, band * 0.9f, 14, linen, R * 0.96f);
		m.set_transform(Transform3D());
		m.beam(c + Vector3(R * 0.72f, h.y * 0.05f, R * 0.62f), c + Vector3(R * 1.02f, -h.y * 1.15f, R * 0.85f), band * 0.5f, band * 0.12f, linen, Vector3(0, 0, 1));
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(m.build());
		mi->set_material_override(toon);
		mi->set_instance_shader_parameter("rim_color", Color(1.0f, 0.94f, 0.78f));
		mi->set_instance_shader_parameter("rim_strength", 0.35f); // (glows: X fixes it)
		mi->set_name("Bandages");
		wrap_on->add_child(mi);
		it.wrap_node = mi;
	} else if (!it.wrapped && it.wrap_node) {
		it.wrap_node->queue_free();
		it.wrap_node = nullptr;
	}
	const bool gummed = it.gum_t > 0.0f;
	if (gummed && !it.gum_node) {
		Node3D *on = it.model.goo ? it.model.goo : at; // (the cauldron: over its own goo)
		AABB box;
		bool any = false;
		jam_box(on, on->get_global_transform().affine_inverse(), box, any, it.model.goo ? -1e9f : -0.3f);
		if (!any) {
			box = AABB(Vector3(-0.3f, -0.1f, -0.3f), Vector3(0.6f, 0.2f, 0.6f));
		}
		const Vector3 c = box.get_center(), h = box.size * 0.5f;
		const float R = Math::max(h.x, h.z);
		const Vector3 top(c.x, c.y + h.y, c.z);
		MeshBuilder m;
		const int goo = mat_cell(pal::GOO_LIME, mat::VINYL), dark = mat_cell(pal::SLIME_GREEN, mat::VINYL);
		m.blob(top, Vector3(R * 0.95f, Math::max(0.08f, R * 0.32f), R * 0.95f), goo, 1, 0.04f, 31u); // the heap
		m.blob(top + Vector3(R * 0.25f, R * 0.18f, -R * 0.2f), Vector3(R * 0.42f, R * 0.25f, R * 0.4f), dark, 1, 0.03f, 32u);
		for (int k = 0; k < 6; ++k) {
			// Drips over the edge, each a little longer than the last.
			const float a = float(k) * 1.05f + 0.3f, len = R * (0.35f + 0.09f * float(k % 3));
			const Vector3 rim = top + Vector3(std::cos(a) * R * 0.9f, -len * 0.5f, std::sin(a) * R * 0.9f);
			m.blob(rim, Vector3(R * 0.13f, len, R * 0.13f), k % 2 ? dark : goo, 1);
		}
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(m.build());
		mi->set_material_override(toon);
		mi->set_instance_shader_parameter("rim_color", Color(0.55f, 1.0f, 0.4f));
		mi->set_instance_shader_parameter("rim_strength", 0.2f);
		mi->set_name("Goo");
		on->add_child(mi);
		it.gum_node = mi;
	} else if (!gummed && it.gum_node) {
		it.gum_node->queue_free();
		it.gum_node = nullptr;
	}
}

// Ghosts (role ignores_barricades, ignores_hedges) drift through the barricades and the hedges: no collision with
// their bodies (their field, Defend::ghost_flow, routes through the hedges too).
void FestivalGame::defend_ghost_pass(Monster *m) {
	Defend &D = *defend_;
	if (!m || !m->role().ignores_barricades) {
		return;
	}
	for (const DefendItem &it : D.items) {
		if (!it.dead && it.kind == DefenseKind::Barricade && it.body) {
			m->add_collision_exception_with(it.body);
		}
	}
	if (m->role().ignores_hedges && D.hedge_body) {
		m->add_collision_exception_with(D.hedge_body);
	}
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
	// The roles that act on defenses (section 3), on the real turrets, traps and barricades.
	// Rattlebones goes after a manned turret (its operator), a Mummy one it has not wrapped yet, a Slime one not
	// already gummed; the nearest within its range. The aim point: the seat for a sniper, the head for the rest.
	D.siege.find_turret = [this](const Monster &m, const Vector3 &pos, float range, Vector3 &out) {
		if (!defend_) {
			return false;
		}
		const MonsterRole role = m.role().role;
		const DefendItem *best = nullptr;
		float bd = range;
		for (const DefendItem &it : defend_->items) {
			if (it.dead || !it.turret() || it.wrapped) {
				continue;
			}
			if ((role == MonsterRole::Sniper && !it.manned && it.crew < 0) || (role == MonsterRole::Gummer && it.gum_t > 0.0f)) {
				continue;
			}
			const float d = flat_distance(it.pos, pos);
			if (d < bd) {
				bd = d;
				best = &it;
			}
		}
		if (!best) {
			return false;
		}
		out = role == MonsterRole::Sniper && best->model.seat ? best->model.seat->get_global_position() + Vector3(0, 0.6f, 0) : best->pos + Vector3(0, 1.0f, 0);
		return true;
	};
	// Its hit landed (a thrown bone or goo when it arrives, a Mummy's grab at once) on the turret nearest `at`.
	D.siege.hit_turret = [this](const Monster &m, const Vector3 &at, MonsterRole role) {
		if (!defend_) {
			return;
		}
		Defend &DD = *defend_;
		DefendItem *it = nullptr;
		float bd = 2.5f;
		for (DefendItem &i : DD.items) {
			const float d = flat_distance(i.pos, at);
			if (!i.dead && i.turret() && d < bd) {
				bd = d;
				it = &i;
			}
		}
		if (!it) {
			return;
		}
		switch (role) {
			case MonsterRole::Sniper: // the operator is knocked off
				it->knocks++;
				if (DD.manning == it->id) {
					defend_man(it->id, false);
					popup(it->pos + Vector3(0, 2.4f, 0), "Knocked off!", Color(1.0f, 0.7f, 0.5f), 1.0f, 1.2f);
				} else if (it->crew >= 0 && it->crew < int(DD.helpers.size())) {
					defend_helper_hit(it->crew, m.get_global_position()); // (spooked: off the seat and away)
				}
				break;
			case MonsterRole::Tank: // wrapped in bandages until someone fixes it
				defend_wrap(*it, -1.0f);
				break;
			case MonsterRole::Gummer: // half the fire rate for 8 s
				if (it->gum_t <= 0.0f) {
					defend_sfx("turret_jam");
				}
				it->gum_t = 8.0f;
				it->gums++;
				combat_->puff(it->pos + Vector3(0, 1.2f, 0), Color(0.55f, 1.0f, 0.4f), 18, 2.0f);
				defend_jam_looks(*it);
				break;
			default: break;
		}
	};
	// A Spider (traps and barricades) or a Hopper (barricades) about to meet one just ahead jumps it: the landing is
	// the far side, clear of it, on open ground.
	D.siege.leap_over = [this](const Monster &m, const Vector3 &pos, const Vector3 &dir, Vector3 &land) {
		if (!defend_) {
			return false;
		}
		Defend &DD = *defend_;
		const bool spider = m.role().can_leap;
		const float pad = m.capsule_radius() + 0.4f;
		for (const DefendItem &it : DD.items) {
			// (the traps a Spider pounces over: the Snap Trap, the Boing Pad, the Pumpkin Mine; never a Taffy Patch, which
			// is its counter: it walks in, is slowed, and cannot leap the trap beyond)
			const bool trap = it.kind == DefenseKind::SnapTrap || it.kind == DefenseKind::Boing || it.kind == DefenseKind::Mine;
			const bool barricade = it.kind == DefenseKind::Barricade;
			if (it.dead || !(barricade || (trap && spider)) || std::abs(it.pos.y - pos.y) > 1.2f) {
				continue;
			}
			// The ray pos + dir t through the footprint (its own frame): where it enters and leaves.
			const Basis inv = Basis(Vector3(0, 1, 0), it.yaw).inverse();
			const Vector3 o = inv.xform(pos - it.pos), d = inv.xform(dir);
			const float hx = (trap ? TRAP_HALF : BARRICADE_HALF_X) + 0.2f, hz = (trap ? TRAP_HALF : BARRICADE_HALF_Z) + 0.2f;
			float t0 = -1e9f, t1 = 1e9f;
			bool miss = false;
			for (int ax = 0; ax < 2 && !miss; ++ax) {
				const float oo = ax == 0 ? o.x : o.z, dd = ax == 0 ? d.x : d.z, h = ax == 0 ? hx : hz;
				if (std::abs(dd) < 1e-4f) {
					miss = std::abs(oo) > h;
					continue;
				}
				float a = (-h - oo) / dd, b = (h - oo) / dd;
				if (a > b) {
					std::swap(a, b);
				}
				t0 = Math::max(t0, a);
				t1 = Math::min(t1, b);
			}
			// (just ahead: it meets the footprint within 2.5 m and is not standing on it already)
			if (miss || t1 < t0 || t0 < 0.1f || t0 > 2.5f) {
				continue;
			}
			Vector3 to = pos + dir * (t1 + pad);
			int cx = 0, cz = 0;
			if (!DD.nav.cell_of(to, cx, cz) || DD.nav.blocked(cx, cz)) {
				continue; // (nowhere to land: it chews or walks round)
			}
			to.y = defend_surface(to.x, to.z, pos.y);
			land = to;
			return true;
		}
		return false;
	};
}

// ---------------------------------------------------------------- spawning
Monster *FestivalGame::defend_spawn_monster(MonsterType type, MonsterTier tier, const Vector3 &at, DefendBoss boss, int avenue) {
	Defend &D = *defend_;
	if (D.live() >= Math::max(D.alive_cap, DEFEND_MAX_ALIVE)) {
		return nullptr; // (the night is full: section 4's cap of 40 alive; more with the dev menu's count multiplier)
	}
	if (boss != DefendBoss::None) {
		tier = MonsterTier::Boss;
		type = boss_stats(boss).type;
	}
	MonsterSpec spec;
	spec.tier = tier;
	spec.boss = boss;
	spec.hp = boss != DefendBoss::None ? defend_boss_hp(boss, D.wave) : defend_tier_hp(tuning(type).hp, tier, D.wave);
	spec.hp *= boss != DefendBoss::None ? defend_dev_boss_hp_ : defend_dev_hp_; // (the dev menu: section 14, item 15)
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
	if (D.spread && boss == DefendBoss::None) {
		// Section 14, item 14: its own lane field and weave (from the night's seed and its spawn count).
		Rng lr(sub_seed(D.seed, 0x1A4E2ULL, uint64_t(D.wave), uint64_t(D.spawned)));
		const int lane = D.lanes.empty() ? -1 : int(lr.next() % uint32_t(D.lanes.size()));
		float weave = lr.range(-1.0f, 1.0f);
		weave = std::abs(weave) < 0.15f ? (weave < 0.0f ? -0.15f : 0.15f) : weave;
		m->set_lane(lane, weave);
	}
	defend_ghost_pass(m); // (a Ghost: through the hedges and barricades)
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
			defend_forget(gone); // (turrets, shots and helpers let go of it)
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
		defend_sfx("boss_arrive"); // (after the wave's horn; play_bell would stop the music)
		camera_->shake(0.3f);
		UtilityFunctions::print(vformat("DEFEND boss %s on avenue %d: %.0f HP, %.2f m/s, scale %.1f, capsule r %.2f h %.2f", D.boss_name, avenue, m->max_hp(), m->speed(), m->scale(),
				m->capsule_radius(), m->capsule_height()));
	}
	return m;
}

// ---------------------------------------------------------------- boss avenues
// Section 2's three avenues, from the crescent map's layout (ordered N, W, E): from behind the shops across the
// crescent, down the 6 m avenue and through its gate to the porch steps. Each point is put on the ground; the
// spawn point nearest each avenue's head is kept for the preview's bookkeeping.
void FestivalGame::defend_avenues() {
	Defend &D = *defend_;
	D.avenues.clear();
	D.avenue_spawn.clear();
	String info;
	for (const std::vector<Vector3> &av : D.layout.avenues) {
		if (av.size() < 2) {
			continue;
		}
		std::vector<Vector3> pts = av;
		for (Vector3 &q : pts) {
			q.y = streamer_->ground(q.x, q.z);
		}
		int near = -1;
		float bd = 1e9f;
		for (int i = 0; i < int(D.spawns.size()); ++i) {
			const float d = flat_distance(D.spawns[size_t(i)], pts.front());
			if (d < bd) {
				bd = d;
				near = i;
			}
		}
		float len = 0.0f;
		for (size_t k = 1; k < pts.size(); ++k) {
			len += flat_distance(pts[k - 1], pts[k]);
		}
		D.avenues.push_back(pts);
		D.avenue_spawn.push_back(near);
		info += vformat(" [%s: %d points, %.0f m, by spawn %d]", D.avenues.size() == 1 ? "N" : D.avenues.size() == 2 ? "W" : "E", int(pts.size()), len, near);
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
	D.next = defend_plan(D.wave); // (a wave written in the wave editor, if it is)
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
	if (std::abs(defend_dev_count_ - DEFEND_DEV_COUNT) > 1e-3f || std::abs(defend_dev_hp_ - DEFEND_DEV_HP) > 1e-3f || std::abs(defend_dev_boss_hp_ - DEFEND_DEV_BOSS_HP) > 1e-3f ||
			std::abs(defend_dev_ratio_ - DEFEND_SPAWN_RATIO) > 1e-3f) { // (off the defaults: say so)
		D.next_line += vformat("   [dev: count x%.2f, HP x%.2f, boss HP x%.2f, ratio %.2f]", defend_dev_count_, defend_dev_hp_, defend_dev_boss_hp_, defend_dev_ratio_);
	}
	UtilityFunctions::print(vformat("DEFEND preview wave %d%s: %d beacons; %s", D.wave, D.next.custom ? " (written in the wave editor)" : "", int(D.beacons.size()), D.next_line));
}

// ---------------------------------------------------------------- frame
void FestivalGame::defend_monsters_step(float dt) {
	(void)dt;
	Defend &D = *defend_;
	D.lanes_step(); // (section 14, item 14: a lane field a frame after a rebuild)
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
