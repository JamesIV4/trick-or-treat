// Defend Town Hall, phase 6 (docs/design/defend-town-hall.md, sections 9, 11 and 12): the night's flow.
// Another translation unit of FestivalGame, beside festival_defend.cpp.
//
//   The night       Cozy, Spooky or Nightmare (the hall's hit points and the waves' budget), a 15-wave Night or an
//                   Endless one. Clearing wave 15 wins it: the sky warms to a sunrise, the celebration, then the
//                   results (Keep going starts Endless, Retry night, Main menu). Losing: the hall's lights go out,
//                   the monsters party, and the results fade up ("The monsters are throwing a party in Town Hall.":
//                   Try this wave again, New night, Main menu). Stars by section 12's rules; a retry caps them at 2.
//   The snapshot    At the start of every setup phase the night is written down as plain data (defend_state): the
//                   wallet, the defenses with their tiers, the kit, the helpers and their roles, the hall and its
//                   upgrades, the Hero upgrades, the wave. Retry puts it back (a fresh world on the same seed, the
//                   state applied as the arena loads), and it is the night's save: its own file beside the Defend
//                   profile, never a game slot, never written mid-wave. Continue on the menu card loads it.
//   The profile     Best wave and stars per difficulty, and a first win (Endless from the menu, Nightmare).
//   The warnings    Section 9's table: the first hit's toast and flash, the edge arrow while the hall is hit off
//                   screen, the bar's shake and a little camera shake within 25 m, orange below half with loose
//                   shutters and smoke, red and pulsing below a quarter with the lights flickering. The camera is
//                   never taken away from the kid.

#include "play/festival_defend.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/vfx.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
constexpr int NIGHT_VERSION = 1; // the night's save format (defend_state)
constexpr float RESULTS_AFTER_LOSS = 4.5f; // seconds of the party before the results fade up
constexpr float NEAR = 25.0f; // section 9: the kid this close to the hall feels a hit (the bar shakes, the camera a little)
constexpr float ARROW_FOR = 2.0f; // the edge arrow stays this long after a hit
const char *SKY_PARAMS[4] = { "zenith", "horizon", "cloud_dark", "cloud_light" };
// sky.gdshader's own values (used when a parameter was never set), and the sunrise's.
const Color SKY_DEFAULT[4] = { Color(0.025f, 0.04f, 0.12f), Color(0.16f, 0.14f, 0.33f), Color(0.07f, 0.08f, 0.17f), Color(0.27f, 0.27f, 0.45f) };
const Color SKY_DAWN[4] = { Color(0.24f, 0.26f, 0.52f), Color(1.0f, 0.6f, 0.4f), Color(0.42f, 0.28f, 0.4f), Color(1.0f, 0.74f, 0.62f) };

float flat_distance(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

Color as_color(const Variant &v, const Color &fallback) {
	if (v.get_type() == Variant::COLOR) {
		return Color(v);
	}
	if (v.get_type() == Variant::VECTOR3) {
		const Vector3 p = v;
		return Color(p.x, p.y, p.z);
	}
	return fallback;
}

// The same type as `like` (a vec3 uniform may hold either).
Variant like(const Variant &orig, const Color &c) {
	if (orig.get_type() == Variant::VECTOR3) {
		return Vector3(c.r, c.g, c.b);
	}
	return c;
}

Ref<ShaderMaterial> sky_material(WorldEnvironment *env) {
	if (!env || env->get_environment().is_null() || env->get_environment()->get_sky().is_null()) {
		return Ref<ShaderMaterial>();
	}
	return env->get_environment()->get_sky()->get_material();
}

// A shutter leaf hanging from its top hinge at the origin: louvred, in a frame, two iron straps; x toward `side`.
Ref<Mesh> shutter_leaf(float side, float w, float h) {
	MeshBuilder m;
	const int frame = mat_cell(pal::ROOF_TEAL, mat::WOOD);
	const int louver = mat_cell(pal::HOUSE_TEAL, mat::PLANKS);
	const int iron = mat_cell(pal::IRON, mat::METAL);
	const float s = side;
	m.rounded_box(Vector3(s * w * 0.5f, -h * 0.5f, 0.012f), Vector3(w * 0.5f - 0.02f, h * 0.5f - 0.02f, 0.01f), 0.006f, louver); // the back boards
	for (float x : { 0.045f, w - 0.045f }) {
		m.rounded_box(Vector3(s * x, -h * 0.5f, 0.024f), Vector3(0.045f, h * 0.5f, 0.022f), 0.012f, frame); // the stiles
	}
	for (float y : { 0.045f, h * 0.5f, h - 0.045f }) {
		m.rounded_box(Vector3(s * w * 0.5f, -y, 0.026f), Vector3(w * 0.5f - 0.04f, 0.045f, 0.022f), 0.012f, frame); // the rails
	}
	for (float y = 0.13f; y < h - 0.1f; y += 0.105f) {
		if (std::abs(y - h * 0.5f) < 0.09f) {
			continue;
		}
		m.box(Vector3(s * w * 0.5f, -y, 0.03f), Vector3(w * 0.5f - 0.085f, 0.022f, 0.012f), louver, frame); // a louvre
	}
	for (float y : { 0.2f, h - 0.2f }) {
		m.box(Vector3(s * 0.13f, -y, 0.05f), Vector3(0.13f, 0.022f, 0.008f), iron); // a hinge strap
		m.cylinder(Vector3(s * -0.01f, -y - 0.05f, 0.03f), 0.022f, 0.1f, 6, iron); // its knuckle
	}
	return m.build();
}
} // namespace

String defend_unlock_names(int wave) {
	String names;
	for (int k = 0; k < DEFENSE_KINDS; ++k) {
		const DefenseDef &def = defense_def(DefenseKind(k));
		if (def.unlock == wave) {
			names += (names.is_empty() ? "" : ", ") + String(def.name);
		}
	}
	return names;
}

int FestivalGame::Defend::candy_banked() const {
	int n = candy_base + picked + bonus_paid + early_paid;
	for (const DefendHelper &h : helpers) {
		n += h.banked;
	}
	return n;
}

// ---------------------------------------------------------------- files
String FestivalGame::defend_profile_file() const {
	return defend_profile_path_.is_empty() ? String("user://defend_profile.cfg") : defend_profile_path_;
}

// Beside the profile, named after it (a test's profile gives a test's night): user://defend_night.save.
String FestivalGame::defend_night_path() const {
	const String base = defend_profile_file().get_basename();
	const String swapped = base.replace("defend_profile", "defend_night");
	return (swapped != base ? swapped : base + String("_night")) + String(".save");
}

bool FestivalGame::defend_save_night(const Dictionary &state) {
	Ref<FileAccess> f = FileAccess::open(defend_night_path(), FileAccess::WRITE);
	if (f.is_null()) {
		UtilityFunctions::push_warning("Defend Town Hall: could not write the night to ", defend_night_path());
		return false;
	}
	Dictionary file;
	file["state"] = state;
	file["time"] = Time::get_singleton()->get_unix_time_from_system();
	f->store_var(file); // (binary: every number comes back exactly)
	f->close();
	return true;
}

bool FestivalGame::defend_load_night(Dictionary &state) const {
	const String path = defend_night_path();
	if (!FileAccess::file_exists(path)) {
		return false;
	}
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}
	const Variant v = f->get_var();
	f->close();
	if (v.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary file = v;
	state = file.get("state", Dictionary());
	return int(state.get("version", 0)) == NIGHT_VERSION && state.has("seed") && state.has("wave");
}

// ---------------------------------------------------------------- the night as data
Dictionary FestivalGame::defend_state() const {
	const Defend &D = *defend_;
	Dictionary s;
	s["version"] = NIGHT_VERSION;
	s["seed"] = int64_t(D.seed);
	s["difficulty"] = D.difficulty;
	s["endless"] = D.endless;
	s["won"] = D.won;
	s["retried"] = D.retried;
	s["wave"] = D.wave;
	s["setup_id"] = D.setup_id;
	s["next_item"] = D.next_item;
	s["wallet"] = wallet_;
	s["hall_hp"] = D.hall_hp;
	s["hall_max"] = D.hall_max;
	s["reinforce"] = D.reinforce;
	s["kit_cap"] = D.kit_cap;
	s["bunk"] = D.bunk;
	s["carry_level"] = D.carry_level;
	s["min_frac"] = D.min_frac;
	s["waves_cleared"] = D.waves_cleared;
	s["popped"] = D.popped;
	s["candy"] = D.candy_banked();
	s["reached"] = D.reached;
	s["bell"] = D.bell; // the Town Hall bell (bought, and how charged)
	s["bell_t"] = D.bell_t;
	s["costume"] = worn_costume(); // the kid's own costume (from the Defend profile's unlocked ones)
	Dictionary u;
	u["fire"] = up_.fire;
	u["quick"] = up_.quick;
	u["triple"] = up_.triple;
	u["blast"] = up_.blast;
	u["lid"] = up_.lid;
	u["magnet"] = up_.magnet;
	s["up"] = u;
	Array items;
	for (const DefendItem &it : D.items) {
		if (it.dead) {
			continue;
		}
		Dictionary e;
		e["id"] = it.id;
		e["kind"] = int(it.kind);
		e["tier"] = it.tier;
		e["pos"] = it.pos;
		e["yaw"] = it.yaw;
		e["spent"] = it.spent;
		e["bought_setup"] = it.bought_setup;
		if (it.kind == DefenseKind::Barricade || it.kind == DefenseKind::Decoy) {
			e["hp"] = it.hp; // (a chewed barricade or decoy comes back chewed)
		}
		if (it.kind == DefenseKind::SnapTrap && it.trap != DefendItem::ARMED) {
			e["sprung"] = true; // (a sprung trap comes back sprung: a retry is no free reset)
		}
		if (it.kind == DefenseKind::Mine && it.trap != DefendItem::ARMED) {
			e["fuse"] = it.trap_t; // (a lit fuse still burning; a used mine is gone: dead, not saved)
		}
		if (it.kind == DefenseKind::Taffy && it.uses > 0) {
			e["uses"] = it.uses; // (its wear)
		}
		if ((it.kind == DefenseKind::Boing || it.kind == DefenseKind::Boo) && it.cd > 0.0f) {
			e["cd"] = it.cd; // (a Boing Pad recharging, a Boo Balloon between shouts)
		}
		if (it.wrapped) {
			e["wrap"] = it.wrap_t; // (and a wrapped turret still wrapped; -1: until fixed)
		}
		if (it.gum_t > 0.0f) {
			e["gum"] = it.gum_t; // (gummed: half rate a while yet)
		}
		// (a Porch Lantern's buffs are not kept: defend_lantern_buffs works them out again)
		items.push_back(e);
	}
	s["items"] = items;
	Array kit;
	for (const DefendKitItem &k : D.kit) {
		Dictionary e;
		e["kind"] = int(k.kind);
		e["tier"] = k.tier;
		e["spent"] = k.spent;
		e["bought_setup"] = k.bought_setup;
		kit.push_back(e);
	}
	s["kit"] = kit;
	Array helpers;
	for (const DefendHelper &H : D.helpers) {
		if (!H.node) {
			continue;
		}
		Dictionary e;
		e["costume"] = H.costume;
		e["role"] = H.whistle_role >= 0 ? H.whistle_role : H.role; // (a whistled helper goes back to its job)
		e["pos"] = H.node->get_global_position();
		e["yaw"] = H.node->facing();
		e["post"] = H.post;
		e["carry"] = H.carry;
		helpers.push_back(e);
	}
	s["helpers"] = helpers;
	return s;
}

// ---------------------------------------------------------------- lifecycle
void FestivalGame::defend_flow_begin() {
	Defend &D = *defend_;
	D.difficulty = Math::clamp(defend_difficulty_, 0, DEFEND_DIFFICULTIES - 1);
	D.endless = defend_endless_;
	D.hall_max = D.hall_hp = DEFEND_HALL_HP * defend_difficulty_hall(D.difficulty); // Cozy: twice as strong
	// The sky's and the moon's own colours, for the sunrise to warm and to put back.
	const Ref<ShaderMaterial> sm = sky_material(env_);
	if (sm.is_valid()) {
		for (int k = 0; k < 4; ++k) {
			D.sky_orig[k] = sm->get_shader_parameter(SKY_PARAMS[k]);
			D.sky_base[k] = as_color(D.sky_orig[k], SKY_DEFAULT[k]);
		}
		D.sky_kept = true;
	}
	if (moon_) {
		D.moon_color = moon_->get_color();
		D.moon_energy = float(moon_->get_param(Light3D::PARAM_ENERGY));
	}
	if (defend_restore_.is_empty()) {
		return;
	}
	// A night coming back (retry, Continue): its numbers now, so the arena's first preview is its wave's; its
	// defenses and helpers once the arena has loaded (defend_flow_loaded).
	const Dictionary s = defend_restore_;
	defend_restore_ = Dictionary();
	D.restore = s;
	D.restored = true;
	D.difficulty = Math::clamp(int(s.get("difficulty", D.difficulty)), 0, DEFEND_DIFFICULTIES - 1);
	defend_difficulty_ = D.difficulty;
	D.endless = bool(s.get("endless", false));
	defend_endless_ = D.endless;
	D.won = bool(s.get("won", false));
	D.retried = bool(s.get("retried", false));
	D.min_frac = float(s.get("min_frac", 1.0f));
	D.waves_cleared = int(s.get("waves_cleared", 0));
	D.popped = int(s.get("popped", 0));
	D.candy_base = int(s.get("candy", 0));
	D.reached = int(s.get("reached", 0));
	D.wave = Math::max(1, int(s.get("wave", 1)));
	D.setup_id = int(s.get("setup_id", 1));
	D.next_item = int(s.get("next_item", 1));
	D.timer = D.wave > 1 ? DEFEND_SETUP_TIME : -1.0f;
	wallet_ = Math::max(0, int(s.get("wallet", DEFEND_START_CANDY)));
	D.hall_max = float(s.get("hall_max", D.hall_max));
	D.hall_hp = Math::clamp(float(s.get("hall_hp", D.hall_max)), 1.0f, D.hall_max);
	D.reinforce = int(s.get("reinforce", 0));
	D.kit_cap = int(s.get("kit_cap", DEFEND_KIT));
	D.bunk = int(s.get("bunk", 0));
	D.carry_level = int(s.get("carry_level", 0));
	// The bell as it stood: bought and mid-recharge, or not bought (then nothing of it stands: built again from
	// D.bell as the arena loads, defend_flow_loaded).
	defend_clear_bell();
	D.bell = bool(s.get("bell", false));
	D.bell_t = Math::clamp(float(s.get("bell_t", DEFEND_BELL_RECHARGE)), 0.0f, DEFEND_BELL_RECHARGE);
	// The kid's costume as it was, when the profile still has it unlocked (else the one worn now, if it is; else
	// the Dragon: defend_begin's fallback has already run).
	const String costume = s.get("costume", String());
	if (player_ && !costume.is_empty() && costume != worn_costume() && D.unlocked(costume) && gen_->asset_published(costume)) {
		wear_costume(costume);
	}
	if (player_ && !D.unlocked(worn_costume())) {
		wear_costume("dragon_kid");
	}
	const Dictionary u = s.get("up", Dictionary());
	up_ = Upgrades();
	up_.fire = int(u.get("fire", 0));
	up_.quick = int(u.get("quick", 0));
	up_.triple = int(u.get("triple", 0));
	up_.blast = int(u.get("blast", 0));
	up_.lid = int(u.get("lid", 0));
	up_.magnet = int(u.get("magnet", 0));
	static const float cooldown[3] = { 0.45f, 0.32f, 0.22f };
	player_->set_fire_cooldown(cooldown[Math::clamp(up_.quick, 0, 2)]);
	D.kit.clear();
	const Array kit = s.get("kit", Array());
	for (int64_t i = 0; i < kit.size(); ++i) {
		const Dictionary e = kit[i];
		const int kind = int(e.get("kind", 0));
		if (kind < 0 || kind >= DEFENSE_KINDS) {
			continue;
		}
		DefendKitItem k;
		k.kind = DefenseKind(kind);
		k.tier = Math::clamp(int(e.get("tier", 1)), 1, 3);
		k.spent = int(e.get("spent", 0));
		k.bought_setup = int(e.get("bought_setup", -1));
		D.kit.push_back(k);
	}
	D.kit_sel = 0;
	Array w;
	w.push_back(wallet_);
	call_ui("set_candy", w);
}

void FestivalGame::defend_flow_loaded(Area &a) {
	Defend &D = *defend_;
	defend_find_hall_lights(a);
	defend_build_hall_fx();
	if (D.restored && !D.restore.is_empty()) {
		const Dictionary s = D.restore;
		D.restore = Dictionary();
		// The defenses, each with its own id, tier and what was paid for it; the walk grid once for all of them.
		const Array items = s.get("items", Array());
		bool walls = false;
		for (int64_t i = 0; i < items.size(); ++i) {
			const Dictionary e = items[i];
			const int kind = int(e.get("kind", 0));
			if (kind < 0 || kind >= DEFENSE_KINDS) {
				continue;
			}
			DefendKitItem k;
			k.kind = DefenseKind(kind);
			k.tier = Math::clamp(int(e.get("tier", 1)), 1, 3);
			k.spent = int(e.get("spent", 0));
			k.bought_setup = int(e.get("bought_setup", -1));
			D.next_item = int(e.get("id", D.next_item));
			DefendItem *it = defend_place(k, Vector3(e.get("pos", Vector3())), float(e.get("yaw", 0.0f)), true);
			if (!it) {
				continue;
			}
			if ((it->kind == DefenseKind::Barricade || it->kind == DefenseKind::Decoy) && e.has("hp")) {
				it->hp = Math::clamp(float(e["hp"]), 1.0f, it->hp_max);
			}
			if (it->kind == DefenseKind::SnapTrap && bool(e.get("sprung", false))) {
				it->trap = DefendItem::SPRUNG;
				it->trap_t = 1.0f; // (already down: no slam again)
			}
			if (it->kind == DefenseKind::Mine && e.has("fuse")) {
				it->trap = DefendItem::CLICK; // (the fuse burning on from where it was)
				it->trap_t = Math::max(0.0f, float(e["fuse"]));
			}
			if (it->kind == DefenseKind::Taffy && e.has("uses")) {
				it->uses = Math::max(0, int(e["uses"]));
			}
			if ((it->kind == DefenseKind::Boing || it->kind == DefenseKind::Boo) && e.has("cd")) {
				it->cd = Math::max(0.0f, float(e["cd"]));
			}
			if (it->turret() && e.has("wrap")) {
				// (as it was, without the wrap's puff, popup and sound: defend_wrap's)
				it->wrapped = true;
				it->wrap_t = float(e["wrap"]);
				it->target = nullptr;
			}
			if (it->turret() && e.has("gum")) {
				it->gum_t = Math::max(0.0f, float(e["gum"]));
			}
			if (it->wrapped || it->gum_t > 0.0f) {
				defend_jam_looks(*it);
			}
			walls = walls || it->solid() || it->kind == DefenseKind::Barricade;
		}
		D.next_item = Math::max(D.next_item, int(s.get("next_item", 1)));
		if (walls) {
			defend_rebuild_nav();
		}
		defend_lantern_buffs(); // (the Porch Lanterns' reach over the turrets, worked out again)
		// The helpers, in their order (the index is the monsters' friend id), at work where they stood.
		const Array hs = s.get("helpers", Array());
		for (int64_t i = 0; i < hs.size(); ++i) {
			const Dictionary e = hs[i];
			const String costume = e.get("costume", String());
			const HelperCostume *c = helper_costume(costume);
			if (!c || !gen_->asset_published(costume)) {
				continue;
			}
			DefendHelper &H = D.add_helper(*c, costume);
			const int idx = int(D.helpers.size()) - 1;
			H.node->place(Vector3(e.get("pos", D.door)), float(e.get("yaw", 0.0f)));
			H.mode = DefendHelper::WORK;
			D.set_role(idx, int(e.get("role", HELPER_FOLLOW)));
			DefendHelper &R = D.helpers[size_t(idx)];
			R.post = Vector3(e.get("post", R.post));
			R.carry = Math::clamp(int(e.get("carry", 0)), 0, D.carry_cap_of(idx)); // (the Skeleton's own, bigger cap)
			R.node->set_carry(R.carry, D.carry_cap_of(idx), R.carry > 0);
			// (its costume's perks come with add_helper: the Black Cat's run, as when hired)
		}
		if (D.bell) {
			defend_make_bell(); // (bought before the snapshot: the rope and the cote up again)
		}
		defend_roster(true);
		UtilityFunctions::print(vformat("DEFEND night restored: wave %d (%s%s%s), %d defenses, %d in the kit, %d helpers, wallet %d, hall %.0f/%.0f", D.wave, defend_difficulty_name(D.difficulty),
				D.endless ? ", Endless" : "", D.retried ? ", retried" : "", int(D.items.size()), int(D.kit.size()), int(D.helpers.size()), wallet_, D.hall_hp, D.hall_max));
	}
	defend_setup_began(); // (the night's first setup: its snapshot and save)
	defend_hud(true);
}

void FestivalGame::defend_flow_stop() {
	Defend &D = *defend_;
	if (D.sun > 0.0f) {
		// The sky as it was (the material is the environment's, shared with every mode).
		const Ref<ShaderMaterial> sm = sky_material(env_);
		if (sm.is_valid() && D.sky_kept) {
			for (int k = 0; k < 4; ++k) {
				sm->set_shader_parameter(SKY_PARAMS[k], D.sky_orig[k]);
			}
		}
		if (moon_) {
			moon_->set_color(D.moon_color);
			moon_->set_param(Light3D::PARAM_ENERGY, D.moon_energy);
		}
	}
}

// ---------------------------------------------------------------- the hall's lights and its overlay
void FestivalGame::defend_find_hall_lights(Area &a) {
	Defend &D = *defend_;
	D.hall_lights.clear();
	D.hall_light_energy.clear();
	Node *lights = a.gen ? a.gen->find_child("Lights", true, false) : nullptr;
	if (!lights) {
		return;
	}
	const Rect2 over = D.layout.steps_rect.grow(1.5f);
	for (int64_t i = 0; i < lights->get_child_count(); ++i) {
		OmniLight3D *o = Object::cast_to<OmniLight3D>(lights->get_child(i));
		if (!o) {
			continue;
		}
		const Vector3 p = o->get_global_position();
		if (over.has_point(Vector2(p.x, p.z)) && p.y < D.hall.y + 30.0f) {
			D.hall_lights.push_back(ObjectID(o->get_instance_id()));
			D.hall_light_energy.push_back(float(o->get_param(Light3D::PARAM_ENERGY)));
		}
	}
}

void FestivalGame::defend_build_hall_fx() {
	Defend &D = *defend_;
	if (D.hall_fx) {
		return;
	}
	const Ref<Material> toon = gen_->get_toon_material();
	D.hall_fx = memnew(Node3D);
	D.hall_fx->set_name("HallWarnings");
	D.root->add_child(D.hall_fx);
	D.hall_fx->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), D.layout.hall_yaw), D.hall));
	// The panes: dark (lights out, a flicker), bright (the first hit's flash).
	for (int k = 0; k < 2; ++k) {
		MeshBuilder m;
		defend_hall_panes(m, k == 0 ? int(pal::SHADOW_NAVY) : int(pal::GLOW_WHITE));
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_name(k == 0 ? "DarkPanes" : "FlashPanes");
		mi->set_mesh(m.build());
		mi->set_material_override(toon);
		mi->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		mi->set_visible(false);
		D.hall_fx->add_child(mi);
		(k == 0 ? D.dark_panes : D.flash_panes) = mi;
	}
	// The end walls' shutters, hanging true until the hall is hurt.
	const std::vector<DefendShutterSpot> spots = defend_hall_shutters();
	Ref<Mesh> leaf[2][2]; // [side][storey]
	const int n = int(spots.size());
	for (int i = 0; i < n; ++i) {
		const DefendShutterSpot &sp = spots[size_t(i)];
		const int si = sp.side > 0.0f ? 1 : 0, st = sp.height > 2.2f ? 0 : 1;
		if (leaf[si][st].is_null()) {
			leaf[si][st] = shutter_leaf(sp.side, sp.width, sp.height);
		}
		Defend::Shutter s;
		s.pivot = memnew(Node3D);
		s.pivot->set_transform(sp.hinge);
		D.hall_fx->add_child(s.pivot);
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(leaf[si][st]);
		mi->set_material_override(toon);
		s.pivot->add_child(mi);
		s.rest = sp.hinge;
		s.side = sp.side;
		s.phase = float(i) * 1.7f;
		s.order = (i * 7) % n; // (which work loose first: spread over both walls)
		D.shutters.push_back(s);
	}
}

// ---------------------------------------------------------------- the setup phase
void FestivalGame::defend_next_setup() {
	Defend &D = *defend_;
	D.wave++;
	D.phase = Defend::SETUP;
	D.setup_id++; // (a sale in this setup of something bought in it is an undo)
	D.timer = DEFEND_SETUP_TIME;
	D.sun_want = 0.0f; // (after a sunrise, Endless goes back to the night)
	defend_preview(); // the next wave's beacons and line
	Array b;
	b.push_back(D.wave > DEFEND_NIGHT_WAVES ? vformat("Wave %d (Endless) is coming", D.wave) : vformat("Wave %d of %d is coming", D.wave, DEFEND_NIGHT_WAVES));
	b.push_back(D.next.boss != DefendBoss::None ? vformat("%s is coming! Watch the tall beacon.", boss_stats(D.next.boss).name)
												 : String("Get ready, or press {interact} at the flag to start early for a bonus."));
	call_ui("banner", b);
	defend_setup_began();
	defend_hud(true);
}

void FestivalGame::defend_setup_began() {
	Defend &D = *defend_;
	D.snapshot = defend_state();
	D.snapshots++;
	D.saves += defend_save_night(D.snapshot) ? 1 : 0; // (never mid-wave: only here, and the loss marking it)
	// Section 11: "New at the hall" when this wave unlocks a defense (the build menu's lock lifts now).
	if (D.wave > 1 && !(D.restored && D.snapshots == 1)) {
		const String names = defend_unlock_names(D.wave);
		if (!names.is_empty()) {
			Array t;
			t.push_back(vformat("New at the hall: %s!", names));
			call_ui("toast", t);
			D.unlock_toasts++;
			UtilityFunctions::print("DEFEND new at the hall: ", names);
		}
	}
	UtilityFunctions::print(vformat("DEFEND setup %d: snapshot (%d defenses, %d helpers, wallet %d, hall %.0f/%.0f) saved to %s", D.wave, int(D.items.size()), int(D.helpers.size()), wallet_,
			D.hall_hp, D.hall_max, defend_night_path()));
}

// The snapshot changed after it was taken (a costume unlocked: its price paid for good; a costume worn): the
// night's save again. Past the setup it is a retry's save (defend_start_wave's marking kept), and a won night
// that is not going on keeps no save.
void FestivalGame::defend_resave_night() {
	Defend &D = *defend_;
	if (D.snapshot.is_empty() || (D.won && !D.endless)) {
		return;
	}
	if (D.phase == Defend::SETUP) {
		defend_save_night(D.snapshot);
		return;
	}
	Dictionary s = D.snapshot.duplicate(true);
	s["retried"] = true;
	defend_save_night(s);
}

// ---------------------------------------------------------------- win, lose
void FestivalGame::defend_flow_cleared() {
	Defend &D = *defend_;
	D.best_by[D.difficulty] = Math::max(D.best_by[D.difficulty], D.wave);
	D.reached = Math::max(D.reached, D.wave);
	if (D.wave == DEFEND_NIGHT_WAVES && !D.won) {
		// The night is won: the sky warms to a sunrise, and the celebration (fireworks, the callout), bigger.
		D.won = true;
		D.profile_won = true; // (Endless from the menu, and Nightmare)
		D.sun_want = 1.0f;
		Array c;
		c.push_back(String("THE TOWN HALL HOLDS!"));
		c.push_back(5);
		call_ui("callout", c);
		Array b;
		b.push_back(String("Sunrise!"));
		b.push_back(String("The monsters scatter at first light. The night is won!"));
		call_ui("banner", b);
		for (int k = 0; k < 6; ++k) {
			burst_fx(D.hall + Vector3(float(k % 3) * 3.0f - 3.0f, 8.0f + float(k), float(k / 3) * 4.0f - 2.0f), true);
		}
		camera_->shake(0.35f);
		defend_stop_loops(); // (the night is over: no alarm or hum into the sunrise)
		defend_sfx("night_won"); // the sunrise fanfare (in place of wave_clear: defend_wave_cleared)
		defend_record_night();
		if (!D.endless) {
			// The night is over: no save to continue (Keep going writes a new one at wave 16's setup).
			DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(defend_night_path()));
		}
		UtilityFunctions::print(vformat("DEFEND night won (%s%s): %d stars, hall lowest %.0f%%", defend_difficulty_name(D.difficulty), D.endless ? ", Endless goes on" : "",
				defend_stars(D.reached, true, D.min_frac, D.retried), D.min_frac * 100.0f));
	}
	defend_save_profile();
}

void FestivalGame::defend_flow_lost() {
	Defend &D = *defend_;
	D.reached = Math::max(D.reached, D.wave);
	D.warn = 3;
	defend_record_night();
	// The night's save stays (Continue from the menu), but now counts as trying this wave again.
	if (!D.snapshot.is_empty()) {
		Dictionary s = D.snapshot.duplicate(true);
		s["retried"] = true;
		defend_save_night(s);
	}
	// (night_lost and stop_loops: defend_lost, just before this)
}

void FestivalGame::defend_record_night() {
	Defend &D = *defend_;
	const int stars = defend_stars(D.reached, D.won, D.min_frac, D.retried);
	D.stars_by[D.difficulty] = Math::max(D.stars_by[D.difficulty], stars);
	D.stars = Math::max(D.stars, stars);
	defend_save_profile();
}

void FestivalGame::defend_show_results() {
	Defend &D = *defend_;
	if (D.results) {
		return;
	}
	D.results = true;
	defend_stop_loops(); // (no alarm or hum under the results; defend_sound_step starts none while they are up)
	// Off whatever the kid was on; the world goes on behind (the monsters' party, the sunrise).
	if (D.manning >= 0) {
		defend_man(D.manning, false);
	}
	if (D.build) {
		defend_build_enter(false);
	}
	if (D.radial) {
		defend_radial_close();
	}
	if (D.menu) {
		Array no;
		no.push_back(false);
		call_ui("_close_menu", no);
		D.menu = false;
		D.helpers_panel = false;
	}
	const bool won = D.phase == Defend::WON;
	const int stars = defend_stars(D.reached, D.won, D.min_frac, D.retried);
	Dictionary r;
	r["won"] = won;
	r["title"] = won ? String("The Town Hall holds!") : String("The monsters are throwing a party in Town Hall.");
	r["sub"] = won ? String("The sun is up and the monsters have scattered.") : vformat("They got in on wave %d.", D.wave);
	r["waves"] = D.waves_cleared;
	r["hall"] = int(std::ceil(D.hall_hp));
	r["hall_max"] = int(D.hall_max);
	r["candy"] = D.candy_banked();
	r["popped"] = D.popped;
	r["stars"] = stars;
	r["retried"] = D.retried;
	r["difficulty"] = String(defend_difficulty_name(D.difficulty));
	r["best"] = D.best_by[D.difficulty];
	r["endless"] = D.endless;
	Array opts;
	auto opt = [&](const char *id, const String &label) {
		Array o;
		o.push_back(String(id));
		o.push_back(label);
		opts.push_back(o);
	};
	if (won) {
		opt("endless", "Keep going (Endless)");
		opt("retry_night", "Retry night");
	} else {
		if (!D.snapshot.is_empty()) {
			opt("retry_wave", "Try this wave again");
		}
		opt("new_night", "New night");
	}
	opt("main_menu", "Main menu");
	r["options"] = opts;
	D.results_data = r;
	menu_open_ = true;
	player_->set_input_enabled(false);
	player_->set_spin_hold(false);
	Array a;
	a.push_back(r);
	call_ui("show_defend_results", a);
	UtilityFunctions::print(vformat("DEFEND results (%s): waves cleared %d, hall %d/%d, candy %d, popped %d, %d stars%s", won ? "won" : "lost", D.waves_cleared, int(r["hall"]), int(D.hall_max),
			int(r["candy"]), D.popped, stars, D.retried ? " (retried: at most 2)" : ""));
}

// ---------------------------------------------------------------- hud.gd's choices
void FestivalGame::on_defend_choice(String id) {
	get_tree()->set_pause(false);
	menu_open_ = false;
	menu_closed_frame_ = Engine::get_singleton()->get_process_frames();
	player_->set_input_enabled(true);
	if (!defend_) {
		return;
	}
	Defend &D = *defend_;
	D.results = false;
	UtilityFunctions::print("DEFEND results choice: ", id);
	if (id == "endless" && D.phase == Defend::WON) {
		D.endless = true; // Keep going: the night goes on, a boss every fifth wave, the budget growing
		defend_next_setup();
		return;
	}
	if (id == "retry_wave" && !D.snapshot.is_empty()) {
		// The snapshot from the start of this wave's setup, on the same seed (the same waves); at most 2 stars now.
		Dictionary s = D.snapshot.duplicate(true);
		s["retried"] = true;
		defend_restore_ = s;
		defend_restart_seed_ = int64_t(s.get("seed", 0));
		defend_restart_ = true;
		return;
	}
	if (id == "retry_night" || id == "new_night" || id == "retry_wave") {
		defend_restore_ = Dictionary();
		defend_restart_seed_ = 0;
		defend_restart_ = true; // (the same difficulty)
		return;
	}
	if (id == "main_menu") {
		on_pause_choice("main_menu");
	}
}

Dictionary FestivalGame::defend_menu_info() {
	Dictionary d;
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	const bool ok = cfg->load(defend_profile_file()) == OK;
	const auto get = [&](const String &key, const Variant &def) { return ok ? cfg->get_value("profile", key, def) : def; };
	d["won"] = bool(get("won", false));
	d["waves_total"] = int(get("waves_cleared_total", 0));
	d["difficulty"] = Math::clamp(int(get("difficulty", DEFEND_SPOOKY)), 0, DEFEND_DIFFICULTIES - 1);
	Array best, stars, names;
	for (int k = 0; k < DEFEND_DIFFICULTIES; ++k) {
		const String n = String(defend_difficulty_name(k));
		names.push_back(n);
		best.push_back(int(get("best_wave_" + n.to_lower(), 0)));
		stars.push_back(int(get("stars_" + n.to_lower(), 0)));
	}
	d["names"] = names;
	d["best"] = best;
	d["stars"] = stars;
	Dictionary s;
	if (defend_load_night(s)) {
		Dictionary sv;
		sv["wave"] = int(s.get("wave", 1));
		sv["difficulty"] = int(s.get("difficulty", DEFEND_SPOOKY));
		sv["endless"] = bool(s.get("endless", false));
		sv["retried"] = bool(s.get("retried", false));
		d["save"] = sv;
	}
	return d;
}

void FestivalGame::on_defend_start(String choice, int difficulty) {
	const Dictionary info = defend_menu_info();
	const bool won = bool(info.get("won", false));
	difficulty = Math::clamp(difficulty, 0, DEFEND_DIFFICULTIES - 1);
	if (difficulty == 2 && !won) {
		difficulty = DEFEND_SPOOKY; // (Nightmare comes with a first win)
	}
	defend_difficulty_ = difficulty;
	defend_endless_ = choice == "endless" && won;
	defend_restore_ = Dictionary();
	int64_t seed = int64_t(Time::get_singleton()->get_ticks_usec() % 1000000) + 1;
	bool resumed = false;
	if (choice == "continue") {
		Dictionary s;
		if (defend_load_night(s)) {
			defend_restore_ = s;
			seed = int64_t(s.get("seed", seed));
			resumed = true;
		}
	}
	in_menu_ = false;
	menu_open_ = false;
	menu_closed_frame_ = Engine::get_singleton()->get_process_frames();
	camera_->set_attract(false);
	mode_ = 2;
	start_world(seed);
	started_ = true;
	player_->set_input_enabled(true);
	if (defend_) {
		defend_save_profile(); // (the card picks this difficulty again next time)
	}
	Array b;
	if (resumed && defend_) {
		b.push_back(vformat("Wave %d", defend_->wave));
		b.push_back(String("Back at the Town Hall. Get ready!"));
	} else if (defend_endless_) {
		b.push_back(String("Endless night!"));
		b.push_back(String("The monsters never stop coming. How long can you hold?"));
	} else {
		b.push_back(String("Defend Town Hall!"));
		b.push_back(vformat("%s. Press {interact} at the flag when you're ready.", defend_difficulty_name(defend_difficulty_)));
	}
	call_ui("banner", b);
	UtilityFunctions::print(vformat("DEFEND start from the menu: %s, %s%s", choice, defend_difficulty_name(defend_difficulty_), resumed ? " (a saved night)" : ""));
}

// ---------------------------------------------------------------- the frame: warnings, the sunrise, the results
void FestivalGame::defend_flow_hit(const Vector3 &from) {
	(void)from;
	Defend &D = *defend_;
	D.since_hit = 0.0f;
	if (flat_distance(player_->get_global_position(), D.hall) < NEAR) {
		D.near_t = 0.3f; // the bar shakes (the camera's little shake is defend_hall_hit's)
		D.near_hits++;
	} else {
		D.far_hits++;
	}
	if (!D.hit_this_wave) {
		D.first_flash = 1.6f; // the first hit of a wave: the bar and the windows flash (the toast and the bell: defend_hall_hit)
		D.first_flashes++;
	}
	// (the clang, hall_hit, and the first hit's two night_bells: defend_hall_hit)
}

void FestivalGame::defend_flow_step(float dt) {
	Defend &D = *defend_;
	D.since_hit += dt;
	D.first_flash = Math::max(0.0f, D.first_flash - dt);
	D.near_t = Math::max(0.0f, D.near_t - dt);
	const float frac = D.hall_hp / Math::max(1.0f, D.hall_max);
	int warn = frac < 0.25f ? 2 : frac < 0.5f ? 1 : 0;
	if (D.phase == Defend::LOST) {
		warn = 3;
	} else if (D.phase == Defend::WON) {
		warn = 0;
	}
	// (the alarm loop below a quarter, hall_alarm: defend_sound_step, so a repair stops it)
	D.warn = warn;
	// The edge arrow: the hall hit lately and off screen (its direction from the screen's middle).
	D.arrow_on = false;
	if (D.since_hit < ARROW_FOR && warn < 3) {
		Viewport *vp = get_viewport();
		Camera3D *cam = vp ? vp->get_camera_3d() : nullptr;
		if (cam) {
			const Vector3 at = D.hall + Vector3(0, 4.0f, 0);
			const Vector2 size = vp->get_visible_rect().size;
			const float m = Math::min(size.x, size.y) * 0.06f;
			Vector2 dir;
			bool off = cam->is_position_behind(at);
			if (off) {
				const Vector3 l = cam->get_global_transform().affine_inverse().xform(at);
				dir = Vector2(l.x, -l.y);
			} else {
				const Vector2 sp = cam->unproject_position(at);
				off = sp.x < m || sp.y < m || sp.x > size.x - m || sp.y > size.y - m;
				dir = sp - size * 0.5f;
			}
			if (off) {
				D.arrow_on = true;
				D.arrow_angle = dir.length() > 1e-3f ? dir.angle() : float(Math_PI) * 0.5f;
				D.arrow_seen++;
			}
		}
	}
	// The hall's lights: steady, flickering below a quarter, out once it has fallen.
	float k = 1.0f;
	if (warn == 3) {
		k = D.timer < 0.7f && std::fmod(D.timer, 0.22f) < 0.09f ? 0.5f : 0.0f; // a last sputter, then out
	} else if (warn == 2) {
		D.flicker_t -= dt;
		if (D.flicker_t <= 0.0f) {
			const bool dip = UtilityFunctions::randf() < 0.3f;
			D.flicker_t = dip ? float(UtilityFunctions::randf_range(0.05, 0.16)) : float(UtilityFunctions::randf_range(0.18, 0.6));
			D.flicker_v = dip ? 0.08f : float(UtilityFunctions::randf_range(0.6, 1.0));
			D.flickers += dip ? 1 : 0;
		}
		k = D.flicker_v;
	}
	for (size_t i = 0; i < D.hall_lights.size(); ++i) {
		if (OmniLight3D *o = Object::cast_to<OmniLight3D>(ObjectDB::get_instance(D.hall_lights[i]))) {
			o->set_param(Light3D::PARAM_ENERGY, D.hall_light_energy[i] * k);
		}
	}
	if (D.dark_panes) {
		D.dark_panes->set_visible(k < 0.2f);
	}
	if (D.flash_panes) {
		D.flash_panes->set_visible(D.first_flash > 0.0f && std::fmod(D.first_flash, 0.4f) > 0.2f && k >= 0.2f);
	}
	// The shutters: half of them work loose below half, all below a quarter (and they swing).
	const int loose = warn == 0 ? 0 : warn == 1 ? int(D.shutters.size()) / 2 : int(D.shutters.size());
	int hanging = 0;
	for (Defend::Shutter &s : D.shutters) {
		const float want = s.order < loose ? 1.0f : 0.0f;
		s.loose = Math::move_toward(s.loose, want, dt * (want > s.loose ? 1.6f : 0.8f));
		s.phase += dt * (1.2f + 0.25f * float(s.order % 3));
		hanging += s.loose > 0.5f ? 1 : 0;
		if (s.loose <= 0.0f) {
			s.pivot->set_transform(s.rest);
			continue;
		}
		const float swing = std::sin(s.phase) * (warn >= 2 ? 0.09f : 0.04f);
		const float angle = s.loose * (0.3f + 0.05f * float(s.order % 3)) + s.loose * swing;
		s.pivot->set_transform(Transform3D(s.rest.basis * Basis(Vector3(0, 0, 1), -s.side * angle) * Basis(Vector3(1, 0, 0), -0.1f * s.loose), s.rest.origin));
	}
	D.loose_most = Math::max(D.loose_most, hanging);
	// A little smoke off the roof below half (more below a quarter).
	if (warn >= 1 && warn <= 2) {
		D.smoke_t -= dt;
		if (D.smoke_t <= 0.0f) {
			D.smoke_t = warn >= 2 ? 0.35f : 0.8f;
			static const Vector3 ROOF[3] = { Vector3(-5.0f, 9.8f, -2.0f), Vector3(5.5f, 9.8f, 1.5f), Vector3(-2.2f, 9.8f, 3.0f) };
			const Vector3 at = D.hall + Basis(Vector3(0, 1, 0), D.layout.hall_yaw).xform(ROOF[D.smoke_puffs % 3]);
			if (Vfx *v = Vfx::get()) {
				v->smoke(at, Color(0.42f, 0.4f, 0.46f), warn >= 2 ? 1.5f : 1.0f, warn >= 2 ? 4 : 3);
			}
			D.smoke_puffs++;
		}
	}
	// The sunrise: the sky and the moon's light warm (and cool again as Endless goes on).
	if (D.sun != D.sun_want) {
		D.sun = Math::move_toward(D.sun, D.sun_want, dt * (D.sun_want > D.sun ? 0.3f : 0.1f));
		const float s = D.sun * D.sun * (3.0f - 2.0f * D.sun);
		const Ref<ShaderMaterial> sm = sky_material(env_);
		if (sm.is_valid() && D.sky_kept) {
			for (int i = 0; i < 4; ++i) {
				sm->set_shader_parameter(SKY_PARAMS[i], D.sun <= 0.0f ? D.sky_orig[i] : like(D.sky_orig[i], D.sky_base[i].lerp(SKY_DAWN[i], s)));
			}
		}
		if (moon_) {
			moon_->set_color(D.moon_color.lerp(Color(1.0f, 0.8f, 0.6f), s));
			moon_->set_param(Light3D::PARAM_ENERGY, D.moon_energy * (1.0f + 0.35f * s));
		}
	}
	// The loss sequence: the party, then the results fade up.
	if (D.phase == Defend::LOST && !D.results && D.timer >= RESULTS_AFTER_LOSS) {
		defend_show_results();
	}
}

void FestivalGame::defend_flow_hud(Dictionary &d) {
	Defend &D = *defend_;
	d["endless"] = D.endless || D.wave > DEFEND_NIGHT_WAVES;
	d["night_waves"] = DEFEND_NIGHT_WAVES;
	if (D.phase == Defend::SETUP && D.next_ok) {
		d["left"] = D.next.monsters; // (setup: how many are coming)
	}
	d["near"] = D.near_t > 0.0f;
	d["first"] = D.first_flash > 0.0f;
	d["arrow"] = D.arrow_on;
	d["arrow_angle"] = D.arrow_angle;
	d["warn"] = D.warn;
	d["difficulty"] = String(defend_difficulty_name(D.difficulty));
}

} // namespace tot
