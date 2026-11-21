#include "play/helper.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/capsule_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cmath>

#include "core/fonts.h"
#include "gen/neighborhood_generator.h"
#include "gen/types.h"
#include "play/drop_shadow.h"

using namespace godot;

namespace tot {

namespace {
constexpr float CAPSULE_BOTTOM = 0.42f; // steps and kerbs below this pass under the capsule
constexpr float STEP_UP = 0.5f, STEP_DOWN = 0.38f;
constexpr float ICON_Y = 1.9f;

float flat(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

float angle_lerp(float a, float b, float t) {
	float d = std::fmod(b - a + float(Math_PI) * 3.0f, float(Math_TAU)) - float(Math_PI);
	return a + d * t;
}

// The role icons over a helper's head (section 7): footprints (Follow), a wrench (Crew), a bucket (Collect), each
// on a round navy badge with a rim in the role's colour, like the HUD's pills.
Ref<ImageTexture> role_icon(int role) {
	constexpr int S = 64;
	Ref<Image> img = Image::create(S, S, false, Image::FORMAT_RGBA8);
	static const Color RIM[HELPER_ROLE_COUNT] = { Color(0.45f, 1.0f, 0.85f), Color(1.0f, 0.8f, 0.38f), Color(1.0f, 0.62f, 0.25f) };
	const Color navy(0.07f, 0.08f, 0.2f, 0.92f), cream(1.0f, 0.93f, 0.8f), ink(0.25f, 0.12f, 0.2f);
	auto seg = [](Vector2 p, Vector2 a, Vector2 b) {
		const Vector2 ab = b - a;
		const float t = Math::clamp((p - a).dot(ab) / ab.length_squared(), 0.0f, 1.0f);
		return (a + ab * t).distance_to(p);
	};
	auto ellipse = [](Vector2 p, Vector2 c, Vector2 r, float rot) {
		const Vector2 q = (p - c).rotated(-rot);
		return Vector2(q.x / r.x, q.y / r.y).length();
	};
	for (int y = 0; y < S; ++y) {
		for (int x = 0; x < S; ++x) {
			const Vector2 p(x + 0.5f, y + 0.5f);
			const float r = p.distance_to(Vector2(32, 32));
			Color c(0, 0, 0, 0);
			if (r < 30.5f) {
				c = r > 27.0f ? RIM[role] : navy;
			} else if (r < 32.0f) {
				c = Color(RIM[role].r, RIM[role].g, RIM[role].b, (32.0f - r) / 1.5f);
			}
			bool fg = false, dark = false;
			Color col = cream;
			if (role == HELPER_FOLLOW) {
				// Two little shoe prints, one stepping ahead of the other.
				for (int k = 0; k < 2; ++k) {
					const Vector2 o = k == 0 ? Vector2(24, 38) : Vector2(40, 24);
					const float sole = ellipse(p, o, Vector2(5.2f, 8.0f), 0.25f), heel = ellipse(p, o + Vector2(2.3f, 11.5f).rotated(0.25f), Vector2(4.0f, 3.6f), 0.25f);
					fg = fg || sole < 1.0f || heel < 1.0f;
				}
				col = Color(0.75f, 1.0f, 0.92f);
			} else if (role == HELPER_CREW) {
				// A spanner: a handle down to the lower left, an open jaw at the upper right.
				const Vector2 a(20, 45), b(38, 27), head(41, 23);
				const bool handle = seg(p, a, b) < 4.2f;
				const bool ring = p.distance_to(head) < 9.5f;
				const Vector2 jaw = (p - head).rotated(float(Math_PI) * 0.25f);
				const bool notch = jaw.y < -1.0f && std::abs(jaw.x) < 3.6f;
				fg = (handle || ring) && !notch;
				dark = p.distance_to(a) < 1.8f;
				col = Color(1.0f, 0.86f, 0.5f);
			} else {
				// A trick-or-treat bucket with its handle, a pumpkin face on the front.
				const float t = (p.y - 27.0f) / 19.0f;
				const float half = 14.0f - 3.5f * t;
				const bool body = t >= 0.0f && t <= 1.0f && std::abs(p.x - 32.0f) < half;
				const float hr = std::abs(p.distance_to(Vector2(32, 28)) - 11.0f);
				const bool handle = hr < 1.6f && p.y < 27.0f;
				const bool rim = body && t < 0.14f;
				fg = body || handle;
				col = handle ? cream : (rim ? Color(1.0f, 0.78f, 0.45f) : Color(1.0f, 0.55f, 0.18f));
				const bool eye = body && !rim && ((p.distance_to(Vector2(27, 34)) < 2.4f) || (p.distance_to(Vector2(37, 34)) < 2.4f));
				const bool mouth = body && std::abs(p.y - 40.5f - 0.04f * (p.x - 32.0f) * (p.x - 32.0f)) < 1.3f && std::abs(p.x - 32.0f) < 6.5f;
				dark = eye || mouth;
			}
			if (fg && r < 27.0f) {
				c = dark ? ink : col;
			}
			img->set_pixel(x, y, c);
		}
	}
	img->generate_mipmaps();
	return ImageTexture::create_from_image(img);
}

Label3D *bubble(float size, const Color &fill) {
	Label3D *l = memnew(Label3D);
	l->set_font(display_font());
	l->set_billboard_mode(BaseMaterial3D::BILLBOARD_ENABLED);
	l->set_font_size(64);
	l->set_outline_size(16);
	l->set_pixel_size(0.004f * size);
	l->set_modulate(fill);
	l->set_outline_modulate(Color(0.15f, 0.05f, 0.25f));
	l->set_draw_flag(Label3D::FLAG_DISABLE_DEPTH_TEST, true);
	l->set_render_priority(2);
	l->set_visible(false);
	return l;
}

Node3D *find_named(Node *n, const StringName &name) {
	if (n->get_name() == name) {
		return Object::cast_to<Node3D>(n);
	}
	for (int i = 0; i < n->get_child_count(); ++i) {
		if (Node3D *f = find_named(n->get_child(i), name)) {
			return f;
		}
	}
	return nullptr;
}
} // namespace

void Helper::_bind_methods() {
}

void Helper::setup(Node3D *visual, RouteFn route, PhysicsBody3D *ignore) {
	route_ = std::move(route);
	set_collision_layer(0);
	set_collision_mask(1 | 2);
	if (ignore) {
		ignore_ = ignore->get_rid(); // (the floor ray skips it too)
		add_collision_exception_with(ignore); // the kid's capsule is on layer 1: walk through it, never shove it
	}
	set_motion_mode(MOTION_MODE_FLOATING); // (its height comes from the ray down, not from a floor)
	CollisionShape3D *cs = memnew(CollisionShape3D);
	Ref<CapsuleShape3D> cap;
	cap.instantiate();
	cap->set_radius(0.28f);
	cap->set_height(0.9f);
	cs->set_shape(cap);
	cs->set_position(Vector3(0, CAPSULE_BOTTOM + 0.45f, 0));
	add_child(cs);
	visual_root_ = memnew(Node3D);
	visual_root_->set_name("VisualRoot");
	add_child(visual_root_);
	visual_ = visual;
	costume_ = visual ? String(visual->get_name()) : String();
	if (visual_) {
		visual_root_->add_child(visual_);
		// As the kid's own (DragonController::set_visual): the moonlight rim, no drop-shadow decals on it, the
		// bucket's candy heap found before the rig takes the parts over.
		set_instance_param_recursive(visual_, "rim_strength", 0.22f);
		set_layers_recursive(visual_, LAYER_NO_DECALS);
		bucket_candy_ = find_named(visual_, "bucket_candy");
		if (bucket_candy_) {
			bucket_candy_rest_ = bucket_candy_->get_transform();
		}
		rig_.bind(visual_root_, visual_);
		rig_.set_tail_style(costume_ == "kid_cat" ? 1 : 0);
	}
	icon_ = memnew(Sprite3D);
	icon_->set_billboard_mode(BaseMaterial3D::BILLBOARD_ENABLED);
	icon_->set_draw_flag(SpriteBase3D::FLAG_SHADED, false);
	icon_->set_draw_flag(SpriteBase3D::FLAG_DISABLE_DEPTH_TEST, true);
	icon_->set_alpha_cut_mode(SpriteBase3D::ALPHA_CUT_DISABLED);
	icon_->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
	icon_->set_render_priority(1);
	icon_->set_pixel_size(0.0058f);
	icon_->set_position(Vector3(0, ICON_Y, 0));
	icon_->set_layer_mask(LAYER_NO_DECALS);
	add_child(icon_);
	count_ = bubble(0.85f, Color(1.0f, 0.86f, 0.5f));
	count_->set_position(Vector3(0, ICON_Y + 0.33f, 0));
	add_child(count_);
	prompt_ = bubble(1.0f, Color(1.0f, 0.93f, 0.8f));
	prompt_->set_position(Vector3(0, ICON_Y + 0.7f, 0));
	add_child(prompt_);
	set_carry(0, 20, false);
	set_physics_process(true);
	set_process(true);
}

void Helper::set_role(int role) {
	role = Math::clamp(role, 0, int(HELPER_ROLE_COUNT) - 1);
	if (role == role_ || !icon_) {
		return;
	}
	role_ = role;
	icon_->set_texture(role_icon(role));
}

void Helper::set_carry(int carry, int cap, bool show) {
	const float fill = cap > 0 ? Math::clamp(float(carry) / float(cap), 0.0f, 1.0f) : 0.0f;
	if (bucket_candy_) {
		// The bucket's heap (as the kid's: DragonController::set_fill): a little showing when empty, heaped when full.
		const float s = Math::max(0.04f, carry > 0 ? 0.2f + 0.8f * fill : 0.04f);
		bucket_candy_->set_transform(Transform3D(bucket_candy_rest_.basis.scaled(Vector3(1.0f, s, 1.0f)), bucket_candy_rest_.origin));
		bucket_candy_->set_visible(carry > 0);
	}
	if (count_) {
		count_->set_text(vformat("%d/%d", carry, cap));
		count_->set_modulate(carry >= cap ? Color(1.0f, 0.6f, 0.4f) : Color(1.0f, 0.86f, 0.5f));
		count_->set_visible(show);
	}
}

void Helper::flinch(const Vector3 &from) {
	Vector3 d = get_global_position() - from;
	d.y = 0.0f;
	hurt_dir_ = d.length() > 0.01f ? d.normalized() : Vector3(0, 0, 1);
	events_ |= KID_EV_HURT;
	knock_t_ = 0.32f;
}

void Helper::cheer(int kind) {
	events_ |= KID_EV_CELEBRATE;
	celebrate_tier_ = candy_tier(kind);
}

void Helper::set_arms_up(bool on) {
	arms_up_ = on;
}

void Helper::set_highlight(bool on) {
	if (on == highlight_ || !visual_) {
		return;
	}
	highlight_ = on;
	set_instance_param_recursive(visual_, "rim_strength", on ? 0.6f : 0.22f); // the outline glow (as the flag's)
}

void Helper::set_prompt(const String &text) {
	if (!prompt_) {
		return;
	}
	prompt_->set_text(text);
	prompt_->set_visible(!text.is_empty());
}

void Helper::go(const Vector3 &to, float speed, bool direct) {
	if (!moving_ || direct != direct_ || flat(to, target_) > 0.05f) {
		if (!moving_ || direct != direct_) {
			path_.clear();
		}
		target_ = to;
	}
	moving_ = true;
	direct_ = direct;
	want_speed_ = speed * speed_scale_;
	face_set_ = false;
}

void Helper::halt() {
	moving_ = false;
	path_.clear();
}

void Helper::place(const Vector3 &pos, float yaw) {
	set_global_position(pos);
	last_pos_ = pos;
	vel_ = Vector3();
	yaw_ = visual_yaw_ = yaw;
	halt();
	tick_smooth_.snap(pos);
	events_ |= KID_EV_TELEPORT;
}

float Helper::flat_distance_to(const Vector3 &p) const {
	return flat(get_global_position(), p);
}

void Helper::face(const Vector3 &p) {
	const Vector3 d = p - get_global_position();
	if (Vector2(d.x, d.z).length() > 0.05f) {
		face_yaw_ = std::atan2(d.x, d.z);
		face_set_ = true;
	}
}

void Helper::look(const Vector3 &p, float weight) {
	rig_.set_look_target(p, weight);
}

void Helper::set_seated(bool on) {
	if (on == seated_) {
		return;
	}
	seated_ = on;
	halt();
	vel_ = Vector3();
	if (on) {
		seat_ = get_global_position();
		seat_yaw_ = yaw_;
	}
}

void Helper::set_seat(const Vector3 &pos, float yaw) {
	if (!seated_) {
		return;
	}
	if (flat(seat_, pos) > 0.5f || std::abs(seat_.y - pos.y) > 0.5f) {
		place(pos, yaw); // (a jump onto the seat: no glide through the turret's base)
		seated_ = true;
	}
	seat_ = pos;
	seat_yaw_ = yaw;
}

// The next waypoint toward the target (a walk-grid route, re-planned every 0.8 s or when the target moves),
// and the velocity that walks to it.
void Helper::follow_path(float dt, Vector3 &desired) {
	const Vector3 pos = get_global_position();
	desired = Vector3();
	if (!moving_) {
		return;
	}
	const float left = flat(pos, target_);
	if (left < 0.3f) {
		return; // (there: stand until told otherwise)
	}
	Vector3 wp = target_;
	if (!direct_) {
		repath_t_ -= dt;
		if (path_.empty() || repath_t_ <= 0.0f || flat(path_goal_, target_) > 1.0f || stuck_t_ > 0.8f) {
			path_.clear();
			path_i_ = 0;
			repath_t_ = 0.8f;
			path_goal_ = target_;
			if (!route_ || !route_(pos, target_, path_) || path_.empty()) {
				path_.assign(1, target_); // (no grid here, or no route: straight)
			} else if (flat(path_.back(), target_) > 0.4f) {
				path_.push_back(target_);
			}
			if (stuck_t_ > 0.8f) {
				stuck_t_ = 0.4f;
			}
		}
		while (path_i_ + 1 < path_.size() && flat(path_[path_i_], pos) < 0.6f) {
			path_i_++;
		}
		wp = path_[path_i_];
	}
	Vector3 to = wp - pos;
	to.y = 0.0f;
	if (to.length() < 0.01f) {
		return;
	}
	const float sp = want_speed_ * Math::clamp(left / 0.9f, 0.35f, 1.0f);
	desired = to.normalized() * sp;
}

// Stand on whatever is under the kid: up a step or a kerb at once (the visual eases up after it), down a small
// one the same way, a fall with gravity past that.
void Helper::stand(float dt) {
	Vector3 p = get_global_position();
	PhysicsDirectSpaceState3D *space = is_inside_tree() ? get_world_3d()->get_direct_space_state() : nullptr;
	float floor_y = -1e9f;
	if (space) {
		Ref<PhysicsRayQueryParameters3D> q = PhysicsRayQueryParameters3D::create(p + Vector3(0, STEP_UP + 0.25f, 0), p - Vector3(0, 1.5f, 0), 1);
		TypedArray<RID> ex;
		ex.push_back(get_rid());
		if (ignore_.is_valid()) {
			ex.push_back(ignore_);
		}
		q->set_exclude(ex);
		const Dictionary hit = space->intersect_ray(q);
		if (!hit.is_empty() && Vector3(hit["normal"]).y > 0.5f) {
			floor_y = Vector3(hit["position"]).y;
		}
	}
	const float rise = floor_y - p.y;
	if (rise > 0.0f && rise <= STEP_UP + 0.01f) {
		p.y = floor_y;
		step_smooth_ -= rise;
		fall_v_ = 0.0f;
		grounded_ = true;
	} else if (rise <= 0.0f && rise >= -STEP_DOWN && (grounded_ || fall_v_ >= -2.0f)) {
		p.y = floor_y;
		step_smooth_ -= rise;
		fall_v_ = 0.0f;
		grounded_ = true;
	} else {
		fall_v_ -= 20.0f * dt;
		p.y += fall_v_ * dt;
		if (p.y <= floor_y) {
			p.y = floor_y;
			fall_v_ = 0.0f;
			grounded_ = true;
		} else {
			grounded_ = false;
		}
	}
	step_smooth_ = Math::clamp(step_smooth_, -0.6f, 0.6f);
	set_global_position(p);
}

void Helper::_physics_process(double delta) {
	if (Engine::get_singleton()->is_editor_hint() || !visual_root_) {
		return;
	}
	const float dt = float(delta);
	if (seated_) {
		// On a turret's seat: held there, turning with its aim (the visual eases after it).
		set_global_position(seat_);
		vel_ = Vector3();
		yaw_ = seat_yaw_;
		grounded_ = true;
		stuck_t_ = 0.0f;
		tick_smooth_.tick(seat_);
		return;
	}
	const Vector3 before = get_global_position();
	Vector3 desired;
	follow_path(dt, desired);
	Vector3 h(vel_.x, 0.0f, vel_.z);
	h = h.move_toward(desired, (desired.length() > h.length() ? 26.0f : 34.0f) * dt);
	set_velocity(h);
	move_and_slide(); // (walls: the hall, hedges, columns, shop fronts)
	stand(dt);
	const Vector3 now = get_global_position();
	Vector3 real = (now - before) / Math::max(dt, 1e-4f);
	if ((now - before).length() > 3.0f) {
		real = Vector3();
	}
	vel_ = Vector3(real.x, grounded_ ? 0.0f : real.y, real.z);
	const float sp = Vector2(real.x, real.z).length();
	if (moving_ && desired.length() > 1.0f && sp < desired.length() * 0.3f) {
		stuck_t_ += dt;
	} else {
		stuck_t_ = Math::max(0.0f, stuck_t_ - dt * 2.0f);
	}
	if (sp > 0.4f) {
		yaw_ = std::atan2(real.x, real.z);
	} else if (face_set_) {
		yaw_ = face_yaw_;
	}
	tick_smooth_.tick(now);
}

void Helper::_process(double delta) {
	if (Engine::get_singleton()->is_editor_hint() || !visual_root_ || !rig_.bound()) {
		return;
	}
	animate(float(delta));
}

// The rig, fed the way DragonController::animate_rig feeds it: real velocity, the gait clock from the ground
// speed, the eased visual yaw, the one-shot events.
void Helper::animate(float dt) {
	time_ += dt;
	const float speed = Vector2(vel_.x, vel_.z).length();
	phase_ += dt * (4.0f + speed * 1.7f);
	visual_yaw_ = angle_lerp(visual_yaw_, yaw_, 1.0f - std::exp(-dt * 12.0f));
	step_smooth_ = Math::lerp(step_smooth_, 0.0f, 1.0f - std::exp(-dt * 18.0f));
	knock_t_ = Math::max(0.0f, knock_t_ - dt);
	const Vector3 smooth = tick_smooth_.offset(get_global_position());
	KidAnimInput in;
	in.dt = dt;
	in.time = time_;
	in.phase = phase_;
	in.velocity = vel_;
	in.run_speed = RUN * speed_scale_; // (the Black Cat's longer, quicker stride at its own run)
	in.yaw = visual_yaw_;
	in.step_offset = step_smooth_;
	in.smooth_offset = smooth;
	in.on_floor = grounded_;
	in.mounted = seated_; // (the car's seated pose)
	in.knocked = knock_t_ > 0.0f;
	in.events = events_;
	in.hurt_dir = hurt_dir_;
	in.celebrate_tier = celebrate_tier_;
	if (Viewport *vp = get_viewport()) {
		if (Camera3D *cam = vp->get_camera_3d()) {
			in.has_camera = true;
			in.camera_pos = cam->get_global_position();
		}
	}
	events_ = 0;
	rig_.update(in);
	// The spook (section 7): running away with both arms thrown up. The rig's pose is written fresh every update;
	// this turns the upper arms up over the head on top of it (the run's swing stays in them, with a little
	// panicky waggle). The head and the body are left exactly as the rig posed them.
	arms_ = Math::move_toward(arms_, arms_up_ ? 1.0f : 0.0f, dt * (arms_up_ ? 5.0f : 3.0f));
	if (arms_ > 0.001f) {
		const float a = arms_ * arms_ * (3.0f - 2.0f * arms_);
		const float wag = std::sin(time_ * 15.0f) * 0.16f;
		if (Node3D *l = rig_.joint(KidRig::J_ARM_L)) {
			l->rotate_object_local(Vector3(0, 0, 1), (2.25f + wag) * a);
			l->rotate_object_local(Vector3(1, 0, 0), -0.3f * a);
		}
		if (Node3D *r = rig_.joint(KidRig::J_ARM_R)) {
			r->rotate_object_local(Vector3(0, 0, 1), -(2.25f - wag) * a);
			r->rotate_object_local(Vector3(1, 0, 0), -0.3f * a);
		}
		for (int j : { int(KidRig::J_FOREARM_L), int(KidRig::J_FOREARM_R) }) {
			if (Node3D *f = rig_.joint(j)) {
				f->rotate_object_local(Vector3(1, 0, 0), -0.35f * a);
			}
		}
	}
	if (icon_) {
		const float bob = std::sin(time_ * 2.4f) * 0.04f;
		icon_->set_position(Vector3(0, ICON_Y + bob, 0) + smooth);
		count_->set_position(Vector3(0, ICON_Y + 0.33f + bob, 0) + smooth);
		prompt_->set_position(Vector3(0, ICON_Y + 0.7f, 0) + smooth);
	}
}

} // namespace tot
