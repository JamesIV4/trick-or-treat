#include "play/festival_camera.h"

#include "play/dragon_controller.h"

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace tot {

namespace {
float wrap(float a) {
	return Math::fmod(a + Math_PI * 3.0f, Math_TAU) - Math_PI;
}
constexpr float DIAGONAL = 0.5f; // radians off the street axis: "looking diagonally down the street"

// Where the target is DRAWN this frame. The kid is drawn between physics ticks (play/tick_smooth.h),
// so the camera must follow that point: following the raw body, which only moves on ticks, made the
// kid judder against the view.
Vector3 drawn_position(const Node3D *target) {
	if (const DragonController *kid = Object::cast_to<DragonController>(target)) {
		return kid->smooth_position();
	}
	return target->get_global_position();
}
} // namespace

void FestivalCamera::_bind_methods() {
	ClassDB::bind_method(D_METHOD("snap"), &FestivalCamera::snap);
	ClassDB::bind_method(D_METHOD("shake", "amount"), &FestivalCamera::shake);
	ClassDB::bind_method(D_METHOD("set_overview", "on"), &FestivalCamera::set_overview);
	ClassDB::bind_method(D_METHOD("set_orbit_speed", "speed"), &FestivalCamera::set_orbit_speed);
	ClassDB::bind_method(D_METHOD("set_invert_orbit", "on"), &FestivalCamera::set_invert_orbit);
	ClassDB::bind_method(D_METHOD("set_auto_follow", "on"), &FestivalCamera::set_auto_follow);
	ClassDB::bind_method(D_METHOD("set_shake_scale", "scale"), &FestivalCamera::set_shake_scale);
	ClassDB::bind_method(D_METHOD("set_base_fov", "fov"), &FestivalCamera::set_base_fov);
}

void FestivalCamera::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	cam_ = memnew(Camera3D);
	cam_->set_fov(56.0f);
	cam_->set_near(0.1f);
	cam_->set_far(400.0f);
	add_child(cam_);
	cam_->make_current();
	set_process(true);
}

void FestivalCamera::face_direction(const Vector3 &dir) {
	guide_ = std::atan2(-dir.x, -dir.z) - DIAGONAL;
	heading_sign_ = 1.0f;
}

void FestivalCamera::set_aim_view(bool on) {
	if (aim_on_ && !on) {
		// Back to the usual camera, looking the way the turret did (it sits behind, at +offset: yaw_ = aim + pi).
		const float base = heading_sign_ > 0 ? guide_ : guide_ + Math_PI;
		user_ = wrap(aim_yaw_ + float(Math_PI) - base - DIAGONAL);
		orbit_quiet_ = 0.0f;
	}
	aim_on_ = on;
}

void FestivalCamera::snap() {
	if (!target_) {
		return;
	}
	focus_ = drawn_position(target_);
	user_ = 0.0f;
	yaw_ = (heading_sign_ > 0 ? guide_ : guide_ + Math_PI) + DIAGONAL;
	_process(0.0);
}

void FestivalCamera::_process(double delta) {
	if (!cam_ || !target_) {
		return;
	}
	const float dt = float(delta);
	time_ += dt;
	if (cinematic_) {
		cam_->set_global_transform(cine_xf_);
		cam_->set_fov(cine_fov_);
		RenderingServer *rs = RenderingServer::get_singleton();
		if (cine_cutout_) {
			rs->global_shader_parameter_set("cutout_from", cine_xf_.origin);
			rs->global_shader_parameter_set("cutout_to", target_->get_global_position() + Vector3(0, 0.7f, 0));
		}
		rs->global_shader_parameter_set("cutout_radius", cine_cutout_ ? 1.6f : 0.0f);
		return;
	}
	cam_->set_fov(base_fov_);
	Input *in = Input::get_singleton();
	const Vector3 tp = drawn_position(target_);

	// The player's orbit input turns the camera, and it stays where they leave it.
	float orbit = in->get_axis("cam_left", "cam_right");
	if (in->is_mouse_button_pressed(MOUSE_BUTTON_RIGHT)) {
		orbit += Math::clamp(in->get_last_mouse_velocity().x * 0.0015f, -2.0f, 2.0f);
	}
	orbit *= orbit_speed_ * (invert_orbit_ ? -1.0f : 1.0f);
	if (aim_on_) {
		orbit = 0.0f; // (the turret view's own aim reads the sticks and the mouse)
	}
	if (std::abs(orbit) > 0.05f) {
		user_ = wrap(user_ + orbit * 2.0f * dt);
		orbit_quiet_ = 0.0f;
	}
	orbit_quiet_ += dt;
	if (attract_) {
		user_ = wrap(user_ + dt * 0.12f);
		orbit_quiet_ = 0.0f;
	}
	// While the kid keeps running one way, the camera swings round behind them (never while the
	// player is orbiting): barely at all for a small difference, faster the further the run points
	// away from the view, capped at a moderate turn rate so it never whips round.
	if (auto_follow_ && !overview_ && orbit_quiet_ > 1.2f && dt > 0.0f) {
		if (CharacterBody3D *body = Object::cast_to<CharacterBody3D>(follow_body_ ? follow_body_ : target_)) {
			const Vector3 v = body->get_velocity();
			const float speed = Vector2(v.x, v.z).length();
			if (speed > 2.0f) {
				const float behind = std::atan2(-v.x, -v.z);
				float off = wrap(behind - yaw_);
				// Running straight at the camera: keep turning the way it already was (no dithering).
				if (std::abs(off) > 2.9f && follow_sign_ != 0.0f) {
					off = follow_sign_ * std::abs(off);
				}
				follow_sign_ = off >= 0.0f ? 1.0f : -1.0f;
				const float away = std::abs(off) / Math_PI; // 0 lined up .. 1 running toward the camera
				const float gain = (0.3f + 1.1f * away) * Math::clamp((speed - 2.0f) / 5.0f, 0.0f, 1.0f);
				const float turn = Math::clamp(off * gain, -1.4f, 1.4f); // rad/s
				user_ = wrap(user_ + turn * dt);
			}
		}
	}
	const float base = heading_sign_ > 0 ? guide_ : guide_ + Math_PI;
	const float desired = base + DIAGONAL + user_;
	yaw_ += wrap(desired - yaw_) * (1.0f - std::exp(-dt * 10.0f));

	// Pull back when the player is high up (roofs, tree house).
	const float want_dist = overview_ ? overview_dist_ : 9.5f + Math::clamp((tp.y - 2.0f) * 0.45f, 0.0f, 3.5f);
	const float want_pitch = overview_ ? overview_pitch_ : 0.52f;
	dist_ = Math::lerp(dist_, want_dist, 1.0f - std::exp(-dt * 2.0f));
	pitch_ = Math::lerp(pitch_, want_pitch, 1.0f - std::exp(-dt * 2.0f));
	// Lazy follow: horizontal quick, vertical slower so jumps don't bounce the frame.
	focus_.x = Math::lerp(focus_.x, tp.x, 1.0f - std::exp(-dt * 8.0f));
	focus_.z = Math::lerp(focus_.z, tp.z, 1.0f - std::exp(-dt * 8.0f));
	focus_.y = Math::lerp(focus_.y, tp.y, 1.0f - std::exp(-dt * 3.0f));
	if (dt == 0.0f) {
		focus_ = tp;
		dist_ = want_dist;
		pitch_ = want_pitch;
	}
	const Vector3 offset = Vector3(std::sin(yaw_) * std::cos(pitch_), std::sin(pitch_), std::cos(yaw_) * std::cos(pitch_)) * dist_;
	// Aim a little ahead of the player so they sit in the lower third with the street opening up.
	const Vector3 ahead = Vector3(-std::sin(yaw_), 0, -std::cos(yaw_)) * (overview_ ? 0.0f : 3.0f);
	const Vector3 pivot = focus_ + Vector3(0, 0.9f, 0);
	Vector3 pos = pivot + offset;
	Vector3 look_at = focus_ + Vector3(0, 1.4f, 0) + ahead;
	// Spring arm against big structures only (layer value 4): pull in fast, ease back out.
	float allowed = dist_;
	if (!overview_ && is_inside_tree()) {
		PhysicsDirectSpaceState3D *space = get_world_3d()->get_direct_space_state();
		if (space) {
			Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(pivot, pivot + offset * 1.08f, 4);
			Dictionary hit = space->intersect_ray(q);
			if (!hit.is_empty()) {
				allowed = Math::max(3.0f, pivot.distance_to(Vector3(hit["position"])) - 0.6f);
			}
		}
	}
	arm_ = allowed < arm_ ? Math::lerp(arm_, allowed, 1.0f - std::exp(-dt * 18.0f)) : Math::lerp(arm_, allowed, 1.0f - std::exp(-dt * 2.0f));
	if (dt == 0.0f) {
		arm_ = allowed;
	}
	pos = pivot + offset * (arm_ / Math::max(dist_, 0.01f));
	if (aim_k_ <= 0.0f && !aim_on_) {
		if (shake_ > 0.0f) {
			pos += Vector3(std::sin(time_ * 53.0f), std::sin(time_ * 71.0f), std::sin(time_ * 37.0f)) * shake_ * shake_scale_ * 0.12f;
			shake_ = Math::max(0.0f, shake_ - dt * 3.0f);
		}
		cam_->set_global_position(pos);
		cam_->look_at(look_at, Vector3(0, 1, 0));

		RenderingServer *rs = RenderingServer::get_singleton();
		rs->global_shader_parameter_set("cutout_from", pos);
		rs->global_shader_parameter_set("cutout_to", tp + Vector3(0, 0.7f, 0));
		rs->global_shader_parameter_set("cutout_radius", overview_ ? 0.0f : 1.6f);
		return;
	}
	// Defend Town Hall's turret view: over the seated kid's right shoulder, the crosshair (the screen's middle) on the
	// line the turret aims along; blended from and back to the usual camera over about a third of a second.
	aim_k_ = dt == 0.0f ? (aim_on_ ? 1.0f : 0.0f) : Math::clamp(aim_k_ + (aim_on_ ? dt : -dt) / 0.35f, 0.0f, 1.0f);
	const float s = aim_k_ * aim_k_ * (3.0f - 2.0f * aim_k_);
	const float cp = std::cos(aim_pitch_);
	const Vector3 fwd(std::sin(aim_yaw_) * cp, std::sin(aim_pitch_), std::cos(aim_yaw_) * cp);
	const Vector3 right(-std::cos(aim_yaw_), 0.0f, std::sin(aim_yaw_));
	Vector3 back = -fwd * 4.1f + right * 1.25f + Vector3(0, 0.75f, 0);
	// (its own spring arm against big structures)
	float want_arm = back.length();
	if (is_inside_tree()) {
		if (PhysicsDirectSpaceState3D *space = get_world_3d()->get_direct_space_state()) {
			Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(aim_pivot_, aim_pivot_ + back * 1.08f, 4);
			Dictionary hit = space->intersect_ray(q);
			if (!hit.is_empty()) {
				want_arm = Math::max(1.0f, aim_pivot_.distance_to(Vector3(hit["position"])) - 0.4f);
			}
		}
	}
	aim_arm_ = want_arm < aim_arm_ || dt == 0.0f ? want_arm : Math::lerp(aim_arm_, want_arm, 1.0f - std::exp(-dt * 3.0f));
	const Vector3 aim_pos = aim_pivot_ + back * (aim_arm_ / Math::max(back.length(), 0.01f));
	const Transform3D usual = Transform3D(Basis(), pos).looking_at(look_at, Vector3(0, 1, 0));
	const Transform3D over = Transform3D(Basis(), aim_pos).looking_at(aim_pos + fwd * 20.0f, Vector3(0, 1, 0));
	Transform3D xf(usual.basis.get_rotation_quaternion().slerp(over.basis.get_rotation_quaternion(), s), usual.origin.lerp(over.origin, s));
	if (shake_ > 0.0f) {
		xf.origin += Vector3(std::sin(time_ * 53.0f), std::sin(time_ * 71.0f), std::sin(time_ * 37.0f)) * shake_ * shake_scale_ * 0.06f;
		shake_ = Math::max(0.0f, shake_ - dt * 3.0f);
	}
	cam_->set_global_transform(xf);
	cam_->set_fov(Math::lerp(base_fov_, base_fov_ - 6.0f, s));
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->global_shader_parameter_set("cutout_from", xf.origin);
	rs->global_shader_parameter_set("cutout_to", aim_pivot_.lerp(tp + Vector3(0, 0.7f, 0), 1.0f - s));
	rs->global_shader_parameter_set("cutout_radius", 1.2f);
}

} // namespace tot
