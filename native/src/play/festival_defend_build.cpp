// Defend Town Hall, phase 3 (docs/design/defend-town-hall.md, sections 5, 6, 8 and 10): the build loop. Another
// translation unit of FestivalGame next to festival_defend.cpp.
//
//   - The hall menu on the shop screen (Defenses, Helpers, Hall, Hero) and the night's own wallet.
//   - The kit (3 items, 5 with a hall upgrade), build mode (hold LT or press B), the ghost with its range ring,
//     rotation, path snap and section 6's forgiving checks (zone, slope, overlap with a slide, the route check).
//   - The first four defenses in the field: the Jack-o'-Blaster and the Goop Cauldron (turrets with a cheap,
//     light-free shot), the Snap Trap (click, slam, sprung until reset) and the Hay Barricade (hit points,
//     chewed through, a cost in the flow field). Solid bases are walls on the walk grid.
//   - Trap resets, the radial menu (Upgrade, Move, Sell, Man) and manning a turret on the car's seat.
// The build zone, the footpaths, the porch and the map's solid cores come from the crescent map's layout
// (gen/defend_map.h: defend_in_build_zone, defend_path_dir); the route check floods the flow field's own goal.

#include "play/festival_defend.h"
#include "core/fonts.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/anim_kit.h"
#include "play/combat.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/vfx.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
constexpr float PAD = 0.45f; // a monster's radius on the walk grid
constexpr float BARRICADE_COST = 6.0f; // flow-field cost per barricade cell (cells): chewing through beats a long way round
constexpr float SHOT_SPEED = 18.0f;
constexpr float RADIAL_HOLD = 0.35f;
const char *TABS[5] = { "Defenses", "Helpers", "Hall", "Hero", "Costumes" }; // (Costumes appended: the other tabs keep their numbers)
constexpr int TAB_COUNT = 5;

struct HeroDef {
	const char *id, *name, *desc;
	int max;
	int cost[3];
};
// Section 8: the main game's upgrade effects at this mode's prices.
const HeroDef HERO[] = {
	{ "fire", "Hotter Flames", "Fireballs hit harder.", 3, { 100, 250, 500 } },
	{ "quick", "Quick Breath", "Breathe fire more often.", 2, { 120, 300, 0 } },
	{ "blast", "Bigger Blast", "The ground-pound fire ring reaches further and burns hotter.", 2, { 150, 350, 0 } },
	{ "magnet", "Candy Magnet", "Candy flies to you from further away.", 1, { 120, 0, 0 } },
	{ "triple", "Triple Flame", "Three fireballs in a fan.", 1, { 800, 0, 0 } },
};
const int REINFORCE[3] = { 150, 300, 500 };
const int BUNK[2] = { 150, 350 }; // section 8: Bunk Beds (room 2, then 4, then 6)
const int CARRY[3] = { 100, 220, 400 }; // section 7: the carry cap (20, then 35 / 50 / 80)

float flat_dist(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

Ref<StandardMaterial3D> tint(const Color &c, bool on_top = false) {
	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	m->set_albedo(c);
	m->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	if (on_top) {
		m->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
		m->set_billboard_mode(BaseMaterial3D::BILLBOARD_ENABLED);
	}
	return m;
}

Label3D *make_label(Node3D *parent, int size, const Color &c) {
	Label3D *l = memnew(Label3D);
	l->set_font(display_font());
	l->set_billboard_mode(BaseMaterial3D::BILLBOARD_ENABLED);
	l->set_font_size(size);
	l->set_outline_size(16);
	l->set_pixel_size(0.004f);
	l->set_modulate(c);
	l->set_outline_modulate(Color(0.15f, 0.05f, 0.25f));
	l->set_draw_flag(Label3D::FLAG_DISABLE_DEPTH_TEST, true);
	l->set_visible(false);
	parent->add_child(l);
	return l;
}

String settings_prompts(Node *from, const String &text) {
	Node *s = from->get_node_or_null(NodePath("/root/Settings"));
	return s && s->has_method("prompts") ? String(s->call("prompts", text)) : text;
}

bool ground_monster(const Monster *m) {
	return !m->role().ignores_traps; // (section 5: flyers and Ghosts ignore every trap, and goop)
}
// A barricade's health bar (shown while hurt): a dark track and a fill, both facing the camera.
void make_bar(DefendItem &it) {
	it.bar = memnew(Node3D);
	it.bar->set_position(Vector3(0, it.model.bar_y > 0.0f ? it.model.bar_y : BARRICADE_H + 0.55f, 0));
	it.bar->set_visible(false);
	it.model.root->add_child(it.bar);
	for (int layer = 0; layer < 2; ++layer) {
		Ref<QuadMesh> q;
		q.instantiate();
		q->set_size(layer == 0 ? Vector2(1.3f, 0.16f) : Vector2(1.22f, 0.1f));
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(q);
		Ref<StandardMaterial3D> m = tint(layer == 0 ? Color(0.12f, 0.06f, 0.18f, 0.85f) : Color(0.45f, 1.0f, 0.7f), true);
		m->set_render_priority(layer);
		mi->set_material_override(m);
		mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		it.bar->add_child(mi);
		if (layer == 1) {
			it.bar_fill = mi;
		}
	}
}
} // namespace

// ---------------------------------------------------------------- small hooks
void FestivalGame::defend_picked(int candy) {
	if (defend_) {
		defend_->picked += candy;
	}
}

bool FestivalGame::defend_manning() const {
	return defend_ && defend_->manning >= 0;
}

void FestivalGame::defend_forget(Monster *m) {
	Defend &D = *defend_;
	if (D.aim_monster == m) {
		D.aim_monster = nullptr;
	}
	for (DefendItem &it : D.items) {
		if (it.target == m) {
			it.target = nullptr;
		}
	}
	for (DefendShot &s : D.shots) {
		if (s.target == m) {
			s.target = nullptr;
		}
	}
	D.thorns.erase(std::remove_if(D.thorns.begin(), D.thorns.end(), [m](const std::pair<Monster *, float> &t) { return t.first == m; }), D.thorns.end());
	for (DefendItem &it : D.items) { // (phase 5)
		if (it.beam_of == m) {
			it.beam_of = nullptr;
		}
		it.seen.erase(std::remove(it.seen.begin(), it.seen.end(), m), it.seen.end());
	}
	D.flung.erase(std::remove_if(D.flung.begin(), D.flung.end(), [m](const DefendFlung &f) { return f.m == m; }), D.flung.end());
}

void FestivalGame::defend_set_glow(DefendItem &it, bool on) {
	for (MeshInstance3D *mi : it.model.meshes) {
		mi->set_instance_shader_parameter("rim_strength", on ? 0.55f : 0.12f);
	}
}

// The walkable height at (x, z) near y: a ray down through the structures (sidewalks, kerbs) and the ground.
float FestivalGame::defend_surface(float x, float z, float y) {
	const float g = streamer_->ground(x, z);
	if (defend_ && defend_->arena) {
		// The porch: its deck and two treads are layer-1 solids the ray below does not see; the layout knows their
		// heights (the deck porch_height up, each tread a third of it lower).
		const DefendLayout &L = defend_->layout;
		const Vector2 q(x, z);
		const float tread = (L.steps_rect.size.x - L.porch_rect.size.x) * 0.5f;
		if (L.porch_rect.has_point(q)) {
			return L.hall_center.y + L.porch_height;
		}
		if (L.steps_rect.has_point(q)) {
			return L.hall_center.y + L.porch_height * (2.0f / 3.0f);
		}
		if (L.steps_rect.grow(tread).has_point(q)) {
			return L.hall_center.y + L.porch_height * (1.0f / 3.0f);
		}
	}
	const Ref<World3D> w3 = get_world_3d();
	if (PhysicsDirectSpaceState3D *space = w3.is_valid() ? w3->get_direct_space_state() : nullptr) {
		Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(Vector3(x, Math::max(y, g) + 1.2f, z), Vector3(x, Math::min(y, g) - 1.0f, z), 4 | 8);
		const Dictionary hit = space->intersect_ray(q);
		if (!hit.is_empty()) {
			return float(Vector3(hit["position"]).y);
		}
	}
	return g;
}

Node3D *FestivalGame::defend_preview(int kind, int tier) {
	DefenseModel m = build_defense_model(DefenseKind(kind), tier, gen_->get_toon_material(), [this](const String &id) { return gen_->instantiate_asset(id); });
	if (!m.root) {
		return nullptr;
	}
	if (!defense_def(DefenseKind(kind)).solid) {
		m.root->set_scale(Vector3(0.62f, 0.62f, 0.62f)); // (the 3 m pieces fit the stage like the turrets)
	}
	return m.root;
}

// ---------------------------------------------------------------- the hall menu (sections 6 and 8)
void FestivalGame::defend_open_menu() {
	Defend &D = *defend_;
	if (D.build) {
		defend_build_enter(false);
	}
	Array items, previews, helper_kids;
	Dictionary helper_info;
	bool helpers_tab = false, costumes_tab = false;
	float stage = 0.0f;
	auto item = [&](const String &id, const String &name, const String &status, const String &desc, bool enabled, Node3D *preview) {
		Dictionary d;
		d["id"] = id;
		d["name"] = name;
		d["status"] = status;
		d["desc"] = desc;
		d["enabled"] = enabled;
		items.push_back(d);
		if (preview) {
			set_instance_param_recursive(preview, "keep_visible", 1.0f);
		}
		previews.push_back(preview);
	};
	const bool kit_full = int(D.kit.size()) >= D.kit_cap;
	switch (D.menu_tab) {
		case 0:
			stage = 4.6f;
			for (int k : [] {
					 std::vector<int> order; // (by the wave each unlocks at)
					 for (int i = 0; i < DEFENSE_KINDS; ++i) {
						 order.push_back(i);
					 }
					 std::stable_sort(order.begin(), order.end(), [](int a, int b) { return defense_def(DefenseKind(a)).unlock < defense_def(DefenseKind(b)).unlock; });
					 return order;
				 }()) {
				const DefenseDef &def = defense_def(DefenseKind(k));
				const bool locked = D.wave < def.unlock;
				String desc = def.blurb;
				if (!locked && kit_full) {
					desc = vformat("Your kit is full (%d/%d): place something first.", int(D.kit.size()), D.kit_cap);
				}
				item(vformat("def:%d", k), def.name, locked ? vformat("Unlocks at wave %d", def.unlock) : vformat("%d candy", def.cost), desc,
						!locked && !kit_full && wallet_ >= def.cost, defend_preview(k, 1));
			}
			break;
		case 1:
			// The Helpers panel (festival_defend_helpers.cpp): the six kids on the stage, to hire.
			helpers_tab = true;
			defend_helpers_data(helper_kids, previews, helper_info);
			break;
		case 4:
			// The Costumes panel (festival_defend_helpers.cpp): the kid's own costumes, the same stage and tiles.
			costumes_tab = true;
			defend_costumes_data(helper_kids, previews, helper_info);
			break;
		case 2: {
			const int missing = int(std::ceil(D.hall_max - D.hall_hp));
			const int repair = (missing + 1) / 2; // 1 candy per 2 HP
			const bool setup = D.phase == Defend::SETUP;
			item("hall:repair", "Repair the Hall", missing <= 0 ? String("(whole)") : vformat("%d candy", repair),
					setup ? vformat("1 candy per 2 HP. The hall is at %d / %d.", int(std::ceil(D.hall_hp)), int(D.hall_max)) : String("Between waves only."), setup && missing > 0 && wallet_ > 0,
					nullptr);
			const bool maxed = D.reinforce >= 3;
			item("hall:reinforce", "Reinforce the Hall", maxed ? vformat("Lv %d/3   (done)", D.reinforce) : vformat("Lv %d/3   %d candy", D.reinforce, REINFORCE[D.reinforce]),
					"+100 hit points for the Town Hall.", !maxed && wallet_ >= REINFORCE[Math::min(D.reinforce, 2)], nullptr);
			const bool big = D.kit_cap >= DEFEND_KIT_BIG;
			item("hall:kit", "Bigger Kit", big ? String("(done)") : vformat("%d candy", DEFEND_KIT_COST), "Carry 5 defenses out at once instead of 3.", !big && wallet_ >= DEFEND_KIT_COST, nullptr);
			// Section 8: Bunk Beds (room for 2, then 4 and 6 helpers), and the carry cap for every collector (section 7).
			const bool bunks = D.bunk >= 2;
			item("hall:bunk", "Bunk Beds", bunks ? vformat("Lv %d/2   (done)", D.bunk) : vformat("Lv %d/2   %d candy", D.bunk, BUNK[D.bunk]),
					vformat("Room for %d helpers (now %d).", helper_room(D.bunk + 1), D.room()), !bunks && wallet_ >= BUNK[Math::min(D.bunk, 1)], nullptr);
			const bool carry = D.carry_level >= 3;
			item("hall:carry", "Bigger Buckets", carry ? vformat("Lv %d/3   (done)", D.carry_level) : vformat("Lv %d/3   %d candy", D.carry_level, CARRY[D.carry_level]),
					carry ? vformat("Collectors carry %d candy.", D.carry_cap()) : vformat("Collectors carry %d candy (now %d).", helper_carry_cap(D.carry_level + 1), D.carry_cap()),
					!carry && wallet_ >= CARRY[Math::min(D.carry_level, 2)], nullptr);
			// Section 9: the Town Hall bell (phase 6, festival_defend_perks.cpp).
			item("hall:bell", "Town Hall Bell", D.bell ? String("(done)") : vformat("%d candy", DEFEND_BELL_PRICE),
					D.bell ? String("Pull the rope by the door to stun every monster for 3 s. Bosses are slowed.")
						   : String("A bell rope by the door: every monster stunned for 3 s, bosses slowed. Recharges in 90 s."),
					!D.bell && wallet_ >= DEFEND_BELL_PRICE, nullptr);
			break;
		}
		default:
			for (const HeroDef &h : HERO) {
				const int lvl = *up_.level(h.id);
				const bool done = lvl >= h.max;
				const String steps = h.max > 1 ? vformat("Lv %d/%d   ", lvl, h.max) : String();
				item(vformat("hero:%s", h.id), h.name, done ? steps + String("(done)") : steps + vformat("%d candy", h.cost[lvl]), h.desc, !done && wallet_ >= h.cost[lvl], nullptr);
			}
			break;
	}
	Array tabs;
	for (const char *t : TABS) {
		tabs.push_back(String(t));
	}
	Array a;
	a.push_back(items);
	a.push_back(wallet_);
	a.push_back(D.menu_tab);
	a.push_back(tabs);
	a.push_back(previews);
	a.push_back(stage);
	a.push_back(shop_focus_);
	a.push_back(String("Town Hall"));
	Dictionary helpers;
	if (helpers_tab || costumes_tab) {
		helpers["kids"] = helper_kids;
		helpers["info"] = helper_info;
	}
	a.push_back(helpers);
	call_ui("open_shop", a);
	D.helpers_panel = helpers_tab;
	if (!D.menu) {
		call_audio("play_menu");
	}
	menu_open_ = true;
	D.menu = true;
	player_->set_input_enabled(false);
}

void FestivalGame::defend_menu_tab(int dir) {
	Defend &D = *defend_;
	D.menu_tab = (D.menu_tab + dir + TAB_COUNT) % TAB_COUNT;
	shop_focus_ = String();
	defend_open_menu();
}

void FestivalGame::defend_menu_closed() {
	if (defend_) {
		defend_->menu = false;
		defend_->helpers_panel = false;
	}
}

void FestivalGame::defend_purchase(const String &id) {
	Defend &D = *defend_;
	shop_focus_ = id;
	auto paid = [&](int cost) {
		D.pay(cost); // (the night's wallet: Defend::pay, as every helper price is)
		D.spent_total += cost;
		call_audio("play_purchase");
	};
	if (id.begins_with("def:")) {
		const int k = id.substr(4).to_int();
		if (k < 0 || k >= DEFENSE_KINDS) {
			call_audio("play_denied");
			return;
		}
		const DefenseDef &def = defense_def(DefenseKind(k));
		if (D.wave < def.unlock || int(D.kit.size()) >= D.kit_cap || wallet_ < def.cost) {
			call_audio("play_denied");
			return;
		}
		paid(def.cost);
		DefendKitItem ki;
		ki.kind = DefenseKind(k);
		ki.tier = 1;
		ki.spent = def.cost;
		ki.bought_setup = D.phase == Defend::SETUP ? D.setup_id : -1;
		D.kit.push_back(ki);
		D.kit_sel = int(D.kit.size()) - 1;
		Array t;
		t.push_back(vformat("%s is in your kit (%d/%d). Hold {build_mode} to place it.", def.name, int(D.kit.size()), D.kit_cap));
		call_ui("toast", t);
	} else if (id == "hall:repair") {
		const int missing = int(std::ceil(D.hall_max - D.hall_hp));
		if (D.phase != Defend::SETUP || missing <= 0 || wallet_ <= 0) {
			call_audio("play_denied");
			return;
		}
		const int pay = Math::min((missing + 1) / 2, wallet_);
		paid(pay);
		D.hall_hp = Math::min(D.hall_max, D.hall_hp + float(pay * 2));
	} else if (id == "hall:reinforce") {
		if (D.reinforce >= 3 || wallet_ < REINFORCE[D.reinforce]) {
			call_audio("play_denied");
			return;
		}
		paid(REINFORCE[D.reinforce]);
		D.reinforce++;
		D.hall_max += 100.0f;
		D.hall_hp += 100.0f;
	} else if (id == "hall:kit") {
		if (D.kit_cap >= DEFEND_KIT_BIG || wallet_ < DEFEND_KIT_COST) {
			call_audio("play_denied");
			return;
		}
		paid(DEFEND_KIT_COST);
		D.kit_cap = DEFEND_KIT_BIG;
	} else if (id == "hall:bunk") {
		if (D.bunk >= 2 || wallet_ < BUNK[D.bunk]) {
			call_audio("play_denied");
			return;
		}
		paid(BUNK[D.bunk]);
		D.bunk++;
	} else if (id == "hall:carry") {
		if (D.carry_level >= 3 || wallet_ < CARRY[D.carry_level]) {
			call_audio("play_denied");
			return;
		}
		paid(CARRY[D.carry_level]);
		D.carry_level++;
		defend_roster(true);
	} else if (id == "hall:bell") {
		if (D.bell || wallet_ < DEFEND_BELL_PRICE) {
			call_audio("play_denied");
			return;
		}
		paid(DEFEND_BELL_PRICE);
		defend_buy_bell();
	} else if (id.begins_with("hero:")) {
		const String h_id = id.substr(5);
		for (const HeroDef &h : HERO) {
			if (h_id != String(h.id)) {
				continue;
			}
			int *lvl = up_.level(h_id);
			if (!lvl || *lvl >= h.max || wallet_ < h.cost[*lvl]) {
				call_audio("play_denied");
				return;
			}
			paid(h.cost[*lvl]);
			*lvl += 1;
			static const float cd[3] = { 0.45f, 0.32f, 0.22f }; // (on_purchase's Quick Breath cooldowns)
			player_->set_fire_cooldown(cd[Math::clamp(up_.quick, 0, 2)]);
		}
	} else {
		call_audio("play_denied");
		return;
	}
	defend_hud(true);
	defend_open_menu(); // refresh
}

// ---------------------------------------------------------------- placement (section 6)
bool FestivalGame::defend_validate(int kind_i, const Vector3 &want, float yaw, bool route, Vector3 &at, String &why, bool &slid) {
	Defend &D = *defend_;
	const DefenseKind kind = DefenseKind(kind_i);
	const bool solid = defense_def(kind).solid;
	at = want;
	slid = false;
	why = String();
	if (int(D.items.size()) >= DEFEND_MAX_PLACED) {
		why = vformat("%d is the most", DEFEND_MAX_PLACED);
		return false;
	}
	std::vector<Footprint> placed;
	for (const DefendItem &it : D.items) {
		if (!it.dead) {
			placed.push_back({ Vector2(it.pos.x, it.pos.z), it.solid() });
		}
	}
	const DefendLayout &L = D.layout;
	// The map's solid cores (section 6): the hall's body, the hedges and their piers, the columns, and the door's
	// and the flag's clearance. A turret's or device's 0.5 m core may not touch one; a trap or a barricade has no
	// core, so only its centre has to keep off them (it may hang over a hedge or a path edge).
	auto clearance_hit = [&](const Vector2 &c, float r) {
		return c.distance_to(Vector2(L.door_pos.x, L.door_pos.z)) < L.clearance + r || c.distance_to(Vector2(L.flag_pos.x, L.flag_pos.z)) < L.clearance + r;
	};
	auto map_core_hit = [&](const Vector2 &c, float r) {
		DefendBox body;
		body.c = Vector2(L.hall_center.x, L.hall_center.z);
		body.half = L.hall_half_extents;
		body.yaw = L.hall_yaw;
		if (body.contains(c, r + 0.05f)) {
			return true;
		}
		for (const DefendBox &h : L.hedges) {
			if (h.contains(c, r)) {
				return true;
			}
		}
		for (const Vector3 &col : L.columns) {
			if (c.distance_to(Vector2(col.x, col.z)) < L.column_radius + r) {
				return true;
			}
		}
		return false;
	};
	// The porch (section 2): turrets and devices stand on its deck, wholly on it (never on the treads); traps and
	// barricades stay on the ground.
	const Rect2 deck = L.porch_rect.grow(-DEFENSE_BASE_R);
	auto steps_ok = [&](const Vector2 &c) {
		if (!solid) {
			return !L.steps_rect.has_point(c);
		}
		const Vector2 sc = L.steps_rect.get_center(), sh = L.steps_rect.size * 0.5f;
		const float off = Vector2(Math::max(0.0f, std::abs(c.x - sc.x) - sh.x), Math::max(0.0f, std::abs(c.y - sc.y) - sh.y)).length();
		return off >= DEFENSE_BASE_R || deck.has_point(c);
	};
	// The zone: inside the crescent's inner curb (a solid core all round), off the map's solid cores, the porch rule.
	auto zone_ok = [&](const Vector2 &c) {
		if (!defend_in_build_zone(L, c)) {
			return false;
		}
		if (solid) {
			for (int k = 0; k < 8; ++k) {
				const float a = float(k) * Math_TAU / 8.0f;
				if (!defend_in_polygon(L.build_zone, c + Vector2(std::cos(a), std::sin(a)) * DEFENSE_CORE_R)) {
					return false;
				}
			}
			if (map_core_hit(c, DEFENSE_CORE_R) || clearance_hit(c, DEFENSE_CORE_R)) {
				return false;
			}
		}
		return steps_ok(c);
	};
	// Ground no steeper than 10 degrees across the footprint.
	const Basis rot(Vector3(0, 1, 0), yaw);
	const Vector3 ex = rot.xform(Vector3(solid ? DEFENSE_BASE_R : (kind == DefenseKind::Barricade ? BARRICADE_HALF_X : TRAP_HALF - 0.1f), 0, 0));
	const Vector3 ez = rot.xform(Vector3(0, 0, solid ? DEFENSE_BASE_R : (kind == DefenseKind::Barricade ? BARRICADE_HALF_Z : TRAP_HALF - 0.1f)));
	const float max_slope = std::tan(Math::deg_to_rad(DEFEND_SLOPE_MAX));
	auto level_ok = [&](const Vector2 &c) {
		const Vector3 p(c.x, 0, c.y);
		for (const Vector3 &e : { ex, ez }) {
			const Vector3 a = p + e, b = p - e;
			const float rise = std::abs(streamer_->ground(a.x, a.z) - streamer_->ground(b.x, b.z));
			if (rise > max_slope * 2.0f * e.length()) {
				return false;
			}
		}
		return true;
	};
	auto spot_ok = [&](const Vector2 &c) { return zone_ok(c) && !footprint_overlaps(placed, c, solid) && level_ok(c); };
	const Vector2 w(want.x, want.z);
	for (const Footprint &f : placed) {
		if (f.c.distance_to(w) < DEFENSE_MIN_GAP * 0.5f) {
			why = "Overlaps"; // right on top of another: not a nudge
			return false;
		}
	}
	Vector2 got;
	if (!footprint_slide(w, spot_ok, got)) {
		// (the reason for the spot itself, the likeliest first)
		if (clearance_hit(w, solid ? DEFENSE_CORE_R : 0.0f)) {
			why = "Keep the door clear";
		} else if (!defend_in_polygon(L.build_zone, w)) {
			why = "Outside the town grounds";
		} else if (!steps_ok(w)) {
			why = solid ? "Not on the steps" : "Not on the porch";
		} else if (!zone_ok(w) || footprint_overlaps(placed, w, solid)) {
			why = "Overlaps"; // (the hall, a hedge, a column, or another defense)
		} else {
			why = "Too steep";
		}
		return false;
	}
	slid = got.distance_squared_to(w) > 1e-6f;
	// On the deck: its height from the layout; elsewhere the walkable surface under it.
	const bool on_deck = solid && deck.has_point(got);
	at = Vector3(got.x, on_deck ? L.hall_center.y + L.porch_height : defend_surface(got.x, got.y, want.y), got.y);
	if (route && solid && !D.nav.empty()) {
		std::vector<int> cells;
		D.nav.disc_cells(at, DEFENSE_BASE_R + PAD, cells);
		if (!D.routes_ok(cells)) {
			why = "Blocks every path";
			return false;
		}
	}
	return true;
}

bool FestivalGame::Defend::on_deck(const Vector3 &at) const {
	return layout.porch_rect.grow(-DEFENSE_BASE_R + 0.01f).has_point(Vector2(at.x, at.z));
}

float defend_range(DefenseKind kind, int tier, bool porch, bool pumpkin) {
	// (every turret's; 0 for the rest. Section 7: a Pumpkin helper on its seat reaches 20% further.)
	return turret_base_range(kind, tier) * (porch ? DEFEND_PORCH_RANGE : 1.0f) * (pumpkin ? PERK_PUMPKIN_RANGE : 1.0f);
}

// The solid bases as walls, the barricades as an extra cost, and the flow field again (on every place and
// removal; the map's footpath cost, flow_cost, is kept as it is).
void FestivalGame::defend_rebuild_nav() {
	Defend &D = *defend_;
	if (D.nav.empty()) {
		return;
	}
	const uint64_t t0 = Time::get_singleton()->get_ticks_usec();
	D.nav.clear_overlay();
	D.flow_extra.assign(size_t(D.nav.cell_count()), 0.0f);
	for (const DefendItem &it : D.items) {
		if (it.dead) {
			continue;
		}
		if (it.solid()) {
			D.nav.block_disc(it.pos, DEFENSE_BASE_R + PAD);
		} else if (it.kind == DefenseKind::Barricade) {
			const Basis inv = Basis(Vector3(0, 1, 0), it.yaw).inverse();
			const float reach = BARRICADE_HALF_X + PAD + NavGrid::CELL;
			int x0, z0, x1, z1;
			D.nav.cell_of(it.pos - Vector3(reach, 0, reach), x0, z0);
			D.nav.cell_of(it.pos + Vector3(reach, 0, reach), x1, z1);
			for (int z = Math::max(z0, 0); z <= Math::min(z1, D.nav.height() - 1); ++z) {
				for (int x = Math::max(x0, 0); x <= Math::min(x1, D.nav.width() - 1); ++x) {
					const Vector3 l = inv.xform(D.nav.centre(x, z, it.pos.y) - it.pos);
					if (std::abs(l.x) < BARRICADE_HALF_X + PAD && std::abs(l.z) < BARRICADE_HALF_Z + PAD) {
						D.flow_extra[size_t(D.nav.index(x, z))] += BARRICADE_COST;
					}
				}
			}
		}
	}
	D.rebuild_flow();
	D.flow_ms = float(Time::get_singleton()->get_ticks_usec() - t0) / 1000.0f;
	D.flow_builds++;
	D.ghost_cell = -1; // (the route check reruns)
	UtilityFunctions::print(vformat("DEFEND flow field rebuilt in %.1f ms (%d defenses, %d reachable cells)", D.flow_ms, int(D.items.size()), D.flow.reachable_cells()));
}

DefendItem *FestivalGame::defend_place(const DefendKitItem &k, const Vector3 &at, float yaw, bool quiet) {
	Defend &D = *defend_;
	DefendItem it;
	it.id = D.next_item++;
	it.kind = k.kind;
	it.tier = k.tier;
	it.pos = at;
	it.yaw = yaw;
	it.aim = yaw;
	it.spent = k.spent;
	it.bought_setup = k.bought_setup;
	it.porch = defense_def(k.kind).solid && D.on_deck(at);
	it.model = build_defense_model(k.kind, k.tier, gen_->get_toon_material(), [this](const String &id) { return gen_->instantiate_asset(id); });
	D.root->add_child(it.model.root);
	it.model.root->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), yaw), at));
	if (it.solid() || k.kind == DefenseKind::Barricade) {
		// Solid to walk into; friendly shots and the kid's fireballs fly through (section 5).
		it.body = memnew(StaticBody3D);
		it.body->set_collision_layer(1);
		it.body->set_collision_mask(0);
		it.body->set_meta("shot_through", true);
		CollisionShape3D *cs = memnew(CollisionShape3D);
		if (it.solid()) {
			Ref<CylinderShape3D> cyl;
			cyl.instantiate();
			cyl->set_radius(DEFENSE_BASE_R);
			cyl->set_height(1.3f);
			cs->set_shape(cyl);
			cs->set_position(Vector3(0, 0.65f, 0));
		} else {
			Ref<BoxShape3D> box;
			box.instantiate();
			box->set_size(Vector3(BARRICADE_HALF_X * 2.0f, BARRICADE_H, BARRICADE_HALF_Z * 2.0f));
			cs->set_shape(box);
			cs->set_position(Vector3(0, BARRICADE_H * 0.5f, 0));
		}
		it.body->add_child(cs);
		it.model.root->add_child(it.body);
	}
	if (defense_hp(k.kind, k.tier) > 0.0f) { // (barricades and the decoy)
		it.hp = it.hp_max = defense_hp(k.kind, k.tier);
		make_bar(it);
	}
	for (MeshInstance3D *mi : it.model.meshes) {
		mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_ON);
	}
	D.items.push_back(it);
	if (k.kind == DefenseKind::Barricade) {
		for (Monster *m : D.alive) {
			defend_ghost_pass(m); // (Ghosts drift through it)
		}
	}
	defend_catalogue_init(D.items.back(), quiet); // (phase 5's nine)
	if (quiet) {
		return &D.items.back(); // (a restored night: the caller rebuilds the walk grid once, for all of them)
	}
	// It lands at once with a poof (no build timers).
	combat_->puff(at + Vector3(0, 0.5f, 0), Color(0.95f, 0.85f, 0.65f), 26, 3.0f);
	if (Vfx *v = Vfx::get()) {
		v->sparkles(at + Vector3(0, 0.6f, 0), Color(0.5f, 1.0f, 0.85f), 20, 2.5f, 0.9f, 1.0f);
	}
	defend_sfx("def_place"); // (a poof and a thunk; a Porch Lantern's chime too: defend_catalogue_init)
	if (D.items.back().solid() || k.kind == DefenseKind::Barricade) {
		defend_rebuild_nav();
	}
	UtilityFunctions::print(vformat("DEFEND placed %s (tier %d) at (%.1f, %.1f) yaw %.0f%s; %d placed", defense_def(k.kind).name, k.tier, at.x, at.z, Math::rad_to_deg(yaw),
			D.items.back().porch ? " on the porch" : "", int(D.items.size())));
	return &D.items.back();
}

bool FestivalGame::defend_place_kit(int kit_index, const Vector3 &want, float yaw, String *why_out) {
	Defend &D = *defend_;
	if (kit_index < 0 || kit_index >= int(D.kit.size())) {
		return false;
	}
	const DefendKitItem k = D.kit[size_t(kit_index)];
	Vector3 at;
	String why;
	bool slid = false;
	if (!defend_validate(int(k.kind), want, yaw, true, at, why, slid)) {
		if (why_out) {
			*why_out = why;
		}
		return false;
	}
	D.kit.erase(D.kit.begin() + kit_index);
	D.kit_sel = Math::clamp(D.kit_sel, 0, Math::max(0, int(D.kit.size()) - 1));
	defend_place(k, at, yaw);
	defend_hud(true);
	return true;
}

void FestivalGame::defend_remove(int id) {
	Defend &D = *defend_;
	for (size_t i = 0; i < D.items.size(); ++i) {
		DefendItem &it = D.items[i];
		if (it.id != id) {
			continue;
		}
		if (D.manning == id) {
			defend_man(id, false);
		}
		for (DefendHelper &H : D.helpers) {
			if (H.job >= 0 && H.job / 4 == id) {
				D.crew_release(H.job); // (off its seat, its job gone with it)
				H.job = -1;
			}
		}
		if (D.hl_item == id) {
			D.hl_item = -1;
			D.highlight = -1; // (the bubble and the glow are redone next frame)
		}
		const bool walls = it.solid() || it.kind == DefenseKind::Barricade;
		if (it.model.root) {
			it.model.root->queue_free();
		}
		D.items.erase(D.items.begin() + long(i));
		if (walls) {
			defend_rebuild_nav();
		}
		return;
	}
}

bool FestivalGame::defend_upgrade(int id) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it || it->tier >= 3) {
		call_audio("play_denied");
		return false;
	}
	const int cost = defense_upgrade_cost(it->kind, it->tier + 1);
	if (wallet_ < cost) {
		call_audio("play_denied");
		Array t;
		t.push_back(vformat("Upgrading needs %d candy.", cost));
		call_ui("toast", t);
		return false;
	}
	wallet_ -= cost;
	D.spent_total += cost;
	it->spent += cost;
	it->tier++;
	// A fresh model at the new tier (its state carried over).
	const Transform3D xf = it->model.root->get_global_transform();
	StaticBody3D *body = it->body;
	if (body) {
		body->get_parent()->remove_child(body);
	}
	it->model.root->queue_free();
	it->model = build_defense_model(it->kind, it->tier, gen_->get_toon_material(), [this](const String &a) { return gen_->instantiate_asset(a); });
	D.root->add_child(it->model.root);
	it->model.root->set_global_transform(xf);
	if (body) {
		it->model.root->add_child(body);
	}
	it->bar = nullptr;
	it->bar_fill = nullptr;
	it->wrap_node = nullptr; // (the jam looks went with the old model: defend_jam_looks fits new ones on the next step)
	it->gum_node = nullptr;
	it->beam = nullptr; // (the old model's looks went with it)
	it->beam_shaft = it->beam_spot = it->aura = nullptr;
	if (defense_hp(it->kind, it->tier) > 0.0f) {
		make_bar(*it);
		const float add = defense_hp(it->kind, it->tier) - it->hp_max;
		it->hp_max = defense_hp(it->kind, it->tier);
		it->hp = Math::min(it->hp_max, it->hp + add);
	}
	defend_catalogue_init(*it);
	defend_set_glow(*it, D.hl_item == id);
	combat_->puff(it->pos + Vector3(0, 0.8f, 0), Color(1.0f, 0.85f, 0.35f), 30, 3.5f);
	if (Vfx *v = Vfx::get()) {
		v->candy_sparkles(it->pos + Vector3(0, 1.0f, 0), Color(1.0f, 0.8f, 0.3f), 36, 3.0f, 1.0f, 1.2f);
	}
	defend_sfx("def_upgrade");
	popup(it->pos + Vector3(0, 2.2f, 0), it->tier == 3 ? String("Tier III!") : String("Tier II!"), Color(1.0f, 0.85f, 0.35f), 1.2f, 1.2f);
	Array w;
	w.push_back(wallet_);
	call_ui("set_candy", w);
	defend_hud(true);
	return true;
}

bool FestivalGame::defend_move(int id) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it || D.phase != Defend::SETUP || int(D.kit.size()) >= D.kit_cap) {
		call_audio("play_denied");
		return false;
	}
	DefendKitItem k;
	k.kind = it->kind;
	k.tier = it->tier;
	k.spent = it->spent;
	k.bought_setup = it->bought_setup;
	combat_->puff(it->pos + Vector3(0, 0.5f, 0), Color(0.95f, 0.85f, 0.65f), 20, 2.5f);
	defend_remove(id);
	D.kit.push_back(k);
	D.kit_sel = int(D.kit.size()) - 1;
	defend_build_enter(true);
	return true;
}

int FestivalGame::defend_sell(int id) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it) {
		return -1;
	}
	const bool undo = D.phase == Defend::SETUP && it->bought_setup == D.setup_id;
	const int refund = defense_refund(it->spent, undo);
	wallet_ += refund;
	D.refunded += refund;
	popup(it->pos + Vector3(0, 1.8f, 0), vformat("+%d", refund), Color(1.0f, 0.85f, 0.35f), 1.2f, 1.2f);
	combat_->puff(it->pos + Vector3(0, 0.5f, 0), Color(1.0f, 0.8f, 0.4f), 26, 3.0f);
	defend_sfx("def_sell");
	defend_remove(id);
	Array w;
	w.push_back(wallet_);
	call_ui("set_candy", w);
	defend_hud(true);
	return refund;
}

// ---------------------------------------------------------------- build mode and the ghost
void FestivalGame::defend_build_enter(bool on) {
	Defend &D = *defend_;
	if (on && D.kit.empty()) {
		Array t;
		t.push_back(String("Your kit is empty. Buy defenses at the Town Hall's door."));
		call_ui("toast", t);
		call_audio("play_denied");
		return;
	}
	if (on == D.build) {
		return;
	}
	D.build = on;
	if (on) {
		D.ghost_manual = false;
		D.ghost_dist = 3.0f;
		D.ghost_cell = -1;
		D.ghost_kind = -1;
		D.kit_sel = Math::clamp(D.kit_sel, 0, int(D.kit.size()) - 1);
		defend_ghost_refresh();
		call_audio("play_menu");
	} else {
		if (D.ghost_root) {
			D.ghost_root->queue_free();
			D.ghost_root = nullptr;
			D.ghost = DefenseModel();
			D.ghost_ring = nullptr;
			D.ghost_label = nullptr;
		}
		D.ghost_kind = -1;
	}
	defend_hud(true);
}

void FestivalGame::defend_ghost_refresh() {
	Defend &D = *defend_;
	if (!D.build || D.kit.empty()) {
		return;
	}
	const DefendKitItem &k = D.kit[size_t(D.kit_sel)];
	if (D.ghost_kind == int(k.kind) && D.ghost_tier == k.tier && D.ghost_root) {
		return;
	}
	if (D.ghost_teal.is_null()) {
		D.ghost_teal = tint(Color(0.35f, 1.0f, 0.85f, 0.42f));
		D.ghost_red = tint(Color(1.0f, 0.3f, 0.3f, 0.42f));
		D.ring_teal = tint(Color(0.35f, 1.0f, 0.85f, 0.7f));
		D.ring_red = tint(Color(1.0f, 0.35f, 0.3f, 0.7f));
	}
	if (D.ghost_root) {
		D.ghost_root->queue_free();
	}
	D.ghost_kind = int(k.kind);
	D.ghost_tier = k.tier;
	D.ghost_cell = -1;
	D.ghost_root = memnew(Node3D);
	D.ghost_root->set_name("BuildGhost");
	D.root->add_child(D.ghost_root);
	D.ghost = build_defense_model(k.kind, k.tier, gen_->get_toon_material(), [this](const String &id) { return gen_->instantiate_asset(id); });
	D.ghost_root->add_child(D.ghost.root);
	for (MeshInstance3D *mi : D.ghost.meshes) {
		mi->set_material_override(D.ghost_teal);
		mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	}
	D.ghost_tint_ok = true;
	// The range ring: a turret's reach, the trap's square, the barricade's footprint.
	D.ghost_ring = memnew(MeshInstance3D);
	D.ghost_porch = false; // (on the deck a turret's ring is scaled up by the porch bonus: defend_build_step)
	float ring_r = defend_range(k.kind, k.tier, false); // (turrets; the devices' reach below)
	if (k.kind == DefenseKind::Decoy) {
		ring_r = decoy_stats(k.tier).radius;
	} else if (k.kind == DefenseKind::Boo) {
		ring_r = boo_stats(k.tier).radius;
	} else if (k.kind == DefenseKind::Lantern) {
		ring_r = lantern_stats(k.tier).radius;
	}
	if (ring_r > 0.0f) {
		D.ghost_ring->set_mesh(range_ring_mesh(ring_r, 0.14f));
	} else if (k.kind == DefenseKind::Barricade) {
		D.ghost_ring->set_mesh(range_square_mesh(BARRICADE_HALF_X, BARRICADE_HALF_Z, 0.1f));
	} else {
		D.ghost_ring->set_mesh(range_square_mesh(TRAP_HALF, TRAP_HALF, 0.12f)); // (the traps' 3 m square)
	}
	D.ghost_ring->set_material_override(D.ring_teal);
	D.ghost_ring->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	D.ghost_ring->set_position(Vector3(0, 0.06f, 0));
	D.ghost.root->add_child(D.ghost_ring);
	D.ghost_label = make_label(D.ghost_root, 76, Color(1.0f, 0.55f, 0.5f));
	D.ghost_label->set_position(Vector3(0, 2.4f, 0));
}

void FestivalGame::defend_build_step(float dt) {
	Defend &D = *defend_;
	Input *in = Input::get_singleton();
	const bool can = !menu_open_ && !in_menu_ && teleport_t_ < 0.0f && D.manning < 0 && !D.radial && player_->get_input_enabled();
	// Hold LT (released: out again) or tap B (a toggle): one action, a hold leaves on release.
	if (can && in->is_action_just_pressed("build_mode")) {
		if (D.build) {
			defend_build_enter(false);
		} else {
			defend_build_enter(true);
			D.build_t = 0.0f;
			D.build_hold = D.build;
		}
	}
	if (D.build_hold) {
		D.build_t += dt;
		if (!in->is_action_pressed("build_mode")) {
			D.build_hold = false;
			if (D.build_t > 0.35f) {
				defend_build_enter(false);
			}
		}
	}
	if (!D.build) {
		return;
	}
	if (!can || D.kit.empty() || in->is_action_just_pressed("roll")) {
		defend_build_enter(false);
		return;
	}
	// Cycle the kit (D-pad left / right, Z / X, the wheel), rotate (D-pad up / down, G / H), push the ghost out
	// (right stick up / down, the mouse).
	const int n = int(D.kit.size());
	if (in->is_action_just_pressed("kit_next") || in->is_action_just_pressed("kit_prev")) {
		D.kit_sel = (D.kit_sel + (in->is_action_just_pressed("kit_next") ? 1 : -1) + n) % n;
		D.ghost_manual = false;
		defend_ghost_refresh();
		defend_hud(true);
		call_audio("play_menu");
	}
	defend_ghost_refresh();
	int rot = 0;
	if (in->is_action_just_pressed("rotate_right") || in->is_action_just_pressed("rotate_left")) {
		rot = in->is_action_just_pressed("rotate_right") ? 1 : -1;
		D.rot_repeat = 0.35f;
	} else if (in->is_action_pressed("rotate_right") || in->is_action_pressed("rotate_left")) {
		D.rot_repeat -= dt;
		if (D.rot_repeat <= 0.0f) {
			rot = in->is_action_pressed("rotate_right") ? 1 : -1;
			D.rot_repeat = 0.1f;
		}
	}
	const Vector3 pp = player_->get_global_position();
	Vector3 face = player_->facing_dir();
	face.y = 0.0f;
	face = face.length() > 0.01f ? face.normalized() : Vector3(0, 0, 1);
	if (!D.ghost_manual) {
		D.ghost_yaw = std::atan2(face.x, face.z);
	}
	if (rot != 0) {
		D.ghost_yaw += float(rot) * Math::deg_to_rad(15.0f);
		D.ghost_manual = true; // (rotating overrides the path snap)
	}
	float push = in->get_axis("build_near", "build_far");
	push -= Math::clamp(in->get_last_mouse_velocity().y * 0.002f, -2.0f, 2.0f);
	D.ghost_dist = Math::clamp(D.ghost_dist + push * 5.0f * dt, 1.5f, 8.0f);
	const DefendKitItem &k = D.kit[size_t(D.kit_sel)];
	const Vector3 want = pp + face * D.ghost_dist;
	float yaw = D.ghost_yaw;
	Vector2 pdir;
	if (!D.ghost_manual && !defense_def(k.kind).solid && defend_path_dir(D.layout, Vector2(want.x, want.z), &pdir)) {
		yaw = std::atan2(pdir.x, pdir.y); // a trap on a footpath lines up with it (a barricade lies across it)
	}
	Vector3 at;
	String why;
	bool slid = false;
	bool ok = defend_validate(int(k.kind), want, yaw, false, at, why, slid);
	if (ok && defense_def(k.kind).solid) {
		// The route check, only when the ghost moves to another walk-grid cell.
		int cx = -1, cz = -1;
		const int cell = D.nav.cell_of(at, cx, cz) ? D.nav.index(cx, cz) : -1;
		if (cell != D.ghost_cell) {
			D.ghost_cell = cell;
			std::vector<int> cells;
			D.nav.disc_cells(at, DEFENSE_BASE_R + PAD, cells);
			D.ghost_route = D.routes_ok(cells);
		}
		if (!D.ghost_route) {
			ok = false;
			why = "Blocks every path";
		}
	}
	D.ghost_ok = ok;
	D.ghost_why = why;
	D.ghost_slid = slid;
	D.ghost_pos = ok ? at : Vector3(want.x, defend_surface(want.x, want.z, pp.y), want.z);
	D.ghost_at_yaw = yaw;
	// A turret on the porch deck: its range ring grows by the height bonus.
	const bool porch = ok && defense_def(k.kind).solid && D.on_deck(at);
	if (porch != D.ghost_porch && D.ghost_ring) {
		D.ghost_porch = porch;
		const float s = porch ? DEFEND_PORCH_RANGE : 1.0f;
		if (defense_def(k.kind).family == DefenseFamily::Turret) {
			D.ghost_ring->set_scale(Vector3(s, 1.0f, s));
		}
	}
	if (D.ghost_root) {
		D.ghost_root->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), yaw), D.ghost_pos + Vector3(0, 0.02f, 0)));
		if (ok != D.ghost_tint_ok) {
			D.ghost_tint_ok = ok;
			if (!ok) {
				defend_sfx("def_invalid"); // (teal to red: a soft bonk)
			}
			for (MeshInstance3D *mi : D.ghost.meshes) {
				mi->set_material_override(ok ? D.ghost_teal : D.ghost_red);
			}
			if (D.ghost_ring) {
				D.ghost_ring->set_material_override(ok ? D.ring_teal : D.ring_red);
			}
		}
		if (D.ghost_label) {
			D.ghost_label->set_text(why);
			D.ghost_label->set_visible(!ok);
			D.ghost_label->set_rotation(Vector3(0, -yaw, 0));
		}
		if (D.ghost.bail) {
			D.ghost.bail->set_rotation(Vector3(Math_PI, 0, 0));
		}
	}
	// X places, at once.
	if (in->is_action_just_pressed("interact")) {
		D.hush = true; // (the same press must not also act on what is highlighted)
		String refused;
		if (ok && defend_place_kit(D.kit_sel, D.ghost_pos, yaw, &refused)) {
			if (D.kit.empty()) {
				defend_build_enter(false);
			} else {
				D.ghost_manual = false;
				defend_ghost_refresh();
			}
		} else {
			defend_sfx("def_invalid"); // (placing refused)
			popup(D.ghost_pos + Vector3(0, 2.0f, 0), refused.is_empty() ? why : refused, Color(1.0f, 0.5f, 0.45f), 0.9f, 1.0f);
		}
	}
}

// ---------------------------------------------------------------- defenses in the field
bool FestivalGame::defend_blocker(const Vector3 &pos, const Vector3 &wp, int &id, Vector3 &point) {
	Defend &D = *defend_;
	float best = 1e9f;
	Vector3 head(wp.x - pos.x, 0, wp.z - pos.z);
	head = head.length() > 0.01f ? head.normalized() : Vector3();
	for (const DefendItem &it : D.items) {
		if (it.dead || it.kind != DefenseKind::Barricade) {
			continue;
		}
		const Basis b(Vector3(0, 1, 0), it.yaw);
		const Vector3 l = b.inverse().xform(pos - it.pos);
		const Vector3 c(Math::clamp(l.x, -BARRICADE_HALF_X, BARRICADE_HALF_X), 0, Math::clamp(l.z, -BARRICADE_HALF_Z, BARRICADE_HALF_Z));
		const float d = Vector2(l.x - c.x, l.z - c.z).length();
		if (d > 1.0f || std::abs(pos.y - it.pos.y) > 1.5f) {
			continue;
		}
		const Vector3 cw = it.pos + b.xform(c);
		Vector3 to(cw.x - pos.x, 0, cw.z - pos.z);
		const bool ahead = d < 0.35f || (to.length() > 0.01f && head.dot(to.normalized()) > 0.35f);
		if (ahead && d < best) {
			best = d;
			id = it.id;
			point = Vector3(cw.x, pos.y, cw.z);
		}
	}
	return best < 1e8f;
}

void FestivalGame::defend_blocker_hit(int id, float damage, MonsterType type, const Vector3 &from) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it) {
		return;
	}
	if (it->kind == DefenseKind::Decoy) {
		defend_decoy_hit(*it, damage, from); // (phase 5: a taunted monster's hit)
		return;
	}
	it->hp -= damage * role_info(type).barricade_mult; // (a Scarecrow: x3)
	it->hit_flash = 0.25f;
	D.barricade_hits++;
	defend_sfx("barricade_chew");
	combat_->puff(Vector3(from.x, it->pos.y + 0.6f, from.z).lerp(it->pos + Vector3(0, 0.6f, 0), 0.6f), Color(0.95f, 0.8f, 0.4f), 10, 2.0f);
	const float thorns = barricade_thorns(it->tier);
	if (thorns > 0.0f) {
		Monster *near = nullptr;
		float bd = 1.6f;
		for (Monster *m : D.alive) {
			const float d = flat_dist(m->get_global_position(), from);
			if (m->target_alive() && d < bd) {
				bd = d;
				near = m;
			}
		}
		if (near) {
			D.thorns.push_back({ near, thorns }); // (applied next step: never inside the monster's own tick)
		}
	}
	if (it->hp <= 0.0f) {
		it->dead = true;
		combat_->puff(it->pos + Vector3(0, 0.6f, 0), Color(0.95f, 0.8f, 0.4f), 40, 4.0f);
		defend_sfx("barricade_break");
		popup(it->pos + Vector3(0, 1.8f, 0), "Barricade down!", Color(1.0f, 0.6f, 0.4f), 1.0f, 1.3f);
	}
}

void FestivalGame::defend_fire(DefendItem &it) {
	Defend &D = *defend_;
	if (!it.model.muzzle) {
		return;
	}
	const Vector3 from = it.model.muzzle->get_global_position();
	const bool goop = it.kind == DefenseKind::Goop;
	DefendShot s;
	s.owner = it.id;
	s.tier = it.tier;
	s.from = from;
	s.pos = from;
	s.target = it.target;
	s.by_player = it.manned;
	MeshInstance3D *node = memnew(MeshInstance3D);
	node->set_material_override(gen_->get_toon_material());
	node->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	node->set_instance_shader_parameter("keep_visible", 1.0f);
	if (goop) {
		Vector3 land;
		if (it.manned && D.aim_on) {
			// The turret view (section 14, item 16): on the crosshair's point, as far as the cauldron reaches.
			Vector3 to(D.aim_point.x - it.pos.x, 0.0f, D.aim_point.z - it.pos.z);
			const float reach = defend_range(it.kind, it.tier, it.porch, defend_crew_pumpkin(it));
			land = to.length() > reach ? it.pos + to.normalized() * reach : Vector3(D.aim_point.x, it.pos.y, D.aim_point.z);
			s.flight = 0.55f + 0.35f * Math::clamp(to.length() / Math::max(reach, 1.0f), 0.0f, 1.0f);
		} else if (it.target && D.is_alive(it.target)) {
			s.flight = 0.9f;
			const Vector3 v = it.target->get_velocity();
			land = it.target->get_global_position() + Vector3(v.x, 0, v.z) * s.flight; // (led by where it is going)
		} else {
			s.flight = 0.8f;
			land = it.pos + Vector3(std::sin(it.aim), 0, std::cos(it.aim)) * Math::min(8.0f, defend_range(it.kind, it.tier, it.porch, defend_crew_pumpkin(it)));
		}
		land.y = defend_surface(land.x, land.z, land.y);
		s.land = land;
		s.goop = true;
		s.power = defend_crew_power(it); // (section 7: a Little Witch on the seat: its puddle 25% stronger)
		node->set_mesh(it.tier >= 3 ? D.glob_sticky_mesh : D.glob_mesh);
		it.fire_anim = 1.0f;
	} else {
		const BlasterStats b = blaster_stats(it.tier);
		Vector3 dir(std::sin(it.aim), 0, std::cos(it.aim));
		if (it.target && D.is_alive(it.target)) {
			dir = (it.target->target_point() - from).normalized();
		} else if (it.manned && D.aim_on && D.aim_point.distance_to(from) > 0.5f) {
			dir = (D.aim_point - from).normalized(); // the turret view: at the crosshair's point (it hits what it meets)
		}
		s.vel = dir * SHOT_SPEED;
		s.life = defend_range(it.kind, it.tier, it.porch, defend_crew_pumpkin(it)) / SHOT_SPEED + 0.4f;
		s.power = defend_crew_power(it); // (section 7: a Dragon on the seat, x1.25, the tier-3 burst's splash too)
		s.damage = b.damage * s.power;
		s.burst = b.burst && (it.shots % 5) == 4;
		node->set_mesh(D.ember_mesh);
		if (s.burst) {
			node->set_scale(Vector3(1.6f, 1.6f, 1.6f));
		}
		it.fire_anim = 1.0f;
	}
	it.shots++;
	D.shots_fired++;
	D.root->add_child(node);
	node->set_global_position(from);
	s.node = node;
	D.shots.push_back(s);
	combat_->puff(from, goop ? Color(0.6f, 1.0f, 0.4f) : Color(1.0f, 0.6f, 0.2f), 4, 1.2f);
	it.crew_shots += it.crew >= 0 ? 1 : 0;
	defend_sfx(goop ? "goop_lob" : "blaster_shot"); // (every shot: audio.gd's gap thins ten Blasters)
}

void FestivalGame::defend_items_step(float dt) {
	Defend &D = *defend_;
	const uint64_t step_t0 = Time::get_singleton()->get_ticks_usec(); // (phase 5: its cost, for the catalogue check)
	if (D.ember_mesh.is_null()) {
		// The shots' looks (no lights): a hot ember, a glob of goop; and the puddles.
		MeshBuilder e;
		e.blob(Vector3(0, 0, 0), Vector3(0.12f, 0.12f, 0.2f), pal::GLOW_JACK_HOT, 1);
		e.blob(Vector3(0, 0, -0.16f), Vector3(0.07f, 0.07f, 0.12f), pal::GLOW_JACK, 0);
		D.ember_mesh = e.build();
		for (int sticky = 0; sticky < 2; ++sticky) {
			const int cell = sticky ? mat_cell(pal::CANDY_VIOLET, mat::VINYL) : mat_cell(pal::GOO_LIME, mat::VINYL);
			const int dark = sticky ? mat_cell(pal::CANDY_VIOLET_LIGHT, mat::VINYL) : mat_cell(pal::SLIME_GREEN, mat::VINYL);
			MeshBuilder g;
			g.blob(Vector3(0, 0, 0), Vector3(0.22f, 0.2f, 0.22f), cell, 1);
			g.blob(Vector3(0.08f, 0.1f, 0.05f), Vector3(0.1f, 0.09f, 0.1f), dark, 0);
			(sticky ? D.glob_sticky_mesh : D.glob_mesh) = g.build();
			MeshBuilder p;
			p.blob(Vector3(0, 0, 0), Vector3(1.0f, 0.05f, 1.0f), cell, 1, 0.04f, 11u);
			p.blob(Vector3(0.35f, 0.03f, -0.2f), Vector3(0.45f, 0.06f, 0.4f), dark, 1, 0.03f, 12u);
			p.blob(Vector3(-0.4f, 0.03f, 0.3f), Vector3(0.35f, 0.05f, 0.32f), dark, 1, 0.03f, 13u);
			for (int k = 0; k < 4; ++k) {
				const float a = float(k) * 1.7f;
				p.blob(Vector3(std::cos(a) * 0.55f, 0.06f, std::sin(a) * 0.5f), Vector3(0.09f, 0.07f, 0.09f), cell, 0);
			}
			(sticky ? D.puddle_sticky_mesh : D.puddle_mesh) = p.build();
		}
		D.prompt = make_label(D.root, 64, Color(1.0f, 0.93f, 0.8f));
	}
	// Barricade thorns from the last step.
	for (const std::pair<Monster *, float> &th : D.thorns) {
		if (D.is_alive(th.first) && th.first->siege_hit(th.second, th.first->get_global_position(), TURRET_KNOCK, false)) {
			D.def_pops++;
		}
	}
	D.thorns.clear();
	// Barricades chewed through go (and decoys torn down, mines gone off, taffy worn out).
	bool rebuild = false;
	for (size_t i = 0; i < D.items.size();) {
		if (D.items[i].dead) {
			if (D.hl_item == D.items[i].id) {
				D.hl_item = -1;
				D.highlight = -1; // (the bubble and the glow are redone next frame)
			}
			if (D.manning == D.items[i].id) {
				defend_man(D.items[i].id, false);
			}
			if (D.items[i].model.root) {
				D.items[i].model.root->queue_free();
			}
			rebuild = rebuild || D.items[i].solid() || D.items[i].kind == DefenseKind::Barricade;
			D.items.erase(D.items.begin() + long(i));
		} else {
			++i;
		}
	}
	if (rebuild) {
		defend_rebuild_nav();
	}
	Input *in = Input::get_singleton();
	D.beams_on = 0; // (counted again by the Moonbeams below: the hum loop)
	defend_catalogue_fx(dt); // (phase 5: Porch Lantern buffs, arcs, flung monsters)
	for (DefendItem &it : D.items) {
		if (it.turret()) {
			// Jams (section 3), on every turret: goo wears off; a boss's wrap runs out; a wrapped turret neither turns
			// nor fires (a Moonbeam's beam goes out).
			if (it.gum_t > 0.0f) {
				it.gum_t = Math::max(0.0f, it.gum_t - dt);
			}
			if (it.wrapped && it.wrap_t > 0.0f) {
				it.wrap_t -= dt;
				if (it.wrap_t <= 0.0f) {
					defend_unjam(it.id, false);
				}
			}
			defend_jam_looks(it);
			if (it.wrapped) {
				it.target = nullptr;
				it.cd = Math::max(it.cd, 0.2f);
				it.beam_of = nullptr;
				it.beam_t = it.beam_acc = 0.0f;
				if (it.beam) {
					it.beam->set_visible(false);
				}
				continue;
			}
		}
		switch (it.kind) {
			case DefenseKind::Blaster:
			case DefenseKind::Goop: {
				const bool goop = it.kind == DefenseKind::Goop;
				// (the porch's range, a Porch Lantern's buff, ground monsters only for goop: defend_turret_can_hit)
				auto fits = [&](const Monster *m) { return m && D.is_alive(m) && defend_turret_can_hit(it, m); };
				if (!it.manned) {
					// The monster nearest the hall within range (the flow field's distance).
					it.retarget -= dt;
					if (it.retarget <= 0.0f || !fits(it.target)) {
						it.retarget = 0.25f;
						it.target = nullptr;
						float best = 1e9f;
						for (Monster *m : D.alive) {
							if (!fits(m)) {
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
						const float want = std::atan2(to.x, to.z);
						it.aim += anim::wrap_angle(want - it.aim) * (1.0f - std::exp(-dt * 9.0f));
					}
				}
				if (it.model.head) {
					it.model.head->set_rotation(Vector3(0, it.aim - it.yaw, 0));
				}
				// Fire: unmanned at the listed rate when lined up; manned at the boosted rate while fire is held.
				// (manned by the kid or a crew helper: x1.75; a Porch Lantern; gummed by a Slime: half)
				const float rate = defend_turret_rate(it);
				it.cd -= dt;
				bool fire = false;
				if (it.manned) {
					fire = in->is_action_pressed("attack") && !menu_open_;
				} else if (it.target) {
					const Vector3 to = it.target->get_global_position() - it.pos;
					fire = std::abs(anim::wrap_angle(std::atan2(to.x, to.z) - it.aim)) < 0.3f;
				}
				if (fire && it.cd <= 0.0f) {
					it.cd = 1.0f / rate;
					defend_fire(it); // (it counts a crew helper's shots)
				}
				it.cd = Math::max(it.cd, -0.1f);
				// Recoil and the goo heaving.
				it.fire_anim = Math::max(0.0f, it.fire_anim - dt * (goop ? 2.5f : 6.0f));
				if (it.model.head && !goop) {
					const float k = it.fire_anim;
					it.model.head->set_scale(Vector3(1.0f + 0.08f * k, 1.0f - 0.1f * k, 1.0f + 0.08f * k));
				}
				if (it.model.spoon) {
					const float f = it.fire_anim;
					it.model.spoon->set_rotation(Vector3(-1.3f * std::sin(Math::min(1.0f, (1.0f - f) * 3.0f) * Math_PI) * (f > 0.0f ? 1.0f : 0.0f), 0, 0));
				}
				if (it.model.goo) {
					const float t = float(Time::get_singleton()->get_ticks_msec()) * 0.001f + float(it.id) * 1.3f;
					it.model.goo->set_scale(Vector3(1.0f + 0.04f * std::sin(t * 3.1f), 1.0f + 0.35f * std::sin(t * 4.3f) * std::sin(t * 1.7f), 1.0f + 0.04f * std::cos(t * 2.7f)));
				}
				break;
			}
			case DefenseKind::SnapTrap: {
				const SnapStats st = snap_stats(it.tier);
				const Basis inv = Basis(Vector3(0, 1, 0), it.yaw).inverse();
				auto on_it = [&](const Monster *m) {
					if (!m->target_alive() || !ground_monster(m) || m->leaping()) {
						return false; // (flyers and Ghosts never set it off; nor a Spider pouncing over it)
					}
					const Vector3 l = inv.xform(m->get_global_position() - it.pos);
					return std::abs(l.x) < TRAP_HALF && std::abs(l.z) < TRAP_HALF && std::abs(l.y) < 1.2f;
				};
				it.trap_t += dt;
				float angle = Math_PI;
				switch (it.trap) {
					case DefendItem::ARMED:
						for (const Monster *m : D.alive) {
							if (on_it(m)) {
								it.trap = DefendItem::CLICK; // click...
								it.trap_t = 0.0f;
								defend_sfx("trap_click");
								break;
							}
						}
						break;
					case DefendItem::CLICK:
						angle = Math_PI - 0.07f * std::abs(std::sin(it.trap_t * 60.0f));
						if (it.trap_t >= 0.22f) {
							// ...slam: everything on it.
							std::vector<Monster *> hit;
							for (Monster *m : D.alive) {
								if (on_it(m)) {
									hit.push_back(m);
								}
							}
							for (Monster *m : hit) {
								if (m->siege_hit(st.damage, it.pos, TURRET_KNOCK, false)) {
									D.def_pops++;
									it.pops++;
								} else {
									m->siege_stun(st.stun);
								}
							}
							it.trap = DefendItem::SPRUNG;
							it.trap_t = 0.0f;
							it.springs++;
							D.trap_springs++;
							combat_->puff(it.pos + Vector3(0, 0.3f, 0), Color(0.9f, 0.85f, 0.75f), 34, 4.0f);
							defend_sfx("trap_slam"); // (King Pumpkin's ring springing it too)
							if (flat_dist(it.pos, player_->get_global_position()) < 14.0f) {
								camera_->shake(0.3f);
							}
						}
						break;
					case DefendItem::SPRUNG:
						angle = it.trap_t < 0.08f ? Math_PI * (1.0f - it.trap_t / 0.08f) : 0.0f;
						if (st.self_reset > 0.0f && it.trap_t >= st.self_reset) {
							it.trap = DefendItem::RESETTING; // (tier 3 re-arms itself)
							it.trap_t = 0.0f;
							defend_sfx("trap_reset");
						}
						break;
					case DefendItem::RESETTING: {
						const float f = Math::clamp(it.trap_t / 0.5f, 0.0f, 1.0f);
						angle = Math_PI * f * f * (3.0f - 2.0f * f);
						if (f >= 1.0f) {
							it.trap = DefendItem::ARMED;
							it.trap_t = 0.0f;
						}
						break;
					}
				}
				if (it.model.bail) {
					it.model.bail->set_rotation(Vector3(angle, 0, 0));
				}
				break;
			}
			case DefenseKind::Barricade:
				it.hit_flash = Math::max(0.0f, it.hit_flash - dt);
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
			default:
				defend_catalogue_step(it, dt); // (phase 5's nine)
				break;
		}
	}
	// Shots.
	for (size_t i = 0; i < D.shots.size();) {
		DefendShot &s = D.shots[i];
		bool done = false;
		s.t += dt;
		if (s.mortar) {
			done = defend_mortar_step(s, dt);
		} else if (s.goop) {
			const float f = Math::clamp(s.t / s.flight, 0.0f, 1.0f);
			s.pos = s.from.lerp(s.land, f) + Vector3(0, std::sin(f * Math_PI) * 2.6f, 0);
			s.node->set_global_position(s.pos);
			s.node->set_scale(Vector3(1.0f, 1.0f + 0.25f * std::sin(s.t * 20.0f), 1.0f));
			if (f >= 1.0f) {
				const GoopStats g = goop_stats(s.tier);
				DefendPuddle p;
				p.pos = s.land;
				p.r = g.radius;
				p.life = g.life;
				p.slow = Math::min(0.9f, g.slow * s.power);
				p.sticky = g.sticky;
				p.dps = g.dps * s.power;
				p.owner = s.owner;
				MeshInstance3D *mi = memnew(MeshInstance3D);
				mi->set_mesh(g.sticky ? D.puddle_sticky_mesh : D.puddle_mesh);
				mi->set_material_override(gen_->get_toon_material());
				mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
				mi->set_instance_shader_parameter("keep_visible", 1.0f);
				D.root->add_child(mi);
				mi->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), float(D.shots_fired) * 1.3f).scaled(Vector3(0.01f, 1.0f, 0.01f)), s.land + Vector3(0, 0.03f, 0)));
				p.node = mi;
				D.puddles.push_back(p);
				D.puddles_made++;
				defend_sfx("goop_splat");
				combat_->puff(s.land + Vector3(0, 0.2f, 0), g.sticky ? Color(0.75f, 0.45f, 1.0f) : Color(0.55f, 1.0f, 0.4f), 14, 2.5f);
				done = true;
			}
		} else {
			if (s.target && D.is_alive(s.target)) {
				const Vector3 to = s.target->target_point() - s.pos;
				if (to.length() < s.target->target_radius() + 0.25f) {
					const Vector3 hitp = s.pos;
					if (s.target->siege_hit(s.damage, s.from, TURRET_KNOCK, s.by_player)) {
						D.def_pops++;
						if (DefendItem *o = D.item(s.owner)) {
							o->pops++;
						}
					}
					if (s.burst) {
						for (Monster *m : std::vector<Monster *>(D.alive)) {
							if (m != s.target && m->target_alive() && m->target_point().distance_to(hitp) < blaster_stats(3).burst_r && m->siege_hit(1.0f * s.power, hitp, TURRET_KNOCK, s.by_player)) {
								D.def_pops++;
							}
						}
						combat_->puff(hitp, Color(1.0f, 0.55f, 0.2f), 24, 4.0f);
					} else {
						combat_->puff(hitp, Color(1.0f, 0.6f, 0.25f), 6, 1.6f);
					}
					done = true;
				} else {
					// Homing; a Runner (the Gremlin, role slips_turrets) jinks: an unmanned turret's shot turns after it
					// far more lazily, so a fast one often slips past.
					const float turn = s.target->role().slips_turrets && !s.by_player ? 2.5f : 10.0f;
					s.vel = s.vel.lerp(to.normalized() * SHOT_SPEED, Math::min(1.0f, dt * turn));
				}
			}
			if (!done && s.by_player && (!s.target || !D.is_alive(s.target))) {
				// The kid's shot with nothing to home on (the turret view's, at the crosshair) hits the first monster it
				// meets on its way this step.
				const Vector3 a = s.pos, ab = s.vel * dt;
				const float l2 = Math::max(ab.length_squared(), 1e-8f);
				Monster *met = nullptr;
				float best = 2.0f;
				for (Monster *m : D.alive) {
					if (!m->target_alive()) {
						continue;
					}
					const Vector3 c = m->target_point();
					const float t = Math::clamp((c - a).dot(ab) / l2, 0.0f, 1.0f);
					if ((a + ab * t).distance_to(c) < m->target_radius() + 0.25f && t < best) {
						best = t;
						met = m;
					}
				}
				if (met) {
					const Vector3 hitp = a + ab * best;
					if (met->siege_hit(s.damage, s.from, TURRET_KNOCK, s.by_player)) {
						D.def_pops++;
						if (DefendItem *o = D.item(s.owner)) {
							o->pops++;
						}
					}
					if (s.burst) {
						for (Monster *m : std::vector<Monster *>(D.alive)) {
							if (m != met && m->target_alive() && m->target_point().distance_to(hitp) < blaster_stats(3).burst_r && m->siege_hit(1.0f * s.power, hitp, TURRET_KNOCK, s.by_player)) {
								D.def_pops++;
							}
						}
						combat_->puff(hitp, Color(1.0f, 0.55f, 0.2f), 24, 4.0f);
					} else {
						combat_->puff(hitp, Color(1.0f, 0.6f, 0.25f), 6, 1.6f);
					}
					done = true;
				}
			}
			if (!done) {
				s.pos += s.vel * dt;
				s.life -= dt;
				if (s.vel.length() > 0.01f) {
					s.node->look_at_from_position(s.pos, s.pos - s.vel, std::abs(s.vel.normalized().y) > 0.95f ? Vector3(1, 0, 0) : Vector3(0, 1, 0));
				}
				done = s.life <= 0.0f || s.pos.y < streamer_->ground(s.pos.x, s.pos.z) - 0.2f;
			}
		}
		if (done) {
			s.node->queue_free();
			D.shots[i] = D.shots.back();
			D.shots.pop_back();
		} else {
			++i;
		}
	}
	// Puddles: slow what wades through, sticky ones burn a little.
	for (size_t i = 0; i < D.puddles.size();) {
		DefendPuddle &p = D.puddles[i];
		p.t += dt;
		const float grow = Math::min(1.0f, p.t / 0.25f), fade = Math::clamp((p.life - p.t) / 0.6f, 0.0f, 1.0f);
		const float s = p.r * Math::max(0.01f, Math::min(grow, fade)) * (1.0f + 0.03f * std::sin(p.t * 5.0f));
		Node3D *n = p.node;
		n->set_scale(Vector3(s, 1.0f, s));
		p.tick -= dt;
		const bool burn = p.dps > 0.0f && p.tick <= 0.0f;
		if (burn) {
			p.tick = 1.0f;
		}
		for (Monster *m : std::vector<Monster *>(D.alive)) {
			if (!m->target_alive() || !ground_monster(m) || flat_dist(m->get_global_position(), p.pos) > p.r || std::abs(m->get_global_position().y - p.pos.y) > 1.0f) {
				continue;
			}
			m->siege_slow(1.0f - p.slow, 0.3f, p.sticky);
			if (burn && m->siege_hit(p.dps, p.pos, 0.0f, false)) {
				D.def_pops++;
			}
		}
		if (p.t >= p.life) {
			p.node->queue_free();
			D.puddles[i] = D.puddles.back();
			D.puddles.pop_back();
		} else {
			++i;
		}
	}
	D.items_us = float(Time::get_singleton()->get_ticks_usec() - step_t0);
}

bool FestivalGame::defend_reset_trap(int id) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (!it || it->kind != DefenseKind::SnapTrap || it->trap != DefendItem::SPRUNG) {
		return false;
	}
	it->trap = DefendItem::RESETTING; // (0.5 s for the player)
	it->trap_t = 0.0f;
	it->resets++;
	D.trap_resets++;
	defend_sfx("trap_reset");
	if (Vfx *v = Vfx::get()) {
		v->sparkles(it->pos + Vector3(0, 0.4f, 0), Color(0.5f, 1.0f, 0.85f), 14, 2.0f, 0.8f, 1.0f);
	}
	return true;
}

// ---------------------------------------------------------------- manning and the radial menu
void FestivalGame::defend_man(int id, bool on) {
	Defend &D = *defend_;
	DefendItem *it = D.item(id);
	if (on) {
		if (!it || !it->turret() || !it->model.seat || D.manning >= 0 || it->wrapped) {
			return;
		}
		if (it->crew >= 0 && it->crew < int(D.helpers.size())) {
			// A crew helper on it hops off and finds other work: the kid takes the seat.
			DefendHelper &H = D.helpers[size_t(it->crew)];
			if (H.job >= 0) {
				D.crew_release(H.job);
				H.job = -1;
			}
		}
		D.manning = id;
		it->manned = true;
		it->target = nullptr;
		player_->set_mounted(true); // (the car's seat: the kid sits, the wand does not fire)
		call_audio("play_car_on");
		Array t;
		t.push_back(String("Aim with the mouse or the sticks, {attack} fires where the crosshair points. {jump} or {interact} to get off."));
		call_ui("toast", t);
		D.hush = true;
		return;
	}
	defend_aim_end(); // (the usual camera back, the mouse freed, the crosshair gone)
	if (it) {
		it->manned = false;
		const Vector3 back(-std::sin(it->aim), 0, -std::cos(it->aim));
		Vector3 p = it->pos + back * 1.9f;
		p.y = defend_surface(p.x, p.z, it->pos.y) + 0.3f;
		player_->set_mounted(false);
		player_->teleport(p, it->aim);
	} else {
		player_->set_mounted(false);
	}
	D.manning = -1;
	D.hush = true;
	call_audio("play_car_off");
}

void FestivalGame::defend_radial_open(int id, bool held, int helper) {
	Defend &D = *defend_;
	if (helper >= 0 ? helper >= int(D.helpers.size()) : !D.item(id)) {
		return;
	}
	D.radial = true;
	D.radial_item = helper >= 0 ? -1 : id;
	D.radial_helper = helper;
	D.radial_sel = -1;
	D.radial_release = held;
	player_->set_input_enabled(false);
	if (!D.radial_labels[0]) {
		for (Label3D *&l : D.radial_labels) {
			l = make_label(D.root, 60, Color(1.0f, 0.93f, 0.8f));
		}
	}
	if (D.prompt) {
		D.prompt->set_visible(false);
	}
	call_audio("play_menu");
}

void FestivalGame::defend_radial_close() {
	Defend &D = *defend_;
	if (!D.radial) {
		return;
	}
	D.radial = false;
	D.radial_item = -1;
	D.radial_helper = -1;
	for (Label3D *l : D.radial_labels) {
		if (l) {
			l->set_visible(false);
		}
	}
	player_->set_input_enabled(true);
	D.hush = true;
	D.highlight = -1; // (the bubble comes back)
}

void FestivalGame::defend_radial_choose(int option) {
	Defend &D = *defend_;
	const int id = D.radial_item, helper = D.radial_helper;
	defend_radial_close();
	if (helper >= 0) {
		// A helper's job (Follow up, Crew right, Collect down).
		if (option >= 0 && option < int(HELPER_ROLE_COUNT) && helper < int(D.helpers.size())) {
			D.set_role(helper, option);
			call_audio("play_purchase");
			static const char *ROLES[HELPER_ROLE_COUNT] = { "Follow", "Crew", "Collect" };
			popup(D.helpers[size_t(helper)].node->get_global_position() + Vector3(0, 2.4f, 0), ROLES[option], Color(0.75f, 1.0f, 0.9f), 1.1f, 1.1f);
			defend_roster(true);
		}
		return;
	}
	switch (option) {
		case 0: defend_upgrade(id); break;
		case 1: defend_sell(id); break;
		case 2: defend_move(id); break;
		case 3: defend_man(id, true); break;
		default: break;
	}
}

void FestivalGame::defend_field_step(float dt) {
	Defend &D = *defend_;
	Input *in = Input::get_singleton();
	if (D.hush && !in->is_action_pressed("interact")) {
		D.hush = false;
	}
	// On a turret: left stick aims (camera-relative, with the aim assist), fire is read by the turret, B, jump or X
	// gets off.
	if (D.manning >= 0) {
		DefendItem *it = D.item(D.manning);
		if (!it) {
			defend_man(D.manning, false);
		} else {
			if (it->model.seat) {
				player_->set_global_position(it->model.seat->get_global_position());
				player_->set_facing(it->aim);
			}
			// The turret view (section 14, item 16): the mouse and the sticks aim, the crosshair picks the point and the
			// monster (festival_defend_aim.cpp).
			defend_aim_step(*it, dt);
			if (!menu_open_) {
				if (!D.hush && (in->is_action_just_pressed("interact") || in->is_action_just_pressed("jump") || in->is_action_just_pressed("roll"))) {
					defend_man(it->id, false);
				}
			}
		}
	}
	// The radial menu, one for everything: a defense's Upgrade (up), Sell (right), Move (down), Man (left); a
	// helper's Follow (up), Crew (right), Collect (down). Picked with the stick or WASD.
	if (D.radial) {
		const bool for_helper = D.radial_helper >= 0;
		DefendItem *it = for_helper ? nullptr : D.item(D.radial_item);
		DefendHelper *hp = for_helper && D.radial_helper < int(D.helpers.size()) ? &D.helpers[size_t(D.radial_helper)] : nullptr;
		if ((!it && !hp) || (hp && !hp->node) || menu_open_) {
			defend_radial_close();
			return;
		}
		bool can[4];
		String text[4];
		Vector3 c;
		if (hp) {
			static const char *ROLES[HELPER_ROLE_COUNT] = { "Follow", "Crew", "Collect" };
			for (int k = 0; k < 3; ++k) {
				can[k] = true;
				text[k] = k == hp->role ? vformat("%s\n(now)", ROLES[k]) : String(ROLES[k]);
			}
			can[3] = false;
			text[3] = vformat("%s's job", hp->name);
			c = hp->node->get_global_position() + Vector3(0, 1.3f, 0);
		} else {
			const bool undo = D.phase == Defend::SETUP && it->bought_setup == D.setup_id;
			can[0] = it->tier < 3 && wallet_ >= defense_upgrade_cost(it->kind, it->tier + 1);
			can[1] = true;
			can[2] = D.phase == Defend::SETUP && int(D.kit.size()) < D.kit_cap;
			can[3] = it->turret() && !it->wrapped;
			text[0] = it->tier >= 3 ? String("Upgrade\n(max)") : vformat("Upgrade\n%d candy", defense_upgrade_cost(it->kind, it->tier + 1));
			text[1] = vformat("Sell\n+%d%s", defense_refund(it->spent, undo), undo ? " (undo)" : "");
			text[2] = D.phase == Defend::SETUP ? String("Move") : String("Move\n(setup only)");
			text[3] = it->turret() ? String("Man") : String("-");
			c = it->pos + Vector3(0, it->solid() ? 1.6f : 1.1f, 0);
		}
		const Vector2 stick = in->get_vector("move_left", "move_right", "move_forward", "move_back");
		if (stick.length() > 0.5f) {
			int sel;
			if (std::abs(stick.y) >= std::abs(stick.x)) {
				sel = stick.y < 0.0f ? 0 : 2;
			} else {
				sel = stick.x > 0.0f ? 1 : 3;
			}
			D.radial_sel = can[sel] ? sel : -1;
		}
		Vector3 right(1, 0, 0), up(0, 1, 0);
		if (Camera3D *cam = get_viewport()->get_camera_3d()) {
			right = cam->get_global_transform().basis.get_column(0);
			up = cam->get_global_transform().basis.get_column(1);
		}
		const Vector3 off[4] = { up * 1.1f, right * 1.6f, -up * 0.9f, -right * 1.6f };
		for (int k = 0; k < 4; ++k) {
			Label3D *l = D.radial_labels[k];
			l->set_visible(true);
			l->set_text(text[k]);
			l->set_global_position(c + off[k]);
			const bool sel = D.radial_sel == k;
			l->set_modulate(!can[k] ? Color(0.6f, 0.6f, 0.7f, 0.8f) : sel ? Color(1.0f, 0.82f, 0.3f) : Color(1.0f, 0.93f, 0.8f));
			l->set_font_size(sel ? 76 : 60);
		}
		if (D.radial_release) {
			if (!in->is_action_pressed("interact")) {
				if (D.radial_sel >= 0) {
					defend_radial_choose(D.radial_sel);
					return;
				}
				D.radial_release = false; // let go with nothing picked: it stays open
			}
		} else if (in->is_action_just_pressed("interact") || in->is_action_just_pressed("jump")) {
			if (D.radial_sel >= 0) {
				defend_radial_choose(D.radial_sel);
			} else {
				defend_radial_close();
			}
			return;
		}
		if (in->is_action_just_pressed("roll")) {
			defend_radial_close();
		}
	}
}

} // namespace tot
