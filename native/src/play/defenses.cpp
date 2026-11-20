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
