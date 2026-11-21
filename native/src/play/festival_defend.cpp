// Defend Town Hall (game mode 2; docs/design/defend-town-hall.md). Another translation unit of FestivalGame,
// like festival_showcase.cpp and festival_doortest.cpp: everything the mode owns lives in Defend.
//
// The arena is region (0, 0) of a world that is woods everywhere else (WorldPlan's defend flag): the fixed
// crescent map (gen/defend_map.h, phase 2), its Town Hall at the centre, Main Street behind it, the arc of
// boarded-up shops beyond the crescent. No Infestation is built there (no nests, vines, travel gate or cart),
// the shops hand out nothing (no doorbells, no placed candy) and nothing is saved, except the small Defend
// profile in its own file.
//
// The siege core: the walk grid (NavGrid) and a flow field from the ring round the hall's porch outward (the
// footpaths cheaper than the grass); the wave director (play/defend_waves.h) sends groups of monsters from the
// spawn points behind the shops, each a MonsterSiege marcher; the hall's hit points, its first-hit warning and
// the loss; the start flag in the forecourt and the interact button (X / E) with section 10's priority rules;
// a minimal HUD (hud.gd set_defend); the soft wall round the arena.
//
// Phase 3 (festival_defend_build.cpp, play/defenses.h): the hall menu and the night's wallet, the kit, build mode,
// free placement on the map with section 6's forgiving checks, the first four defenses, trap resets, the radial
// menu and manning.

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
constexpr float RING = 2.2f; // the goal ring: open cells within this of the porch's footprint (monsters attack from it)
constexpr float REACH = 2.2f; // section 10: highlighted = the nearest interactable within 2.2 m, roughly in front
constexpr float DANGER = 2.5f; // a live monster this close: X spins (unless the thing is urgent)
constexpr float WALL_HARD = 20.0f; // past the soft wall by this much the kid is brought back to the hall
const char *PROFILE_DEFAULT = "user://defend_profile.cfg";

float flat_distance(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

// Flat distance from p to an xz rectangle (0 inside): the hall's footprint, the soft wall.
float rect_distance(const Rect2 &r, const Vector3 &p) {
	const Vector2 c = r.get_center(), h = r.size * 0.5f;
	return Vector2(Math::max(0.0f, std::abs(p.x - c.x) - h.x), Math::max(0.0f, std::abs(p.z - c.y) - h.y)).length();
}
} // namespace

float defend_flow_walk(const FlowField &flow, Vector3 p) {
	if (flow.distance(p) >= FlowField::UNREACHED) {
		return FlowField::UNREACHED;
	}
	float walked = 0.0f;
	for (int i = 0; i < 400 && flow.distance(p) > 0.0f; ++i) {
		const Vector3 q = flow.next(p, p);
		const float step = flat_distance(p, q);
		if (step < 0.01f) {
			break;
		}
		walked += step;
		p = q;
	}
	return walked;
}

std::vector<float> defend_flow_cost(const NavGrid &nav, const DefendLayout &layout) {
	std::vector<float> cost(size_t(nav.cell_count()), 1.0f);
	// Each path segment's cells (its box on the grid, then the cells whose centres lie on the path).
	for (const DefendPath &P : layout.footpaths) {
		for (size_t i = 0; i + 1 < P.pts.size(); ++i) {
			const Vector2 a = P.pts[i], b = P.pts[i + 1], ab = b - a;
			const float hw = P.width * 0.5f, l2 = Math::max(ab.length_squared(), 1e-6f);
			int x0, z0, x1, z1;
			nav.cell_of(Vector3(Math::min(a.x, b.x) - hw, 0.0f, Math::min(a.y, b.y) - hw), x0, z0);
			nav.cell_of(Vector3(Math::max(a.x, b.x) + hw, 0.0f, Math::max(a.y, b.y) + hw), x1, z1);
			for (int z = Math::max(z0, 0); z <= Math::min(z1, nav.height() - 1); ++z) {
				for (int x = Math::max(x0, 0); x <= Math::min(x1, nav.width() - 1); ++x) {
					const Vector3 c = nav.centre(x, z, 0.0f);
					const Vector2 q(c.x, c.z);
					const float t = Math::clamp((q - a).dot(ab) / l2, 0.0f, 1.0f);
					if ((a + ab * t).distance_to(q) <= hw) {
						cost[size_t(z) * nav.width() + x] = DEFEND_PATH_COST;
					}
				}
			}
		}
	}
	return cost;
}

std::vector<float> defend_lane_cost(const NavGrid &nav, const std::vector<float> &base, uint64_t seed, int k) {
	// Smooth value noise in world metres (two octaves, about 9 m and 4 m across), mapped to x0.5..x2 of the base.
	const auto lattice = [&](int ix, int iz, int oct) {
		const uint64_t h = sub_seed(seed, 0x1A4E5ULL + uint64_t(k) * 7919ULL + uint64_t(oct) * 104729ULL, uint64_t(int64_t(ix) + (1 << 20)), uint64_t(int64_t(iz) + (1 << 20)));
		return float(h >> 40) / float(1 << 24) * 2.0f - 1.0f;
	};
	const auto noise = [&](float x, float z, float cell, int oct) {
		const float fx = x / cell, fz = z / cell;
		const int ix = int(std::floor(fx)), iz = int(std::floor(fz));
		float tx = fx - float(ix), tz = fz - float(iz);
		tx = tx * tx * (3.0f - 2.0f * tx);
		tz = tz * tz * (3.0f - 2.0f * tz);
		const float a = Math::lerp(lattice(ix, iz, oct), lattice(ix + 1, iz, oct), tx);
		const float b = Math::lerp(lattice(ix, iz + 1, oct), lattice(ix + 1, iz + 1, oct), tx);
		return Math::lerp(a, b, tz);
	};
	std::vector<float> cost(base);
	for (int z = 0; z < nav.height(); ++z) {
		for (int x = 0; x < nav.width(); ++x) {
			const Vector3 c = nav.centre(x, z, 0.0f);
			const float n = (noise(c.x, c.z, 9.0f, 0) + 0.45f * noise(c.x, c.z, 4.0f, 1)) / 1.45f;
			const size_t i = size_t(nav.index(x, z));
			cost[i] = (i < base.size() ? base[i] : 1.0f) * std::exp(0.7f * n);
		}
	}
	return cost;
}

void FestivalGame::Defend::rebuild_flow() {
	flow.build(nav, hall, 0.0f, goal_out, siege.hall_half, flow_cost.empty() ? nullptr : &flow_cost, flow_extra.empty() ? nullptr : &flow_extra);
	// The lanes: all at once the first time; after that one a frame (lanes_step), so a placement or a barricade chewed
	// through mid-wave costs one field's build, not six. (A lane a frame or two stale is harmless: its steps still
	// never enter a blocked cell.)
	if (lanes.size() != lane_cost.size()) {
		lanes.resize(lane_cost.size());
		for (size_t k = 0; k < lane_cost.size(); ++k) {
			lanes[k].build(nav, hall, 0.0f, goal_out, siege.hall_half, &lane_cost[k], flow_extra.empty() ? nullptr : &flow_extra);
		}
		lanes_dirty = 0;
	} else {
		lanes_dirty = int(lanes.size());
	}
}

void FestivalGame::Defend::lanes_step() {
	if (lanes_dirty > 0 && lanes_dirty <= int(lanes.size())) {
		const size_t k = size_t(int(lanes.size()) - lanes_dirty);
		lanes[k].build(nav, hall, 0.0f, goal_out, siege.hall_half, &lane_cost[k], flow_extra.empty() ? nullptr : &flow_extra);
		lanes_dirty--;
	}
	// A Ghost's: the same grid (defense bases and all) with the hedges open, barricades costing it nothing.
	ghost_nav = nav;
	ghost_nav.open_cells(hedge_cells);
	ghost_flow.build(ghost_nav, hall, 0.0f, goal_out, siege.hall_half, flow_cost.empty() ? nullptr : &flow_cost);
}

bool FestivalGame::Defend::routes_ok(const std::vector<int> &blocked) const {
	return FlowField::all_reach(nav, hall, 0.0f, goal_out, siege.hall_half, blocked, spawns);
}

// ---------------------------------------------------------------- lifecycle
void FestivalGame::defend_begin(int64_t seed) {
	defend_stop();
	defend_ = new Defend();
	Defend &D = *defend_;
	D.seed = uint64_t(seed);
	D.spread = defend_spread_; // (section 14, item 14; off only for tests staged on the main field's exact walk)
	D.wave = defend_first_wave_;
	D.timer = D.wave > 1 ? DEFEND_SETUP_TIME : -1.0f; // wave 1 has no timer: it starts at the flag
	D.profile_path = defend_profile_path_.is_empty() ? String(PROFILE_DEFAULT) : defend_profile_path_;
	defend_load_profile();
	if (player_ && !D.unlocked(worn_costume())) {
		wear_costume("dragon_kid"); // (the kid's costumes here are the Defend profile's: nothing from Save the Town)
	}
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
			if (defend_) {
				defend_->footfalls++;
				defend_sfx("boss_step", 0.85f, 2.0f); // (King Pumpkin's landings: deeper, louder)
			}
		}
		monster_event(e, p);
	};
	D.siege.hall_radius = 0.0f; // (the porch's rectangle: set when the arena loads)
	D.siege.hall_damage = DEFEND_NORMAL_HALL_DAMAGE;
	D.siege.flow = [this](const Vector3 &pos, const Vector3 &fallback) { return defend_ ? defend_->flow.next(pos, fallback) : fallback; };
	D.siege.flow_phase = [this](const Vector3 &pos, const Vector3 &fallback) { return defend_ ? defend_->ghost_flow.next(pos, fallback) : fallback; };
	// Section 14, item 14: each marcher on its own lane field, its waypoint swung gently from side to side (a slow
	// weave, so the swing never adds up into a drift), less as it nears the hall and never out of plain sight.
	D.siege.march = [this](const Monster &m, const Vector3 &pos, const Vector3 &fallback) {
		if (!defend_) {
			return fallback;
		}
		const Defend &DD = *defend_;
		const bool ghost = m.role().ignores_hedges;
		const bool laned = DD.spread && !ghost && m.lane() >= 0 && m.lane() < int(DD.lanes.size());
		const FlowField &field = ghost ? DD.ghost_flow : laned ? DD.lanes[size_t(m.lane())] : DD.flow;
		const NavGrid &grid = ghost ? DD.ghost_nav : DD.nav;
		const Vector3 wp = field.next(pos, fallback);
		if (!DD.spread || m.weave() == 0.0f) {
			return wp;
		}
		Vector3 to(wp.x - pos.x, 0.0f, wp.z - pos.z);
		const float l = to.length();
		if (l < 0.8f) {
			return wp;
		}
		to /= l;
		const float left = DD.flow.distance(pos); // (metres to the porch's ring)
		const float fade = Math::clamp((left - 5.0f) / 12.0f, 0.0f, 1.0f) * Math::min(1.0f, l / 4.0f);
		const float w = std::abs(m.weave());
		const float swing = std::sin(m.siege_age() * (0.3f + 0.3f * w) + m.weave() * 11.0f);
		float off = DEFEND_WEAVE * (0.45f + 0.55f * w) * swing * fade;
		const Vector3 side(-to.z, 0.0f, to.x);
		for (int k = 0; k < 3 && std::abs(off) > 0.2f; ++k) {
			const Vector3 q = wp + side * off;
			int cx, cz;
			if (grid.cell_of(q, cx, cz) && !grid.blocked(cx, cz) && grid.line(pos, q)) {
				return q;
			}
			off *= 0.5f;
		}
		return wp;
	};
	// Marchers crowding each other step apart (they never collide: layer 16, mask 1 | 2).
	D.siege.crowd = [this](const Monster &m, const Vector3 &pos) {
		Vector3 push;
		if (!defend_ || !defend_->spread) {
			return push;
		}
		const float rm = m.capsule_radius();
		for (const Monster *o : defend_->alive) {
			if (o == &m || !o->target_alive()) {
				continue;
			}
			const Vector3 q = o->get_global_position();
			float dx = pos.x - q.x, dz = pos.z - q.z;
			const float want = rm + o->capsule_radius() + 0.7f;
			const float d2 = dx * dx + dz * dz;
			if (d2 >= want * want || std::abs(pos.y - q.y) > 2.5f) {
				continue;
			}
			float d = std::sqrt(d2);
			if (d < 1e-3f) {
				// (on the very same spot: apart by their ids)
				const float a = float((m.get_instance_id() * 2654435761ull) % 6283ull) * 0.001f;
				dx = std::cos(a);
				dz = std::sin(a);
				d = 1.0f;
			}
			push += Vector3(dx / d, 0.0f, dz / d) * ((1.0f - std::sqrt(d2) / want) * (o->is_boss() ? 2.0f : 1.0f));
		}
		const float pl = push.length();
		return pl > 1.5f ? push * (1.5f / pl) : push;
	};
	D.siege.hit_hall = [this](const Vector3 &from, float damage, MonsterType type) { defend_hall_hit(from, damage, type); };
	// Phase 3: barricades in the way are chewed through.
	D.siege.blocker = [this](const Vector3 &pos, const Vector3 &wp, int &id, Vector3 &point) { return defend_ && defend_blocker(pos, wp, id, point); };
	D.siege.hit_blocker = [this](int id, float damage, MonsterType type, const Vector3 &from) {
		if (defend_) {
			defend_blocker_hit(id, damage, type, from);
		}
	};
	// Phase 5: Scarecrow Decoys taunt ground monsters near them (their hits come through hit_blocker).
	D.siege.taunt = [this](const Vector3 &pos, int &id, Vector3 &point) { return defend_ && defend_taunt(pos, id, point); };
	D.setup_id = 1;
	defend_monsters_begin(); // phase 5: the role and boss hooks, the health bars' material
	defend_helpers_begin(); // phase 4: the helpers (monsters swing at them too)
	defend_flow_begin(); // phase 6: the difficulty, a restored night's numbers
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
	for (DefendHelper &h : defend_->helpers) {
		h.node->set_physics_process(false); // (its routes read the freed Defend's walk grid)
		h.node->set_process(false);
	}
	if (defend_->root) {
		defend_->root->queue_free(); // (the defenses, the ghost, shots and puddles are all under it)
	}
	defend_aim_end(); // (the turret view: the usual camera, the mouse free)
	if (player_) {
		player_->set_spin_hold(false);
		if (defend_->manning >= 0) {
			player_->set_mounted(false);
		}
		if (defend_->radial) {
			player_->set_input_enabled(true);
		}
	}
	// Leaving the mode (or a fresh night): the alarm and the hum fade out. (At _exit_tree the audio node has left
	// the tree already and stops every player itself: it can make no fade tween then.)
	if (audio_ && audio_->is_inside_tree()) {
		defend_stop_loops();
	}
	defend_flow_stop(); // (the sky's own colours back)
	delete defend_;
	defend_ = nullptr;
}

// ---------------------------------------------------------------- sound (docs/design/defend-sfx.md)
// Non-positional, as every sound in the game; audio.gd's per-name gap does the throttling, so these fire on every
// event. Under a --defend-test each name is counted first (FestivalGame::defend_sfx_heard_, kept across a fresh night: the sfx check, and the list of sounds
// a test run played), whether or not an audio node is there to play it.
void FestivalGame::defend_sfx(const char *name, float pitch, float volume_db) {
	if (defend_test_) {
		const String n(name);
		defend_sfx_heard_[n] = int(defend_sfx_heard_.get(n, 0)) + 1;
	}
	Array a;
	a.push_back(String(name));
	a.push_back(pitch);
	a.push_back(volume_db);
	call_audio("play_sfx", a);
}

void FestivalGame::defend_sfx_limited(const char *name, float min_gap, float pitch, float volume_db) {
	if (defend_test_) {
		const String n(name);
		defend_sfx_heard_[n] = int(defend_sfx_heard_.get(n, 0)) + 1;
	}
	Array a;
	a.push_back(String(name));
	a.push_back(min_gap);
	a.push_back(pitch);
	a.push_back(volume_db);
	call_audio("play_limited", a);
}

void FestivalGame::defend_loop(const char *name, bool on) {
	if (defend_test_ && on) {
		const String n(name);
		defend_sfx_heard_[n] = int(defend_sfx_heard_.get(n, 0)) + 1;
	}
	Array a;
	a.push_back(String(name));
	a.push_back(on);
	call_audio("set_loop", a);
}

void FestivalGame::defend_stop_loops() {
	if (defend_test_) {
		defend_sfx_heard_["stop_loops"] = int(defend_sfx_heard_.get("stop_loops", 0)) + 1; // (not a sound: the sfx check's count of the fade-outs)
	}
	if (defend_) {
		defend_->alarm_on = defend_->hum_on = false;
	}
	call_audio("stop_loops");
}

void FestivalGame::defend_sound_step(float dt) {
	Defend &D = *defend_;
	// The loops, set when their state changes (audio.gd's set_loop is idempotent; a repair stops the alarm). None
	// once the hall has fallen or the night is won, nor under the results (defend_lost, defend_flow_cleared and
	// defend_show_results stopped them).
	const bool over = D.phase == Defend::LOST || D.phase == Defend::WON || D.results || (D.phase == Defend::CLEAR && D.wave == DEFEND_NIGHT_WAVES); // (lost, or won)
	const bool alarm = !over && D.hall_hp < 0.25f * D.hall_max;
	if (alarm != D.alarm_on) {
		D.alarm_on = alarm;
		defend_loop("hall_alarm", alarm);
	}
	const bool hum = !over && D.beams_on > 0;
	if (hum != D.hum_on) {
		D.hum_on = hum;
		defend_loop("moonbeam_hum", hum);
	}
	// Footfalls (the animators keep theirs to themselves): Big and Huge monsters and bosses on the ground, by the
	// distance walked, a step every 0.35 m x the tier's scale; hoppers on each landing. Normals keep no footsteps;
	// Bats and Ghosts have no feet on the ground; King Pumpkin's landings are the boss_land event's.
	for (const Monster *m : D.alive) {
		if (!m->target_alive() || m->tier() == MonsterTier::Normal || m->role().role == MonsterRole::Flyer || m->role().ignores_hedges ||
				m->boss() == DefendBoss::KingPumpkin) {
			continue;
		}
		Defend::Stride *s = nullptr;
		for (Defend::Stride &x : D.strides) {
			s = x.m == m ? &x : s;
		}
		if (!s) {
			D.strides.push_back({ m, 0.0f, true });
			s = &D.strides.back();
		}
		const bool floor = m->is_on_floor();
		bool step = false;
		if (tuning(m->type()).hops) {
			step = floor && !s->floor; // (a hop lands)
		} else if (floor) {
			const Vector3 v = m->get_real_velocity();
			s->walked += Vector2(v.x, v.z).length() * dt;
			const float stride = 0.35f * m->scale();
			if (s->walked >= stride) {
				s->walked = std::fmod(s->walked, stride);
				step = true;
			}
		}
		s->floor = floor;
		if (step) {
			D.footfalls++;
			defend_sfx(m->is_boss() ? "boss_step" : m->tier() == MonsterTier::Huge ? "stomp_huge" : "stomp_big");
		}
	}
	D.strides.erase(std::remove_if(D.strides.begin(), D.strides.end(), [&D](const Defend::Stride &s) { return std::find(D.alive.begin(), D.alive.end(), s.m) == D.alive.end(); }),
			D.strides.end());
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
		defend_->hedge_body = nullptr; // (the area's own body: never kept past it)
		defend_->hall_lights.clear(); // (and its lights)
		defend_->hall_light_energy.clear();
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
		// A re-attach: everything is kept but the area's own hedge body (Ghosts drift through it), found again.
		D.hedge_body = Object::cast_to<StaticBody3D>(a.gen->find_child("Fences", true, false));
		for (Monster *m : D.alive) {
			defend_ghost_pass(m);
		}
		defend_find_hall_lights(a); // (the hall's lanterns: the area's own lights, found again)
		return;
	}
	const GenContext &ctx = *a.gen->context();
	D.map = ctx.defend;
	if (!ctx.defend) {
		UtilityFunctions::push_error("Defend Town Hall: the arena is not the crescent map (port side ", a.plan.hood_port, ")");
	}
	// The layout in the world (the map is level: everything stands at the region's ground height).
	D.layout = defend_layout_at(a.plan.origin);
	const DefendLayout &L = D.layout;
	D.fwd = Vector3(std::sin(L.hall_yaw), 0.0f, std::cos(L.hall_yaw));
	D.hall = L.hall_center;
	D.flag = L.flag_pos;
	D.door = L.door_pos; // (on the porch, before the door: the hall menu opens within 6 m of it)
	D.kid = L.kid_pos;
	D.kid_yaw = L.kid_yaw;
	// The siege: the hall is the porch's rectangle (the deck with its upper tread: monsters stand on the bottom
	// tread to hit it); the field runs from the ring round it, the footpaths cheaper than the grass. The route
	// check floods the same ring (Defend::rebuild_flow, Defend::routes_ok).
	D.siege.hall = D.hall;
	D.siege.hall_radius = 0.0f;
	D.siege.hall_half = L.steps_rect.size * 0.5f;
	D.goal_out = RING;
	D.nav.build(ctx, a.plan);
	D.flow_cost = defend_flow_cost(D.nav, L);
	D.flow_extra.assign(size_t(D.nav.cell_count()), 0.0f); // (barricades add to it: defend_rebuild_nav)
	D.lane_cost.clear();
	for (int k = 0; k < DEFEND_LANES; ++k) {
		D.lane_cost.push_back(defend_lane_cost(D.nav, D.flow_cost, D.seed, k)); // (section 14, item 14: each lane its own way)
	}
	// The hedges' cells (the blocks, not the stone piers at their ends), grown as the grid grows walls: a Ghost's
	// field has them open, and the arena's shot-through body (the hedges) lets it drift through.
	for (const DefendBox &h : L.hedges) {
		if (h.half.x < 0.6f && h.half.y < 0.6f) {
			continue; // (a pier)
		}
		const float grow = 0.5f, reach = h.half.length() + grow + NavGrid::CELL;
		int x0, z0, x1, z1;
		D.nav.cell_of(Vector3(h.c.x - reach, 0, h.c.y - reach), x0, z0);
		D.nav.cell_of(Vector3(h.c.x + reach, 0, h.c.y + reach), x1, z1);
		for (int z = Math::max(z0, 0); z <= Math::min(z1, D.nav.height() - 1); ++z) {
			for (int x = Math::max(x0, 0); x <= Math::min(x1, D.nav.width() - 1); ++x) {
				const Vector3 cc = D.nav.centre(x, z, 0.0f);
				bool pier = false;
				for (const DefendBox &p : L.hedges) {
					pier = pier || (p.half.x < 0.6f && p.half.y < 0.6f && p.contains(Vector2(cc.x, cc.z), grow));
				}
				if (!pier && h.contains(Vector2(cc.x, cc.z), grow) && D.nav.blocked(x, z)) {
					D.hedge_cells.push_back(D.nav.index(x, z));
				}
			}
		}
	}
	D.hedge_body = Object::cast_to<StaticBody3D>(a.gen->find_child("Fences", true, false));
	D.rebuild_flow();
	// The spawn points behind the shops, and how far each walks to the porch.
	for (const Vector3 &s : L.spawns) {
		D.spawns.push_back(s);
		D.spawn_walk.push_back(defend_flow_walk(D.flow, s));
	}
	D.flag_node = defend_make_flag();
	D.root->add_child(D.flag_node);
	D.flag_node->set_global_transform(Transform3D(Basis(Vector3(0, 1, 0), L.hall_yaw), D.flag)); // (the pennant's face to the fields)
	D.arena = true;
	defend_avenues(); // phase 5: the three boss avenues
	defend_preview(); // and the first wave's beacons and "Next:" line
	String sp;
	for (size_t i = 0; i < D.spawns.size(); ++i) {
		sp += vformat(" %.0f", D.spawn_walk[i] >= FlowField::UNREACHED ? -1.0f : D.spawn_walk[i]);
	}
	UtilityFunctions::print(vformat("DEFEND arena %s: %s, hall at (%.1f, %.1f), walk grid %dx%d (%d open), flow %d goal cells, %d reachable; %d spawn points, metres to the porch:%s",
			String(a.plan.name.c_str()), D.map ? "the crescent map" : "NOT the crescent map", D.hall.x, D.hall.z, D.nav.width(), D.nav.height(), D.nav.open_count(), D.flow.goal_cells(),
			D.flow.reachable_cells(), int(D.spawns.size()), sp));
	defend_flow_loaded(a); // phase 6: the hall's lights and overlay; a restored night's defenses and helpers; the setup's start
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
	D.costumes.push_back("dragon_kid"); // open from the start (section 7: Dragon and Black Cat)
	D.costumes.push_back("kid_cat");
	if (cfg->load(D.profile_path) == OK) {
		D.waves_total = int(cfg->get_value("profile", "waves_cleared_total", 0));
		D.best_wave = int(cfg->get_value("profile", "best_wave", 0));
		D.stars = int(cfg->get_value("profile", "stars", 0));
		D.profile_won = bool(cfg->get_value("profile", "won", false));
		for (int k = 0; k < DEFEND_DIFFICULTIES; ++k) {
			const String n = String(defend_difficulty_name(k)).to_lower();
			D.best_by[k] = int(cfg->get_value("profile", "best_wave_" + n, 0));
			D.stars_by[k] = int(cfg->get_value("profile", "stars_" + n, 0));
		}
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
	cfg->set_value("profile", "won", D.profile_won); // a first win: Endless from the menu, and Nightmare
	cfg->set_value("profile", "difficulty", D.difficulty); // (the menu card picks it again)
	for (int k = 0; k < DEFEND_DIFFICULTIES; ++k) {
		const String n = String(defend_difficulty_name(k)).to_lower();
		cfg->set_value("profile", "best_wave_" + n, D.best_by[k]);
		cfg->set_value("profile", "stars_" + n, D.stars_by[k]);
	}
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
	D.plan = D.next_ok && D.next.wave == D.wave ? D.next : defend_plan_wave(D.wave, int(D.spawns.size()), D.seed, int(D.avenues.size()), defend_difficulty_budget(D.difficulty));
	D.reached = Math::max(D.reached, D.wave);
	if (!D.snapshot.is_empty()) {
		// The night's save stays at this setup's start; quitting mid-wave and continuing from it is trying the wave again.
		Dictionary s = D.snapshot.duplicate(true);
		s["retried"] = true;
		defend_save_night(s);
	}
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
	defend_sfx("wave_start"); // (a boss's own stinger, boss_arrive, follows when it spawns)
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
	const Vector3 anchor = D.spawns[size_t(g.spawn) % D.spawns.size()];
	float ring = 1.4f;
	for (size_t k = 0; k < g.members.size(); ++k) {
		ring = Math::max(ring, 1.4f * tier_stats(g.tier(k)).scale); // (room for the biggest of them)
	}
	// The dev menu's count multiplier (section 14, item 15): round(size x it) bodies, the group's members by turns
	// (a fraction rounds by chance, from the night's seed).
	Rng rng(sub_seed(D.seed, 0x5CA77E2ULL, uint64_t(D.wave), uint64_t(D.next_group) * 977ULL + uint64_t(D.spawned)));
	const float want = float(g.members.size()) * Math::max(0.0f, defend_dev_count_);
	int n = int(std::floor(want));
	n += rng.chance(want - float(n)) ? 1 : 0;
	if (!D.spread) {
		for (int k = 0; k < n; ++k) {
			const size_t i = size_t(k) % g.members.size();
			const float a = float(k) * 2.4f, r = k == 0 ? 0.0f : ring * (1.0f + 0.5f * float(k / int(g.members.size())));
			defend_spawn_monster(g.members[i], g.tier(i), anchor + Vector3(std::cos(a) * r, 0, std::sin(a) * r), g.boss);
		}
		monster_event("spawn", anchor);
		return;
	}
	// Section 14, item 14: the group comes out somewhere round its spawn point behind the shops (along the shops' row,
	// and a little nearer or further), each member a few metres from the next.
	const auto open_spot = [&](const Vector3 &p, float r) {
		// Open ground, routed to the hall, clear for a capsule of radius r (the grid is grown for a Normal's only), on
		// the map, and never in the build zone (the route check only promises the spawn points themselves).
		int cx, cz;
		if (!D.nav.cell_of(p, cx, cz) || D.flow.distance(p) >= FlowField::UNREACHED || !D.layout.boundary.has_point(Vector2(p.x, p.z)) ||
				defend_in_build_zone(D.layout, Vector2(p.x, p.z))) {
			return false;
		}
		const int reach = int(std::ceil(Math::max(0.0f, r - 0.3f) / NavGrid::CELL));
		for (int dz = -reach; dz <= reach; ++dz) {
			for (int dx = -reach; dx <= reach; ++dx) {
				if (D.nav.blocked(cx + dx, cz + dz)) {
					return false;
				}
			}
		}
		return true;
	};
	Vector3 out(anchor.x - D.hall.x, 0.0f, anchor.z - D.hall.z);
	out = out.length() > 0.01f ? out.normalized() : Vector3(0, 0, 1);
	const Vector3 along(-out.z, 0.0f, out.x);
	float gap = 1e9f; // (half-way to the next spawn point at most, so the beacons stay true)
	for (const Vector3 &s : D.spawns) {
		const float d = Vector2(s.x - anchor.x, s.z - anchor.z).length();
		if (d > 0.5f) {
			gap = Math::min(gap, d);
		}
	}
	const float spread_along = Math::min(9.0f, gap * 0.42f);
	Vector3 base = anchor;
	for (int tries = 0; tries < 12; ++tries) {
		const Vector3 p = anchor + along * rng.range(-spread_along, spread_along) + out * rng.range(-2.5f, 4.0f);
		if (open_spot(p, ring * 0.5f)) {
			base = p;
			break;
		}
	}
	const float scatter = ring * (1.3f + 0.35f * std::sqrt(float(Math::max(n, 1))));
	std::vector<Vector3> placed;
	for (int k = 0; k < n; ++k) {
		const size_t i = size_t(k) % g.members.size();
		const float r = 0.5f * tier_stats(g.tier(i)).scale;
		Vector3 at = base;
		bool ok = false;
		for (int tries = 0; tries < 10 && !ok; ++tries) {
			const float a = rng.range(0.0f, float(Math_TAU)), d = scatter * std::sqrt(rng.range(0.05f, 1.0f));
			const Vector3 p = base + Vector3(std::cos(a) * d, 0.0f, std::sin(a) * d);
			ok = open_spot(p, r);
			for (const Vector3 &q : placed) {
				ok = ok && Vector2(p.x - q.x, p.z - q.z).length() > 1.0f + r; // (a body's room from the others)
			}
			at = ok ? p : at;
		}
		if (!ok) {
			const float a = float(k) * 2.4f;
			at = base + Vector3(std::cos(a), 0.0f, std::sin(a)) * (k == 0 ? 0.0f : ring); // (the old ring)
		}
		placed.push_back(at);
		defend_spawn_monster(g.members[i], g.tier(i), at, g.boss);
	}
	monster_event("spawn", base);
}

void FestivalGame::defend_hall_hit(const Vector3 &from, float damage, MonsterType type) {
	if (!defend_ || defend_->phase == Defend::LOST || defend_->phase == Defend::WON) {
		return;
	}
	Defend &D = *defend_;
	D.hall_damage_taken += damage;
	if (!D.invulnerable) {
		D.hall_hp = Math::max(0.0f, D.hall_hp - damage);
		D.min_frac = Math::min(D.min_frac, D.hall_hp / Math::max(1.0f, D.hall_max)); // (the third star)
	}
	defend_flow_hit(from); // section 9's warnings (before the first-hit flag below is set)
	D.hall_hits++;
	D.hits_by_type[int(type) % int(MonsterType::Count)]++;
	D.hit_flash = 0.35f;
	if (!D.hit_this_wave) {
		// Section 9: the first hit of a wave rings the bell twice and says so.
		D.hit_this_wave = true;
		Array t;
		t.push_back(String("The Town Hall is under attack!"));
		call_ui("toast", t);
		defend_sfx("night_bell"); // (not play_bell: that one also stops the music)
		D.bell2 = 0.5f;
	}
	defend_sfx("hall_hit"); // a knock and a clang per hit (its 1 s gap: at most one a second)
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
	if (D.wave != DEFEND_NIGHT_WAVES || D.won) {
		defend_sfx("wave_clear"); // (clearing wave 15 wins the night: its sunrise fanfare instead, defend_flow_cleared)
	}
	for (int k = 0; k < 3; ++k) {
		burst_fx(D.hall + Vector3(k * 1.5f - 1.5f, 7.0f + k, -1.0f + k), true);
	}
	UtilityFunctions::print(vformat("DEFEND wave %d cleared at %.1f s: hall %.0f/%.0f, bonus %d, popped %d, profile waves %d", D.wave, took, D.hall_hp, D.hall_max, bonus, D.popped,
			D.waves_total));
	defend_tally(took);
	defend_flow_cleared(); // phase 6: wave 15 wins the night (the sunrise); the profile's bests
	defend_hud(true);
}

void FestivalGame::defend_lost() {
	Defend &D = *defend_;
	D.phase = Defend::LOST;
	D.timer = 0.0f;
	D.siege.party = true; // the monsters bounce in celebration
	Array b;
	b.push_back(String("The Town Hall has fallen!"));
	b.push_back(String("The lights go out... and the monsters start a party."));
	call_ui("banner", b);
	defend_stop_loops(); // (the night is over: no alarm into the results)
	defend_sfx("night_lost");
	camera_->shake(0.5f);
	UtilityFunctions::print(vformat("DEFEND lost on wave %d: %d hits on the hall, %d monsters alive", D.wave, D.hall_hits, D.live()));
	defend_flow_lost(); // phase 6: lights out, the profile, the save marked; the results follow (defend_flow_step)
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
	// Section 10: the shop button opens the hall menu within 6 m of the door; elsewhere it says where it is.
	if (defend_ && defend_->arena && defend_->manning < 0 && !defend_->radial && flat_distance(player_->get_global_position(), defend_->door) < 6.0f) {
		if (defend_->build) {
			defend_build_enter(false);
		}
		defend_open_menu();
		return;
	}
	Array t;
	t.push_back(String("The shop is at the Town Hall's door."));
	call_ui("toast", t);
	call_audio("play_denied");
}

// ---------------------------------------------------------------- interact (section 10)
// X / E share the button with the tail spin. Section 10's order: a menu open does nothing in the world; build
// mode places (festival_defend_build.cpp); on a turret X gets off; in the air it spins; something urgent
// highlighted (a sprung trap, a jammed turret, the charged bell rope) interacts even with monsters close; a live
// monster within 2.5 m spins; anything else highlighted interacts; else it spins. "Highlighted" is the nearest
// interactable within 2.2 m, roughly in front, ties broken by section 10's list: a sprung trap (reset), a jammed
// turret (fix), the bell rope (phase 6: when bought, charged and there are monsters out), the start flag (setup only), a helper (cycle its role), a turret (man it, or send the
// follower beside you to it), the hall door (the hall menu); then the other defenses (their radial).
// While X would interact the spin is held back (DragonController::set_spin_hold, every frame, never consuming
// the press). A tap acts on release; a 0.35 s hold on a defense or a helper opens its radial menu. J is always spin.
void FestivalGame::defend_interact(float dt) {
	Defend &D = *defend_;
	Input *in = Input::get_singleton();
	const Vector3 pp = player_->get_global_position();
	const bool can = !menu_open_ && !in_menu_ && teleport_t_ < 0.0f && player_->get_input_enabled() && !D.radial && D.manning < 0 && !D.build;
	int hl = Defend::HL_NONE, hl_item = -1, helper = -1;
	Vector3 hl_at;
	if (can) {
		const Vector3 face = player_->facing_dir();
		int best_rank = 99;
		float best_d = 1e9f;
		// p: the thing's nearest point to the kid (its footprint's edge, or the kid's own spot when on it).
		auto consider = [&](int kind, int rank, const Vector3 &p, int item, const Vector3 &label, int helper_i = -1) {
			Vector3 to = p - pp;
			to.y = 0.0f;
			const float d = to.length();
			const bool front = d < 1.0f || face.dot(to / Math::max(d, 1e-4f)) > 0.2f;
			if (d < REACH && front && std::abs(p.y - pp.y) < 1.5f && (rank < best_rank || (rank == best_rank && d < best_d))) {
				best_rank = rank;
				best_d = d;
				hl = kind;
				hl_item = item;
				hl_at = label;
				helper = helper_i;
			}
		};
		for (const DefendItem &it : D.items) {
			if (it.dead) {
				continue;
			}
			const Basis inv = Basis(Vector3(0, 1, 0), it.yaw).inverse();
			Vector3 l = inv.xform(pp - it.pos);
			Vector3 near;
			float top = 0.4f;
			if (it.solid()) {
				Vector3 f(l.x, 0, l.z);
				near = f.length() > DEFENSE_BASE_R ? f.normalized() * DEFENSE_BASE_R : f;
				top = 2.0f;
			} else if (it.kind != DefenseKind::Barricade) { // (the traps' 3 m squares)
				near = Vector3(Math::clamp(l.x, -TRAP_HALF, TRAP_HALF), 0, Math::clamp(l.z, -TRAP_HALF, TRAP_HALF));
				top = 0.9f;
			} else {
				near = Vector3(Math::clamp(l.x, -BARRICADE_HALF_X, BARRICADE_HALF_X), 0, Math::clamp(l.z, -BARRICADE_HALF_Z, BARRICADE_HALF_Z));
				top = BARRICADE_H + 0.7f;
			}
			const Vector3 p = it.pos + Basis(Vector3(0, 1, 0), it.yaw).xform(near);
			const Vector3 label = it.pos + Vector3(0, top, 0);
			if (it.kind == DefenseKind::SnapTrap && it.trap == DefendItem::SPRUNG) {
				consider(Defend::HL_TRAP_RESET, 0, Vector3(p.x, it.pos.y, p.z), it.id, label);
			} else if (it.turret() && it.wrapped) {
				consider(Defend::HL_UNJAM, 1, Vector3(p.x, it.pos.y, p.z), it.id, label);
			} else if (it.turret()) {
				consider(Defend::HL_TURRET, 5, Vector3(p.x, it.pos.y, p.z), it.id, label);
			} else {
				consider(Defend::HL_ITEM, 7, Vector3(p.x, it.pos.y, p.z), it.id, label);
			}
		}
		if (D.phase == Defend::SETUP && D.flag_node) {
			consider(Defend::HL_FLAG, 3, D.flag, -1, D.flag + Vector3(0, 4.05f, 0));
		}
		if (D.bell_ready() && D.live() > 0 && !D.results && D.phase != Defend::LOST && D.phase != Defend::WON) {
			// Phase 6: the bell rope (charged, and something to stun), on the deck by the door.
			consider(Defend::HL_BELL, 2, D.rope, -1, D.rope + Vector3(0, 2.5f, 0));
		}
		for (size_t i = 0; i < D.helpers.size(); ++i) {
			const DefendHelper &H = D.helpers[i];
			if (H.node && H.mode != DefendHelper::OUT && H.crew_on < 0) { // (one on a turret: X there is the turret's)
				consider(Defend::HL_HELPER, 4, H.node->get_global_position(), -1, H.node->get_global_position() + Vector3(0, 2.3f, 0), int(i));
			}
		}
		consider(Defend::HL_DOOR, 6, D.door, -1, D.door + Vector3(0, 2.6f, 0));
	}
	// The follower that X on this turret would send (section 7: a Follow helper beside the kid mans it).
	const int sender = hl == Defend::HL_TURRET ? defend_follower_for(hl_item) : -1;
	if (hl != D.highlight || hl_item != D.hl_item || helper != D.highlight_helper || sender != D.hl_sender) {
		if (DefendItem *old = D.item(D.hl_item)) {
			defend_set_glow(*old, false);
		}
		D.highlight = hl;
		D.hl_item = hl_item;
		D.highlight_helper = helper;
		D.hl_sender = sender;
		defend_highlight_helpers(hl, helper); // (a helper's glow and its own bubble; the hall door's leaves)
		if (D.flag_prompt) {
			String text = "{interact}  Start the wave";
			Node *s = get_node_or_null(NodePath("/root/Settings"));
			if (s && s->has_method("prompts")) {
				text = String(s->call("prompts", text));
			}
			D.flag_prompt->set_text(text);
			D.flag_prompt->set_visible(hl == Defend::HL_FLAG);
		}
		const float rim = hl == Defend::HL_FLAG ? 0.55f : 0.12f; // the outline glow on what X will act on
		D.flag_mesh->set_instance_shader_parameter("rim_strength", rim);
		D.pennant_mesh->set_instance_shader_parameter("rim_strength", rim);
		if (DefendItem *it = D.item(hl_item)) {
			defend_set_glow(*it, true);
		}
		if (D.prompt) {
			String text;
			switch (hl) {
				case Defend::HL_DOOR: text = "{interact}  Town Hall: defenses, helpers, upgrades"; break;
				case Defend::HL_TRAP_RESET: text = "{interact}  Reset trap"; break;
				case Defend::HL_UNJAM: text = "{interact}  Fix turret"; break;
				case Defend::HL_TURRET:
					text = sender >= 0 ? vformat("{interact}  Send %s to man it    hold: more", D.helpers[size_t(sender)].name) : String("{interact}  Man it    hold: more");
					break;
				case Defend::HL_ITEM: text = "{interact}  Upgrade, move, sell"; break;
				case Defend::HL_BELL: text = "{interact}  Ring the bell: stun every monster"; break;
				default: break;
			}
			Node *s = get_node_or_null(NodePath("/root/Settings"));
			if (s && s->has_method("prompts") && !text.is_empty()) {
				text = String(s->call("prompts", text));
			}
			D.prompt->set_text(text);
			D.prompt->set_visible(!text.is_empty());
		}
	}
	if (D.prompt && D.prompt->is_visible()) {
		D.prompt->set_global_position(hl_at);
	}
	bool danger = false;
	for (const Monster *m : D.alive) {
		danger = danger || (m->target_alive() && m->get_global_position().distance_to(pp) < DANGER);
	}
	const bool urgent = hl == Defend::HL_TRAP_RESET || hl == Defend::HL_UNJAM || hl == Defend::HL_BELL; // (section 10's urgent three)
	const bool wins = hl != Defend::HL_NONE && player_->is_on_floor() && (urgent || !danger);
	player_->set_spin_hold(wins || D.build || D.manning >= 0 || D.radial);
	if (wins && !D.hush && in->is_action_just_pressed("interact")) {
		D.press_armed = true;
		D.press_t = 0.0f;
	}
	if (D.press_armed && !wins) {
		D.press_armed = false; // walked away or a monster came close: nothing happens on release
	}
	if (!D.press_armed) {
		return;
	}
	D.press_t += dt;
	if (in->is_action_pressed("interact")) {
		if (D.press_t >= 0.35f && (D.item(hl_item) || (hl == Defend::HL_HELPER && helper >= 0))) {
			D.press_armed = false;
			if (hl == Defend::HL_HELPER) {
				defend_open_radial(helper); // a hold on a helper: its role radial
			} else {
				defend_radial_open(hl_item, true); // a hold on a defense: the radial menu
			}
		}
		return;
	}
	D.press_armed = false; // a tap acts on release
	switch (hl) {
		case Defend::HL_FLAG:
			defend_sfx("flag_start"); // (then wave_start)
			defend_start_wave(true);
			break;
		case Defend::HL_DOOR: defend_open_menu(); break;
		case Defend::HL_TRAP_RESET: defend_reset_trap(hl_item); break;
		case Defend::HL_UNJAM: defend_unjam(hl_item, true); break;
		case Defend::HL_BELL: defend_ring_bell(); break;
		case Defend::HL_TURRET:
			if (sender >= 0) {
				defend_send_to_turret(sender, hl_item);
			} else {
				defend_man(hl_item, true);
			}
			break;
		case Defend::HL_HELPER:
			if (helper >= 0) {
				const int i = helper;
				D.set_role(i, (D.helpers[size_t(i)].role + 1) % HELPER_ROLE_COUNT); // Follow, Crew, Collect, Follow
				call_audio("play_purchase");
				popup(D.helpers[size_t(i)].node->get_global_position() + Vector3(0, 2.4f, 0), D.helpers[size_t(i)].role == HELPER_FOLLOW ? "Follow" : D.helpers[size_t(i)].role == HELPER_CREW ? "Crew" : "Collect",
						Color(0.75f, 1.0f, 0.9f), 1.1f, 1.1f);
				D.highlight = -1; // (the prompt names the next role: refresh it)
				defend_roster(true);
			}
			break;
		case Defend::HL_ITEM: defend_radial_open(hl_item, false); break;
		default: break;
	}
}

// ---------------------------------------------------------------- frame
void FestivalGame::defend_step(float dt) {
	Defend &D = *defend_;
	if (!D.arena) {
		return;
	}
	D.hit_flash = Math::max(0.0f, D.hit_flash - dt);
	if (D.bell2 >= 0.0f) {
		D.bell2 -= dt;
		if (D.bell2 < 0.0f) {
			defend_sfx("night_bell"); // (the second ring)
		}
	}
	const Vector3 pp = player_->get_global_position();
	// The soft wall (section 2), about 25 m behind the shops: past it the kid is eased back in, harder the further
	// out; well past it (a launch off something) brought back to the hall. The arena never unloads.
	D.wall_t -= dt;
	const float out = rect_distance(D.layout.boundary, pp);
	if (out > 0.0f && !menu_open_ && teleport_t_ < 0.0f) {
		if (out > WALL_HARD && !defend_test_) {
			player_->teleport(D.kid + Vector3(0, 0.4f, 0), D.kid_yaw);
			camera_->snap();
		} else {
			const Rect2 &B = D.layout.boundary;
			const Vector3 in = Vector3(Math::clamp(pp.x, B.position.x, B.get_end().x) - pp.x, 0.0f, Math::clamp(pp.z, B.position.y, B.get_end().y) - pp.z).normalized();
			player_->set_global_position(pp + in * Math::min(out, (2.5f + 6.0f * out) * dt));
		}
		if (D.wall_t <= 0.0f) {
			D.wall_t = 6.0f;
			Array t;
			t.push_back(String("The woods are too dark tonight. The Town Hall needs you!"));
			call_ui("toast", t);
		}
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
			D.alive_cap = defend_dev_cap();
			// (a group's size after the dev menu's count multiplier; a group bigger than the room left waits, but never
			// on an empty field)
			const auto group_size = [&](const DefendGroup &g) {
				return g.boss != DefendBoss::None ? int(g.members.size()) : int(std::ceil(float(g.members.size()) * Math::max(0.0f, defend_dev_count_)));
			};
			while (D.next_group < D.plan.groups.size() && D.plan.groups[D.next_group].at <= D.timer &&
					(live + group_size(D.plan.groups[D.next_group]) <= D.alive_cap || live == 0)) {
				defend_spawn_group(D.plan.groups[D.next_group]);
				live = D.live();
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
				if (D.won && !D.endless && D.wave >= DEFEND_NIGHT_WAVES) {
					D.phase = Defend::WON; // the sunrise has had its moment: the results (Keep going starts Endless)
					D.timer = 0.0f;
					defend_show_results();
				} else {
					defend_next_setup();
				}
			}
			break;
		case Defend::LOST:
		case Defend::WON:
			D.timer += dt; // (the loss sequence and the results: defend_flow_step)
			break;
	}
	defend_flow_step(dt);
	if (defend_) {
		defend_items_step(dt);
		defend_build_step(dt);
		defend_field_step(dt);
		defend_monsters_step(dt);
		defend_helpers_step(dt);
		defend_bell_step(dt); // phase 6: the Town Hall bell
		defend_interact(dt);
		defend_sound_step(dt);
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
	static const char *PHASES[] = { "setup", "wave", "clear", "lost", "won" };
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
	// Phase 3: the kit and build mode.
	Array kit;
	for (const DefendKitItem &k : D.kit) {
		kit.push_back(k.tier > 1 ? vformat("%s %s", defense_def(k.kind).name, k.tier == 2 ? "II" : "III") : String(defense_def(k.kind).name));
	}
	d["kit"] = kit;
	d["kit_sel"] = D.kit_sel;
	d["kit_cap"] = D.kit_cap;
	d["build"] = D.build;
	d["manning"] = D.manning >= 0;
	d["placed"] = int(D.items.size());
	defend_hud_extra(d); // phase 5: the "Next:" line and the boss bar
	defend_flow_hud(d); // phase 6: "of 15" or Endless, the warnings
	defend_bell_hud(d); // phase 6: the bell's pip
	Array a;
	a.push_back(d);
	call_ui("set_defend", a);
}

} // namespace tot
