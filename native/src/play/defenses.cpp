#include "play/defenses.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/transform3d.hpp>

#include <algorithm>
#include <cmath>

#include "mesh/mesh_builder.h"

using namespace godot;

namespace tot {

// ---------------------------------------------------------------- the catalogue (section 5)
namespace {
const DefenseDef DEFS[DEFENSE_KINDS] = {
	{ "blaster", "Jack-o'-Blaster", "Rapid fireballs. 14 m, hits flyers.", 60, 1, DefenseFamily::Turret, true, true,
			{ "1 damage, 1.5 shots a second, 14 m.", "2.2 shots a second, 16 m.", "3.5 shots a second; every fifth shot bursts." } },
	{ "snap", "Snap Trap", "Slams a 3 m square: 6 damage and a 1 s stun. Reset it with {interact}.", 40, 1, DefenseFamily::Trap, false, false,
			{ "6 damage, 1 s stun. Stays sprung until reset.", "10 damage.", "14 damage, and it resets itself after 12 s." } },
	{ "goop", "Goop Cauldron", "Lobs goop: puddles slow monsters by 45%. 12 m.", 80, 2, DefenseFamily::Turret, true, false,
			{ "A lob every 2.5 s: 45% slow for 4 s.", "55% slow, puddles last 6 s.", "Sticky: 1 damage a second, no hops or leaps." } },
	{ "barricade", "Hay Barricade", "Blocks the way: 30 HP. Monsters chew through or walk round.", 20, 1, DefenseFamily::Trap, false, false,
			{ "30 HP.", "Crate wall: 60 HP.", "100 HP, and 1 damage back to each attacker." } },
	{ "spark", "Spark Coil", "Arcing electricity: 2 damage, jumping across 3 monsters. 9 m, hits flyers.", 140, 4, DefenseFamily::Turret, true, true,
		{ "2 damage every 1.6 s, arcs to 3 monsters.", "Arcs to 5 monsters.", "3 damage, and a 0.4 s stun on Normals." } },
	{ "mortar", "Gumball Mortar", "Lobs gumball shells: 5 damage in a 3 m burst. 10 to 30 m, never close or airborne.", 180, 6, DefenseFamily::Turret, true, false,
		{ "A shell every 3.5 s. Poor aim unmanned.", "7 damage.", "Each shell splits into three bursts." } },
	{ "moonbeam", "Moonbeam Lantern", "A steady beam on one target, growing from 1 to 5 damage a second. 16 m, hits flyers.", 220, 10, DefenseFamily::Turret, true, true,
		{ "1 to 5 damage a second over 4 s.", "Grows to 7 a second.", "Also slows its target by 30%." } },
	{ "taffy", "Taffy Patch", "A sticky square: monsters on it wade at half speed. Wears out.", 30, 2, DefenseFamily::Trap, false, false,
		{ "50% slow. Wears out after 25 monsters.", "Lasts 60 monsters.", "Also roots hoppers and leapers." } },
	{ "boing", "Boing Pad", "Flings Normal and Big monsters 10 m back up the path. Bounce on it too!", 60, 4, DefenseFamily::Trap, false, false,
		{ "10 m back, 1 damage on landing. Recharges in 4 s.", "14 m back, recharges in 2.5 s.", "3 damage on landing." } },
	{ "mine", "Pumpkin Mine", "One use: 8 damage in a 3 m burst when a monster steps on it.", 25, 6, DefenseFamily::Trap, false, false,
		{ "8 damage in a 3 m burst. Gone when used.", "12 damage.", "16 damage." } },
	{ "decoy", "Scarecrow Decoy", "Ground monsters within 8 m attack it instead of marching. 40 HP. Not bosses.", 70, 6, DefenseFamily::Device, true, false,
		{ "Taunts within 8 m. 40 HP.", "80 HP.", "Bursts into straw when destroyed: a 2 s stun." } },
	{ "boo", "Boo Balloon", "Every 10 s it shouts BOO! Normals within 6 m run back for 2.5 s, Bigs for 1 s.", 120, 8, DefenseFamily::Device, true, false,
		{ "BOO! every 10 s, 6 m.", "Every 8 s.", "Reaches 8 m." } },
	{ "lantern", "Porch Lantern", "Turrets within 7 m fire 25% faster.", 150, 8, DefenseFamily::Device, true, false,
		{ "Turrets within 7 m: 25% faster.", "35% faster, and 10% more range.", "50% faster." } },
};
} // namespace

const DefenseDef &defense_def(DefenseKind k) {
	return DEFS[Math::clamp(int(k), 0, DEFENSE_KINDS - 1)];
}

int defense_upgrade_cost(DefenseKind k, int to_tier) {
	const int base = defense_def(k).cost;
	if (to_tier == 2) {
		return int(std::lround(base * 1.25f));
	}
	if (to_tier == 3) {
		return int(std::lround(base * 2.5f));
	}
	return base;
}

int defense_total_cost(DefenseKind k, int tier) {
	int total = defense_def(k).cost;
	for (int t = 2; t <= tier; ++t) {
		total += defense_upgrade_cost(k, t);
	}
	return total;
}

int defense_refund(int spent, bool same_setup) {
	return same_setup ? spent : (spent * 7) / 10;
}

BlasterStats blaster_stats(int tier) {
	switch (tier) {
		case 3: return { 16.0f, 3.5f, 1.0f, true, 2.0f };
		case 2: return { 16.0f, 2.2f, 1.0f, false, 0.0f };
		default: return { 14.0f, 1.5f, 1.0f, false, 0.0f };
	}
}

SnapStats snap_stats(int tier) {
	switch (tier) {
		case 3: return { 14.0f, 1.0f, 12.0f };
		case 2: return { 10.0f, 1.0f, 0.0f };
		default: return { 6.0f, 1.0f, 0.0f };
	}
}

GoopStats goop_stats(int tier) {
	switch (tier) {
		case 3: return { 12.0f, 2.5f, 1.25f, 6.0f, 0.55f, true, 1.0f };
		case 2: return { 12.0f, 2.5f, 1.25f, 6.0f, 0.55f, false, 0.0f };
		default: return { 12.0f, 2.5f, 1.25f, 4.0f, 0.45f, false, 0.0f };
	}
}

float barricade_hp(int tier) {
	return tier >= 3 ? 100.0f : tier == 2 ? 60.0f : 30.0f;
}

float barricade_thorns(int tier) {
	return tier >= 3 ? 1.0f : 0.0f;
}

SparkStats spark_stats(int tier) {
	switch (tier) {
		case 3: return { 9.0f, 1.6f, 3.0f, 5, 4.0f, 0.4f };
		case 2: return { 9.0f, 1.6f, 2.0f, 5, 4.0f, 0.0f };
		default: return { 9.0f, 1.6f, 2.0f, 3, 4.0f, 0.0f };
	}
}

MortarStats mortar_stats(int tier) {
	switch (tier) {
		case 3: return { 10.0f, 30.0f, 3.5f, 7.0f, 3.0f, 3, 2.5f, 2.6f };
		case 2: return { 10.0f, 30.0f, 3.5f, 7.0f, 3.0f, 1, 2.5f, 0.0f };
		default: return { 10.0f, 30.0f, 3.5f, 5.0f, 3.0f, 1, 2.5f, 0.0f };
	}
}

MoonStats moon_stats(int tier) {
	switch (tier) {
		case 3: return { 16.0f, 1.0f, 7.0f, 4.0f, 0.3f };
		case 2: return { 16.0f, 1.0f, 7.0f, 4.0f, 0.0f };
		default: return { 16.0f, 1.0f, 5.0f, 4.0f, 0.0f };
	}
}

TaffyStats taffy_stats(int tier) {
	switch (tier) {
		case 3: return { 0.5f, 60, true, 1.5f };
		case 2: return { 0.5f, 60, false, 0.0f };
		default: return { 0.5f, 25, false, 0.0f };
	}
}

BoingStats boing_stats(int tier) {
	switch (tier) {
		case 3: return { 14.0f, 2.5f, 3.0f, 15.0f };
		case 2: return { 14.0f, 2.5f, 1.0f, 14.0f };
		default: return { 10.0f, 4.0f, 1.0f, 13.5f };
	}
}

MineStats mine_stats(int tier) {
	// (section 5 leaves its tiers blank: more bang per tier)
	switch (tier) {
		case 3: return { 16.0f, 3.0f, 0.4f };
		case 2: return { 12.0f, 3.0f, 0.4f };
		default: return { 8.0f, 3.0f, 0.4f };
	}
}

DecoyStats decoy_stats(int tier) {
	switch (tier) {
		case 3: return { 8.0f, 80.0f, true, 4.0f, 2.0f };
		case 2: return { 8.0f, 80.0f, false, 0.0f, 0.0f };
		default: return { 8.0f, 40.0f, false, 0.0f, 0.0f };
	}
}

BooStats boo_stats(int tier) {
	switch (tier) {
		case 3: return { 8.0f, 8.0f, 2.5f, 1.0f };
		case 2: return { 8.0f, 6.0f, 2.5f, 1.0f };
		default: return { 10.0f, 6.0f, 2.5f, 1.0f };
	}
}

LanternStats lantern_stats(int tier) {
	switch (tier) {
		case 3: return { 7.0f, 1.5f, 1.1f };
		case 2: return { 7.0f, 1.35f, 1.1f };
		default: return { 7.0f, 1.25f, 1.0f };
	}
}

float defense_hp(DefenseKind k, int tier) {
	if (k == DefenseKind::Barricade) {
		return barricade_hp(tier);
	}
	if (k == DefenseKind::Decoy) {
		return decoy_stats(tier).hp;
	}
	return 0.0f;
}

float turret_base_range(DefenseKind k, int tier) {
	switch (k) {
		case DefenseKind::Blaster: return blaster_stats(tier).range;
		case DefenseKind::Goop: return goop_stats(tier).range;
		case DefenseKind::Spark: return spark_stats(tier).range;
		case DefenseKind::Mortar: return mortar_stats(tier).range;
		case DefenseKind::Moonbeam: return moon_stats(tier).range;
		default: return 0.0f;
	}
}

float turret_base_rate(DefenseKind k, int tier) {
	switch (k) {
		case DefenseKind::Blaster: return blaster_stats(tier).rate;
		case DefenseKind::Goop: return 1.0f / goop_stats(tier).every;
		case DefenseKind::Spark: return 1.0f / spark_stats(tier).every;
		case DefenseKind::Mortar: return 1.0f / mortar_stats(tier).every;
		case DefenseKind::Moonbeam: return 1.0f; // (a steady beam: the rate scales its damage)
		default: return 0.0f;
	}
}

float turret_min_range(DefenseKind k, int tier) {
	return k == DefenseKind::Mortar ? mortar_stats(tier).min_range : 0.0f;
}

// ---------------------------------------------------------------- placement rules (section 6)
bool footprint_overlaps(const std::vector<Footprint> &placed, const Vector2 &c, bool core) {
	for (const Footprint &f : placed) {
		const float d = f.c.distance_to(c);
		if (d < DEFENSE_MIN_GAP) {
			return true; // centres too close
		}
		if (core && f.core && d < DEFENSE_CORE_R * 2.0f) {
			return true; // two solid cores touch
		}
	}
	return false;
}

bool footprint_slide(const Vector2 &want, const std::function<bool(const Vector2 &)> &ok, Vector2 &out) {
	if (ok(want)) {
		out = want;
		return true;
	}
	for (float r = 0.2f; r <= DEFENSE_SLIDE + 1e-3f; r += 0.2f) {
		for (int k = 0; k < 16; ++k) {
			const float a = float(k) * Math_TAU / 16.0f;
			const Vector2 p = want + Vector2(std::cos(a), std::sin(a)) * r;
			if (ok(p)) {
				out = p;
				return true;
			}
		}
	}
	return false;
}

// ---------------------------------------------------------------- models
namespace {
using M = MeshBuilder;

MeshInstance3D *add_mesh(Node3D *parent, const M &m, const Ref<Material> &toon, DefenseModel &out, float rim = 0.12f) {
	MeshInstance3D *mi = memnew(MeshInstance3D);
	mi->set_mesh(m.build());
	mi->set_material_override(toon);
	mi->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
	mi->set_instance_shader_parameter("rim_strength", rim);
	mi->set_instance_shader_parameter("keep_visible", 1.0f);
	parent->add_child(mi);
	out.meshes.push_back(mi);
	return mi;
}

// A rotation taking +Y to dir.
Basis up_to(const Vector3 &dir) {
	const Vector3 d = dir.normalized();
	const Vector3 axis = Vector3(0, 1, 0).cross(d);
	if (axis.length() < 1e-4f) {
		return d.y > 0.0f ? Basis() : Basis(Vector3(1, 0, 0), Math_PI);
	}
	return Basis(axis.normalized(), std::acos(Math::clamp(d.y, -1.0f, 1.0f)));
}

// A cylinder (or a cone with r1 = 0) from a along dir for len (the builder's own transform kept).
void tube(M &m, const Vector3 &a, const Vector3 &dir, float len, float r0, int sides, int cell, float r1 = -1.0f, int cap = -1) {
	const Transform3D keep = m.transform();
	m.set_transform(keep * Transform3D(up_to(dir), a));
	m.cylinder(Vector3(), r0, len, sides, cell, r1, cap);
	m.set_transform(keep);
}

// The shared turret footing: a round stone plinth 1.6 m across with a gold trim (its top at 0.42).
void plinth(M &m, int tier) {
	m.set_ground_ao(true);
	m.cylinder(Vector3(0, 0, 0), DEFENSE_BASE_R, 0.16f, 14, mat_cell(pal::STONE_DARK, mat::STONE), DEFENSE_BASE_R - 0.04f, mat_cell(pal::STONE, mat::STONE));
	m.set_ground_ao(false);
	m.cylinder(Vector3(0, 0.16f, 0), 0.56f, 0.26f, 12, mat_cell(pal::STONE_LIGHT, mat::STONE), 0.5f, mat_cell(pal::STONE_LIGHT, mat::STONE));
	m.cylinder(Vector3(0, 0.15f, 0), 0.6f, 0.05f, 12, mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::IRON, mat::METAL));
	// Four little stone feet round the rim.
	for (int k = 0; k < 4; ++k) {
		const float a = float(k) * Math_PI * 0.5f + Math_PI * 0.25f;
		m.rounded_box(Vector3(std::cos(a) * 0.66f, 0.2f, std::sin(a) * 0.66f), Vector3(0.09f, 0.05f, 0.09f), 0.02f, mat_cell(pal::STONE, mat::STONE));
	}
}

// The world-space-ish bounding box of a model's meshes, relative to `root` (not yet in the tree).
void subtree_aabb(Node *n, const Transform3D &xf, AABB &box, bool &any) {
	Transform3D here = xf;
	if (Node3D *n3 = Object::cast_to<Node3D>(n)) {
		here = xf * n3->get_transform();
		if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n)) {
			if (mi->get_mesh().is_valid()) {
				const AABB a = here.xform(mi->get_mesh()->get_aabb());
				box = any ? box.merge(a) : a;
				any = true;
			}
		}
	}
	for (int i = 0; i < n->get_child_count(); ++i) {
		subtree_aabb(n->get_child(i), here, box, any);
	}
}

void collect_meshes(Node *n, DefenseModel &out) {
	if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(n)) {
		mi->set_instance_shader_parameter("keep_visible", 1.0f);
		mi->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
		mi->set_instance_shader_parameter("rim_strength", 0.12f);
		out.meshes.push_back(mi);
	}
	for (int i = 0; i < n->get_child_count(); ++i) {
		collect_meshes(n->get_child(i), out);
	}
}

// A published model fitted into a box: centred on x and z, standing on y = 0, scaled to `size` (per axis; 0:
// the largest of the others keeps its proportion). Null when the asset is missing.
Node3D *fit_asset(const std::function<Node3D *(const String &)> &asset, const char *id, const Vector3 &size) {
	if (!asset) {
		return nullptr;
	}
	Node3D *n = asset(id);
	if (!n) {
		return nullptr;
	}
	AABB box;
	bool any = false;
	subtree_aabb(n, Transform3D(), box, any);
	if (!any || box.size.x < 1e-3f || box.size.y < 1e-3f || box.size.z < 1e-3f) {
		memdelete(n);
		return nullptr;
	}
	Vector3 s(size.x / box.size.x, size.y / box.size.y, size.z / box.size.z);
	const float keep = Math::max(size.x > 0 ? s.x : 0.0f, Math::max(size.y > 0 ? s.y : 0.0f, size.z > 0 ? s.z : 0.0f));
	s.x = size.x > 0 ? s.x : keep;
	s.y = size.y > 0 ? s.y : keep;
	s.z = size.z > 0 ? s.z : keep;
	Node3D *holder = memnew(Node3D);
	holder->add_child(n);
	n->set_transform(Transform3D(Basis().scaled(s), Vector3(-(box.position.x + box.size.x * 0.5f) * s.x, -box.position.y * s.y, -(box.position.z + box.size.z * 0.5f) * s.z)));
	return holder;
}

void build_blaster(DefenseModel &d, int tier, const Ref<Material> &toon) {
	M base;
	plinth(base, tier);
	// The turned wooden yoke the head sits in.
	base.cylinder(Vector3(0, 0.42f, 0), 0.17f, 0.36f, 10, mat_cell(pal::WOOD_DARK, mat::WOOD), 0.14f);
	base.cylinder(Vector3(0, 0.76f, 0), 0.22f, 0.06f, 10, mat_cell(tier >= 2 ? pal::FOIL_GOLD : pal::IRON, mat::METAL));
	add_mesh(d.root, base, toon, d);
	d.head = memnew(Node3D);
	d.head->set_position(Vector3(0, 1.17f, 0));
	d.root->add_child(d.head);
	M h;
	// A carved jack-o'-lantern: a core and eight lobes, the carved face glowing.
	const int skin = mat_cell(pal::PUMPKIN, mat::PUMPKIN);
	h.blob(Vector3(0, 0, 0), Vector3(0.4f, 0.36f, 0.4f), skin, 1);
	for (int k = 0; k < 8; ++k) {
		const float a = float(k) * Math_TAU / 8.0f + 0.2f;
		h.blob(Vector3(std::cos(a) * 0.16f, 0, std::sin(a) * 0.16f), Vector3(0.28f, 0.37f, 0.28f), k % 2 ? skin : mat_cell(pal::PUMPKIN_LIGHT, mat::PUMPKIN), 1, 0.02f, uint32_t(k + 7));
	}
	const int glow = pal::GLOW_JACK, hot = pal::GLOW_JACK_HOT;
	h.prism_xy({ Vector2(-0.25f, 0.08f), Vector2(-0.07f, 0.08f), Vector2(-0.15f, 0.24f) }, 0.42f, 0.1f, glow);
	h.prism_xy({ Vector2(0.07f, 0.08f), Vector2(0.25f, 0.08f), Vector2(0.15f, 0.24f) }, 0.42f, 0.1f, glow);
	h.prism_xy({ Vector2(-0.04f, -0.02f), Vector2(0.04f, -0.02f), Vector2(0.0f, 0.06f) }, 0.44f, 0.08f, glow); // the nose
	h.prism_xy({ Vector2(-0.27f, -0.06f), Vector2(0.27f, -0.06f), Vector2(0.2f, -0.2f), Vector2(-0.2f, -0.2f) }, 0.41f, 0.1f, hot);
	for (float tx : { -0.13f, 0.11f }) { // two teeth left in the grin
		h.prism_xy({ Vector2(tx - 0.035f, -0.06f), Vector2(tx + 0.035f, -0.06f), Vector2(tx + 0.03f, -0.12f), Vector2(tx - 0.03f, -0.12f) }, 0.45f, 0.06f, skin);
	}
	// The stem, a leaf and a curl of vine.
	tube(h, Vector3(0, 0.3f, 0), Vector3(0.25f, 1, 0.1f), 0.2f, 0.06f, 6, mat_cell(pal::STEM_BROWN, mat::BARK), 0.045f);
	h.blob(Vector3(-0.14f, 0.36f, 0.04f), Vector3(0.13f, 0.03f, 0.08f), mat_cell(pal::STEM_GREEN, mat::LEAVES), 1);
	if (tier >= 2) {
		// A brass muzzle poking out of the grin, with a ring at its mouth.
		const float r = tier >= 3 ? 0.13f : 0.1f;
		tube(h, Vector3(0, -0.12f, 0.2f), Vector3(0, 0, 1), 0.55f, r, 10, mat_cell(pal::FOIL_GOLD, mat::METAL));
		tube(h, Vector3(0, -0.12f, 0.7f), Vector3(0, 0, 1), 0.08f, r + 0.035f, 10, mat_cell(pal::FOIL_GOLD_DARK, mat::METAL));
		tube(h, Vector3(0, -0.12f, 0.45f), Vector3(0, 0, 1), 0.05f, r + 0.02f, 10, mat_cell(pal::IRON, mat::METAL));
	}
	if (tier >= 3) {
		// A gold crown of three points and two side flues puffing embers.
		for (int k = -1; k <= 1; ++k) {
			tube(h, Vector3(k * 0.12f, 0.3f, -0.08f), Vector3(k * 0.25f, 1, 0), 0.2f, 0.05f, 5, mat_cell(pal::FOIL_GOLD, mat::METAL), 0.0f);
		}
		for (float sx : { -1.0f, 1.0f }) {
			tube(h, Vector3(sx * 0.36f, 0.05f, -0.05f), Vector3(sx * 0.5f, 1, -0.2f), 0.26f, 0.06f, 8, mat_cell(pal::IRON, mat::METAL), 0.08f);
			h.blob(Vector3(sx * 0.5f, 0.3f, -0.1f), Vector3(0.05f, 0.05f, 0.05f), hot, 0);
		}
	}
	add_mesh(d.head, h, toon, d);
	d.muzzle = memnew(Node3D);
	d.muzzle->set_position(Vector3(0, -0.12f, tier >= 2 ? 0.8f : 0.5f));
	d.head->add_child(d.muzzle);
	// The gunner's stool behind the head (it swings round with it).
	M stool;
	stool.set_ground_ao(true);
	for (float sx : { -0.16f, 0.16f }) {
		for (float sz : { -0.12f, 0.12f }) {
			stool.beam(Vector3(sx, -1.17f, -1.05f + sz), Vector3(sx * 0.8f, -0.75f, -1.05f + sz * 0.8f), 0.05f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD));
		}
	}
	stool.set_ground_ao(false);
	stool.cylinder(Vector3(0, -0.77f, -1.05f), 0.22f, 0.07f, 10, mat_cell(pal::WOOD, mat::WOOD), 0.22f, mat_cell(pal::BANNER_PURPLE, mat::FABRIC));
	stool.beam(Vector3(0, -0.74f, -0.88f), Vector3(0, -0.2f, -0.3f), 0.06f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD)); // its arm to the head
	add_mesh(d.head, stool, toon, d);
	d.seat = memnew(Node3D);
	d.seat->set_position(Vector3(0, -0.72f, -1.05f));
	d.head->add_child(d.seat);
}

void build_snap(DefenseModel &d, int tier, const Ref<Material> &toon) {
	M b;
	// The board: a big wooden mousetrap base with dark rails round it and painted candy-corn chevrons.
	b.set_ground_ao(true);
	b.rounded_box(Vector3(0, 0.05f, 0), Vector3(TRAP_HALF - 0.02f, 0.05f, TRAP_HALF - 0.02f), 0.03f, mat_cell(pal::WOOD_LIGHT, mat::PLANKS), mat_cell(pal::WOOD_LIGHT, mat::PLANKS));
	b.set_ground_ao(false);
	const int rail = mat_cell(tier >= 2 ? pal::WOOD_DARK : pal::WOOD, mat::WOOD);
	const float e = TRAP_HALF - 0.07f;
	b.beam(Vector3(-e, 0.12f, -e), Vector3(e, 0.12f, -e), 0.12f, 0.05f, rail);
	b.beam(Vector3(-e, 0.12f, e), Vector3(e, 0.12f, e), 0.12f, 0.05f, rail);
	b.beam(Vector3(-e, 0.12f, -e), Vector3(-e, 0.12f, e), 0.12f, 0.05f, rail);
	b.beam(Vector3(e, 0.12f, -e), Vector3(e, 0.12f, e), 0.12f, 0.05f, rail);
	for (float sx : { -e, e }) {
		for (float sz : { -e, e }) {
			b.cylinder(Vector3(sx, 0.1f, sz), 0.07f, 0.07f, 8, mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::IRON, mat::METAL));
		}
	}
	const int chev[2] = { pal::CANDY_CORN_YELLOW, pal::PUMPKIN };
	for (int k = 0; k < 5; ++k) {
		const float x = -1.0f + k * 0.5f;
		const Vector3 in(x, 0.0f, -1.15f);
		b.tri_out(Vector3(x - 0.18f, 0.101f, -1.0f), Vector3(x + 0.18f, 0.101f, -1.0f), Vector3(x, 0.101f, -1.28f), chev[k % 2], in);
		b.tri_out(Vector3(x - 0.18f, 0.101f, 1.0f), Vector3(x + 0.18f, 0.101f, 1.0f), Vector3(x, 0.101f, 1.28f), chev[(k + 1) % 2], Vector3(x, 0.0f, 1.15f));
	}
	// The trigger plate and its bait: a big candy corn.
	b.cylinder(Vector3(0, 0.1f, 0.7f), 0.3f, 0.04f, 12, mat_cell(pal::SILVER, mat::METAL));
	b.cylinder(Vector3(0, 0.14f, 0.7f), 0.17f, 0.11f, 8, pal::CANDY_CORN_YELLOW, 0.14f);
	b.cylinder(Vector3(0, 0.25f, 0.7f), 0.14f, 0.1f, 8, pal::PUMPKIN, 0.08f);
	b.cylinder(Vector3(0, 0.35f, 0.7f), 0.08f, 0.08f, 8, pal::CANDY_CORN_WHITE, 0.0f);
	// The hinge across the middle: a rod and two fat coil springs.
	tube(b, Vector3(-1.42f, 0.16f, 0), Vector3(1, 0, 0), 2.84f, 0.035f, 6, mat_cell(pal::SILVER, mat::METAL));
	for (float sx : { -0.95f, 0.95f }) {
		for (int c = 0; c < 4; ++c) {
			tube(b, Vector3(sx - 0.16f + c * 0.09f, 0.16f, 0), Vector3(1, 0, 0), 0.06f, 0.11f, 8, mat_cell(pal::IRON, mat::METAL));
		}
	}
	// The catch bar lying from the hinge to the plate.
	b.beam(Vector3(0, 0.12f, 0.05f), Vector3(0, 0.12f, 0.55f), 0.04f, 0.03f, mat_cell(pal::IRON, mat::METAL));
	add_mesh(d.root, b, toon, d);
	// The bail: a steel U-frame with a row of spikes on its bar and its middle bar. Built slammed (lying on the
	// front half, spikes down into the board); turned pi about the hinge it lies set on the back half, spikes up.
	d.bail = memnew(Node3D);
	d.bail->set_position(Vector3(0, 0.16f, 0));
	d.root->add_child(d.bail);
	M s;
	const int steel = mat_cell(pal::FOIL_SILVER, mat::METAL), grip = mat_cell(pal::METAL_RED, mat::METAL);
	const float bx = TRAP_HALF - 0.14f, bz = TRAP_HALF - 0.12f;
	s.beam(Vector3(-bx, 0, 0), Vector3(-bx, 0, bz), 0.07f, 0.07f, steel);
	s.beam(Vector3(bx, 0, 0), Vector3(bx, 0, bz), 0.07f, 0.07f, steel);
	s.beam(Vector3(-bx, 0, bz), Vector3(bx, 0, bz), 0.09f, 0.09f, grip);
	s.beam(Vector3(-bx, 0, bz * 0.55f), Vector3(bx, 0, bz * 0.55f), 0.06f, 0.06f, steel);
	const int spikes = tier >= 2 ? 11 : 9;
	const float len = tier >= 3 ? 0.26f : 0.2f;
	for (int k = 0; k < spikes; ++k) {
		const float x = -bx + 0.1f + (2.0f * bx - 0.2f) * float(k) / float(spikes - 1);
		tube(s, Vector3(x, -0.03f, bz), Vector3(0, -1, 0), len, 0.055f, 5, steel, 0.0f);
		tube(s, Vector3(x, -0.03f, bz * 0.55f), Vector3(0, -1, 0), len * 0.8f, 0.045f, 5, steel, 0.0f);
	}
	add_mesh(d.bail, s, toon, d);
	d.bail->set_rotation(Vector3(Math_PI, 0, 0)); // set
}

void build_goop(DefenseModel &d, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	M base;
	plinth(base, tier);
	if (tier >= 2) {
		// A stoked fire under the pot: glowing logs and flames.
		for (int k = 0; k < 3; ++k) {
			const float a = float(k) * Math_TAU / 3.0f;
			base.beam(Vector3(std::cos(a) * 0.3f, 0.46f, std::sin(a) * 0.3f), Vector3(-std::cos(a) * 0.05f, 0.5f, -std::sin(a) * 0.05f), 0.09f, 0.08f, mat_cell(pal::BARK_DARK, mat::BARK));
		}
		base.prism_xy({ Vector2(-0.14f, 0.44f), Vector2(0.14f, 0.44f), Vector2(0.0f, 0.7f) }, 0.0f, 0.05f, pal::GLOW_JACK_HOT);
		base.prism_xy({ Vector2(-0.24f, 0.44f), Vector2(-0.05f, 0.44f), Vector2(-0.15f, 0.62f) }, 0.12f, 0.05f, pal::GLOW_JACK);
	}
	add_mesh(d.root, base, toon, d);
	// The pot: the published cauldron if it loads, else a squat iron pot on three legs.
	float rim = 1.25f;
	const int goo_cell = tier >= 3 ? mat_cell(pal::CANDY_VIOLET, mat::VINYL) : mat_cell(pal::GOO_LIME, mat::VINYL);
	if (Node3D *pot = fit_asset(asset, "cauldron", Vector3(1.1f, 0.0f, 1.1f))) {
		pot->set_position(Vector3(0, 0.42f, 0));
		d.root->add_child(pot);
		collect_meshes(pot, d);
		AABB box;
		bool any = false;
		subtree_aabb(pot, Transform3D(), box, any);
		// (the model's own stirring stick and bubbles rise above the pot: its mouth is about 0.6 of the way up)
		rim = any ? box.position.y + box.size.y * 0.6f : rim;
	} else {
		M p;
		for (int k = 0; k < 3; ++k) {
			const float a = float(k) * Math_TAU / 3.0f;
			p.beam(Vector3(std::cos(a) * 0.38f, 0.42f, std::sin(a) * 0.38f), Vector3(std::cos(a) * 0.3f, 0.62f, std::sin(a) * 0.3f), 0.07f, 0.07f, mat_cell(pal::IRON, mat::METAL));
		}
		p.cylinder(Vector3(0, 0.55f, 0), 0.4f, 0.2f, 12, mat_cell(pal::CHARCOAL, mat::METAL), 0.52f);
		p.cylinder(Vector3(0, 0.75f, 0), 0.52f, 0.42f, 12, mat_cell(pal::CHARCOAL, mat::METAL), 0.46f);
		p.cylinder(Vector3(0, 1.17f, 0), 0.5f, 0.06f, 12, mat_cell(pal::IRON, mat::METAL), 0.5f);
		add_mesh(d.root, p, toon, d);
		rim = 1.18f;
	}
	if (tier >= 2) {
		M bands;
		bands.cylinder(Vector3(0, rim - 0.28f, 0), 0.56f, 0.05f, 14, mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::IRON, mat::METAL));
		add_mesh(d.root, bands, toon, d);
	}
	// The goo, bubbling (its own node: it heaves).
	d.goo = memnew(Node3D);
	d.goo->set_position(Vector3(0, rim, 0));
	d.root->add_child(d.goo);
	M g;
	g.blob(Vector3(0, 0, 0), Vector3(0.44f, 0.07f, 0.44f), goo_cell, 1);
	g.blob(Vector3(0.14f, 0.06f, -0.1f), Vector3(0.08f, 0.07f, 0.08f), goo_cell, 1);
	g.blob(Vector3(-0.16f, 0.05f, 0.12f), Vector3(0.06f, 0.05f, 0.06f), goo_cell, 1);
	if (tier >= 3) {
		for (int k = 0; k < 5; ++k) { // sticky drips down the sides
			const float a = float(k) * Math_TAU / 5.0f + 0.3f;
			g.blob(Vector3(std::cos(a) * 0.46f, -0.12f, std::sin(a) * 0.46f), Vector3(0.06f, 0.16f, 0.06f), goo_cell, 1);
		}
	}
	add_mesh(d.goo, g, toon, d);
	// The catapult spoon: a wooden ladle hinged at the back of the rim, its bowl over the goo; it turns to aim.
	d.head = memnew(Node3D);
	d.head->set_position(Vector3(0, rim, 0));
	d.root->add_child(d.head);
	d.spoon = memnew(Node3D);
	d.spoon->set_position(Vector3(0, 0.08f, -0.5f));
	d.head->add_child(d.spoon);
	M sp;
	sp.beam(Vector3(0, 0, 0), Vector3(0, 0.02f, 0.7f), 0.07f, 0.05f, mat_cell(pal::WOOD, mat::WOOD));
	sp.blob(Vector3(0, 0.03f, 0.8f), Vector3(0.17f, 0.06f, 0.17f), mat_cell(pal::WOOD_LIGHT, mat::WOOD), 1);
	sp.blob(Vector3(0, 0.08f, 0.8f), Vector3(0.12f, 0.05f, 0.12f), goo_cell, 1);
	add_mesh(d.spoon, sp, toon, d);
	M post; // the spoon's hinge post on the rim
	post.beam(Vector3(-0.1f, -0.15f, -0.5f), Vector3(-0.1f, 0.12f, -0.5f), 0.05f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD));
	post.beam(Vector3(0.1f, -0.15f, -0.5f), Vector3(0.1f, 0.12f, -0.5f), 0.05f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD));
	tube(post, Vector3(-0.14f, 0.08f, -0.5f), Vector3(1, 0, 0), 0.28f, 0.03f, 6, mat_cell(pal::IRON, mat::METAL));
	add_mesh(d.head, post, toon, d);
	d.muzzle = memnew(Node3D);
	d.muzzle->set_position(Vector3(0, 0.3f, 0.2f));
	d.head->add_child(d.muzzle);
	// The gunner's stool behind the pot (it swings round with the spoon), as on the Blaster.
	const float down = -rim; // (head-local y of the ground)
	M stool;
	stool.set_ground_ao(true);
	for (float sx : { -0.16f, 0.16f }) {
		for (float sz : { -0.12f, 0.12f }) {
			stool.beam(Vector3(sx, down, -1.05f + sz), Vector3(sx * 0.8f, down + 0.42f, -1.05f + sz * 0.8f), 0.05f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD));
		}
	}
	stool.set_ground_ao(false);
	stool.cylinder(Vector3(0, down + 0.4f, -1.05f), 0.22f, 0.07f, 10, mat_cell(pal::WOOD, mat::WOOD), 0.22f, mat_cell(pal::BANNER_GREEN, mat::FABRIC));
	add_mesh(d.head, stool, toon, d);
	d.seat = memnew(Node3D);
	d.seat->set_position(Vector3(0, down + 0.45f, -1.05f));
	d.head->add_child(d.seat);
}

void build_barricade(DefenseModel &d, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	const float hx = BARRICADE_HALF_X, hz = BARRICADE_HALF_Z;
	if (tier <= 1) {
		// Two hay bales side by side and a third on top, staked and tied.
		Node3D *first = fit_asset(asset, "hay_bale", Vector3(1.46f, 0.68f, 0.98f));
		const bool ok = first != nullptr;
		if (ok) {
			for (int k = 0; k < 3; ++k) {
				Node3D *bale = k == 0 ? first : fit_asset(asset, "hay_bale", k == 1 ? Vector3(1.46f, 0.68f, 0.98f) : Vector3(1.2f, 0.42f, 0.8f));
				if (!bale) {
					continue;
				}
				bale->set_position(k == 2 ? Vector3(0.1f, 0.64f, 0.02f) : Vector3(k == 0 ? -0.74f : 0.74f, 0, 0));
				bale->set_rotation(Vector3(0, k == 2 ? 0.08f : 0.0f, 0));
				d.root->add_child(bale);
				collect_meshes(bale, d);
			}
		}
		M m;
		if (!ok) {
			const int hay = mat_cell(pal::HAY, mat::STRAW);
			m.set_ground_ao(true);
			m.rounded_box(Vector3(-0.74f, 0.34f, 0), Vector3(0.72f, 0.34f, 0.48f), 0.08f, hay);
			m.rounded_box(Vector3(0.74f, 0.34f, 0), Vector3(0.72f, 0.34f, 0.48f), 0.08f, hay);
			m.set_ground_ao(false);
			m.rounded_box(Vector3(0.1f, 0.86f, 0.02f), Vector3(0.6f, 0.21f, 0.4f), 0.07f, mat_cell(pal::STRAW, mat::STRAW));
			for (float sx : { -1.1f, -0.4f, 0.4f, 1.1f }) { // twine
				m.rounded_box(Vector3(sx, 0.34f, 0), Vector3(0.025f, 0.35f, 0.49f), 0.01f, mat_cell(pal::ROPE, mat::FABRIC));
			}
		}
		// Wooden stakes at the ends and a rope across the front.
		m.set_ground_ao(true);
		for (float sx : { -hx + 0.05f, hx - 0.05f }) {
			for (float sz : { -hz - 0.02f, hz + 0.02f }) {
				m.beam(Vector3(sx, 0.0f, sz), Vector3(sx, 1.0f, sz), 0.08f, 0.08f, mat_cell(pal::WOOD_DARK, mat::WOOD));
				tube(m, Vector3(sx, 1.0f, sz), Vector3(0, 1, 0), 0.1f, 0.05f, 4, mat_cell(pal::WOOD_DARK, mat::WOOD), 0.0f);
			}
		}
		m.set_ground_ao(false);
		m.beam(Vector3(-hx + 0.05f, 0.75f, hz + 0.05f), Vector3(hx - 0.05f, 0.7f, hz + 0.05f), 0.035f, 0.035f, mat_cell(pal::ROPE, mat::FABRIC));
		m.beam(Vector3(-hx + 0.05f, 0.75f, -hz - 0.05f), Vector3(hx - 0.05f, 0.7f, -hz - 0.05f), 0.035f, 0.035f, mat_cell(pal::ROPE, mat::FABRIC));
		m.blob(Vector3(-0.3f, 1.08f, 0.1f), Vector3(0.14f, 0.12f, 0.14f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1); // a little pumpkin on top
		m.cylinder(Vector3(-0.3f, 1.18f, 0.1f), 0.02f, 0.06f, 5, pal::STEM_GREEN);
		add_mesh(d.root, m, toon, d);
		return;
	}
	// Tier 2: a crate wall; tier 3 with iron corners and a row of spikes out front and back.
	M m;
	const int plank = mat_cell(pal::WOOD, mat::PLANKS), frame = mat_cell(pal::WOOD_DARK, mat::WOOD);
	for (int k = 0; k < 3; ++k) {
		const float cx = -1.0f + float(k);
		const float h = k == 1 ? 1.0f : 0.92f;
		m.set_ground_ao(true);
		m.rounded_box(Vector3(cx, h * 0.5f, 0), Vector3(0.48f, h * 0.5f, 0.47f), 0.03f, plank);
		m.set_ground_ao(false);
		for (float sz : { -0.48f, 0.48f }) {
			m.beam(Vector3(cx - 0.46f, 0.04f, sz), Vector3(cx + 0.46f, 0.04f, sz), 0.07f, 0.08f, frame);
			m.beam(Vector3(cx - 0.46f, h - 0.04f, sz), Vector3(cx + 0.46f, h - 0.04f, sz), 0.07f, 0.08f, frame);
			m.beam(Vector3(cx - 0.42f, 0.08f, sz), Vector3(cx + 0.42f, h - 0.08f, sz), 0.07f, 0.06f, frame, Vector3(0, 0, 1)); // the brace
		}
		const int corner = mat_cell(tier >= 3 ? pal::IRON : pal::WOOD_DARK, tier >= 3 ? mat::METAL : mat::WOOD);
		for (float sx : { -0.47f, 0.47f }) {
			for (float sz : { -0.47f, 0.47f }) {
				m.beam(Vector3(cx + sx, 0.0f, sz), Vector3(cx + sx, h, sz), 0.08f, 0.08f, corner);
			}
		}
		if (k == 1) { // a stencilled candy corn on the middle crate
			m.prism_xy({ Vector2(cx - 0.16f, 0.36f), Vector2(cx + 0.16f, 0.36f), Vector2(cx, 0.72f) }, 0.49f, 0.02f, pal::CANDY_CORN_YELLOW);
			m.prism_xy({ Vector2(cx - 0.1f, 0.48f), Vector2(cx + 0.1f, 0.48f), Vector2(cx, 0.62f) }, 0.5f, 0.02f, pal::PUMPKIN);
		}
	}
	if (tier >= 3) {
		for (float sz : { -1.0f, 1.0f }) {
			for (int k = 0; k < 7; ++k) {
				const float x = -1.3f + float(k) * (2.6f / 6.0f);
				tube(m, Vector3(x, 0.55f, sz * 0.5f), Vector3(0, 0.25f, sz), 0.32f, 0.06f, 5, mat_cell(pal::FOIL_SILVER, mat::METAL), 0.0f);
			}
		}
	}
	add_mesh(d.root, m, toon, d);
}

// ---------------------------------------------------------------- phase 5: the other nine
// A ring lying flat round c (R: the ring, r: its tube), in the builder's own frame.
void torus(M &m, const Vector3 &c, float R, float r, int segs, int sides, int cell) {
	for (int i = 0; i < segs; ++i) {
		const float u0 = float(i) * Math_TAU / float(segs), u1 = float(i + 1) * Math_TAU / float(segs), um = (u0 + u1) * 0.5f;
		for (int j = 0; j < sides; ++j) {
			const float v0 = float(j) * Math_TAU / float(sides), v1 = float(j + 1) * Math_TAU / float(sides);
			auto P = [&](float u, float v) { return c + Vector3(std::cos(u), 0, std::sin(u)) * (R + r * std::cos(v)) + Vector3(0, r * std::sin(v), 0); };
			m.quad_out(P(u0, v0), P(u1, v0), P(u1, v1), P(u0, v1), cell, c + Vector3(std::cos(um), 0, std::sin(um)) * R);
		}
	}
}

// The same ring stood up: its axis along `axis` (a vertical hoop for axis (1, 0, 0) or (0, 0, 1)).
void hoop(M &m, const Vector3 &c, const Vector3 &axis, float R, float r, int segs, int sides, int cell) {
	const Transform3D keep = m.transform();
	m.set_transform(keep * Transform3D(up_to(axis), c));
	torus(m, Vector3(), R, r, segs, sides, cell);
	m.set_transform(keep);
}

// A crescent moon in the XY plane at c.z (its horns opening toward +x), radius R, `depth` thick.
void crescent(M &m, const Vector3 &c, float R, float depth, int cell) {
	const int n = 14;
	const float o = 0.25f * R, ri = std::sqrt((0.5f * R - o) * (0.5f * R - o) + 0.75f * R * R);
	const float a0 = Math::deg_to_rad(60.0f), a1 = Math::deg_to_rad(300.0f);
	const float b0 = std::atan2(0.866f * R, 0.5f * R - o), b1 = float(Math_TAU) - b0;
	const float za = c.z - depth * 0.5f, zb = c.z + depth * 0.5f;
	auto outer = [&](int i, float z) {
		const float a = a0 + (a1 - a0) * float(i) / float(n);
		return Vector3(c.x + std::cos(a) * R, c.y + std::sin(a) * R, z);
	};
	auto inner = [&](int i, float z) {
		const float a = b0 + (b1 - b0) * float(i) / float(n);
		return Vector3(c.x + o + std::cos(a) * ri, c.y + std::sin(a) * ri, z);
	};
	for (int i = 0; i < n; ++i) {
		for (float z : { za, zb }) {
			const Vector3 mid = (outer(i, z) + outer(i + 1, z) + inner(i, z) + inner(i + 1, z)) * 0.25f;
			m.quad_out(outer(i, z), outer(i + 1, z), inner(i + 1, z), inner(i, z), cell, Vector3(mid.x, mid.y, c.z));
		}
		m.quad_out(outer(i, za), outer(i + 1, za), outer(i + 1, zb), outer(i, zb), cell, c);
		m.quad_out(inner(i, za), inner(i + 1, za), inner(i + 1, zb), inner(i, zb), cell, (outer(i, c.z) + outer(i + 1, c.z)) * 0.5f);
	}
}

// A five-pointed star in the XY plane at c.z (r: its points).
void star(M &m, const Vector3 &c, float r, float depth, int cell) {
	for (int k = 0; k < 5; ++k) {
		const float a = float(Math_PI) * 0.5f + float(k) * float(Math_TAU) / 5.0f;
		const float l = a - float(Math_TAU) / 10.0f, rr = a + float(Math_TAU) / 10.0f;
		m.prism_xy({ Vector2(c.x, c.y), Vector2(c.x + std::cos(l) * r * 0.42f, c.y + std::sin(l) * r * 0.42f), Vector2(c.x + std::cos(a) * r, c.y + std::sin(a) * r),
						   Vector2(c.x + std::cos(rr) * r * 0.42f, c.y + std::sin(rr) * r * 0.42f) },
				c.z, depth, cell);
	}
}

// A gunner's stool behind a turret's head (in the head's frame; `down` is the ground's height there). It swings
// round with the head, as on the Blaster.
void turret_stool(DefenseModel &d, const Ref<Material> &toon, float down, int fabric, float back = 1.05f) {
	M stool;
	stool.set_ground_ao(true);
	for (float sx : { -0.16f, 0.16f }) {
		for (float sz : { -0.12f, 0.12f }) {
			stool.beam(Vector3(sx, down, -back + sz), Vector3(sx * 0.8f, down + 0.42f, -back + sz * 0.8f), 0.05f, 0.05f, mat_cell(pal::WOOD_DARK, mat::WOOD));
		}
	}
	stool.set_ground_ao(false);
	stool.cylinder(Vector3(0, down + 0.4f, -back), 0.22f, 0.07f, 10, mat_cell(pal::WOOD, mat::WOOD), 0.22f, mat_cell(fabric, mat::FABRIC));
	add_mesh(d.head, stool, toon, d);
	d.seat = memnew(Node3D);
	d.seat->set_position(Vector3(0, down + 0.45f, -back));
	d.head->add_child(d.seat);
}

void build_spark(DefenseModel &d, int tier, const Ref<Material> &toon) {
	const int copper = mat_cell(pal::RUST, mat::METAL), copper_l = mat_cell(pal::CARAMEL, mat::METAL), brass = mat_cell(pal::FOIL_GOLD, mat::METAL);
	const int iron = mat_cell(pal::IRON, mat::METAL), ceramic = mat_cell(pal::CANDY_MINT_LIGHT, mat::VINYL), glow = pal::GLOW_MAGIC_TEAL;
	M base;
	plinth(base, tier);
	// A stack of ceramic insulators, then the coil: a dark former wound with copper, brass caps at both ends.
	for (int k = 0; k < 3; ++k) {
		base.cylinder(Vector3(0, 0.42f + float(k) * 0.08f, 0), 0.32f - float(k) * 0.035f, 0.06f, 12, ceramic, 0.28f - float(k) * 0.035f);
	}
	const float c0 = 0.66f, ch = tier >= 2 ? 1.2f : 1.0f;
	base.cylinder(Vector3(0, c0 - 0.03f, 0), 0.27f, 0.07f, 12, brass);
	base.cylinder(Vector3(0, c0, 0), 0.15f, ch, 10, mat_cell(pal::WOOD_DARK, mat::WOOD));
	const int turns = int(ch / 0.07f);
	for (int k = 0; k < turns; ++k) {
		torus(base, Vector3(0, c0 + 0.05f + float(k) * 0.07f, 0), 0.175f, 0.03f, 14, 5, k % 2 ? copper : copper_l);
	}
	base.cylinder(Vector3(0, c0 + ch, 0), 0.25f, 0.06f, 12, brass);
	if (tier >= 2) {
		// Three lightning rods on the plinth, each ending in a little spark gap.
		for (int k = 0; k < 3; ++k) {
			const float a = float(k) * float(Math_TAU) / 3.0f + 0.5f;
			const Vector3 p(std::cos(a) * 0.5f, 0.42f, std::sin(a) * 0.5f);
			tube(base, p, Vector3(0, 1, 0), 0.75f, 0.025f, 6, iron);
			base.cylinder(p, 0.07f, 0.06f, 8, ceramic, 0.05f);
			base.blob(p + Vector3(0, 0.8f, 0), Vector3(0.05f, 0.05f, 0.05f), brass, 1);
			base.blob(p + Vector3(0, 0.8f, 0) - Vector3(p.x, 0, p.z).normalized() * 0.09f, Vector3(0.03f, 0.03f, 0.03f), glow, 0);
		}
	}
	if (tier >= 3) {
		// Gold-banded ceramic fins round the coil's foot.
		for (int k = 0; k < 4; ++k) {
			const float a = float(k) * float(Math_PI) * 0.5f;
			base.rounded_box(Vector3(std::cos(a) * 0.3f, 0.82f, std::sin(a) * 0.3f), Vector3(std::abs(std::sin(a)) * 0.08f + 0.03f, 0.18f, std::abs(std::cos(a)) * 0.08f + 0.03f), 0.02f,
					ceramic);
			base.cylinder(Vector3(std::cos(a) * 0.3f, 0.92f, std::sin(a) * 0.3f), 0.06f, 0.03f, 6, brass);
		}
	}
	add_mesh(d.root, base, toon, d);
	// The head: the crown (it spins, faster while it fires) and the orb with an emitter prong pointing where it aims.
	const float top = c0 + ch + 0.06f;
	d.head = memnew(Node3D);
	d.head->set_position(Vector3(0, top, 0));
	d.root->add_child(d.head);
	d.spin = memnew(Node3D);
	d.head->add_child(d.spin);
	M crown;
	crown.cylinder(Vector3(0, 0, 0), 0.12f, 0.2f, 10, iron, 0.08f);
	const float cr = tier >= 2 ? 0.42f : 0.34f;
	torus(crown, Vector3(0, 0.18f, 0), cr, tier >= 2 ? 0.085f : 0.07f, 18, 8, tier >= 3 ? brass : mat_cell(pal::SILVER, mat::METAL));
	const int prongs = tier >= 2 ? 6 : 4;
	for (int k = 0; k < prongs; ++k) {
		const float a = float(k) * float(Math_TAU) / float(prongs);
		const Vector3 out(std::cos(a), 0, std::sin(a));
		tube(crown, out * cr + Vector3(0, 0.2f, 0), out + Vector3(0, 0.9f, 0), 0.24f, 0.03f, 5, iron, 0.012f);
		crown.blob(out * (cr + 0.1f) + Vector3(0, 0.42f, 0), Vector3(0.035f, 0.035f, 0.035f), glow, 0);
	}
	if (tier >= 3) {
		torus(crown, Vector3(0, 0.05f, 0), 0.22f, 0.035f, 14, 5, brass);
	}
	add_mesh(d.spin, crown, toon, d);
	M orb;
	const float orb_r = tier >= 3 ? 0.2f : 0.16f;
	orb.blob(Vector3(0, 0.42f, 0), Vector3(orb_r, orb_r, orb_r), glow, 1);
	tube(orb, Vector3(0, 0.4f, 0.1f), Vector3(0, 0.12f, 1), 0.34f, 0.035f, 6, brass, 0.015f);
	orb.blob(Vector3(0, 0.44f, 0.45f), Vector3(0.05f, 0.05f, 0.05f), glow, 0);
	add_mesh(d.head, orb, toon, d);
	d.muzzle = memnew(Node3D);
	d.muzzle->set_position(Vector3(0, 0.44f, 0.45f));
	d.head->add_child(d.muzzle);
	turret_stool(d, toon, -top, pal::FELT_TEAL);
}

void build_mortar(DefenseModel &d, int tier, const Ref<Material> &toon) {
	const int red = mat_cell(pal::METAL_RED, mat::METAL), brass = mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::FOIL_GOLD_DARK, mat::METAL);
	const int chrome = mat_cell(pal::FOIL_SILVER, mat::METAL), iron = mat_cell(pal::IRON, mat::METAL);
	M base;
	plinth(base, tier);
	base.cylinder(Vector3(0, 0.42f, 0), 0.5f, 0.1f, 14, mat_cell(pal::WOOD_DARK, mat::WOOD), 0.5f, mat_cell(pal::WOOD, mat::PLANKS)); // the turntable
	add_mesh(d.root, base, toon, d);
	d.head = memnew(Node3D);
	d.head->set_position(Vector3(0, 0.52f, 0));
	d.root->add_child(d.head);
	M h;
	// A big gumball machine: a red cast body, a coin plate and a crank, a globe heaped with gumballs in a chrome cage.
	h.cylinder(Vector3(0, 0, 0), 0.4f, 0.14f, 12, red, 0.34f);
	h.cylinder(Vector3(0, 0.14f, 0), 0.34f, 0.32f, 12, red, 0.27f);
	h.cylinder(Vector3(0, 0.46f, 0), 0.29f, 0.05f, 12, brass);
	h.rounded_box(Vector3(0, 0.27f, 0.3f), Vector3(0.11f, 0.08f, 0.03f), 0.015f, brass); // the coin plate
	h.rounded_box(Vector3(0, 0.29f, 0.33f), Vector3(0.05f, 0.012f, 0.01f), 0.004f, mat_cell(pal::INK, mat::METAL));
	tube(h, Vector3(0.31f, 0.27f, 0), Vector3(1, 0, 0), 0.12f, 0.03f, 6, chrome);
	h.beam(Vector3(0.43f, 0.27f, 0), Vector3(0.43f, 0.12f, 0.06f), 0.04f, 0.04f, chrome);
	h.blob(Vector3(0.43f, 0.1f, 0.07f), Vector3(0.05f, 0.05f, 0.05f), mat_cell(pal::CANDY_CHERRY, mat::VINYL), 1);
	const Vector3 g(0, 0.82f, 0);
	const float gr = 0.34f;
	const int gum[6] = { pal::GUMBALL_RED, pal::GUMBALL_BLUE, pal::CANDY_LEMON, pal::CANDY_MINT, pal::CANDY_PINK, pal::CANDY_GRAPE };
	for (int k = 0; k < 34; ++k) { // a Fibonacci sphere of gumballs
		const float y = 1.0f - 2.0f * (float(k) + 0.5f) / 34.0f, rr = std::sqrt(Math::max(0.0f, 1.0f - y * y)), a = float(k) * 2.39996f;
		h.blob(g + Vector3(std::cos(a) * rr, y, std::sin(a) * rr) * (gr - 0.07f), Vector3(0.085f, 0.085f, 0.085f), mat_cell(gum[k % 6], mat::VINYL), 1);
	}
	for (int k = 0; k < 4; ++k) { // the cage
		const float a = float(k) * float(Math_PI) / 4.0f;
		hoop(h, g, Vector3(std::cos(a), 0, std::sin(a)), gr, 0.014f, 20, 4, chrome);
	}
	torus(h, g, gr, 0.018f, 20, 4, chrome);
	h.cylinder(g + Vector3(0, gr - 0.04f, 0), 0.16f, 0.07f, 10, red, 0.12f); // the lid and its knob
	h.blob(g + Vector3(0, gr + 0.06f, 0), Vector3(0.06f, 0.05f, 0.06f), red, 1);
	// The mortar: a stubby wide tube out of the body's front at 50 degrees (tier 3: three of them, for the split).
	const Vector3 dir = Vector3(0, std::sin(0.87f), std::cos(0.87f));
	const float len = 0.62f;
	const int tubes = tier >= 3 ? 3 : 1;
	for (int k = 0; k < tubes; ++k) {
		const float sx = tubes == 1 ? 0.0f : float(k - 1) * 0.2f;
		const Vector3 o(sx, 0.22f, 0.22f);
		const Vector3 dd = (dir + Vector3(sx * 0.6f, 0, 0)).normalized();
		const float r = tubes == 1 ? (tier >= 2 ? 0.17f : 0.15f) : 0.11f;
		tube(h, o, dd, len, r, 12, iron, r * 1.05f);
		tube(h, o + dd * (len - 0.07f), dd, 0.09f, r + 0.035f, 12, brass);
		tube(h, o + dd * 0.12f, dd, 0.06f, r + 0.025f, 12, tier >= 2 ? brass : iron);
		tube(h, o + dd * (len + 0.015f), dd, 0.01f, r * 0.8f, 12, mat_cell(pal::INK, mat::METAL)); // its dark mouth
	}
	add_mesh(d.head, h, toon, d);
	d.muzzle = memnew(Node3D);
	d.muzzle->set_position(Vector3(0, 0.22f, 0.22f) + dir * (len + 0.1f));
	d.head->add_child(d.muzzle);
	turret_stool(d, toon, -0.52f, pal::BANNER_ORANGE);
}

void build_moonbeam(DefenseModel &d, int tier, const Ref<Material> &toon) {
	const int black = mat_cell(pal::LAMP_BLACK, mat::METAL), brass = mat_cell(pal::FOIL_GOLD, mat::METAL), silver = mat_cell(pal::FOIL_SILVER, mat::METAL);
	M base;
	plinth(base, tier);
	// A wrought-iron lamp post with collars and two scrolls.
	const float post_h = tier >= 2 ? 1.55f : 1.35f;
	base.cylinder(Vector3(0, 0.42f, 0), 0.17f, 0.12f, 8, black, 0.13f);
	base.cylinder(Vector3(0, 0.42f, 0), 0.09f, post_h, 8, black, 0.065f);
	base.cylinder(Vector3(0, 0.42f + post_h * 0.45f, 0), 0.11f, 0.05f, 8, tier >= 2 ? silver : brass);
	for (float sx : { -1.0f, 1.0f }) {
		hoop(base, Vector3(sx * 0.13f, 0.42f + post_h * 0.7f, 0), Vector3(0, 0, 1), 0.08f, 0.018f, 12, 4, black);
		hoop(base, Vector3(sx * 0.11f, 0.42f + post_h * 0.7f - 0.17f, 0), Vector3(0, 0, 1), 0.055f, 0.016f, 10, 4, black);
	}
	add_mesh(d.root, base, toon, d);
	const float top = 0.42f + post_h;
	d.head = memnew(Node3D);
	d.head->set_position(Vector3(0, top, 0));
	d.root->add_child(d.head);
	M h;
	// The lantern: a hexagonal iron cage with a pointed roof, a glowing crescent moon inside, a lens out front.
	h.cylinder(Vector3(0, -0.04f, 0), 0.24f, 0.08f, 6, black, 0.3f);
	for (int k = 0; k < 6; ++k) {
		const float a = float(k) * float(Math_TAU) / 6.0f;
		h.beam(Vector3(std::cos(a) * 0.28f, 0.04f, std::sin(a) * 0.28f), Vector3(std::cos(a) * 0.28f, 0.6f, std::sin(a) * 0.28f), 0.035f, 0.035f, black);
	}
	h.cylinder(Vector3(0, 0.6f, 0), 0.32f, 0.06f, 6, black, 0.3f);
	h.cylinder(Vector3(0, 0.66f, 0), 0.3f, 0.22f, 6, black, 0.03f);
	h.blob(Vector3(0, 0.92f, 0), Vector3(0.05f, 0.05f, 0.05f), brass, 1);
	crescent(h, Vector3(-0.03f, 0.32f, 0), 0.19f, 0.09f, pal::GLOW_MOON);
	if (tier >= 2) {
		for (int k = 0; k < 3; ++k) { // little stars round the moon
			star(h, Vector3(0.1f + 0.05f * float(k), 0.2f + 0.1f * float(k), 0.02f), 0.045f, 0.02f, pal::GLOW_WHITE);
		}
	}
	tube(h, Vector3(0, 0.32f, 0.26f), Vector3(0, 0, 1), 0.1f, 0.14f, 12, tier >= 2 ? silver : brass);
	tube(h, Vector3(0, 0.32f, 0.34f), Vector3(0, 0, 1), 0.02f, 0.11f, 12, pal::GLOW_WHITE);
	if (tier >= 3) {
		// A gold crescent on the roof and violet trim on the cage.
		crescent(h, Vector3(-0.02f, 1.08f, 0), 0.13f, 0.04f, brass);
		torus(h, Vector3(0, 0.6f, 0), 0.3f, 0.025f, 12, 4, mat_cell(pal::CANDY_VIOLET, mat::METAL));
		torus(h, Vector3(0, 0.0f, 0), 0.27f, 0.025f, 12, 4, mat_cell(pal::CANDY_VIOLET, mat::METAL));
	}
	add_mesh(d.head, h, toon, d);
	d.muzzle = memnew(Node3D);
	d.muzzle->set_position(Vector3(0, 0.32f, 0.38f));
	d.head->add_child(d.muzzle);
	turret_stool(d, toon, -top, pal::CANDY_COBALT);
}

void build_taffy(DefenseModel &d, int tier, const Ref<Material> &toon) {
	const int pink = mat_cell(tier >= 3 ? pal::CANDY_VIOLET : pal::CANDY_PINK, mat::VINYL);
	const int stripe = mat_cell(tier >= 2 ? pal::CANDY_MINT_LIGHT : pal::CANDY_ROSE_LIGHT, mat::VINYL);
	const int white = mat_cell(pal::LOLLY_WHITE, mat::VINYL), red = mat_cell(pal::WRAPPER_RED, mat::VINYL);
	// Four candy-striped pegs mark the 3 m square.
	M b;
	for (float sx : { -1.36f, 1.36f }) {
		for (float sz : { -1.36f, 1.36f }) {
			b.set_ground_ao(true);
			b.cylinder(Vector3(sx, 0, sz), 0.08f, 0.24f, 8, white, 0.08f);
			b.set_ground_ao(false);
			b.cylinder(Vector3(sx, 0.06f, sz), 0.085f, 0.04f, 8, red);
			b.cylinder(Vector3(sx, 0.15f, sz), 0.085f, 0.04f, 8, red);
			b.blob(Vector3(sx, 0.26f, sz), Vector3(0.09f, 0.06f, 0.09f), tier >= 3 ? mat_cell(pal::FOIL_GOLD, mat::METAL) : red, 1);
		}
	}
	add_mesh(d.root, b, toon, d);
	// The taffy (its own node: it thins as it wears, and wobbles when trodden on): a flat splat with a swirl,
	// pulled strands and wrapped pieces.
	d.bob = memnew(Node3D);
	d.root->add_child(d.bob);
	M g;
	g.set_ground_ao(true);
	g.blob(Vector3(0, 0.02f, 0), Vector3(1.25f, 0.06f, 1.2f), pink, 1, 0.07f, 21u);
	for (int k = 0; k < 7; ++k) {
		const float a = float(k) * float(Math_TAU) / 7.0f + 0.3f;
		g.blob(Vector3(std::cos(a) * 0.95f, 0.02f, std::sin(a) * 0.9f), Vector3(0.45f, 0.05f, 0.36f), pink, 1, 0.05f, uint32_t(30 + k));
	}
	g.set_ground_ao(false);
	for (int k = 0; k < 16; ++k) { // the swirl
		const float t = float(k) / 15.0f, a = t * 3.4f * float(Math_PI), r = 0.12f + t * 0.85f;
		g.blob(Vector3(std::cos(a) * r, 0.075f, std::sin(a) * r), Vector3(0.15f, 0.03f, 0.1f), k % 2 ? stripe : white, 1);
	}
	for (int s = 0; s < 3; ++s) { // strands pulled up out of it
		const float a = float(s) * float(Math_TAU) / 3.0f + 0.9f;
		const Vector3 p0(std::cos(a) * 0.5f, 0.05f, std::sin(a) * 0.5f), p1(std::cos(a + 0.7f) * 0.8f, 0.05f, std::sin(a + 0.7f) * 0.8f);
		Vector3 prev = p0;
		for (int i = 1; i <= 6; ++i) {
			const float t = float(i) / 6.0f;
			const Vector3 p = p0.lerp(p1, t) + Vector3(0, std::sin(t * float(Math_PI)) * (0.28f + 0.06f * float(s)), 0);
			const float w = 0.05f - 0.02f * std::sin(t * float(Math_PI));
			g.beam(prev, p, w, w, s == 1 ? stripe : pink);
			prev = p;
		}
	}
	const int pieces = tier >= 3 ? 4 : 2;
	for (int k = 0; k < pieces; ++k) { // wrapped taffy pieces
		const float a = float(k) * float(Math_TAU) / float(pieces) + 0.2f;
		const Vector3 c(std::cos(a) * 1.05f, 0.1f, std::sin(a) * 1.05f);
		const Vector3 along(-std::sin(a), 0, std::cos(a));
		g.blob(c, Vector3(0.12f, 0.065f, 0.12f), k % 2 ? white : stripe, 1);
		tube(g, c + along * 0.1f, along, 0.12f, 0.06f, 6, k % 2 ? stripe : white, 0.0f);
		tube(g, c - along * 0.1f, -along, 0.12f, 0.06f, 6, k % 2 ? stripe : white, 0.0f);
	}
	if (tier >= 3) {
		for (int k = 0; k < 9; ++k) { // sugar crystals glinting on top
			const float a = float(k) * 2.1f, r = 0.25f + 0.08f * float(k);
			g.blob(Vector3(std::cos(a) * r, 0.1f, std::sin(a) * r), Vector3(0.035f, 0.035f, 0.035f), pal::GLOW_WHITE, 0);
		}
		g.blob(Vector3(0.3f, 0.09f, -0.4f), Vector3(0.12f, 0.08f, 0.12f), mat_cell(pal::CANDY_VIOLET_LIGHT, mat::VINYL), 1); // a sticky bubble
	}
	add_mesh(d.bob, g, toon, d);
}

void build_boing(DefenseModel &d, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	// The trampoline (its own node: it squashes and springs): the published one, squashed low and wide.
	d.bob = memnew(Node3D);
	d.root->add_child(d.bob);
	if (Node3D *t = fit_asset(asset, "trampoline_large", Vector3(2.6f, 0.42f, 2.6f))) {
		d.bob->add_child(t);
		collect_meshes(t, d);
	} else {
		M tm;
		for (int k = 0; k < 6; ++k) {
			const float a = float(k) * float(Math_TAU) / 6.0f;
			tm.beam(Vector3(std::cos(a) * 1.2f, 0, std::sin(a) * 1.2f), Vector3(std::cos(a) * 1.25f, 0.38f, std::sin(a) * 1.25f), 0.06f, 0.06f, mat_cell(pal::IRON, mat::METAL));
		}
		torus(tm, Vector3(0, 0.38f, 0), 1.25f, 0.07f, 24, 6, mat_cell(pal::CANDY_AQUA, mat::VINYL));
		tm.cylinder(Vector3(0, 0.36f, 0), 1.15f, 0.04f, 24, mat_cell(pal::INK, mat::FABRIC));
		add_mesh(d.bob, tm, toon, d);
	}
	M b;
	// Soft bumpers on the 3 m square's corners; tier 2 a ring of candy-coloured pads round the rim; tier 3 a gold rim.
	const int bump[2] = { mat_cell(pal::CANDY_AQUA, mat::VINYL), mat_cell(pal::WRAPPER_RED, mat::VINYL) };
	int idx = 0;
	for (float sx : { -1.3f, 1.3f }) {
		for (float sz : { -1.3f, 1.3f }) {
			b.set_ground_ao(true);
			b.blob(Vector3(sx, 0.1f, sz), Vector3(0.17f, 0.12f, 0.17f), bump[idx++ % 2], 1);
			b.set_ground_ao(false);
		}
	}
	if (tier >= 2) {
		for (int k = 0; k < 12; ++k) {
			const float a = float(k) * float(Math_TAU) / 12.0f;
			b.blob(Vector3(std::cos(a) * 1.33f, 0.42f, std::sin(a) * 1.33f), Vector3(0.12f, 0.06f, 0.12f), k % 2 ? bump[0] : mat_cell(pal::CANDY_LEMON, mat::VINYL), 1);
		}
	}
	if (tier >= 3) {
		torus(b, Vector3(0, 0.45f, 0), 1.33f, 0.04f, 28, 5, mat_cell(pal::FOIL_GOLD, mat::METAL));
	}
	// The ready lamp's post on the near corner.
	b.set_ground_ao(true);
	b.beam(Vector3(1.38f, 0, 1.38f), Vector3(1.38f, 0.62f, 1.38f), 0.06f, 0.06f, mat_cell(pal::WOOD_DARK, mat::WOOD));
	b.set_ground_ao(false);
	b.cylinder(Vector3(1.38f, 0.62f, 1.38f), 0.08f, 0.04f, 8, mat_cell(pal::IRON, mat::METAL));
	add_mesh(d.root, b, toon, d);
	// The lamp itself, lit while the pad is charged: a glowing star.
	d.ready = memnew(Node3D);
	d.ready->set_position(Vector3(1.38f, 0.82f, 1.38f));
	d.root->add_child(d.ready);
	M l;
	star(l, Vector3(0, 0, 0), tier >= 3 ? 0.17f : 0.14f, 0.06f, pal::GLOW_CANDY_GOLD);
	l.blob(Vector3(0, 0, 0), Vector3(0.06f, 0.06f, 0.06f), pal::GLOW_WHITE, 0);
	add_mesh(d.ready, l, toon, d);
}

void build_mine(DefenseModel &d, int tier, const Ref<Material> &toon) {
	M b;
	// A dug-in mound with fallen leaves, and four warning stakes with orange flags on the square's corners.
	b.set_ground_ao(true);
	b.blob(Vector3(0, 0, 0), Vector3(0.72f, 0.14f, 0.72f), mat_cell(pal::GRAVE_SOIL, mat::SOIL), 1, 0.05f, 31u);
	for (float sx : { -1.3f, 1.3f }) {
		for (float sz : { -1.3f, 1.3f }) {
			b.beam(Vector3(sx, 0, sz), Vector3(sx, 0.55f, sz), 0.05f, 0.05f, mat_cell(pal::WOOD, mat::WOOD));
		}
	}
	b.set_ground_ao(false);
	for (float sx : { -1.3f, 1.3f }) {
		for (float sz : { -1.3f, 1.3f }) {
			const float d0 = sx * sz > 0 ? 1.0f : -1.0f;
			b.prism_xy({ Vector2(sx, 0.55f), Vector2(sx, 0.38f), Vector2(sx + d0 * 0.26f, 0.47f) }, sz, 0.015f, mat_cell(pal::BANNER_ORANGE, mat::FABRIC));
		}
	}
	const int leaf[3] = { pal::MAPLE_RED, pal::GOLDEN_LEAF, pal::MAPLE_ORANGE };
	for (int k = 0; k < 6; ++k) {
		const float a = float(k) * 1.9f, r = 0.45f + 0.04f * float(k);
		b.blob(Vector3(std::cos(a) * r, 0.1f, std::sin(a) * r), Vector3(0.1f, 0.012f, 0.07f), mat_cell(leaf[k % 3], mat::LEAVES), 0);
	}
	add_mesh(d.root, b, toon, d);
	// The pumpkin (its own node: it jitters and swells as the fuse burns down).
	d.bob = memnew(Node3D);
	d.bob->set_position(Vector3(0, 0.12f, 0));
	d.root->add_child(d.bob);
	M p;
	const int skin = mat_cell(pal::PUMPKIN, mat::PUMPKIN), light = mat_cell(pal::PUMPKIN_LIGHT, mat::PUMPKIN);
	const float s = tier >= 3 ? 1.15f : 1.0f;
	p.blob(Vector3(0, 0.2f * s, 0), Vector3(0.3f, 0.24f, 0.3f) * s, skin, 1);
	for (int k = 0; k < 7; ++k) {
		const float a = float(k) * float(Math_TAU) / 7.0f;
		p.blob(Vector3(std::cos(a) * 0.12f, 0.2f, std::sin(a) * 0.12f) * s, Vector3(0.2f, 0.25f, 0.2f) * s, k % 2 ? skin : light, 1, 0.02f, uint32_t(k + 40));
	}
	// A cross face: slanted eyes and a jagged grin, glowing.
	const float fz = 0.31f * s;
	p.prism_xy({ Vector2(-0.17f, 0.28f) * s, Vector2(-0.04f, 0.24f) * s, Vector2(-0.13f, 0.34f) * s }, fz, 0.06f, pal::GLOW_JACK);
	p.prism_xy({ Vector2(0.04f, 0.24f) * s, Vector2(0.17f, 0.28f) * s, Vector2(0.13f, 0.34f) * s }, fz, 0.06f, pal::GLOW_JACK);
	p.prism_xy({ Vector2(-0.18f, 0.16f) * s, Vector2(0.18f, 0.16f) * s, Vector2(0.12f, 0.08f) * s, Vector2(-0.12f, 0.08f) * s }, fz - 0.01f, 0.06f, pal::GLOW_JACK_HOT);
	// The fuse: a curl of twine out of the top with a spark on its tip.
	Vector3 prev(0, 0.44f * s, 0);
	for (int i = 1; i <= 5; ++i) {
		const float t = float(i) / 5.0f;
		const Vector3 q(std::sin(t * 4.0f) * 0.08f, 0.44f * s + t * 0.28f, std::cos(t * 4.0f) * 0.08f - 0.08f);
		p.beam(prev, q, 0.03f, 0.03f, mat_cell(pal::ROPE, mat::FABRIC));
		prev = q;
	}
	p.blob(prev, Vector3(0.05f, 0.05f, 0.05f), pal::GLOW_JACK_HOT, 0);
	p.blob(prev + Vector3(0, 0.03f, 0), Vector3(0.025f, 0.04f, 0.025f), pal::GLOW_WHITE, 0);
	if (tier >= 2) {
		// Iron straps round it (gold at tier 3), and at tier 3 a crown of candy-corn spikes.
		const int strap = mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::IRON, mat::METAL);
		torus(p, Vector3(0, 0.2f * s, 0), 0.31f * s, 0.025f, 18, 4, strap);
		hoop(p, Vector3(0, 0.2f * s, 0), Vector3(1, 0, 0), 0.27f * s, 0.022f, 18, 4, strap);
	}
	if (tier >= 3) {
		for (int k = 0; k < 8; ++k) {
			const float a = float(k) * float(Math_TAU) / 8.0f + 0.4f;
			const Vector3 out = Vector3(std::cos(a), 0.15f, std::sin(a)).normalized();
			tube(p, Vector3(0, 0.22f * s, 0) + out * 0.3f, out, 0.08f, 0.045f, 6, pal::CANDY_CORN_YELLOW, 0.04f);
			tube(p, Vector3(0, 0.22f * s, 0) + out * 0.38f, out, 0.06f, 0.04f, 6, pal::PUMPKIN, 0.025f);
			tube(p, Vector3(0, 0.22f * s, 0) + out * 0.44f, out, 0.05f, 0.025f, 6, pal::CANDY_CORN_WHITE, 0.0f);
		}
	}
	add_mesh(d.bob, p, toon, d);
}

// A round plank platform: the devices' solid base (1.6 m across).
void platform(M &m, int tier, int top_cell) {
	m.set_ground_ao(true);
	m.cylinder(Vector3(0, 0, 0), DEFENSE_BASE_R, 0.16f, 14, mat_cell(pal::WOOD_DARK, mat::WOOD), DEFENSE_BASE_R - 0.03f, top_cell);
	m.set_ground_ao(false);
	for (int k = -2; k <= 2; ++k) { // plank seams
		const float x = float(k) * 0.28f, half = std::sqrt(Math::max(0.0f, (DEFENSE_BASE_R - 0.08f) * (DEFENSE_BASE_R - 0.08f) - x * x));
		m.beam(Vector3(x, 0.162f, -half), Vector3(x, 0.162f, half), 0.02f, 0.004f, mat_cell(pal::WOOD_DARK, mat::WOOD));
	}
	torus(m, Vector3(0, 0.1f, 0), DEFENSE_BASE_R - 0.005f, 0.03f, 20, 4,
			mat_cell(tier >= 3 ? pal::FOIL_GOLD : tier >= 2 ? pal::IRON : pal::WOOD_DARK, tier >= 2 ? mat::METAL : mat::WOOD));
}

void build_decoy(DefenseModel &d, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	M base;
	platform(base, tier, mat_cell(pal::PLANK, mat::PLANKS));
	for (int k = 0; k < 7; ++k) { // straw tufts round the rim
		const float a = float(k) * float(Math_TAU) / 7.0f + 0.2f;
		base.blob(Vector3(std::cos(a) * 0.62f, 0.2f, std::sin(a) * 0.62f), Vector3(0.14f, 0.07f, 0.12f), mat_cell(k % 2 ? pal::HAY : pal::STRAW, mat::STRAW), 1, 0.03f, uint32_t(50 + k));
	}
	base.blob(Vector3(0.5f, 0.27f, 0.32f), Vector3(0.14f, 0.11f, 0.14f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1);
	base.cylinder(Vector3(0.5f, 0.36f, 0.32f), 0.02f, 0.06f, 5, pal::STEM_GREEN);
	base.blob(Vector3(-0.42f, 0.23f, 0.45f), Vector3(0.09f, 0.07f, 0.09f), mat_cell(pal::GOURD_WHITE, mat::PUMPKIN), 1);
	add_mesh(d.root, base, toon, d);
	// The scarecrow (its own node: it sways to taunt and shudders when hit).
	d.bob = memnew(Node3D);
	d.bob->set_position(Vector3(0, 0.16f, 0));
	d.root->add_child(d.bob);
	if (Node3D *s = fit_asset(asset, "scarecrow", Vector3(0.0f, 2.05f, 0.0f))) {
		d.bob->add_child(s);
		collect_meshes(s, d);
	} else {
		M sm;
		sm.beam(Vector3(0, 0, 0), Vector3(0, 1.9f, 0), 0.07f, 0.07f, mat_cell(pal::WOOD, mat::WOOD));
		sm.beam(Vector3(-0.7f, 1.35f, 0), Vector3(0.7f, 1.35f, 0), 0.06f, 0.06f, mat_cell(pal::WOOD, mat::WOOD));
		sm.rounded_box(Vector3(0, 1.2f, 0), Vector3(0.22f, 0.3f, 0.14f), 0.05f, mat_cell(pal::FLANNEL_RED, mat::FABRIC));
		sm.blob(Vector3(0, 1.72f, 0), Vector3(0.17f, 0.19f, 0.17f), mat_cell(pal::CLAY, mat::BURLAP), 1);
		sm.cylinder(Vector3(0, 1.85f, 0), 0.3f, 0.03f, 10, mat_cell(pal::STRAW, mat::STRAW));
		sm.cylinder(Vector3(0, 1.87f, 0), 0.14f, 0.24f, 8, mat_cell(pal::STRAW, mat::STRAW), 0.04f);
		add_mesh(d.bob, sm, toon, d);
	}
	M x;
	if (tier >= 2) {
		// A bullseye board hung on its front: "over here!"
		const Vector3 c(0, 0.95f, 0.3f);
		x.beam(c + Vector3(-0.12f, 0.28f, -0.1f), c + Vector3(0, 0.27f, 0), 0.015f, 0.015f, mat_cell(pal::ROPE, mat::FABRIC));
		x.beam(c + Vector3(0.12f, 0.28f, -0.1f), c + Vector3(0, 0.27f, 0), 0.015f, 0.015f, mat_cell(pal::ROPE, mat::FABRIC));
		const int ring[4] = { pal::LOLLY_WHITE, pal::WRAPPER_RED, pal::LOLLY_WHITE, pal::WRAPPER_RED };
		const float rr[4] = { 0.26f, 0.19f, 0.12f, 0.055f };
		for (int k = 0; k < 4; ++k) {
			tube(x, c + Vector3(0, 0, float(k) * 0.012f), Vector3(0, 0, 1), 0.03f, rr[k], 16, mat_cell(ring[k], mat::PAPER));
		}
		hoop(x, c + Vector3(0, 0, 0.01f), Vector3(0, 0, 1), 0.27f, 0.025f, 18, 4, mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::WOOD_DARK, tier >= 3 ? mat::METAL : mat::WOOD));
	}
	if (tier >= 3) {
		// Straw sheaves bundled round its foot (the burst to come) and a gold star on the board.
		for (int k = 0; k < 4; ++k) {
			const float a = float(k) * float(Math_PI) * 0.5f + float(Math_PI) * 0.25f;
			const Vector3 c(std::cos(a) * 0.36f, 0.0f, std::sin(a) * 0.36f);
			for (int j = 0; j < 5; ++j) {
				const float b = float(j) * float(Math_TAU) / 5.0f;
				tube(x, c + Vector3(std::cos(b) * 0.05f, 0, std::sin(b) * 0.05f), Vector3(std::cos(b) * 0.15f, 1, std::sin(b) * 0.15f), 0.5f, 0.03f, 4,
						mat_cell(j % 2 ? pal::GOLDEN_LEAF : pal::STRAW, mat::STRAW), 0.015f);
			}
			x.cylinder(c + Vector3(0, 0.2f, 0), 0.085f, 0.05f, 8, mat_cell(pal::WRAPPER_RED, mat::FABRIC));
		}
		star(x, Vector3(0, 0.95f, 0.36f), 0.07f, 0.02f, pal::GLOW_CANDY_GOLD);
	}
	if (!x.empty()) {
		add_mesh(d.bob, x, toon, d);
	}
	d.bar_y = 2.65f;
}

void build_boo(DefenseModel &d, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	M base;
	platform(base, tier, mat_cell(pal::WOOD_LIGHT, mat::PLANKS));
	// The blower that keeps the ghost up: a blue fan box with a grille, standing on the lawn at the front corner of the
	// deck (clear of the ghost's hem, as a yard inflatable's blower sits beside it), its hose curling up into the hem.
	const int blue = mat_cell(pal::METAL_BLUE, mat::METAL), chrome = mat_cell(pal::FOIL_SILVER, mat::METAL), hose = mat_cell(pal::CHARCOAL, mat::VINYL);
	base.set_transform(Transform3D(Basis(Vector3(0, 1, 0), 0.85f), Vector3()));
	base.set_ground_ao(true);
	base.rounded_box(Vector3(0, 0.2f, 1.02f), Vector3(0.27f, 0.2f, 0.19f), 0.05f, blue);
	base.set_ground_ao(false);
	base.rounded_box(Vector3(0, 0.41f, 1.02f), Vector3(0.1f, 0.025f, 0.05f), 0.02f, hose); // its carry handle
	hoop(base, Vector3(0, 0.2f, 1.21f), Vector3(0, 0, 1), 0.15f, 0.025f, 16, 4, chrome); // the grille, facing out
	for (int k = 0; k < 4; ++k) {
		const float a = float(k) * float(Math_TAU) / 4.0f + 0.4f;
		base.beam(Vector3(0, 0.2f, 1.22f), Vector3(std::cos(a) * 0.13f, 0.2f + std::sin(a) * 0.13f, 1.22f), 0.045f, 0.012f, chrome, Vector3(0, 0, 1));
	}
	base.blob(Vector3(0, 0.2f, 1.23f), Vector3(0.035f, 0.035f, 0.02f), chrome, 1); // the fan's hub
	base.rounded_box(Vector3(0.2f, 0.33f, 1.18f), Vector3(0.035f, 0.025f, 0.012f), 0.008f, pal::GLOW_MAGIC_TEAL); // its "on" lamp
	// The hose: out of the box's back, over the deck's rim and up under the hem.
	base.beam(Vector3(0, 0.26f, 0.84f), Vector3(0, 0.36f, 0.62f), 0.1f, 0.1f, hose);
	base.beam(Vector3(0, 0.36f, 0.62f), Vector3(0, 0.5f, 0.42f), 0.1f, 0.1f, hose);
	base.set_transform(Transform3D());
	// Three tether stakes with ropes up to the ghost.
	for (int k = 0; k < 3; ++k) {
		const float a = float(k) * float(Math_TAU) / 3.0f + float(Math_PI) * 0.5f;
		const Vector3 p(std::cos(a) * 0.68f, 0.16f, std::sin(a) * 0.68f);
		base.beam(p, p + Vector3(0, 0.22f, 0), 0.04f, 0.04f, mat_cell(pal::WOOD_DARK, mat::WOOD));
		base.beam(p + Vector3(0, 0.2f, 0), Vector3(std::cos(a) * 0.45f, 1.05f, std::sin(a) * 0.45f), 0.018f, 0.018f, mat_cell(pal::ROPE, mat::FABRIC));
		if (tier >= 2) {
			base.blob(p + Vector3(0, 0.24f, 0), Vector3(0.07f, 0.05f, 0.04f), mat_cell(pal::CANDY_VIOLET, mat::FABRIC), 1); // a bow on each tether
		}
	}
	if (tier >= 3) {
		// A brass megaphone on the blower (it reaches 8 m).
		base.set_transform(Transform3D(Basis(Vector3(0, 1, 0), 0.85f), Vector3()));
		tube(base, Vector3(0.16f, 0.42f, 1.0f), Vector3(0.35f, 0.55f, 0.75f), 0.36f, 0.04f, 10, mat_cell(pal::FOIL_GOLD, mat::METAL), 0.15f);
		base.set_transform(Transform3D());
	}
	add_mesh(d.root, base, toon, d);
	// The inflatable ghost (its own node: it swells on every BOO).
	const float h = tier >= 3 ? 2.3f : tier >= 2 ? 2.1f : 1.9f;
	d.bob = memnew(Node3D);
	d.bob->set_position(Vector3(0, 0.16f, 0));
	d.root->add_child(d.bob);
	if (Node3D *g = fit_asset(asset, "inflatable_ghost", Vector3(0.0f, h, 0.0f))) {
		d.bob->add_child(g);
		collect_meshes(g, d);
	} else {
		M gm;
		gm.blob(Vector3(0, h * 0.62f, 0), Vector3(0.6f, h * 0.38f, 0.5f), mat_cell(pal::GHOST_WHITE, mat::VINYL), 2);
		gm.cylinder(Vector3(0, 0, 0), 0.7f, h * 0.55f, 12, mat_cell(pal::GHOST_WHITE, mat::VINYL), 0.55f);
		add_mesh(d.bob, gm, toon, d);
	}
	if (tier >= 2) {
		// A little witch's hat on its head (tier 3: a gold band).
		M hat;
		const Vector3 top(0.05f, h - 0.12f, 0);
		hat.cylinder(top, 0.36f, 0.04f, 14, mat_cell(pal::WITCH_PURPLE, mat::FABRIC));
		tube(hat, top + Vector3(0, 0.03f, 0), Vector3(-0.15f, 1, 0), 0.5f, 0.2f, 12, mat_cell(pal::WITCH_PURPLE, mat::FABRIC), 0.02f);
		hat.cylinder(top + Vector3(0, 0.04f, 0), 0.205f, 0.07f, 12, mat_cell(tier >= 3 ? pal::FOIL_GOLD : pal::WITCH_GREEN, tier >= 3 ? mat::METAL : mat::FABRIC));
		add_mesh(d.bob, hat, toon, d);
	}
}

void build_lantern(DefenseModel &d, int tier, const Ref<Material> &toon) {
	const int black = mat_cell(pal::LAMP_BLACK, mat::METAL), cream = mat_cell(pal::HOUSE_CREAM, mat::WOOD);
	M base;
	// A brick footing, a turned porch post painted cream, a little cap, and an iron bracket with a curl.
	base.set_ground_ao(true);
	base.cylinder(Vector3(0, 0, 0), 0.66f, 0.22f, 12, mat_cell(pal::BRICK, mat::BRICK), 0.6f, mat_cell(pal::STONE_LIGHT, mat::STONE));
	base.set_ground_ao(false);
	base.rounded_box(Vector3(0, 0.36f, 0), Vector3(0.15f, 0.14f, 0.15f), 0.02f, cream);
	base.rounded_box(Vector3(0, 1.15f, 0), Vector3(0.08f, 0.66f, 0.08f), 0.02f, cream);
	for (float y : { 0.62f, 0.78f, 1.5f, 1.66f }) { // turned rings
		base.cylinder(Vector3(0, y, 0), 0.11f, 0.06f, 10, cream, 0.09f);
	}
	base.rounded_box(Vector3(0, 1.86f, 0), Vector3(0.13f, 0.05f, 0.13f), 0.015f, cream);
	base.cylinder(Vector3(0, 1.91f, 0), 0.13f, 0.14f, 4, mat_cell(pal::ROOF_PLUM, mat::SHINGLES), 0.01f);
	base.beam(Vector3(0, 1.75f, 0.06f), Vector3(0, 1.75f, 0.56f), 0.04f, 0.04f, black);
	base.beam(Vector3(0, 1.45f, 0.08f), Vector3(0, 1.73f, 0.4f), 0.03f, 0.03f, black);
	hoop(base, Vector3(0, 1.84f, 0.38f), Vector3(1, 0, 0), 0.07f, 0.015f, 12, 4, black);
	base.blob(Vector3(0.32f, 0.3f, 0.3f), Vector3(0.13f, 0.1f, 0.13f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1); // a pumpkin at its foot
	base.cylinder(Vector3(0.32f, 0.38f, 0.3f), 0.02f, 0.05f, 5, pal::STEM_GREEN);
	// A lantern hung from a hook.
	auto lamp = [&](M &m, const Vector3 &hook, float s) {
		m.beam(hook, hook - Vector3(0, 0.1f * s, 0), 0.015f, 0.015f, black);
		const Vector3 c = hook - Vector3(0, 0.3f * s, 0);
		m.cylinder(c + Vector3(0, 0.15f * s, 0), 0.15f * s, 0.1f * s, 4, black, 0.02f);
		m.rounded_box(c, Vector3(0.1f, 0.14f, 0.1f) * s, 0.01f, pal::GLOW_PORCH);
		for (float sx : { -1.0f, 1.0f }) {
			for (float sz : { -1.0f, 1.0f }) {
				m.beam(c + Vector3(sx * 0.105f, -0.15f, sz * 0.105f) * s, c + Vector3(sx * 0.105f, 0.15f, sz * 0.105f) * s, 0.025f * s, 0.025f * s, black);
			}
		}
		m.rounded_box(c - Vector3(0, 0.16f * s, 0), Vector3(0.12f, 0.025f, 0.12f) * s, 0.008f, black);
	};
	// More lanterns with the tiers: a second on the back (tier 2) and a third on the side (tier 3).
	if (tier >= 2) {
		base.beam(Vector3(0, 1.62f, -0.06f), Vector3(0, 1.62f, -0.46f), 0.035f, 0.035f, black);
		lamp(base, Vector3(0, 1.6f, -0.44f), 0.8f);
		for (int k = 0; k < 5; ++k) { // candy-corn bunting down to the footing
			const float t = float(k) / 4.0f;
			const Vector3 p = Vector3(0.1f, 1.7f, 0.12f).lerp(Vector3(0.58f, 0.36f, 0.12f), t) + Vector3(0, -std::sin(t * float(Math_PI)) * 0.1f, 0);
			base.prism_xy({ Vector2(p.x - 0.06f, p.y), Vector2(p.x + 0.06f, p.y), Vector2(p.x, p.y - 0.12f) }, p.z, 0.01f, k % 2 ? pal::CANDY_CORN_YELLOW : pal::PUMPKIN);
		}
		base.beam(Vector3(0.1f, 1.7f, 0.12f), Vector3(0.58f, 0.36f, 0.12f), 0.01f, 0.01f, mat_cell(pal::ROPE, mat::FABRIC));
	}
	if (tier >= 3) {
		base.beam(Vector3(0.06f, 1.4f, 0), Vector3(0.46f, 1.4f, 0), 0.035f, 0.035f, black);
		lamp(base, Vector3(0.44f, 1.38f, 0), 0.75f);
		base.blob(Vector3(0, 2.1f, 0), Vector3(0.06f, 0.06f, 0.06f), mat_cell(pal::FOIL_GOLD, mat::METAL), 1); // a gold finial
		for (int k = 0; k < 3; ++k) { // moths round the light
			const float a = float(k) * 2.2f;
			base.blob(Vector3(std::cos(a) * 0.3f, 1.45f + 0.08f * float(k), 0.56f + std::sin(a) * 0.25f), Vector3(0.035f, 0.012f, 0.025f), pal::CREAM, 0);
		}
	}
	add_mesh(d.root, base, toon, d);
	// The main lantern swings on its hook (its own node).
	d.spin = memnew(Node3D);
	d.spin->set_position(Vector3(0, 1.73f, 0.54f));
	d.root->add_child(d.spin);
	M l;
	lamp(l, Vector3(0, 0, 0), tier >= 3 ? 1.2f : 1.05f);
	l.blob(Vector3(0, -0.3f * (tier >= 3 ? 1.2f : 1.05f), 0), Vector3(0.045f, 0.07f, 0.045f), pal::GLOW_CANDLE, 0);
	add_mesh(d.spin, l, toon, d);
}
} // namespace

DefenseModel build_defense_model(DefenseKind k, int tier, const Ref<Material> &toon, const std::function<Node3D *(const String &)> &asset) {
	DefenseModel d;
	d.root = memnew(Node3D);
	d.root->set_name(defense_def(k).id);
	switch (k) {
		case DefenseKind::Blaster: build_blaster(d, tier, toon); break;
		case DefenseKind::SnapTrap: build_snap(d, tier, toon); break;
		case DefenseKind::Goop: build_goop(d, tier, toon, asset); break;
		case DefenseKind::Barricade: build_barricade(d, tier, toon, asset); break;
		case DefenseKind::Spark: build_spark(d, tier, toon); break;
		case DefenseKind::Mortar: build_mortar(d, tier, toon); break;
		case DefenseKind::Moonbeam: build_moonbeam(d, tier, toon); break;
		case DefenseKind::Taffy: build_taffy(d, tier, toon); break;
		case DefenseKind::Boing: build_boing(d, tier, toon, asset); break;
		case DefenseKind::Mine: build_mine(d, tier, toon); break;
		case DefenseKind::Decoy: build_decoy(d, tier, toon, asset); break;
		case DefenseKind::Boo: build_boo(d, tier, toon, asset); break;
		case DefenseKind::Lantern: build_lantern(d, tier, toon); break;
		default: break;
	}
	return d;
}

namespace {
Ref<Mesh> strip_mesh(const std::vector<Vector3> &loop, float w) {
	PackedVector3Array v, n;
	const int count = int(loop.size());
	for (int i = 0; i < count; ++i) {
		const Vector3 a = loop[i], b = loop[(i + 1) % count];
		const Vector3 oa = Vector3(a.x, 0, a.z).normalized() * (w * 0.5f), ob = Vector3(b.x, 0, b.z).normalized() * (w * 0.5f);
		const Vector3 a0 = a - oa, a1 = a + oa, b0 = b - ob, b1 = b + ob;
		for (const Vector3 &p : { a0, b0, b1, a0, b1, a1 }) {
			v.push_back(p);
			n.push_back(Vector3(0, 1, 0));
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = v;
	arrays[Mesh::ARRAY_NORMAL] = n;
	Ref<ArrayMesh> m;
	m.instantiate();
	m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return m;
}
} // namespace

Ref<Mesh> range_ring_mesh(float r, float w) {
	std::vector<Vector3> loop;
	const int seg = Math::clamp(int(r * 6.0f), 24, 96);
	for (int i = 0; i < seg; ++i) {
		const float a = float(i) * Math_TAU / float(seg);
		loop.push_back(Vector3(std::cos(a) * r, 0, std::sin(a) * r));
	}
	return strip_mesh(loop, w);
}

Ref<Mesh> range_square_mesh(float hx, float hz, float w) {
	// (corners pushed out along their diagonal: the strip's offset is radial)
	std::vector<Vector3> loop;
	const int per = 8;
	const Vector3 c[4] = { Vector3(-hx, 0, -hz), Vector3(hx, 0, -hz), Vector3(hx, 0, hz), Vector3(-hx, 0, hz) };
	for (int s = 0; s < 4; ++s) {
		for (int i = 0; i < per; ++i) {
			loop.push_back(c[s].lerp(c[(s + 1) % 4], float(i) / float(per)));
		}
	}
	return strip_mesh(loop, w);
}

} // namespace tot
