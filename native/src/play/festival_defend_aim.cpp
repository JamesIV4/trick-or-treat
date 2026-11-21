// Defend Town Hall's turret view (docs/design/defend-town-hall.md, section 14, item 16). Another translation unit of
// FestivalGame. While the kid is seated on a turret:
//
//   - the camera goes over the kid's right shoulder (FestivalCamera::set_aim_view), the crosshair in the middle of the
//     screen (hud.gd's defend_crosshair);
//   - the mouse aims (captured while seated, unless a menu or the dev panel is up), and so do the right stick, the
//     left stick and WASD;
//   - the crosshair's point is where the view's middle ray first meets a monster, the ground or a big structure (the
//     hall, a shop: the hedges, fences, props and defense bases the turrets fire over are looked past); the monster
//     under it, or within a small aim assist, is the turret's target;
//   - the turret's head turns to that point, and its fire goes there (festival_defend_build.cpp's defend_fire,
//     festival_defend_catalogue.cpp's mortar and coil).

#include "play/festival_defend.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "world/world_streamer.h"

using namespace godot;

namespace tot {

namespace {
constexpr float PITCH_LO = -0.62f, PITCH_HI = 0.38f; // radians from level
constexpr float AIM_FAR = 150.0f; // metres: the crosshair's ray
constexpr float ASSIST = 0.045f; // radians off the ray a monster may be and still be the target (about 2.6 degrees)
float wrap_pi(float a) {
	return std::atan2(std::sin(a), std::cos(a));
}
} // namespace

void FestivalGame::_input(const Ref<InputEvent> &event) {
	if (!defend_ || defend_->manning < 0 || event.is_null()) {
		return; // (every other mode, and Defend off a turret: nothing)
	}
	if (const InputEventMouseMotion *mm = Object::cast_to<InputEventMouseMotion>(event.ptr())) {
		if (Input::get_singleton()->get_mouse_mode() == Input::MOUSE_MODE_CAPTURED) {
			aim_mouse_ += mm->get_relative();
		}
	}
}

bool FestivalGame::defend_aim_pick(const Vector3 &from, const Vector3 &dir, float max_t, Monster *&hit, float &hit_t) const {
	// The nearest monster the ray passes through (its body's sphere, a little generous) before max_t; or, with none,
	// the one nearest the ray within the aim assist.
	hit = nullptr;
	hit_t = max_t;
	Monster *near = nullptr;
	float near_off = ASSIST, near_t = max_t;
	for (Monster *m : defend_->alive) {
		if (!m->target_alive()) {
			continue;
		}
		const Vector3 c = m->target_point();
		const float t = (c - from).dot(dir);
		if (t <= 0.5f || t > max_t + 2.0f) {
			continue;
		}
		const float miss = (from + dir * t).distance_to(c);
		const float r = m->target_radius() + 0.3f;
		if (miss < r) {
			const float enter = t - std::sqrt(Math::max(0.0f, r * r - miss * miss));
			if (enter < hit_t) {
				hit_t = Math::max(0.0f, enter);
				hit = m;
			}
		} else if (miss / t < near_off) {
			near_off = miss / t;
			near = m;
			near_t = t;
		}
	}
	if (!hit && near) {
		hit = near;
		hit_t = near_t;
	}
	return hit != nullptr;
}

void FestivalGame::defend_aim_step(DefendItem &it, float dt) {
	Defend &D = *defend_;
	Input *in = Input::get_singleton();
	const bool busy = menu_open_ || in_menu_ || defend_dev_panel_ || D.radial;
	// The mouse is the aim while seated (captured), free whenever a menu or the dev panel is up. (Tests leave it be.)
	if (!defend_test_) {
		const bool want = !busy;
		const bool captured = in->get_mouse_mode() == Input::MOUSE_MODE_CAPTURED;
		if (want != captured) {
			in->set_mouse_mode(want ? Input::MOUSE_MODE_CAPTURED : Input::MOUSE_MODE_VISIBLE);
			aim_mouse_ = Vector2();
		}
	}
	if (!D.aim_on) {
		D.aim_on = true;
		D.view_yaw = it.aim; // (the way the turret already faced, a little down)
		D.view_pitch = -0.12f;
		D.crosshair = -1;
		aim_mouse_ = Vector2();
		camera_->set_aim_view(true);
	}
	if (!busy) {
		const float speed = camera_->orbit_speed();
		D.view_yaw -= aim_mouse_.x * 0.0026f * speed;
		D.view_pitch -= aim_mouse_.y * 0.0026f * speed;
		// The sticks and the keys: the left stick and WASD (x turns, y tilts: W up), the right stick (its x reads
		// inverted as cam_left / cam_right: boot.gd; its y is build_far / build_near).
		const Vector2 mv = in->get_vector("move_left", "move_right", "move_forward", "move_back");
		const float turn = -mv.x + in->get_axis("cam_left", "cam_right");
		const float tilt = -mv.y + in->get_axis("build_near", "build_far");
		D.view_yaw += turn * 2.1f * speed * dt;
		D.view_pitch += tilt * 1.3f * speed * dt;
	}
	aim_mouse_ = Vector2();
	D.view_yaw = wrap_pi(D.view_yaw);
	D.view_pitch = Math::clamp(D.view_pitch, PITCH_LO, PITCH_HI);
	// The view's pivot: the seated kid's head.
	const Vector3 seat = it.model.seat ? it.model.seat->get_global_position() : it.pos + Vector3(0, 1.0f, 0);
	const Vector3 pivot = seat + Vector3(0, 1.15f, 0);
	camera_->set_aim_pose(pivot, D.view_yaw, D.view_pitch);
	// The crosshair's ray: the camera's own middle once the view is in (what the player sees), the view's line before.
	const float cp = std::cos(D.view_pitch);
	Vector3 dir(std::sin(D.view_yaw) * cp, std::sin(D.view_pitch), std::cos(D.view_yaw) * cp);
	Vector3 from = pivot;
	if (Camera3D *cam = camera_->camera()) {
		if (camera_->aim_blend() >= 0.99f) {
			const Transform3D xf = cam->get_global_transform();
			from = xf.origin;
			dir = -xf.basis.get_column(2).normalized();
		}
	}
	// (from in front of the kid and the turret's own parts: the ray starts past the pivot)
	const float start = Math::max(0.0f, (pivot - from).dot(dir)) + 0.6f;
	float t_world = AIM_FAR;
	// The ground (the heightfield, walked in half-metre steps), then anything solid (the hedges and fences shots fly
	// through are looked past, as Combat::ray_blocked does).
	for (float t = start; t < AIM_FAR; t += 0.5f) {
		const Vector3 p = from + dir * t;
		if (p.y < streamer_->ground(p.x, p.z)) {
			float lo = t - 0.5f, hi = t;
			for (int k = 0; k < 6; ++k) {
				const float mid = 0.5f * (lo + hi);
				const Vector3 q = from + dir * mid;
				(q.y < streamer_->ground(q.x, q.z) ? hi : lo) = mid;
			}
			t_world = hi;
			break;
		}
	}
	if (is_inside_tree()) {
		if (PhysicsDirectSpaceState3D *space = get_world_3d()->get_direct_space_state()) {
			// (layer 4 only, the big structures: the hall, the shops. The turrets' fire flies over the hedges, fences,
			// props and defense bases on layer 1, so the crosshair looks past them too.)
			Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(from + dir * start, from + dir * t_world, 4);
			TypedArray<RID> skip;
			skip.push_back(player_->get_rid());
			if (it.body) {
				skip.push_back(it.body->get_rid());
			}
			if (D.hedge_body) {
				skip.push_back(D.hedge_body->get_rid()); // (the turrets' embers fly over the hedges: so does the crosshair)
			}
			q->set_exclude(skip);
			for (int tries = 0; tries < 5; ++tries) {
				const Dictionary r = space->intersect_ray(q);
				if (r.is_empty()) {
					break;
				}
				Object *col = r["collider"];
				if (col && col->has_meta("shot_through")) {
					skip.push_back(RID(r["rid"]));
					q->set_exclude(skip);
					continue;
				}
				t_world = Math::min(t_world, (Vector3(r["position"]) - from).dot(dir));
				break;
			}
		}
	}
	Monster *m = nullptr;
	float t_m = t_world;
	defend_aim_pick(from, dir, t_world, m, t_m);
	D.aim_monster = m;
	D.aim_point = m ? m->target_point() : from + dir * t_world;
	// The turret: its head on the point, its target the monster there (when it can reach it).
	const Vector3 to = D.aim_point - it.pos;
	if (Vector2(to.x, to.z).length() > 0.3f) {
		it.aim = std::atan2(to.x, to.z);
	}
	it.target = m && defend_turret_can_hit(it, m) ? m : nullptr;
	const float d = Vector2(to.x, to.z).length();
	D.aim_in_range = d <= defend_turret_range(it) && d >= turret_min_range(it.kind, it.tier);
	// The crosshair: 0 plain, 1 on a monster it can hit, 2 the point out of reach; hidden until the view is in.
	const int state = camera_->aim_blend() < 0.6f ? -1 : it.target ? 1 : D.aim_in_range ? 0 : 2;
	if (state != D.crosshair) {
		D.crosshair = state;
		Array a;
		a.push_back(state >= 0);
		a.push_back(Math::max(state, 0));
		call_ui("defend_crosshair", a);
	}
}

void FestivalGame::defend_aim_end() {
	if (camera_) {
		camera_->set_aim_view(false);
	}
	aim_mouse_ = Vector2();
	if (!defend_test_ && Input::get_singleton()->get_mouse_mode() == Input::MOUSE_MODE_CAPTURED) {
		Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	}
	if (!defend_) {
		return;
	}
	Defend &D = *defend_;
	D.aim_on = false;
	D.aim_monster = nullptr;
	if (D.crosshair >= 0) {
		Array a;
		a.push_back(false);
		a.push_back(0);
		call_ui("defend_crosshair", a);
	}
	D.crosshair = -1;
}

} // namespace tot
