#pragma once
// A hired helper in Defend Town Hall (docs/design/defend-town-hall.md, section 7): one of the six costume kids,
// a CharacterBody3D with its own KidRig (no new animation: the rig poses it exactly as it poses the player).
//
// This node is the body only: it walks where the game tells it (walk-grid routes, or straight), stands on
// whatever is under it (porch treads and kerbs included), feeds the rig its real velocity, floats its role icon
// over its head and fills its bucket with what it carries. What it does (its role, the candy, the spook) is
// decided in festival_defend_helpers.cpp.
//
// Collision: layer 0 (nothing bumps into it, the kid's rays and the candy's never hit it), mask 1 | 2 (the
// town and the soft wall). The capsule starts 0.42 m up, so steps and kerbs pass under it; its height comes from
// a ray down each tick.

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/sprite3d.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <functional>
#include <vector>

#include "play/kid_rig.h"
#include "play/tick_smooth.h"

namespace tot {

enum HelperRole { HELPER_FOLLOW, HELPER_CREW, HELPER_COLLECT, HELPER_ROLE_COUNT };

class Helper : public godot::CharacterBody3D {
	GDCLASS(Helper, godot::CharacterBody3D)

public:
	static constexpr float RUN = 6.5f; // section 7 (the kid runs at 7.9)
	using RouteFn = std::function<bool(const godot::Vector3 &from, const godot::Vector3 &to, std::vector<godot::Vector3> &path)>;

	// visual: the costume's asset instance (its name is the costume id). route: the walk grid. ignore: a body the
	// helper neither bumps into nor stands on (the kid).
	void setup(godot::Node3D *visual, RouteFn route, godot::PhysicsBody3D *ignore);
	void _physics_process(double delta) override;
	void _process(double delta) override;

	// Orders. go: head for `to` at `speed` (a walk-grid route, re-planned as `to` moves; straight when `direct`
	// or when the grid has no route). halt: stand. place: move there at once.
	void go(const godot::Vector3 &to, float speed, bool direct = false);
	// Every speed it is told to go at is scaled by this (the Black Cat's perk: 1.2). The rig is fed the real velocity.
	void set_speed_scale(float s) { speed_scale_ = s; }
	float speed_scale() const { return speed_scale_; }
	void halt();
	void place(const godot::Vector3 &pos, float yaw);
	bool moving() const { return moving_; }
	float flat_distance_to(const godot::Vector3 &p) const;
	float speed() const { return godot::Vector2(vel_.x, vel_.z).length(); }
	bool stuck() const { return stuck_t_ > 1.2f; }
	float facing() const { return yaw_; }
	void face(const godot::Vector3 &p); // turn to look that way while standing
	// Where the head looks (KidRig::set_look_target); weight 0 hands it back.
	void look(const godot::Vector3 &p, float weight);
	// Sitting on a turret's seat (a crew helper manning it): held at the seat, the rig's seated pose (the car's, as
	// the kid has it on a turret), no walking. set_seat says where the seat is now; off, it stands where it is.
	void set_seated(bool on);
	void set_seat(const godot::Vector3 &pos, float yaw);
	bool seated() const { return seated_; }

	// Showing.
	void set_role(int role); // the icon over the head
	void set_carry(int carry, int cap, bool show); // the bucket's heap and the count under the icon
	void flinch(const godot::Vector3 &from); // knocked (the rig's hurt pose)
	void cheer(int kind); // candy into the bucket (the rig's celebration)
	void set_arms_up(bool on); // the spook's run: both arms thrown up over the head
	void set_highlight(bool on); // the outline glow on what X will act on
	void set_prompt(const godot::String &text); // the bubble over it (empty: none)
	const godot::String &costume() const { return costume_; }
	// The bucket's candy heap: its height scale (tests), -1 when the costume has no bucket_candy part.
	float bucket_heap() const { return bucket_candy_ ? bucket_candy_->get_transform().basis.get_scale().y : -1.0f; }
	KidRig &rig() { return rig_; }

protected:
	static void _bind_methods();

private:
	void follow_path(float dt, godot::Vector3 &desired);
	void stand(float dt);
	void animate(float dt);

	godot::Node3D *visual_root_ = nullptr, *visual_ = nullptr, *bucket_candy_ = nullptr;
	godot::Transform3D bucket_candy_rest_;
	godot::Sprite3D *icon_ = nullptr;
	godot::Label3D *count_ = nullptr, *prompt_ = nullptr;
	godot::String costume_;
	KidRig rig_;
	RouteFn route_;
	godot::RID ignore_;
	TickSmooth tick_smooth_;
	// Movement.
	bool moving_ = false, direct_ = false, grounded_ = true;
	godot::Vector3 target_, path_goal_, vel_, last_pos_;
	float want_speed_ = RUN, speed_scale_ = 1.0f, repath_t_ = 0.0f, stuck_t_ = 0.0f, fall_v_ = 0.0f;
	std::vector<godot::Vector3> path_;
	size_t path_i_ = 0;
	float yaw_ = 0.0f, visual_yaw_ = 0.0f, face_yaw_ = 0.0f;
	bool face_set_ = false;
	bool seated_ = false;
	godot::Vector3 seat_;
	float seat_yaw_ = 0.0f;
	// Animation.
	float time_ = 0.0f, phase_ = 0.0f, step_smooth_ = 0.0f, knock_t_ = 0.0f, arms_ = 0.0f;
	bool arms_up_ = false;
	uint32_t events_ = 0;
	godot::Vector3 hurt_dir_;
	int celebrate_tier_ = 0, role_ = -1;
	bool highlight_ = false;
};

} // namespace tot
