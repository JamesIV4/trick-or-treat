// Defend Town Hall, phase 6 (docs/design/defend-town-hall.md, sections 7, 9 and 10): the costume perks on the
// turrets, and the Town Hall bell. Another translation unit of FestivalGame next to festival_defend.cpp.
//
//   Perks   Each costume gives its helper one bonus (section 7). The ones that live on a turret are read from the
//           helper on its seat (DefendItem::crew) here: a Dragon's Blaster hits 25% harder; a Little Witch's Goop
//           Cauldron (its puddle's slow and burn), Spark Coil or Moonbeam is 25% stronger; a Pumpkin's turret
//           reaches 20% further (through defend_range). The rest live with the helpers
//           (festival_defend_helpers.cpp, helper.h): monsters ignore the Bedsheet Ghost and it is never spooked;
//           the Black Cat runs 20% faster and resets a sprung trap with no 2 s of work; the Skeleton carries 50%
//           more. The kid on a turret brings no perk.
//   The bell  A Hall-tab upgrade (200). A bell rope hangs on the porch by the door, from a pulley under the
//           portico's soffit, with a striped woollen grip; a little Greco-Roman bell-cote stands on the portico's
//           ridge behind the pediment's gilt finial (four Doric columns, an entablature and a pediment, a bronze
//           bell with a gilt sound-bow on a wooden headstock). The belfry's own bell and the tympanum's pumpkin
//           medallion are left as they are. Charged, the grip glows and X on it (section 10: urgent, third after a
//           sprung trap and a jammed turret, so it beats the tail spin even with monsters close) rings it:
//           every monster is stunned for 3 s, a boss slowed instead (Monster::siege_stun); the bell swings, the
//           rope jerks, hall_bell plays. Then it recharges over 90 s (the HUD's pip).

#include "play/festival_defend.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/festival_camera.h"
#include "play/vfx.h"

using namespace godot;

namespace tot {

namespace {
// The hall's measurements (gen/defend_map.cpp, build_hall), in the hall's own frame: x across the front, +z out
// of the door (north), y up from the ground. The wall's face, the deck, the colonnade's entablature, the
// portico's ridge (its gabled roof runs level from the pediment back to the wall).
constexpr float HALL_HZ = 5.0f, DECK_H = 0.6f, ENT_TOP = 6.17f;
constexpr float RIDGE_Y = 8.32f; // ENT_TOP + tan(20 deg) x 5 + 0.33
// The rope: beside the door, between its east lantern and the next window, 0.55 m out from the wall; 2.7 m
// from door_pos, so inside the door's 3 m no-build clearance and past the 2.2 m interact reach (at the door the
// door's prompt wins).
constexpr float ROPE_X = 2.6f, ROPE_Z = HALL_HZ + 0.55f;
constexpr float SOFFIT_Y = ENT_TOP - 0.06f; // the portico's underside (the pulley hangs from it)
// The bell-cote on the ridge: clear of the cornice and balustrade behind (z < 5.35) and of the pediment's gilt
// finial in front (z > 7.18).
constexpr float COTE_Z = 6.05f;
constexpr float SWING_TIME = 6.0f, PULL_TIME = 0.8f;

// Vertex-coloured looks for an additive glow (no lights): a soft star, bright in the middle, black at the tips.
Ref<ArrayMesh> glow_star(const Color &hot) {
	PackedVector3Array v;
	PackedColorArray c;
	const Vector3 axes[3][2] = { { Vector3(1, 0, 0), Vector3(0, 1, 0) }, { Vector3(0, 1, 0), Vector3(0, 0, 1) }, { Vector3(1, 0, 0), Vector3(0, 0, 1) } };
	for (const auto &ax : axes) {
		const Vector3 tips[4] = { ax[0], ax[1], -ax[0], -ax[1] };
		for (int k = 0; k < 4; ++k) {
			v.push_back(Vector3());
			c.push_back(hot);
			v.push_back(tips[k]);
			c.push_back(Color(0, 0, 0));
			v.push_back(tips[(k + 1) % 4]);
			c.push_back(Color(0, 0, 0));
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = v;
	arrays[Mesh::ARRAY_COLOR] = c;
	Ref<ArrayMesh> m;
	m.instantiate();
	m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return m;
}

MeshInstance3D *add_mesh(Node3D *parent, MeshBuilder &b, const Ref<Material> &toon, std::vector<MeshInstance3D *> &list) {
	MeshInstance3D *mi = memnew(MeshInstance3D);
	mi->set_mesh(b.build());
	mi->set_material_override(toon);
	mi->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
	mi->set_instance_shader_parameter("rim_strength", 0.12f);
	parent->add_child(mi);
	list.push_back(mi);
	return mi;
}
} // namespace

// ---------------------------------------------------------------- the perks on the turrets (section 7)
float FestivalGame::defend_crew_power(const DefendItem &it) const {
	if (!defend_) {
		return 1.0f;
	}
	const String who = defend_->crew_costume(it);
	if (who == "dragon_kid" && it.kind == DefenseKind::Blaster) {
		return PERK_DRAGON_DAMAGE;
	}
	if (who == "kid_witch" && (it.kind == DefenseKind::Goop || it.kind == DefenseKind::Spark || it.kind == DefenseKind::Moonbeam)) {
		return PERK_WITCH_POWER;
	}
	return 1.0f;
}

bool FestivalGame::defend_crew_pumpkin(const DefendItem &it) const {
	return defend_ && it.turret() && defend_->crew_costume(it) == "kid_pumpkin";
}

// ---------------------------------------------------------------- the Town Hall bell (section 9)
void FestivalGame::defend_buy_bell() {
	Defend &D = *defend_;
	D.bell = true;
	D.bell_t = DEFEND_BELL_RECHARGE; // (charged from the start)
	defend_make_bell();
	popup(D.rope + Vector3(0, 2.6f, 0), "The bell is up!", Color(1.0f, 0.85f, 0.45f), 1.3f, 1.6f);
	Array t;
	t.push_back(String("The Town Hall bell is up! Pull its rope by the door ({interact}) to stun every monster."));
	call_ui("toast", t);
	UtilityFunctions::print(vformat("DEFEND bell bought: the rope at (%.1f, %.1f, %.1f)", D.rope.x, D.rope.y, D.rope.z));
}

void FestivalGame::defend_make_bell() {
	Defend &D = *defend_;
	if (D.rope_node || !D.arena) {
		return;
	}
	const DefendLayout &L = D.layout;
	const Basis hb(Vector3(0, 1, 0), L.hall_yaw);
	const Vector3 o = L.hall_center;
	const Ref<Material> toon = gen_->get_toon_material();
	const int stone = mat_cell(pal::STONE_LIGHT, mat::STUCCO), marble = mat_cell(pal::BONE, mat::STUCCO), marble_lt = mat_cell(pal::IVORY, mat::STUCCO);
	const int shaft = mat_cell(pal::BONE, mat::STUCCO), iron = mat_cell(pal::IRON, mat::METAL), gold = mat_cell(pal::FOIL_GOLD, mat::METAL);
	const int bronze = mat_cell(pal::BURNT_AMBER, mat::METAL), wood = mat_cell(pal::WOOD_DARK, mat::WOOD), rope = mat_cell(pal::ROPE, mat::FABRIC);
	D.rope = o + hb.xform(Vector3(ROPE_X, DECK_H, ROPE_Z));

	// ---- the rope: a pulley under the soffit, the rope down through it, a striped woollen grip (the sally), a
	// gilt-capped tassel. The rope and grip are their own node (it jerks down when pulled).
	D.rope_node = memnew(Node3D);
	D.rope_node->set_name("BellRope");
	D.root->add_child(D.rope_node);
	D.rope_node->set_global_transform(Transform3D(hb, D.rope));
	{
		const float top = SOFFIT_Y - DECK_H; // (in the rope's frame: y up from the deck)
		MeshBuilder m;
		m.box(Vector3(0, top - 0.03f, 0), Vector3(0.05f, 0.04f, 0.2f), iron); // the strap under the soffit
		m.box(Vector3(0, top - 0.16f, 0), Vector3(0.055f, 0.1f, 0.11f), iron); // the block's cheeks
		m.set_transform(Transform3D(Basis(Vector3(0, 0, 1), float(Math_PI) * 0.5f), Vector3(0.0f, top - 0.2f, 0.0f)));
		m.cylinder(Vector3(0, -0.035f, 0), 0.13f, 0.07f, 14, gold); // the sheave (its axle across the block)
		m.cylinder(Vector3(0, -0.05f, 0), 0.035f, 0.1f, 6, iron);
		m.set_transform(Transform3D());
		add_mesh(D.rope_node, m, toon, D.bell_meshes);
	}
	D.rope_pull = memnew(Node3D);
	D.rope_node->add_child(D.rope_pull);
	{
		const float top = SOFFIT_Y - DECK_H - 0.12f + 0.55f; // (runs on up into the portico: it still reaches when pulled)
		MeshBuilder m;
		m.cylinder(Vector3(0.0f, 2.12f, 0.0f), 0.032f, top - 2.12f, 6, rope);
		// The sally: woollen bands, orange, cream and purple, fat in the middle, rounded off at both ends.
		const int bands[3] = { mat_cell(pal::BANNER_ORANGE, mat::FABRIC), mat_cell(pal::CANDY_CORN_WHITE, mat::FABRIC), mat_cell(pal::BANNER_PURPLE, mat::FABRIC) };
		const float y0 = 1.42f, y1 = 2.14f, n = 9.0f;
		for (int k = 0; k < int(n); ++k) {
			const float a = y0 + (y1 - y0) * float(k) / n, b = y0 + (y1 - y0) * float(k + 1) / n;
			const float mid = 1.0f - std::abs(((a + b) * 0.5f - (y0 + y1) * 0.5f) / ((y1 - y0) * 0.5f));
			m.cylinder(Vector3(0, a, 0), 0.068f + 0.022f * mid, b - a, 10, bands[k % 3]);
		}
		m.blob(Vector3(0, y1, 0), Vector3(0.07f, 0.045f, 0.07f), bands[0], 1);
		m.blob(Vector3(0, y0, 0), Vector3(0.07f, 0.045f, 0.07f), bands[0], 1);
		// The tail below it, a gilt cap and the tassel.
		m.cylinder(Vector3(0, 1.05f, 0), 0.03f, 0.37f, 6, rope);
		m.cylinder(Vector3(0, 0.98f, 0), 0.05f, 0.08f, 8, gold, 0.035f);
		m.cylinder(Vector3(0, 0.74f, 0), 0.085f, 0.24f, 10, mat_cell(pal::BANNER_ORANGE, mat::FABRIC), 0.045f);
		add_mesh(D.rope_pull, m, toon, D.bell_meshes);
		// The charged glow round the grip (additive, no light).
		Ref<StandardMaterial3D> g;
		g.instantiate();
		g->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
		g->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD);
		g->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		g->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		g->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
		D.rope_halo = memnew(MeshInstance3D);
		D.rope_halo->set_name("BellRopeGlow");
		D.rope_halo->set_mesh(glow_star(Color(0.55f, 0.42f, 0.16f)));
		D.rope_halo->set_material_override(g);
		D.rope_halo->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		D.rope_halo->set_position(Vector3(0, (y0 + y1) * 0.5f, 0));
		D.rope_halo->set_scale(Vector3(0.42f, 0.62f, 0.42f));
		D.rope_pull->add_child(D.rope_halo);
	}

	// ---- the bell-cote on the portico's ridge: a plinth saddling the ridge, four little Doric columns, a dark
	// back, an entablature, a pediment with a gilt finial, and the bell on a headstock under it.
	D.cote_node = memnew(Node3D);
	D.cote_node->set_name("BellCote");
	D.root->add_child(D.cote_node);
	D.cote_node->set_global_transform(Transform3D(hb, o + hb.xform(Vector3(0, 0, COTE_Z))));
	{
		const float W = 0.95f, Dp = 0.6f;
		MeshBuilder m;
		// (a tall plinth, its foot below the roof's slope: from the forecourt the bell clears the pediment's finial)
		const float top = RIDGE_Y + 0.6f;
		m.rounded_box(Vector3(0, (top + RIDGE_Y - 0.42f) * 0.5f, 0), Vector3(W, (top - RIDGE_Y + 0.42f) * 0.5f, Dp), 0.03f, stone, marble);
		m.rounded_box(Vector3(0, top - 0.24f, 0), Vector3(W + 0.03f, 0.04f, Dp + 0.03f), 0.02f, marble); // a string course
		m.rounded_box(Vector3(0, top - 0.05f, 0), Vector3(W + 0.06f, 0.05f, Dp + 0.06f), 0.02f, marble_lt);
		const float c0 = top, c1 = c0 + 1.24f;
		for (float sx : { -1.0f, 1.0f }) {
			for (float sz : { -1.0f, 1.0f }) {
				const Vector3 c(sx * 0.7f, 0, sz * 0.38f);
				m.cylinder(c + Vector3(0, c0, 0), 0.16f, 0.07f, 12, marble_lt, 0.14f);
				m.cylinder(c + Vector3(0, c0 + 0.07f, 0), 0.115f, c1 - c0 - 0.2f, 12, shaft, 0.095f);
				m.cylinder(c + Vector3(0, c1 - 0.13f, 0), 0.105f, 0.08f, 12, marble_lt, 0.15f);
				m.box(c + Vector3(0, c1 - 0.03f, 0), Vector3(0.16f, 0.03f, 0.16f), marble_lt);
			}
		}
		m.box(Vector3(0, (c0 + c1) * 0.5f, -0.44f), Vector3(0.58f, (c1 - c0) * 0.5f, 0.025f), pal::SHADOW_NAVY); // the dark back
		m.box(Vector3(0, c1 + 0.12f, 0), Vector3(0.86f, 0.12f, 0.5f), marble);
		for (float x = -0.72f; x <= 0.73f; x += 0.36f) {
			m.box(Vector3(x, c1 + 0.12f, 0.51f), Vector3(0.05f, 0.09f, 0.02f), mat_cell(pal::STONE, mat::STUCCO)); // triglyphs
		}
		m.rounded_box(Vector3(0, c1 + 0.29f, 0), Vector3(0.95f, 0.05f, 0.6f), 0.02f, marble_lt);
		m.set_transform(Transform3D(Basis(), Vector3(0, c1 + 0.34f, 0)));
		m.prism_xy({ Vector2(-0.95f, 0.0f), Vector2(0.95f, 0.0f), Vector2(0.0f, 0.38f) }, 0.0f, 1.2f, stone, marble);
		m.set_transform(Transform3D());
		m.blob(Vector3(0, c1 + 0.8f, 0.5f), Vector3(0.12f, 0.1f, 0.12f), gold, 1); // the finial and the corner acroteria
		m.cylinder(Vector3(0, c1 + 0.88f, 0.5f), 0.02f, 0.07f, 5, pal::STEM_GREEN);
		for (float sx : { -1.0f, 1.0f }) {
			m.blob(Vector3(sx * 0.92f, c1 + 0.41f, 0.55f), Vector3(0.08f, 0.07f, 0.08f), gold, 0);
		}
		// The headstock (front to back under the entablature) on iron straps.
		m.beam(Vector3(0, c1 - 0.04f, -0.42f), Vector3(0, c1 - 0.04f, 0.42f), 0.15f, 0.13f, wood);
		for (float z : { -0.3f, 0.3f }) {
			m.box(Vector3(0, c1 - 0.04f, z), Vector3(0.09f, 0.08f, 0.02f), iron);
		}
		add_mesh(D.cote_node, m, toon, D.bell_meshes);
		// The bell: hung from its pivot under the headstock (it swings side to side about z when rung).
		D.bell_node = memnew(Node3D);
		D.bell_node->set_name("Bell");
		D.bell_node->set_position(Vector3(0, c1 - 0.12f, 0));
		D.cote_node->add_child(D.bell_node);
		MeshBuilder b;
		b.blob(Vector3(0, -0.04f, 0), Vector3(0.11f, 0.08f, 0.11f), bronze, 1); // the crown
		b.blob(Vector3(0, -0.16f, 0), Vector3(0.26f, 0.12f, 0.26f), bronze, 1); // the shoulder
		b.cylinder(Vector3(0, -0.74f, 0), 0.46f, 0.6f, 16, bronze, 0.25f); // the waist
		b.cylinder(Vector3(0, -0.4f, 0), 0.355f, 0.05f, 16, gold, 0.34f); // a gilt band
		b.cylinder(Vector3(0, -0.8f, 0), 0.5f, 0.08f, 16, gold, 0.47f); // the sound-bow, gilt
		b.cylinder(Vector3(0, -0.806f, 0), 0.42f, 0.012f, 16, pal::SHADOW_NAVY); // the dark mouth
		b.cylinder(Vector3(0, -0.88f, 0), 0.022f, 0.1f, 6, iron); // the clapper's shank and its ball
		b.blob(Vector3(0, -0.9f, 0), Vector3(0.075f, 0.075f, 0.075f), iron, 1);
		add_mesh(D.bell_node, b, toon, D.bell_meshes);
	}
}

void FestivalGame::defend_clear_bell() {
	Defend &D = *defend_;
	for (Node3D *n : { D.rope_node, D.cote_node }) {
		if (n) {
			n->queue_free(); // (the pull, the halo and the bell are their children)
		}
	}
	D.rope_node = D.rope_pull = D.cote_node = D.bell_node = nullptr;
	D.rope_halo = nullptr;
	D.bell_meshes.clear();
	D.bell_swing = D.bell_pull = -1.0f;
	if (D.highlight == Defend::HL_BELL) {
		D.highlight = -1; // (the prompt is worked out again)
	}
}

void FestivalGame::defend_bell_step(float dt) {
	Defend &D = *defend_;
	if (!D.bell) {
		return;
	}
	if (!D.rope_node) {
		defend_make_bell();
		if (!D.rope_node) {
			return;
		}
	}
	const bool was = D.bell_ready();
	D.bell_t = Math::min(DEFEND_BELL_RECHARGE, D.bell_t + dt);
	if (!was && D.bell_ready()) {
		if (Vfx *v = Vfx::get()) {
			v->sparkles(D.rope + Vector3(0, 1.8f, 0), Color(1.0f, 0.85f, 0.45f), 12, 1.6f, 0.7f, 0.8f); // charged again
		}
		popup(D.rope + Vector3(0, 2.6f, 0), "Bell ready!", Color(1.0f, 0.85f, 0.45f), 1.0f, 1.2f);
	}
	// The swing (a damped side-to-side about the headstock) and the rope's tug (down at once, eased back).
	if (D.bell_swing >= 0.0f) {
		D.bell_swing += dt;
		const float s = D.bell_swing;
		// (0.2 rad at most: the lip, 0.5 m round and 0.8 m under the headstock, then just clears the columns' shafts)
		D.bell_node->set_rotation(Vector3(0, 0, 0.2f * std::sin(s * 5.2f) * std::exp(-s * 0.75f)));
		if (s > SWING_TIME) {
			D.bell_swing = -1.0f;
			D.bell_node->set_rotation(Vector3());
		}
	}
	if (D.bell_pull >= 0.0f) {
		D.bell_pull += dt;
		const float p = D.bell_pull;
		const float down = p < 0.12f ? p / 0.12f : Math::max(0.0f, 1.0f - (p - 0.12f) / (PULL_TIME - 0.12f));
		D.rope_pull->set_position(Vector3(0, -0.38f * down * down * (3.0f - 2.0f * down), 0));
		if (p > PULL_TIME) {
			D.bell_pull = -1.0f;
			D.rope_pull->set_position(Vector3());
		}
	}
	// The glow: charged, the grip breathes a warm light and the rope and bell carry a soft gold rim; highlighted
	// (X would ring it), the full outline glow.
	const float now = float(Time::get_singleton()->get_ticks_msec()) * 0.001f;
	const bool ready = D.bell_ready();
	const bool hl = D.highlight == Defend::HL_BELL;
	D.rope_halo->set_visible(ready);
	if (ready) {
		const float k = 0.75f + 0.25f * std::sin(now * 3.2f) + (hl ? 0.35f : 0.0f);
		D.rope_halo->set_scale(Vector3(0.42f, 0.62f, 0.42f) * (0.9f + 0.12f * std::sin(now * 3.2f)));
		if (Ref<StandardMaterial3D> g = D.rope_halo->get_material_override(); g.is_valid()) {
			g->set_albedo(Color(k, k, k));
		}
	}
	const float rim = hl ? 0.55f : ready ? 0.26f + 0.06f * std::sin(now * 3.2f) : 0.12f;
	for (MeshInstance3D *mi : D.bell_meshes) {
		mi->set_instance_shader_parameter("rim_strength", mi->get_parent() == D.cote_node ? 0.12f : rim); // (the cote's stone is not the thing to press)
	}
}

bool FestivalGame::defend_ring_bell() {
	Defend &D = *defend_;
	if (!D.bell_ready() || D.results || D.phase == Defend::LOST || D.phase == Defend::WON) {
		return false; // (not over the loss's party, the sunrise's results or any results screen)
	}
	D.bell_t = 0.0f;
	D.bell_rings++;
	D.bell_swing = 0.0f;
	D.bell_pull = 0.0f;
	D.bell_stunned = D.bell_slowed = 0;
	Vfx *v = Vfx::get();
	int shown = 0;
	for (Monster *m : D.alive) {
		if (!m->target_alive()) {
			continue;
		}
		m->siege_stun(DEFEND_BELL_STUN); // (a boss: slowed to half for as long instead)
		(m->is_boss() ? D.bell_slowed : D.bell_stunned)++;
		if (v && shown++ < 24) {
			v->sparkles(m->target_point() + Vector3(0, 0.6f * m->scale(), 0), Color(1.0f, 0.9f, 0.55f), 8, 1.8f, 0.7f, 0.6f);
		}
	}
	const Vector3 bell_at = D.bell_node ? D.bell_node->get_global_position() : D.hall + Vector3(0, 9.0f, 0);
	defend_sfx("hall_bell");
	camera_->shake(0.3f);
	if (v) {
		v->ring(D.hall + Vector3(0, 0.3f, 0), Color(1.0f, 0.85f, 0.45f), 40.0f, 1.2f); // the peal rolls out over the fields
		v->ring(bell_at, Color(1.0f, 0.9f, 0.6f), 3.0f, 0.5f);
		v->sparkles(bell_at, Color(1.0f, 0.85f, 0.45f), 24, 3.0f, 1.0f, 0.8f);
	}
	popup(bell_at + Vector3(0, 1.4f, 0), "DONG!", Color(1.0f, 0.88f, 0.5f), 1.6f, 1.8f);
	UtilityFunctions::print(vformat("DEFEND bell rung (%d): %d monsters stunned for %.0f s, %d bosses slowed; recharges in %.0f s", D.bell_rings, D.bell_stunned, DEFEND_BELL_STUN,
			D.bell_slowed, DEFEND_BELL_RECHARGE));
	defend_hud(true);
	return true;
}

// The HUD's pip (hud.gd _defend_bell): bell -1 when not bought, else its charge 0..1; the seconds left.
void FestivalGame::defend_bell_hud(Dictionary &d) {
	const Defend &D = *defend_;
	d["bell"] = D.bell ? D.bell_t / DEFEND_BELL_RECHARGE : -1.0f;
	d["bell_left"] = D.bell ? DEFEND_BELL_RECHARGE - D.bell_t : 0.0f;
}

} // namespace tot
