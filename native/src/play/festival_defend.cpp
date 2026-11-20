// Defend Town Hall (game mode 2; docs/design/defend-town-hall.md). Another translation unit of FestivalGame,
// like festival_showcase.cpp and festival_doortest.cpp: everything the mode owns lives in Defend.
//
// Phases 0 and 1 (this file): the arena is region (0, 0) of a world that is woods everywhere else (WorldPlan's
// defend flag), for now a stock town whose square's gazebo stands in for the Town Hall. No Infestation is
// built there (no nests, vines, travel gate or cart), the shops hand out nothing (no doorbells, no placed
// candy) and nothing is saved, except the small Defend profile in its own file.
//
// The siege core: the walk grid (NavGrid) and a flow field from the ring round the hall outward; the wave
// director (play/defend_waves.h) sends groups of monsters from the town's road ends, each a MonsterSiege
// marcher; the hall's hit points, its first-hit warning and the loss; the start flag in the forecourt and
// the interact button (X / E) with section 10's priority rules; a minimal HUD (hud.gd set_defend).

#include "play/festival_defend.h"
#include "core/fonts.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "gen/context.h"
#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/candy_field.h"
#include "play/combat.h"
#include "play/defend_waves.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
#include "play/nav_grid.h"
#include "play/vfx.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
constexpr float GAZEBO_R = 3.0f; // town.cpp place_town_square: the gazebo's radius
constexpr float HALL_R = GAZEBO_R + 0.2f; // its deck (the hall's footprint for now)
constexpr float MAX_MARCH = 65.0f; // walking metres from a spawn point to the hall at most (section 2: 55-65 m)
constexpr float SPAWN_SPACING = 12.0f;
constexpr float REACH = 2.2f; // section 10: highlighted = the nearest interactable within 2.2 m, roughly in front
constexpr float DANGER = 2.5f; // a live monster this close: X spins (unless the thing is urgent)
constexpr float LEASH = 110.0f; // the arena stays loaded (it drops at 175 m from its footprint)
const char *PROFILE_DEFAULT = "user://defend_profile.cfg";

float flat_distance(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}
} // namespace

// ---------------------------------------------------------------- lifecycle
void FestivalGame::defend_begin(int64_t seed) {
	defend_stop();
	defend_ = new Defend();
	Defend &D = *defend_;
	D.seed = uint64_t(seed);
	D.wave = defend_first_wave_;
	D.timer = D.wave > 1 ? DEFEND_SETUP_TIME : -1.0f; // wave 1 has no timer: it starts at the flag
	D.profile_path = defend_profile_path_.is_empty() ? String(PROFILE_DEFAULT) : defend_profile_path_;
	defend_load_profile();
	// A night is its own game (section 8): its own wallet and Hero upgrades, nothing carried in.
	wallet_ = defend_candy_ >= 0 ? defend_candy_ : DEFEND_START_CANDY;
	up_ = Upgrades();
	D.root = memnew(Node3D);
	D.root->set_name("DefendTownHall");
	add_child(D.root);
	D.world = mworld_;
	D.world.player_pos = [this]() { return defend_ && defend_->ignore_player ? Vector3(0, -1000.0f, 0) : player_->get_global_position(); };
	D.world.drop_candy = [this](const Vector3 &p, int count) {
		// The tier's drop (section 3: 3, 14, 40, a boss 150 to 400; 40 s on the ground). A spill makes at most a
		// dozen pieces (300 candy at most): a big drop goes in several.
		for (int left = count; left > 0; left -= 300) {
			loose_->spill(p, Math::min(left, 300), false);
		}
		if (defend_) {
			defend_->candy_dropped += count;
			defend_->wave_candy += count;
		}
	};
	D.world.route = [this](const Vector3 &from, const Vector3 &to, std::vector<Vector3> &path) { return defend_ && defend_->nav.route(from, to, path); };
	D.world.event = [this](const char *e, const Vector3 &p) {
		if (defend_ && String(e) == "monster_die") {
			defend_->popped++;
		}
		if (defend_ && String(e) == "boss_land") {
			// A boss's footfall: the ground shakes for anyone near.
			const float d = flat_distance(player_->get_global_position(), p);
			if (d < 30.0f) {
				camera_->shake(0.35f * (1.0f - d / 30.0f));
			}
		}
		monster_event(e, p);
	};
	D.siege.hall_radius = HALL_R;
	D.siege.hall_damage = DEFEND_NORMAL_HALL_DAMAGE;
	D.siege.flow = [this](const Vector3 &pos, const Vector3 &fallback) { return defend_ ? defend_->flow.next(pos, fallback) : fallback; };
	D.siege.hit_hall = [this](const Vector3 &from, float damage, MonsterType type) { defend_hall_hit(from, damage, type); };
	defend_monsters_begin(); // phase 5: the role and boss hooks, the health bars' material
}

// Monsters, flag and director go (start_world, _exit_tree). The monsters stop at once: nothing of theirs may
// run against the freed Defend before the tree deletes them at the end of the frame.
void FestivalGame::defend_stop() {
	if (!defend_) {
		return;
	}
	for (Monster *m : defend_->alive) {
		m->on_gone = nullptr;
		m->set_siege(nullptr);
		m->set_physics_process(false);
		m->set_process(false);
	}
	if (defend_->root) {
		defend_->root->queue_free();
	}
	if (player_) {
		player_->set_spin_hold(false);
	}
	delete defend_;
	defend_ = nullptr;
}

Vector3 FestivalGame::defend_spawn_point() const {
	if (defend_ && defend_->arena) {
		return defend_->kid;
	}
	return streamer_->plan().region(0, 0).spawn;
}

float FestivalGame::defend_spawn_yaw() const {
	return defend_ && defend_->arena ? defend_->kid_yaw : streamer_->plan().region(0, 0).spawn_yaw;
}

void FestivalGame::defend_area_unloading(Area &a) {
	if (defend_ && a.key == defend_->key) {
		defend_->loaded = false; // (the grid, the field and the hall are copies: the night goes on)
	}
}

// The arena attached: the hall, the walk grid and its flow field, the spawn points, the flag. Everything is
// copied out of the area (it may unload; it is never kept by pointer).
void FestivalGame::defend_area_loaded(Area &a) {
	if (CandyField *cf = a.gen->candy_field()) {
		cf->set_visible(false); // the shops are boarded up for the night: no placed candy
	}
	if (!defend_ || a.key != WorldStreamer::area_key(0, 0)) {
		return;
	}
	Defend &D = *defend_;
	D.key = a.key;
	D.loaded = true;
	if (D.arena) {
		return; // a re-attach: everything is kept
	}
	const GenContext &ctx = *a.gen->context();
	Vector3 local, fwd;
	D.square = ctx.square.valid;
	if (ctx.square.valid) {
		// The gazebo's centre and the way its opening faces (toward the street), as place_town_square builds it.
		const Lot &A = ctx.square.area;
		const float gz = Math::max(ctx.square.pad_z - GAZEBO_R - 0.6f, -A.depth + GAZEBO_R + 2.6f);
		local = A.xf.xform(Vector3(0, 0, gz));
		fwd = A.xf.basis.xform(Vector3(0, 0, 1));
	} else {
		local = ctx.spawn; // (no square: the hall is the spot in the street the kid would spawn on)
		fwd = Vector3(std::sin(ctx.spawn_yaw), 0, std::cos(ctx.spawn_yaw));
		UtilityFunctions::print("DEFEND warning: the arena town has no square; the hall stands in the street");
	}
	fwd.y = 0.0f;
	fwd = fwd.normalized();
	D.fwd = fwd;
	D.hall = a.to_world(local);
	D.hall.y = streamer_->ground(D.hall.x, D.hall.z);
	const Vector3 side(-fwd.z, 0, fwd.x);
	D.flag = D.hall + fwd * (GAZEBO_R + 2.3f);
	D.flag.y = streamer_->ground(D.flag.x, D.flag.z);
	D.kid = D.hall + fwd * (GAZEBO_R + 4.9f) + side * 1.3f;
	D.kid.y = streamer_->ground(D.kid.x, D.kid.z);
	const Vector3 look = D.flag - D.kid;
	D.kid_yaw = std::atan2(look.x, look.z);
	D.siege.hall = D.hall;
	// The walk grid (as an Infestation builds it) and the field from the ring round the gazebo's deck (blocked).
	D.nav.build(ctx, a.plan);
	D.flow.build(D.nav, D.hall, HALL_R, HALL_R + 1.8f);
	// Spawn points: the town's road ends (ports, dead ends, turning circles), walked in along their road until
	// they are no more than MAX_MARCH from the hall.
	for (const Road &R : ctx.roads.roads) {
		for (bool at_end : { true, false }) {
			if ((at_end ? R.end_kind : R.start_kind) == RoadEnd::Junction) {
				continue;
			}
			const float s0 = at_end ? R.s_end() : R.s_begin(), s1 = at_end ? R.s_begin() : R.s_end();
			const float step = s1 > s0 ? 2.0f : -2.0f;
			Vector3 best;
			float best_walk = FlowField::UNREACHED, end_walk = FlowField::UNREACHED;
			for (float s = s0; step > 0.0f ? s <= s1 : s >= s1; s += step) {
				const Vector3 p = a.to_world(R.at(s));
				const float w = D.flow.distance(p);
				if (s == s0) {
					end_walk = w;
				}
				if (w < best_walk) {
					best_walk = w;
					best = p;
				}
				if (w <= MAX_MARCH) {
					break;
				}
			}
			if (best_walk >= FlowField::UNREACHED || best_walk < 20.0f) {
				continue; // cut off, or a road end right by the hall
			}
			bool close = false;
			for (const Vector3 &q : D.spawns) {
				close = close || flat_distance(q, best) < SPAWN_SPACING;
			}
			if (close) {
				continue;
			}
			best.y = streamer_->ground(best.x, best.z);
			D.spawns.push_back(best);
			D.spawn_walk.push_back(best_walk);
			D.spawn_end_walk.push_back(end_walk);
		}
	}
	if (D.spawns.empty()) {
		// (never seen: a hall with no road end round it) monsters come from the far side of the square.
		D.spawns.push_back(D.hall + fwd * 40.0f);
		D.spawn_walk.push_back(D.flow.distance(D.spawns.back()));
		D.spawn_end_walk.push_back(D.spawn_walk.back());
	}
	D.flag_node = defend_make_flag();
	D.root->add_child(D.flag_node);
	D.flag_node->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), std::atan2(fwd.x, fwd.z)), D.flag)); // (the pennant's face to the street)
	D.arena = true;
	defend_avenues(); // phase 5: the three boss avenues
	defend_preview(); // and the first wave's beacons and "Next:" line
	String sp;
	for (size_t i = 0; i < D.spawns.size(); ++i) {
		sp += vformat(" %.0fm(end %.0fm)", D.spawn_walk[i], D.spawn_end_walk[i] >= FlowField::UNREACHED ? -1.0f : D.spawn_end_walk[i]);
	}
	UtilityFunctions::print(vformat("DEFEND arena %s: hall at (%.1f, %.1f) %s, walk grid %dx%d (%d open), flow %d goal cells, %d reachable; %d spawn points, walk to the hall:%s",
			String(a.plan.name.c_str()), D.hall.x, D.hall.z, D.square ? "(the square's gazebo)" : "(no square)", D.nav.width(), D.nav.height(), D.nav.open_count(), D.flow.goal_cells(),
			D.flow.reachable_cells(), int(D.spawns.size()), sp));
}

// ---------------------------------------------------------------- the start flag
// A tall pennant on a turned pole with a stone footing and a little gold pumpkin finial: the shared palette and
// painted materials, like the town's props. The pennant is its own node so it can sway.
Node3D *FestivalGame::defend_make_flag() {
	Defend &D = *defend_;
	const Ref<Material> toon = gen_->get_toon_material();
	Node3D *root = memnew(Node3D);
	root->set_name("StartFlag");
	MeshBuilder m;
	m.set_ground_ao(true);
	m.cylinder(Vector3(0, 0, 0), 0.46f, 0.16f, 10, mat_cell(pal::STONE, mat::STONE), 0.42f, mat_cell(pal::STONE_LIGHT, mat::STONE));
	m.cylinder(Vector3(0, 0.16f, 0), 0.32f, 0.12f, 10, mat_cell(pal::STONE_LIGHT, mat::STONE), 0.28f);
	m.set_ground_ao(false);
	m.cylinder(Vector3(0, 0.28f, 0), 0.06f, 3.15f, 8, mat_cell(pal::WOOD_DARK, mat::WOOD), 0.045f);
	m.cylinder(Vector3(0, 0.46f, 0), 0.085f, 0.09f, 8, mat_cell(pal::FOIL_GOLD, mat::METAL));
	m.cylinder(Vector3(0, 3.36f, 0), 0.07f, 0.06f, 8, mat_cell(pal::FOIL_GOLD, mat::METAL));
	m.beam(Vector3(0.07f, 0.62f, 0.0f), Vector3(0.07f, 3.3f, 0.0f), 0.018f, 0.018f, mat_cell(pal::ROPE, mat::FABRIC), Vector3(0, 0, 1)); // the halyard
	m.blob(Vector3(0, 3.52f, 0), Vector3(0.14f, 0.11f, 0.14f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1);
	m.cylinder(Vector3(0, 3.6f, 0), 0.022f, 0.08f, 5, pal::STEM_GREEN);
	D.flag_mesh = memnew(MeshInstance3D);
	D.flag_mesh->set_mesh(m.build());
	D.flag_mesh->set_material_override(toon);
	D.flag_mesh->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
	D.flag_mesh->set_instance_shader_parameter("rim_strength", 0.12f);
	D.flag_mesh->set_instance_shader_parameter("keep_visible", 1.0f); // never dithered away by the camera cutout (it stands by the kid's start)
	root->add_child(D.flag_mesh);
	// The pennant: an orange swallowtail (a body and two tails, each convex) with a purple chevron and a cream
	// star at the hoist.
	MeshBuilder p;
	const int cloth = mat_cell(pal::BANNER_ORANGE, mat::FABRIC);
	p.prism_xy({ Vector2(0.0f, 0.0f), Vector2(1.0f, -0.06f), Vector2(1.0f, -0.76f), Vector2(0.0f, -0.82f) }, 0.0f, 0.04f, cloth);
	p.prism_xy({ Vector2(1.0f, -0.06f), Vector2(1.5f, -0.10f), Vector2(1.0f, -0.41f) }, 0.0f, 0.04f, cloth);
	p.prism_xy({ Vector2(1.0f, -0.41f), Vector2(1.5f, -0.72f), Vector2(1.0f, -0.76f) }, 0.0f, 0.04f, cloth);
	p.prism_xy({ Vector2(0.1f, -0.12f), Vector2(0.7f, -0.41f), Vector2(0.1f, -0.70f) }, 0.0f, 0.06f, mat_cell(pal::BANNER_PURPLE, mat::FABRIC));
	p.prism_xy({ Vector2(0.18f, -0.37f), Vector2(0.27f, -0.31f), Vector2(0.36f, -0.37f), Vector2(0.33f, -0.48f), Vector2(0.21f, -0.48f) }, 0.0f, 0.08f, pal::CANDY_CORN_WHITE);
	D.pennant = memnew(Node3D);
	D.pennant->set_position(Vector3(0.06f, 3.3f, 0));
	root->add_child(D.pennant);
	D.pennant_mesh = memnew(MeshInstance3D);
	D.pennant_mesh->set_mesh(p.build());
	D.pennant_mesh->set_material_override(toon);
	D.pennant_mesh->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
	D.pennant_mesh->set_instance_shader_parameter("rim_strength", 0.12f);
	D.pennant_mesh->set_instance_shader_parameter("keep_visible", 1.0f);
	D.pennant->add_child(D.pennant_mesh);
	D.flag_light = memnew(OmniLight3D);
	D.flag_light->set_color(Color(1.0f, 0.72f, 0.38f));
	D.flag_light->set_param(Light3D::PARAM_RANGE, 4.5f);
	D.flag_light->set_param(Light3D::PARAM_ENERGY, 1.1f);
	D.flag_light->set_position(Vector3(0.5f, 3.1f, 0.4f));
	root->add_child(D.flag_light);
	D.flag_prompt = memnew(Label3D);
	D.flag_prompt->set_font(display_font());
	D.flag_prompt->set_billboard_mode(BaseMaterial3D::BILLBOARD_ENABLED);
	D.flag_prompt->set_font_size(64);
	D.flag_prompt->set_outline_size(16);
	D.flag_prompt->set_pixel_size(0.004f);
	D.flag_prompt->set_modulate(Color(1.0f, 0.93f, 0.8f));
	D.flag_prompt->set_outline_modulate(Color(0.15f, 0.05f, 0.25f));
	D.flag_prompt->set_draw_flag(Label3D::FLAG_DISABLE_DEPTH_TEST, true);
	D.flag_prompt->set_position(Vector3(0, 4.05f, 0));
	D.flag_prompt->set_visible(false);
	root->add_child(D.flag_prompt);
	return root;
}

// ---------------------------------------------------------------- the profile
void FestivalGame::defend_load_profile() {
	Defend &D = *defend_;
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	D.costumes = PackedStringArray();
	D.costumes.push_back("kid_pumpkin"); // open from the start (section 7)
	D.costumes.push_back("kid_cat");
	if (cfg->load(D.profile_path) == OK) {
		D.waves_total = int(cfg->get_value("profile", "waves_cleared_total", 0));
		D.best_wave = int(cfg->get_value("profile", "best_wave", 0));
		D.stars = int(cfg->get_value("profile", "stars", 0));
		const PackedStringArray c = cfg->get_value("profile", "costumes_unlocked", D.costumes);
		for (int64_t i = 0; i < c.size(); ++i) {
			if (!D.costumes.has(c[i])) {
				D.costumes.push_back(c[i]);
			}
		}
	}
}

// Written after every cleared wave, so the wave total survives a loss or a quit.
bool FestivalGame::defend_save_profile() {
	Defend &D = *defend_;
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	cfg->set_value("profile", "waves_cleared_total", D.waves_total);
	cfg->set_value("profile", "costumes_unlocked", D.costumes);
	cfg->set_value("profile", "best_wave", D.best_wave);
	cfg->set_value("profile", "stars", D.stars);
	D.profile_ok = cfg->save(D.profile_path) == OK;
	if (!D.profile_ok) {
		UtilityFunctions::push_warning("Defend Town Hall: could not write the profile to ", D.profile_path);
	}
	return D.profile_ok;
}

// ---------------------------------------------------------------- the director
void FestivalGame::defend_start_wave(bool early) {
	Defend &D = *defend_;
	if (D.phase != Defend::SETUP || !D.arena) {
		return;
	}
	if (early && D.timer > 0.0f) {
		// Starting early pays (section 4): 1 candy per second skipped x (1 + wave / 10).
		const int bonus = defend_early_bonus(D.wave, D.timer);
		if (bonus > 0) {
			wallet_ += bonus;
			D.early_paid += bonus;
			popup(D.flag + Vector3(0, 3.0f, 0), vformat("+%d early!", bonus), Color(1.0f, 0.85f, 0.35f), 1.3f, 1.6f);
			Array w;
			w.push_back(wallet_);
			call_ui("set_candy", w);
		}
	}
	D.phase = Defend::WAVE;
	D.timer = 0.0f;
	// The plan the preview showed (the same night and wave always give the same one).
	D.plan = D.next_ok && D.next.wave == D.wave ? D.next : defend_plan_wave(D.wave, int(D.spawns.size()), D.seed, int(D.avenues.size()));
	defend_preview_clear();
	for (auto &row : D.spawned_by) {
		for (int &n : row) {
			n = 0;
		}
	}
	D.leaks = D.wave_candy = D.splits = D.broods = D.heals = D.stomps = D.wraps = D.tramples = D.max_live = 0;
	D.hall_damage_taken = 0.0f;
	D.boss_spawned = DefendBoss::None;
	D.next_group = 0;
	D.hit_this_wave = false;
	D.press_armed = false;
	Array b;
	b.push_back(vformat("Wave %d", D.wave));
	b.push_back(String("Here they come! Hold the Town Hall."));
	call_ui("banner", b);
	call_audio("play_telegraph");
	UtilityFunctions::print(vformat("DEFEND wave %d start%s: %d monsters (budget %d) in %d groups from %d of %d spawn points", D.wave, early ? " (flag)" : "", D.plan.monsters,
			D.plan.budget, int(D.plan.groups.size()), int(D.plan.active.size()), int(D.spawns.size())));
	UtilityFunctions::print(vformat("DEFEND wave %d plan: Normal %d, Big %d, Huge %d, boss %s (avenue %d, %.0f HP)%s%s; peak alive %d (%d upgrades); next line \"%s\"", D.wave, D.plan.by_tier[0],
			D.plan.by_tier[1], D.plan.by_tier[2], D.plan.boss == DefendBoss::None ? "none" : boss_stats(D.plan.boss).name, D.plan.boss_avenue, D.plan.boss_hp, D.plan.rush ? ", rush" : "",
			D.plan.double_groups ? ", double groups" : "", D.plan.peak, D.plan.upgrades, String(defend_wave_summary(D.plan).c_str())));
	defend_hud(true);
}

void FestivalGame::defend_spawn_group(const DefendGroup &g) {
	Defend &D = *defend_;
	if (g.boss != DefendBoss::None && g.avenue >= 0 && !D.avenues.empty()) {
		// A boss: at the head of its avenue, walking it to the hall.
		const int av = g.avenue % int(D.avenues.size());
		defend_spawn_monster(g.members.empty() ? boss_stats(g.boss).type : g.members[0], MonsterTier::Boss, D.avenues[size_t(av)].front(), g.boss, av);
		monster_event("spawn", D.avenues[size_t(av)].front());
		return;
	}
	const Vector3 base = D.spawns[size_t(g.spawn) % D.spawns.size()];
	float ring = 1.4f;
	for (size_t k = 0; k < g.members.size(); ++k) {
		ring = Math::max(ring, 1.4f * tier_stats(g.tier(k)).scale); // (room for the biggest of them)
	}
	for (size_t k = 0; k < g.members.size(); ++k) {
		const float a = float(k) * 2.4f, r = k == 0 ? 0.0f : ring;
		defend_spawn_monster(g.members[k], g.tier(k), base + Vector3(std::cos(a) * r, 0, std::sin(a) * r), g.boss);
	}
	monster_event("spawn", base);
}

void FestivalGame::defend_hall_hit(const Vector3 &from, float damage, MonsterType type) {
	if (!defend_ || defend_->phase == Defend::LOST) {
		return;
	}
	Defend &D = *defend_;
	D.hall_damage_taken += damage;
	if (!D.invulnerable) {
		D.hall_hp = Math::max(0.0f, D.hall_hp - damage);
	}
	D.hall_hits++;
	D.hits_by_type[int(type) % int(MonsterType::Count)]++;
	D.hit_flash = 0.35f;
	if (!D.hit_this_wave) {
		// Section 9: the first hit of a wave rings the bell twice and says so.
		D.hit_this_wave = true;
		Array t;
		t.push_back(String("The Town Hall is under attack!"));
		call_ui("toast", t);
		call_audio("play_bell");
		D.bell2 = 0.5f;
	}
	if (D.clang_t <= 0.0f) {
		D.clang_t = 1.0f; // a clang per hit, at most one a second
		Array a;
		a.push_back(0);
		call_audio("play_hit", a);
	}
	if (flat_distance(player_->get_global_position(), D.hall) < 25.0f) {
		camera_->shake(0.12f);
	}
	(void)from;
	if (D.hall_hp <= 0.0f) {
		defend_lost();
	}
	defend_hud(true);
}

void FestivalGame::defend_wave_cleared() {
	Defend &D = *defend_;
	const float took = D.timer; // (seconds into the wave)
	D.phase = Defend::CLEAR;
	D.timer = DEFEND_CLEAR_TIME;
	const int bonus = defend_clear_bonus(D.wave);
	wallet_ += bonus;
	D.bonus_paid += bonus;
	Array w;
	w.push_back(wallet_);
	call_ui("set_candy", w);
	D.hall_hp = Math::min(D.hall_max, D.hall_hp + D.hall_max * DEFEND_FREE_REPAIR); // the free repair
	D.waves_cleared++;
	D.waves_total++;
	D.best_wave = Math::max(D.best_wave, D.wave);
	defend_save_profile();
	Array c;
	c.push_back(vformat("WAVE %d CLEARED!", D.wave));
	c.push_back(2);
	call_ui("callout", c);
	popup(D.hall + Vector3(0, 5.5f, 0), vformat("+%d", bonus), Color(1.0f, 0.85f, 0.35f), 1.5f, 1.8f);
	call_audio("play_freed");
	for (int k = 0; k < 3; ++k) {
		burst_fx(D.hall + Vector3(k * 1.5f - 1.5f, 7.0f + k, -1.0f + k), true);
	}
	UtilityFunctions::print(vformat("DEFEND wave %d cleared at %.1f s: hall %.0f/%.0f, bonus %d, popped %d, profile waves %d", D.wave, took, D.hall_hp, D.hall_max, bonus, D.popped,
			D.waves_total));
	defend_tally(took);
	defend_hud(true);
}

void FestivalGame::defend_lost() {
	Defend &D = *defend_;
	D.phase = Defend::LOST;
	D.timer = 0.0f;
	D.siege.party = true; // the monsters bounce in celebration
	Array b;
	b.push_back(String("The monsters are throwing a party in Town Hall!"));
	b.push_back(D.waves_cleared > 0 ? vformat("You held it for %d waves tonight. A new night begins...", D.waves_cleared) : String("A new night begins..."));
	call_ui("banner", b);
	call_audio("play_denied");
	camera_->shake(0.5f);
	UtilityFunctions::print(vformat("DEFEND lost on wave %d: %d hits on the hall, %d monsters alive", D.wave, D.hall_hits, D.live()));
	defend_hud(true);
}

void FestivalGame::defend_gather(std::vector<Damageable *> &out) {
	if (!defend_) {
		return;
	}
	for (Monster *m : defend_->alive) {
		if (m->target_alive()) {
			out.push_back(m); // the wave's monsters only: the hall and friendly things are never fire targets
		}
	}
}

void FestivalGame::defend_shop() {
	// The hall menu comes with the build loop (phase 3). Until then the button says where it will be.
	Array t;
	if (defend_ && defend_->arena && flat_distance(player_->get_global_position(), defend_->hall) < HALL_R + 6.0f) {
		t.push_back(String("The Town Hall's shop isn't open yet tonight."));
	} else {
		t.push_back(String("The shop is at the Town Hall."));
	}
	call_ui("toast", t);
	call_audio("play_denied");
}

// ---------------------------------------------------------------- interact (section 10)
// X / E share the button with the tail spin. With something highlighted (the nearest interactable within
// 2.2 m, roughly in front), on the ground and no live monster within 2.5 m, the press interacts (on release)
// and the spin is held back: DragonController::set_spin_hold, every frame, never consuming the press. In the
// air, or with a monster in reach, it spins. J is always spin.
void FestivalGame::defend_interact() {
	Defend &D = *defend_;
	Input *in = Input::get_singleton();
	const Vector3 pp = player_->get_global_position();
	const bool can = !menu_open_ && !in_menu_ && teleport_t_ < 0.0f && player_->get_input_enabled();
	int hl = 0;
	if (can && D.phase == Defend::SETUP && D.flag_node) {
		Vector3 to = D.flag - pp;
		to.y = 0.0f;
		const float d = to.length();
		const bool front = d < 1.0f || player_->facing_dir().dot(to / Math::max(d, 1e-4f)) > 0.2f;
		if (d < REACH && front && std::abs(D.flag.y - pp.y) < 1.5f) {
			hl = 1;
		}
	}
	if (hl != D.highlight) {
		D.highlight = hl;
		if (D.flag_prompt) {
			String text = "{interact}  Start the wave";
			Node *s = get_node_or_null(NodePath("/root/Settings"));
			if (s && s->has_method("prompts")) {
				text = String(s->call("prompts", text));
			}
			D.flag_prompt->set_text(text);
			D.flag_prompt->set_visible(hl == 1);
		}
		const float rim = hl == 1 ? 0.55f : 0.12f; // the outline glow on what X will act on
		D.flag_mesh->set_instance_shader_parameter("rim_strength", rim);
		D.pennant_mesh->set_instance_shader_parameter("rim_strength", rim);
	}
	bool danger = false;
	for (const Monster *m : D.alive) {
		danger = danger || (m->target_alive() && m->get_global_position().distance_to(pp) < DANGER);
	}
	const bool wins = hl != 0 && player_->is_on_floor() && !danger; // (no urgent interactables before phase 3)
	player_->set_spin_hold(wins);
	if (wins && in->is_action_just_pressed("interact")) {
		D.press_armed = true;
	}
	if (D.press_armed && !wins) {
		D.press_armed = false; // walked away or a monster came close: nothing happens on release
	}
	if (D.press_armed && !in->is_action_pressed("interact")) {
		D.press_armed = false; // a tap acts on release (a hold will open the radial menu in phase 3)
		if (hl == 1) {
			call_audio("play_purchase");
			defend_start_wave(true);
		}
	}
}

// ---------------------------------------------------------------- frame
void FestivalGame::defend_step(float dt) {
	Defend &D = *defend_;
	if (!D.arena) {
		return;
	}
	D.hit_flash = Math::max(0.0f, D.hit_flash - dt);
	D.clang_t -= dt;
	if (D.bell2 >= 0.0f) {
		D.bell2 -= dt;
		if (D.bell2 < 0.0f) {
			call_audio("play_bell");
		}
	}
	const Vector3 pp = player_->get_global_position();
	// The arena stays loaded: wandering far off brings the kid back to the square.
	if (!menu_open_ && teleport_t_ < 0.0f && !defend_test_ && flat_distance(pp, D.hall) > LEASH) {
		player_->teleport(D.kid + Vector3(0, 0.4f, 0), D.kid_yaw);
		camera_->snap();
		Array t;
		t.push_back(String("The Town Hall needs you!"));
		call_ui("toast", t);
	}
	switch (D.phase) {
		case Defend::SETUP:
			if (D.timer >= 0.0f) {
				D.timer -= dt;
				if (D.timer <= 0.0f) {
					D.timer = 0.0f;
					defend_start_wave(false);
				}
			}
			break;
		case Defend::WAVE: {
			D.timer += dt;
			int live = D.live();
			while (D.next_group < D.plan.groups.size() && D.plan.groups[D.next_group].at <= D.timer &&
					live + int(D.plan.groups[D.next_group].members.size()) <= DEFEND_MAX_ALIVE) {
				defend_spawn_group(D.plan.groups[D.next_group]);
				live += int(D.plan.groups[D.next_group].members.size());
				D.next_group++;
			}
			if (D.next_group >= D.plan.groups.size() && live == 0 && D.pending.empty()) { // (a popped Big Slime's two halves are still to come)
				defend_wave_cleared();
			}
			break;
		}
		case Defend::CLEAR:
			D.timer -= dt;
			if (D.timer <= 0.0f) {
				D.wave++;
				D.phase = Defend::SETUP;
				D.timer = DEFEND_SETUP_TIME;
				defend_preview(); // the next wave's beacons and line
				Array b;
				b.push_back(vformat("Wave %d is coming", D.wave));
				b.push_back(D.next.boss != DefendBoss::None ? vformat("%s is coming! Watch the tall beacon.", boss_stats(D.next.boss).name)
															 : String("Get ready, or press {interact} at the flag to start early for a bonus."));
				call_ui("banner", b);
				defend_hud(true);
			}
			break;
		case Defend::LOST:
			D.timer += dt;
			if (D.timer > 9.0f && !defend_test_) {
				defend_restart_ = true; // a fresh night (the results screen comes with phase 6)
			}
			break;
	}
	if (defend_) {
		defend_monsters_step(dt);
		defend_interact();
		// The flag: the pennant sways, it glows while it can be pressed.
		D.flag_t += dt;
		if (D.pennant) {
			const float lively = D.phase == Defend::SETUP ? 1.0f : 0.35f;
			D.pennant->set_rotation(Vector3(0, std::sin(D.flag_t * 1.7f) * 0.22f * lively, std::sin(D.flag_t * 2.3f + 0.6f) * 0.04f * lively - (1.0f - lively) * 0.35f));
		}
		if (D.flag_light) {
			const float e = D.phase == Defend::SETUP ? 1.0f + 0.25f * std::sin(D.flag_t * 3.0f) + (D.highlight ? 0.6f : 0.0f) : 0.0f;
			D.flag_light->set_param(Light3D::PARAM_ENERGY, e);
		}
		D.hud_t -= dt;
		if (D.hud_t <= 0.0f) {
			defend_hud(false);
		}
	}
}

void FestivalGame::defend_hud(bool force) {
	Defend &D = *defend_;
	if (!force && D.hud_t > 0.0f) {
		return;
	}
	D.hud_t = 0.1f;
	static const char *PHASES[] = { "setup", "wave", "clear", "lost" };
	int left = D.live();
	for (size_t g = D.next_group; D.phase == Defend::WAVE && g < D.plan.groups.size(); ++g) {
		left += int(D.plan.groups[g].members.size());
	}
	Dictionary d;
	d["wave"] = D.wave;
	d["phase"] = PHASES[int(D.phase)];
	d["timer"] = D.timer;
	d["waiting"] = D.phase == Defend::SETUP && D.timer < 0.0f; // wave 1: no timer, the flag starts it
	d["bonus"] = D.phase == Defend::SETUP && D.timer > 0.0f ? defend_early_bonus(D.wave, D.timer) : 0;
	d["hall"] = D.hall_hp;
	d["hall_max"] = D.hall_max;
	d["hit"] = D.hit_flash > 0.0f;
	d["left"] = left;
	defend_hud_extra(d); // phase 5: the "Next:" line and the boss bar
	Array a;
	a.push_back(d);
	call_ui("set_defend", a);
}

} // namespace tot
