#pragma once
// The dragon kid: a forgiving full-3D platformer moveset (coyote time, jump buffering, variable
// jump with apex hang, ceiling-edge and ledge-lip assists, wing-flap double jump with glide, tail
// spin, roll, ground pound, bounce pads, ledge grab: hang, climb up or drop), fire breath, knockback when hurt, riding the car, a drop
// shadow straight below, plus
// procedural squash-and-stretch animation of the authored character's parts.

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/cpu_particles3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>

#include <vector>

#include "play/kid_rig.h"
#include "play/tick_smooth.h"

namespace tot {

// Animation: KidRig (play/kid_rig.h) poses the costume from a KidAnimInput filled here each frame.
// The previous hand-written animation is kept as animate_legacy() and runs instead when the game is
// started with --anim-v1 (a before/after reference and a kill switch).
class DragonController : public godot::CharacterBody3D {
	GDCLASS(DragonController, godot::CharacterBody3D)

public:
	void _ready() override;
	void _physics_process(double delta) override;
	void _process(double delta) override;

	void set_visual(godot::Node3D *visual);
	// How the tail moves: 0 the dragon's heavy sway, 1 a cat's swish (quick S-curve swings and flicks).
	void set_tail_style(int s) {
		tail_style_ = s;
		rig_.set_tail_style(s);
	}
	// Where the kid's head should look (world position); weight 0 hands it back to the default (the
	// head leads turns and glances at the camera when standing about). No effect with --anim-v1.
	void set_look_target(const godot::Vector3 &pos, float weight) { rig_.set_look_target(pos, weight); }
	// The fire wand held in the left hand (asset fire_wand, with socket_tip); fireballs leave its tip.
	void set_wand(godot::Node3D *wand);
	// Raises the wand arm to the cast pose now (facing already set) and returns where the shot leaves.
	godot::Vector3 cast_from();
	void set_fill(float fill);
	// Pickup feedback: the bucket bounces and the kid does a happy little squash.
	void celebrate(int kind);
	void teleport(const godot::Vector3 &pos, float yaw);
	float collect_radius() const;
	bool is_spinning() const { return spin_t_ > 0.0f; }
	float get_speed() const;
	void set_input_enabled(bool e) { input_enabled_ = e; }
	// Defend Town Hall: set every frame while the shared X / E press should interact instead of spinning.
	void set_spin_hold(bool h) { spin_hold_ = h; }
	bool get_input_enabled() const { return input_enabled_; }
	// Autopilot (review bot): world-space wish direction and buttons replace device input.
	void set_bot(bool active) { bot_ = active; }
	void bot_input(const godot::Vector3 &wish, bool jump_pressed, bool jump_held, bool spin_pressed, bool fire = false) {
		bot_wish_ = wish;
		bot_jump_ = bot_jump_ || jump_pressed;
		bot_hold_ = jump_held;
		bot_spin_ = bot_spin_ || spin_pressed;
		bot_fire_ = bot_fire_ || fire;
	}
	// The bot's roll button (on the ground: roll; in the air: ground pound), for the character showcase.
	void bot_roll() { bot_roll_ = true; }
	// Combat hooks.
	void knockback(const godot::Vector3 &from, float force);
	void set_fire_cooldown(float s) { fire_cooldown_ = s; }
	void set_mounted(bool m);
	bool is_mounted() const { return mounted_; }
	void set_blink(bool hidden);
	godot::Vector3 facing_dir() const;
	void set_facing(float yaw) { facing_ = visual_yaw_ = yaw; }
	const KidRig &rig() const { return rig_; }
	bool is_pounding() const { return pounding_; }
	int grab_count() const { return grabs_; }
	void set_bot_ledges(bool on) { bot_ledges_ = on; } // review: let the bot grab ledges (ledge test)
	bool is_hanging() const { return hanging_ || climb_t_ >= 0.0f; }
	// Where the kid is drawn on the current frame: the body's position eased between physics ticks
	// (see play/tick_smooth.h). Cameras aim at this, not at get_global_position(), or the kid judders
	// on screen. Computed for the frame being drawn whenever it is asked for, so it does not matter
	// whether the camera or the kid is processed first.
	godot::Vector3 smooth_position() const {
		const godot::Vector3 p = get_global_position();
		return p + tick_smooth_.offset(p);
	}

protected:
	static void _bind_methods();

private:
	struct Part {
		godot::Node3D *node = nullptr;
		godot::Transform3D rest;
	};
	void find_parts(godot::Node *n);
	void assist(const godot::Vector3 &wish);
	void step_up(const godot::Vector3 &wish);
	bool try_grab(const godot::Vector3 &wish);
	void super_bounce();
	bool trampoline_below(float vy);
	bool try_mantle(const godot::Vector3 &wish);
	void begin_climb(const godot::Vector3 &to, float arc, float duration);
	void release_ledge(bool climb);
	void puff(const godot::Vector3 &pos, int amount, float spread, const godot::Color &color, float speed);
	void magic_dust_burst(); // the double jump for costumes without wings
	std::vector<godot::CPUParticles3D *> puffs_;
	int next_puff_ = 0;
	float bucket_punch_ = 0.0f;
	godot::Transform3D bucket_rest_;
	godot::Node3D *bucket_ = nullptr;
	float step_phase_prev_ = 0.0f;
	int step_parity_ = 0;
	void pose(Part &p, const godot::Vector3 &euler, const godot::Vector3 &offset = godot::Vector3());

	godot::Node3D *visual_root_ = nullptr; // yaw + squash
	godot::Node3D *visual_ = nullptr; // authored model
	godot::OmniLight3D *bucket_light_ = nullptr;
	Part body_, head_, wing_l_, wing_r_, tail_, leg_l_, leg_r_, arm_l_, arm_r_, bucket_candy_;
	// The cat's swish: the tail's meshes get a travelling sideways wave in the toon shader (tail_wave).
	std::vector<godot::GeometryInstance3D *> tail_meshes_;
	float tail_len_ = 0.0f;
	void swish_tail(float sf, bool air);

	bool input_enabled_ = true;
	bool spin_hold_ = false;
	bool bot_ = false, bot_jump_ = false, bot_hold_ = false, bot_spin_ = false, bot_fire_ = false, bot_roll_ = false;
	float fire_cd_ = 0.0f, fire_cooldown_ = 0.45f, knock_t_ = 0.0f;
	bool mounted_ = false;
	float step_smooth_ = 0.0f;
	godot::Vector3 bot_wish_;
	float coyote_ = 0.0f, buffer_ = 0.0f;
	bool flap_used_ = false, jump_cut_ = false, spin_air_used_ = false;
	float glide_t_ = 0.0f, flap_anim_ = 0.0f, bounce_grace_ = 0.0f;
	float since_jump_press_ = 10.0f, bounce_t_ = 10.0f, bounce_speed_ = 0.0f; // trampoline timing
	bool super_done_ = true;
	bool bounce_air_ = false; // launched by a trampoline and not pressed jump since
	float spin_t_ = 0.0f, roll_t_ = 0.0f, roll_cd_ = 0.0f;
	float pound_stall_ = 0.0f;
	bool pounding_ = false;
	float shockwave_t_ = 0.0f;
	float facing_ = 0.0f, visual_yaw_ = 0.0f;
	int tail_style_ = 0;
	float phase_ = 0.0f, squash_ = 0.0f, squash_v_ = 0.0f;
	float roar_t_ = 0.0f, time_ = 0.0f;
	float cele_last_ = -10.0f; // time_ of the last candy pickup (fades the squash kick along a trail)
	// Drawing between physics ticks: the visual (and the drop shadow) are shifted by smooth_off_.
	void physics_step(double delta);
	TickSmooth tick_smooth_;
	godot::Vector3 smooth_off_;
	godot::Node3D *shadow_ = nullptr;
	godot::Vector3 shadow_rest_;
	godot::Node3D *wand_ = nullptr, *wand_tip_ = nullptr;
	float cast_t_ = 0.0f; // the wand-flick animation
	void attach_wand();
	void pose_cast_arm();
	// Animation: the rig (default), or the legacy path with --anim-v1.
	KidRig rig_;
	bool anim_v1_ = false;
	uint32_t anim_events_ = 0; // KidEvent bits latched since the last _process
	float ev_land_impact_ = 0.0f;
	godot::Vector3 ev_hurt_dir_;
	int ev_celebrate_tier_ = 0;
	void animate_legacy(double delta);
	void animate_rig(float dt);
	// Review aids (TOT_RIG_COSTUME, TOT_RIG_REVIEW, TOT_RIG_CAM; see dragon_controller.cpp): inert without them.
	void review_step(float dt);
	void review_camera();
	godot::Node3D *review_asset(const godot::String &id);
	bool was_on_floor_ = true;
	float last_vy_ = 0.0f;
	float fill_ = 0.0f;
	// Ledge grab: hanging from ledge_ (the lip point, top surface height) on a wall facing ledge_n_;
	// climbing eases from climb_from_ to climb_to_ while climb_t_ runs 0..1.
	bool hanging_ = false, ledge_enabled_ = true, bot_ledges_ = false;
	int grabs_ = 0;
	godot::Vector3 ledge_, ledge_n_, climb_from_, climb_to_;
	float climb_t_ = -1.0f, regrab_cd_ = 0.0f, hang_t_ = 0.0f;
	float climb_arc_ = 0.0f, climb_dur_ = 0.3f; // > 0 arc: a vault over a fence
};

} // namespace tot
