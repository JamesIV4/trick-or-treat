#include "play/health_bar.h"

#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace tot {

namespace {
// A pill in camera space: its own billboard (scale-free, so a bar on a scaled node keeps its size), a dark
// plum track and rim like the HUD's pills, the fill with a soft painted sheen across its top, the pale chunk
// that was just lost, notches, a white flash on a hit, and the fade.
const char *SHADER = R"(
shader_type spatial;
render_mode unshaded, cull_disabled, shadows_disabled, fog_disabled, depth_draw_never, blend_mix;

instance uniform float fill = 1.0;
instance uniform float trail = 1.0;
instance uniform vec4 fill_color : source_color = vec4(1.0, 0.4, 0.3, 1.0);
instance uniform float alpha = 1.0;
instance uniform float flash = 0.0;
instance uniform float segments = 0.0;
instance uniform vec2 size = vec2(1.0, 0.2);

void vertex() {
	vec3 right = normalize(INV_VIEW_MATRIX[0].xyz);
	vec3 up = normalize(INV_VIEW_MATRIX[1].xyz);
	vec3 toward = normalize(INV_VIEW_MATRIX[3].xyz - MODEL_MATRIX[3].xyz);
	// (pulled a little toward the lens so it never sinks into a bobbing head)
	vec3 world = MODEL_MATRIX[3].xyz + right * VERTEX.x * size.x + up * VERTEX.y * size.y + toward * 0.25;
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(world, 1.0);
}

void fragment() {
	vec2 half_size = size * 0.5;
	vec2 p = (UV - 0.5) * size;
	float r = half_size.y;
	vec2 q = abs(p) - (half_size - vec2(r));
	float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
	float aa = max(fwidth(d), 1e-4);
	float outer = 1.0 - smoothstep(-aa, aa, d);
	float rim_w = size.y * 0.2;
	float inner = 1.0 - smoothstep(-aa, aa, d + rim_w);
	float x = (p.x + half_size.x - rim_w) / max(size.x - 2.0 * rim_w, 1e-3);
	float ty = clamp((p.y + half_size.y - rim_w) / max(size.y - 2.0 * rim_w, 1e-3), 0.0, 1.0);
	vec3 track = vec3(0.07, 0.035, 0.13);
	vec3 rim = vec3(0.2, 0.09, 0.3);
	vec3 col = track * mix(1.3, 0.8, ty);
	if (x < fill) {
		vec3 c = fill_color.rgb * mix(1.12, 0.78, ty);
		c = mix(c, vec3(1.0, 0.97, 0.9), smoothstep(0.42, 0.12, ty) * 0.38);
		col = c;
	} else if (x < trail) {
		col = mix(vec3(1.0, 0.9, 0.72), fill_color.rgb, 0.2);
	}
	if (segments > 0.5) {
		float s = abs(fract(x * segments + 0.5) - 0.5) / max(fwidth(x * segments), 1e-4);
		col *= mix(0.55, 1.0, smoothstep(0.5, 1.5, s));
	}
	col = mix(col, vec3(1.0), flash * 0.65);
	col = mix(rim, col, inner);
	ALBEDO = col;
	ALPHA = outer * alpha;
}
)";
} // namespace

Ref<ShaderMaterial> HealthBar::make_material() {
	Ref<Shader> sh;
	sh.instantiate();
	sh->set_code(SHADER);
	Ref<ShaderMaterial> m;
	m.instantiate();
	m->set_shader(sh);
	m->set_render_priority(10); // over the monsters' outlines and the candy glows
	return m;
}

void HealthBar::attach(Node3D *parent, const Ref<Material> &material, const Vector3 &offset, float width, Show show, const Color &fill) {
	detach();
	if (!parent) {
		return;
	}
	width_ = Math::max(0.2f, width);
	height_ = Math::clamp(width_ * 0.16f, 0.11f, 0.26f);
	show_ = show;
	Ref<QuadMesh> q;
	q.instantiate();
	q->set_size(Vector2(1.0f, 1.0f));
	node_ = memnew(MeshInstance3D);
	node_->set_name("HealthBar");
	node_->set_mesh(q);
	node_->set_material_override(material);
	node_->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	// The quad is moved in the vertex shader: give culling a box that holds it from any side.
	const float e = width_ * 0.6f + 0.3f;
	node_->set_custom_aabb(AABB(Vector3(-e, -e, -e), Vector3(e, e, e) * 2.0f));
	node_->set_position(offset);
	node_->set_visible(false);
	parent->add_child(node_);
	node_id_ = node_->get_instance_id();
	alpha_ = 0.0f;
	dirty_ = true;
	set_fill(fill);
	node_->set_instance_shader_parameter("size", Vector2(width_, height_));
	push();
}

void HealthBar::detach() {
	if (node_ && UtilityFunctions::is_instance_id_valid(node_id_)) {
		node_->queue_free();
	}
	node_ = nullptr;
	node_id_ = 0;
}

void HealthBar::set_value(float hp, float max_hp) {
	max_hp = Math::max(max_hp, 1e-3f);
	hp = Math::clamp(hp, 0.0f, max_hp);
	if (hp < hp_ - 1e-4f && max_hp == max_) {
		flash_ = 1.0f;
		trail_hold_ = 0.35f;
	}
	if (hp != hp_ || max_hp != max_) {
		dirty_ = true;
	}
	hp_ = hp;
	max_ = max_hp;
	if (trail_ < fraction()) {
		trail_ = fraction(); // (healed: no chunk)
	}
}

bool HealthBar::shown() const {
	if (!node_ || hidden_ || hp_ <= 0.0f) {
		return false;
	}
	return show_ == ALWAYS || hp_ < max_ - 1e-4f;
}

void HealthBar::update(float dt) {
	if (!node_) {
		return;
	}
	const float want = shown() ? 1.0f : 0.0f;
	const float a = Math::move_toward(alpha_, want, dt * (want > alpha_ ? 8.0f : 3.0f));
	const float f = fraction();
	const float sf = Math::move_toward(shown_fill_, f, dt * 4.0f);
	float tr = trail_;
	if (trail_hold_ > 0.0f) {
		trail_hold_ -= dt;
	} else {
		tr = Math::move_toward(trail_, sf, dt * 0.9f);
	}
	const float fl = Math::max(0.0f, flash_ - dt * 5.0f);
	if (a != alpha_ || sf != shown_fill_ || tr != trail_ || fl != flash_) {
		dirty_ = true;
	}
	alpha_ = a;
	shown_fill_ = sf;
	trail_ = Math::max(tr, sf);
	flash_ = fl;
	push();
}

void HealthBar::set_offset(const Vector3 &offset) {
	if (node_) {
		node_->set_position(offset);
	}
}

void HealthBar::set_fill(const Color &c) {
	if (node_) {
		node_->set_instance_shader_parameter("fill_color", c);
	}
}

void HealthBar::set_segments(int segments) {
	if (node_) {
		node_->set_instance_shader_parameter("segments", float(Math::max(0, segments)));
	}
}

void HealthBar::push() {
	if (!node_ || !dirty_) {
		return;
	}
	dirty_ = false;
	node_->set_visible(alpha_ > 0.01f);
	node_->set_instance_shader_parameter("fill", shown_fill_);
	node_->set_instance_shader_parameter("trail", trail_);
	node_->set_instance_shader_parameter("flash", flash_);
	node_->set_instance_shader_parameter("alpha", alpha_);
}

} // namespace tot
