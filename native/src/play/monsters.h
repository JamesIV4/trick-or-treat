#pragma once
// Monster infestations. Each unfreed settlement has nests (one monster type each) that keep
// replacing the monsters you defeat, and big thorn vines blocking paths and doorsteps. Monsters
// wander, then wobble their way toward the player and telegraph simple attacks: lunges, hops,
// swoops, thrown bones and goo, charges, pounces and spore puffs. Destroy every nest and burn
// every vine to free the area and wake its travel gate.

#include <godot_cpp/classes/character_body3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>

#include <functional>
#include <memory>
#include <vector>

#include "core/rng.h"
#include "play/combat.h"
#include "play/health_bar.h"
#include "play/monster_anim.h"
#include "play/monster_tiers.h"
#include "play/monster_art.h"
#include "play/monster_rig.h"
#include "play/nav_grid.h"
#include "play/tick_smooth.h"

namespace tot {

struct Area;
struct AreaState;
struct RegionPlan;

// Everything monsters need from the game.
struct MonsterWorld {
	Combat *combat = nullptr;
	MonsterArtKit *art = nullptr;
	godot::Ref<godot::Material> toon;
	std::function<godot::Vector3()> player_pos;
	std::function<void(const godot::Vector3 &from)> hurt_player;
	std::function<float(float, float)> ground;
	std::function<void(const char *event, const godot::Vector3 &pos)> event;
	std::function<void(const godot::Vector3 &pos, int count)> drop_candy;
	// A brief fountain of candy shooting up out of a destroyed spawner or thorn nest.
	std::function<void(const godot::Vector3 &pos, int count)> candy_fountain;
	// Walkable route from rom to 	o around houses, fences and hedges (waypoints, last = goal);
	// false when no settlement grid covers rom (open country: go straight).
	std::function<bool(const godot::Vector3 &from, const godot::Vector3 &to, std::vector<godot::Vector3> &path)> route;
};

struct MonsterTuning {
	enum Attack { LUNGE, HOP, SWOOP, THROW, CHARGE, POUNCE, PUFF, GRAB };
	float speed, hp, reach, aggro, windup, cooldown;
	Attack attack;
	bool flying, phase, hops;
	float hover;
	int max_alive;
	float nest_hp;
	godot::Color color;
};
const MonsterTuning &tuning(MonsterType t);

// Review aid (TOT_MONSTER_TEST in festival_game.cpp): a line of text in the top-left corner of the
// picture (created under `parent` on the first call), so a recording says what it shows.
void monster_review_label(godot::Node *parent, const godot::String &text);

class MonsterNest;
class Monster;

// Defend Town Hall (game mode 2, festival_defend.cpp): the target a marching monster heads for and hits.
// A monster with one set walks the flow field to the hall at full speed (no nest, no leash), takes a swing
// at the player only when they come within `engage`, then carries on, and attacks the hall from the ring
// round it with its usual wind-up and attack; a landed hit there calls hit_hall. A monster with none
// (every other mode) targets the player exactly as before.
struct MonsterSiege {
	godot::Vector3 hall; // the hall's centre, on the ground
	float hall_radius = 3.2f; // its footprint: the point attacked is the nearest one on this circle
	// Or (x > 0) an axis-aligned rectangle of these half extents (x, z) round `hall` (the crescent map's Town Hall
	// on its porch): the point attacked is the nearest one on its edge.
	godot::Vector2 hall_half;
	float engage = 5.0f; // the player within this (flat): fight them; 2 m further and they carry on
	float hall_damage = 2.0f; // per landed hit
	bool party = false; // the hall fell: everyone stops where they are and bounces
	// The next waypoint from pos toward the hall (the flow field); fallback when off the grid.
	std::function<godot::Vector3(const godot::Vector3 &pos, const godot::Vector3 &fallback)> flow;
	// The same for a monster that drifts through hedges (role ignores_hedges: the Ghost); unset: flow.
	std::function<godot::Vector3(const godot::Vector3 &pos, const godot::Vector3 &fallback)> flow_phase;
	// The march's spread (the user's ask, 2026-11-21): this monster's next waypoint (its own lane field, its weave),
	// in place of flow / flow_phase when set. It must be in plain sight of pos (blocker, the Scarecrow's charge and the
	// Spider's leap all read it).
	std::function<godot::Vector3(const Monster &m, const godot::Vector3 &pos, const godot::Vector3 &fallback)> march;
	// The push away from other marchers crowding this one (flat; zero when it has room). Unset: none.
	std::function<godot::Vector3(const Monster &m, const godot::Vector3 &pos)> crowd;
	std::function<void(const godot::Vector3 &from, float damage, MonsterType type)> hit_hall;
	// Phase 3: something chewable in the way (a Hay Barricade). blocker: from pos, heading for the waypoint wp,
	// is one right in front (within about a metre)? Its id and the point on it to attack. hit_blocker: a landed
	// hit on it (it may be gone by then: ignore unknown ids). Ground monsters only; never while partying.
	std::function<bool(const godot::Vector3 &pos, const godot::Vector3 &wp, int &id, godot::Vector3 &point)> blocker;
	std::function<void(int id, float damage, MonsterType type, const godot::Vector3 &from)> hit_blocker;

	// ---- Phase 5: roles and bosses (festival_defend_monsters.cpp fills the ones that need no defenses). Each may
	// be empty: the behaviour is then skipped. They are called from the monster's physics tick.
	// Toadstool: is any other live monster within `radius` of pos hurt? (its spore puff's trigger)
	std::function<bool(const Monster &healer, const godot::Vector3 &pos, float radius)> hurt_ally_near;
	// Toadstool: its spore puff landed: heal the monsters within `radius` (HEAL_FRACTION of their max HP).
	std::function<void(Monster &healer, const godot::Vector3 &pos, float radius)> heal_near;
	// Slime of tier Big or Huge popped (with a reward) at pos: two of the tier below come out of it.
	std::function<void(Monster &popped, const godot::Vector3 &pos)> split;
	// The Broodmother: drop a pack of `count` small spiders round pos (the alive cap still holds).
	std::function<void(Monster &boss, const godot::Vector3 &pos, int count)> brood;
	// Bosses: King Pumpkin landed (each landing; `radius` BOSS_SHOCKWAVE_RADIUS), The Wrapped One wrapped
	// (every BOSS_WRAP_EVERY s), and every boss's footprint a few times a second (flattens barricades).
	std::function<void(Monster &boss, const godot::Vector3 &pos, float radius)> stomp;
	std::function<void(Monster &boss, const godot::Vector3 &pos, float radius, float secs)> wrap;
	std::function<void(Monster &boss, const godot::Vector3 &pos, float radius)> trample;

	// ---- Role hooks that act on defenses (festival_defend_monsters.cpp, against Defend::items). ----
	// Rattlebones, Mummy, Slime (MonsterRoleInfo::targets_turrets): the turret it should go after now, within
	// `range` (flat metres) of pos: true and its aim point (the operator's seat, the barrel) in `turret`.
	// Asked at most twice a second per monster; never asked again for 8 s after a hit lands.
	std::function<bool(const Monster &m, const godot::Vector3 &pos, float range, godot::Vector3 &turret)> find_turret;
	// Its attack on that turret landed (a thrown bone or goo: when it arrives). By role: Sniper knocks the
	// operator off, Tank wraps the turret in bandages, Gummer halves its fire rate for 8 s.
	std::function<void(const Monster &m, const godot::Vector3 &turret, MonsterRole role)> hit_turret;
	// Spider (can_leap, not slowed): is there a trap tile or barricade just ahead on its way (pos, heading
	// `dir`, flat unit)? True and where to land (the far side, on the ground) in `land`. Asked 4 times a second.
	std::function<bool(const Monster &m, const godot::Vector3 &pos, const godot::Vector3 &dir, godot::Vector3 &land)> leap_over;

	// Friendly targets (the hired helpers, phase 4): the player's "swing at them when they come close" path,
	// generalised. With the player not close, a friend within friend_engage (2 m further once picked) is the foe:
	// chased, attacked, and a landed hit calls hit_friend (it is never hurt: it is spooked). friend_near: the
	// nearest one within `radius` of pos (its id and position; false: none); friend_at: where friend `id` is now
	// (false: gone, or not to be targeted any more). Unset: no friends.
	float friend_engage = 5.0f;
	std::function<bool(const godot::Vector3 &pos, float radius, int &id, godot::Vector3 &at)> friend_near;
	std::function<bool(int id, godot::Vector3 &at)> friend_at;
	std::function<void(int id, const godot::Vector3 &from)> hit_friend;
	// Phase 5: a Scarecrow Decoy taunting from pos (within its reach): its id and the point on its base to attack.
	// Ground monsters only (not bosses); a taunted monster walks straight at it and its hits go to hit_blocker.
	std::function<bool(const godot::Vector3 &pos, int &id, godot::Vector3 &point)> taunt;
};
// How far from the hall's footprint a monster stops to attack it (its attack's reach), at scale x1.
float siege_standoff(const MonsterTuning &t);
// Section 3's size tiers (one enum: monster_tiers.h's).
using SiegeTier = MonsterTier;
// The per-tier flinch rule (section 3), read from tier_stats: does a hit make a marching monster flinch (the
// Hurt stop and the knock)? Normal: at most once a second; Big: only hits of 3+ or the player's, at most once
// every 2 s; Huge and Boss: never. `since` is seconds since its last flinch.
bool siege_flinches(SiegeTier tier, float damage, bool by_player, float since);

// Defend Town Hall: what a monster is beyond its type (monster_tiers.h). Set with Monster::set_spec before init;
// a monster that never gets one is a Normal with its base HP and no bar, exactly as in every other mode.
struct MonsterSpec {
	MonsterTier tier = MonsterTier::Normal;
	DefendBoss boss = DefendBoss::None;
	float hp = -1.0f; // its max HP (-1: the type's base HP x the tier)
	float speed = -1.0f; // m/s (-1: the type's speed x the tier's)
	int drop = -1; // candy when popped (-1: the tier's)
	// A health bar (section 3) drawn with this material (HealthBar::make_material); null: no bar.
	godot::Ref<godot::Material> bar;
};
// A soft additive column of light (fading toward the top) that marks something: nests, the next wave's spawn
// points, a boss's avenue.
godot::MeshInstance3D *monster_beacon(const godot::Color &color, float y);

class Monster : public godot::CharacterBody3D, public Damageable {
	GDCLASS(Monster, godot::CharacterBody3D)

public:
	void init(MonsterType type, MonsterWorld *world, MonsterNest *home, uint64_t seed, const godot::Rect2 &leash);
	void _physics_process(double delta) override;
	void _process(double delta) override;
	godot::Vector3 target_point() const override;
	float target_radius() const override;
	bool target_alive() const override { return !dead_; }
	bool is_monster() const override { return true; }
	bool take_hit(float damage, const godot::Vector3 &from) override;
	// Poof away with no reward (the area was freed).
	void vanish();
	MonsterType type() const { return type_; }
	MonsterNest *home() const { return home_; }
	std::function<void(Monster *)> on_gone;
	// Defend Town Hall: march on the hall instead (see MonsterSiege; it must outlive the monster). After init.
	void set_siege(const MonsterSiege *s) { siege_ = s; }
	// Seconds since it first stood in the hall's attack ring (-1: not yet), counted from init; and its age.
	float siege_reached_at() const { return reached_at_; }
	float siege_age() const { return age_; }
	bool siege_on_hall() const { return siege_ && foe_hall_ && foe_block_ < 0 && !foe_turret_; }
	// Phase 3: a hit with a given knock speed (the player's: 5 m/s; turrets: 2 m/s) under the tier's flinch
	// rule; take_hit on a marching monster is siege_hit(damage, from, 5, true). True when it popped.
	// soft: a steady damage-over-time tick (the Moonbeam's beam, four a second) tints it a dim moonlight blue instead
	// of the white hit flash, which would otherwise hold it blown out white the whole time it is lit.
	bool siege_hit(float damage, const godot::Vector3 &from, float knock, bool by_player, bool soft = false);
	// (the tier is the spec's: set_siege_tier before init is set_spec with only the tier)
	void set_siege_tier(SiegeTier t) { spec_.tier = t; }
	SiegeTier siege_tier() const { return spec_.tier; }
	// Held in place for `seconds` (a Snap Trap's slam); slowed to `factor` of its speed for `seconds` (goop;
	// sticky: no hops or leaps either). Marching monsters only. A boss is never held: a stun slows it to half
	// for as long, and every slow works on it at half strength (slow_resist).
	void siege_stun(float seconds);
	void siege_slow(float factor, float seconds, bool sticky);
	bool siege_stunned() const { return stun_t_ > 0.0f; }
	bool siege_slowed() const { return slow_t_ > 0.0f; }
	int siege_flinches_taken() const { return flinches_; }
	int siege_blocker() const { return foe_block_; } // the barricade it is chewing (-1: none)
	bool siege_on_turret() const { return foe_turret_; } // going after a turret (a role)
	// Phase 5 (marching monsters only). A Boing Pad's fling: launched with `vel`, no steering until it lands.
	void siege_fling(const godot::Vector3 &vel);
	bool siege_flung() const { return fling_; }
	// A Boo Balloon's scare: runs for `to` (back up the path) for `seconds`, no attacks meanwhile.
	void siege_fear(const godot::Vector3 &to, float seconds);
	bool siege_afraid() const { return fear_t_ > 0.0f; }
	bool siege_taunted() const { return taunted_ && foe_block_ >= 0; } // attacking a Scarecrow Decoy
	float siege_slow_factor() const { return slow_t_ > 0.0f ? slow_ : 1.0f; }
	float siege_hp() const { return hp_; }
	// Tests and stills: hit points (a sturdier target), and held where it stands (it neither walks nor attacks;
	// stuns, slows, flings and scares still apply).
	void siege_set_hp(float hp) { hp_ = hp; }
	void siege_hold(bool on) { hold_ = on; }
	// The march's spread: which of the siege's lane fields it walks (-1: the main one), and its weave (-1..1: which
	// way and how much it drifts from side to side on that lane; 0: none).
	void set_lane(int lane, float weave) {
		lane_ = lane;
		weave_ = weave;
	}
	int lane() const { return lane_; }
	float weave() const { return weave_; }
	bool airborne() const { return !is_on_floor(); }
	bool leaping() const { return leaping_; }
	// ---- Defend Town Hall phase 5: size tiers, bosses, roles (monster_tiers.h). set_spec goes before init.
	void set_spec(const MonsterSpec &spec) { spec_ = spec; }
	// A boss walks this polyline (its avenue, world points ending by the hall) instead of the flow field.
	void set_avenue(const std::vector<godot::Vector3> &pts) {
		avenue_ = pts;
		avenue_i_ = 0;
	}
	MonsterTier tier() const { return spec_.tier; }
	DefendBoss boss() const { return spec_.boss; }
	bool is_boss() const { return spec_.boss != DefendBoss::None; }
	float scale() const { return scale_; } // of the visual and the capsule (the body itself is never scaled)
	float hp() const { return hp_; }
	float max_hp() const { return max_hp_; }
	float speed() const { return tun_.speed; } // m/s, after the tier
	float reach() const { return tun_.reach; } // m, after the tier
	float hall_damage() const { return hall_damage_; } // per landed hit on the hall
	int drop() const { return drop_; } // candy when popped
	float capsule_radius() const { return cap_radius_; }
	float capsule_height() const { return cap_height_; }
	// The flinch rule's numbers, as data (section 3; siege_flinches reads the same table).
	float flinch_min_damage() const { return tier_stats(spec_.tier).flinch_min_damage; }
	float flinch_interval() const { return tier_stats(spec_.tier).flinch_interval; }
	bool player_always_flinches() const { return tier_stats(spec_.tier).player_always_flinches; }
	float slow_resist() const { return tier_stats(spec_.tier).slow_resist; }
	const MonsterRoleInfo &role() const { return role_info(type_); }
	// Slowed (Goop, Taffy): siege_slow sets it; set_slowed is a manual override. A slowed Spider cannot leap.
	void set_slowed(bool on) { slowed_ = on; }
	bool slowed() const { return slowed_ || slow_t_ > 0.0f; }
	bool can_leap() const { return role().can_leap && !slowed() && !dead_; }
	// A Spider (traps and barricades) or a Hopper (barricades only) may jump what is ahead (MonsterSiege::leap_over).
	bool can_vault() const { return (role().can_leap || role().hops_barricades) && !slowed() && !sticky_ && !dead_; }
	// Hit points back (a Toadstool's puff); never above max. Returns what it healed.
	float heal(float amount);
	HealthBar &health_bar() { return bar_; }
	const HealthBar &health_bar() const { return bar_; }
	// How many role hits on a turret landed, and how many leaps it made (tests).
	int turret_hits() const { return turret_hits_; }
	int leaps() const { return leaps_; }
	// Showcase hooks (festival_showcase.cpp records each monster through a fixed timeline). Additive:
	// nothing in play calls them, and they only set gameplay state (where it may roam, where it is
	// heading, which way it faces, start a wind-up), never the art or the animation.
	void showcase_leash(const godot::Rect2 &r) { leash_ = r; } // an empty rect: stand where it is
	void showcase_goal(const godot::Vector3 &goal, float seconds) {
		goal_ = goal;
		goal_t_ = seconds;
		path_.clear();
	}
	void showcase_face(float yaw) { yaw_ = yaw; }
	// Review aid (TOT_MONSTER_TEST in festival_game.cpp): read-only, for timing a test hit.
	MonsterAnimState review_state() const { return MonsterAnimState(int(state_)); }
	float review_state_time() const { return state_t_; }
	// Start the wind-up now, whatever the range and the cooldown (the attack follows as in play).
	void showcase_windup() {
		if (!dead_) {
			cooldown_ = 0.0f;
			set_state(State::Windup);
			if (world_ && world_->event) {
				world_->event("telegraph", get_global_position());
			}
		}
	}

protected:
	static void _bind_methods();

private:
	enum class State { Rise, Roam, Windup, Attack, Recover, Hurt, Dying };
	void set_state(State s);
	void begin_attack();
	void attack_step(float dt, const godot::Vector3 &player);
	void flash(const godot::Color &c, bool peak = false); // peak: a hit (the body near white for its first frames)
	void die(bool reward);
	godot::Vector3 pick_goal(const godot::Vector3 &player, bool chasing);
	godot::Vector3 steer_toward(const godot::Vector3 &pos, const godot::Vector3 &target, float dt);
	// What an attack hits: the player (hurt_player), or the hall when marching on it.
	void land_hit(const godot::Vector3 &from);
	// The siege's foe this tick: the player close by, else the nearest point of the hall's footprint.
	godot::Vector3 siege_foe(const godot::Vector3 &pos, const godot::Vector3 &player);
	const MonsterSiege *siege_ = nullptr;
	bool foe_hall_ = false; // the siege's foe is the hall (locked through a wind-up and its attack)
	int foe_friend_ = -1; // ... or this friend (MonsterSiege::friend_near), locked the same way
	int friend_hit_id_ = -1; // a thrown bone or goo on its way to that friend (lands after friend_hit_t_)
	float friend_hit_t_ = -1.0f;
	godot::Vector3 friend_hit_at_;
	godot::Vector3 foe_; // what the AI targets this tick (the player's position without a siege)
	godot::Vector3 flow_wp_;
	float flow_t_ = 0.0f, hall_hit_t_ = -1.0f, age_ = 0.0f, reached_at_ = -1.0f;
	// Phase 3 (siege only).
	float flinch_t_ = 1000.0f, stun_t_ = 0.0f, slow_t_ = 0.0f, slow_ = 1.0f;
	bool sticky_ = false;
	int flinches_ = 0;
	int foe_block_ = -1, pending_block_ = -1; // the barricade it is attacking; the one a thrown bone is flying at
	godot::Vector3 block_pt_;
	// Phase 5. tun_ is this monster's tuning: the type's, with the speed and reach of its tier (in every other
	// mode it is the type's exactly). k_ multiplies the metre constants of the attack ranges (1 in other modes).
	MonsterSpec spec_;
	MonsterTuning tun_;
	float scale_ = 1.0f, k_ = 1.0f, jump_k_ = 1.0f, max_hp_ = 1.0f, hall_damage_ = 2.0f, cap_radius_ = 0.3f, cap_height_ = 1.0f;
	int drop_ = -1;
	godot::Node3D *scaler_ = nullptr; // between the body and visual_ (scale_; absent at x1)
	HealthBar bar_;
	// The foe can also be a turret (role hooks): its aim point, the delayed hit's target, the cool-off.
	bool foe_turret_ = false, pending_turret_ = false, march_charge_ = false, heal_puff_ = false, leaping_ = false, slowed_ = false;
	godot::Vector3 turret_;
	float turret_look_t_ = 0.0f, turret_rest_t_ = 0.0f, leap_look_t_ = 0.0f;
	float kid_engage_t_ = 0.0f, kid_rest_t_ = 0.0f; // a swing at the kid, then it carries on (section 3)
	int turret_hits_ = 0, leaps_ = 0;
	// Bosses: the avenue, ability clocks, landing.
	std::vector<godot::Vector3> avenue_;
	size_t avenue_i_ = 0;
	float ability_t_ = 0.0f, trample_t_ = 0.0f, air_t_ = 0.0f;
	bool was_floor_ = true;
	void siege_abilities(float dt, const godot::Vector3 &pos);
	// The animator's frame: the world divided by scale_ (a similarity, so planted feet stay planted).
	std::function<float(float, float)> anim_ground_;
	// Phase 5 (siege only).
	bool fling_ = false, taunted_ = false, hold_ = false;
	float fling_age_ = 0.0f, fear_t_ = 0.0f;
	int lane_ = -1;
	float weave_ = 0.0f;
	godot::Vector3 fear_to_;

	MonsterType type_ = MonsterType::PumpkinHopper;
	MonsterWorld *world_ = nullptr;
	MonsterNest *home_ = nullptr;
	godot::Rect2 leash_;
	Rng rng_;
	State state_ = State::Rise;
	float state_t_ = 0.0f, cooldown_ = 1.0f, goal_t_ = 0.0f, stuck_t_ = 0.0f, hop_t_ = 0.0f;
	float hp_ = 1.0f, flash_t_ = 0.0f, anim_t_ = 0.0f, orbit_ = 0.0f;
	godot::Color flash_color_;
	bool flash_peak_ = false;
	godot::Vector3 goal_, attack_dir_, knock_;
	std::vector<godot::Vector3> path_; // waypoints toward path_goal_
	godot::Vector3 path_goal_;
	float repath_t_ = 0.0f;
	bool hit_landed_ = false, dead_ = false, airborne_attack_ = false;
	float yaw_ = 0.0f;
	godot::Node3D *visual_ = nullptr;
	// The look in motion: the parts under visual_ and the animator that poses them (monster_rig.h,
	// monster_anim.h). Everything below only feeds the animator; none of it steers the AI.
	MonsterRig rig_;
	std::unique_ptr<MonsterAnimator> anim_;
	float rise_time_ = MONSTER_RISE_TIME, death_time_ = MONSTER_DEATH_TIME; // from the animator, read once
	bool chasing_ = false; // the player is inside the aggro range (as of the last physics tick)
	godot::Vector3 hit_dir_ = godot::Vector3(0, 0, 1); // the way the last hit pushed it (world, flat, unit)
	float since_hit_ = 1000.0f;
	godot::Vector3 accel_; // smoothed acceleration, world
	State anim_state_ = State::Rise, anim_prev_state_ = State::Rise; // last state the animator saw, and the one before
	bool anim_started_ = false, far_ = false;
	uint32_t anim_seed_ = 0;
	int lod_frame_ = 0;
	float lod_dt_ = 0.0f, lod_check_ = 0.0f, anim_state_t_ = 0.0f;
	// Drawn between physics ticks (play/tick_smooth.h): the animator's root transform is kept here and
	// the visual is placed from it every frame with the tick offset added.
	void physics_step(double delta);
	TickSmooth tick_smooth_;
	godot::Transform3D anim_root_;
	// For the animator only (AnimInput::surface): the walkable height under (x, z) near y, by a ray down
	// through the ground and the structures (kerbs, sidewalks, porch steps).
	std::function<float(float, float, float)> surface_;
};

class MonsterNest : public godot::Node3D, public Damageable {
	GDCLASS(MonsterNest, godot::Node3D)

public:
	void init(MonsterType type, MonsterWorld *world, uint64_t seed);
	void _process(double delta) override;
	godot::Vector3 target_point() const override;
	float target_radius() const override;
	bool target_alive() const override { return !destroyed_; }
	bool is_nest() const override { return true; }
	bool take_hit(float damage, const godot::Vector3 &from) override;
	MonsterType type() const { return type_; }
	bool destroyed() const { return destroyed_; }
	void set_dormant(bool d) { dormant_ = d; }
	void preset_destroyed();
	int alive = 0; // monsters from this nest currently out
	std::function<void(MonsterNest *)> spawn_monster;
	std::function<void(MonsterNest *)> on_destroyed;

protected:
	static void _bind_methods();

private:
	MonsterType type_ = MonsterType::PumpkinHopper;
	MonsterWorld *world_ = nullptr;
	Rng rng_;
	float hp_ = 8.0f, timer_ = 2.0f, wobble_ = 0.0f, flash_t_ = 0.0f, sink_ = 0.0f;
	bool destroyed_ = false, dormant_ = false;
	godot::MeshInstance3D *mesh_ = nullptr;
	godot::StaticBody3D *body_ = nullptr;
	godot::OmniLight3D *glow_ = nullptr;
	godot::MeshInstance3D *beacon_ = nullptr;
};

class ThornVine : public godot::Node3D, public Damageable {
	GDCLASS(ThornVine, godot::Node3D)

public:
	void init(MonsterWorld *world, int variant, float scale, uint64_t seed);
	void _process(double delta) override;
	godot::Vector3 target_point() const override;
	float target_radius() const override { return 1.3f * scale_; }
	bool target_alive() const override { return !burned_ && !hidden_; }
	bool is_nest() const override { return heart_; }
	bool take_hit(float damage, const godot::Vector3 &from) override;
	bool burned() const { return burned_; }
	void preset_burned();
	// The nest died: burn away after `delay` seconds (no reward).
	void wither(float delay);
	// Turn this cluster into a thorn nest (a beating heart, a beacon, lots of hit points).
	void make_heart();
	bool is_heart() const { return heart_; }
	// Trailer shots: hidden vines are gone in every way (no mesh, no collision, no thorns, not a target).
	void set_hidden(bool on);
	std::function<void(ThornVine *)> on_burned;

protected:
	static void _bind_methods();

private:
	MonsterWorld *world_ = nullptr;
	float hp_ = 6.0f, scale_ = 1.0f, flash_t_ = 0.0f, burn_t_ = -1.0f, shake_ = 0.0f, wither_in_ = -1.0f, pulse_t_ = 0.0f;
	bool heart_ = false;
	godot::MeshInstance3D *heart_core_ = nullptr, *heart_beacon_ = nullptr;
	godot::OmniLight3D *heart_light_ = nullptr;
	bool burned_ = false, hidden_ = false;
	godot::MeshInstance3D *mesh_ = nullptr;
	godot::StaticBody3D *body_ = nullptr;
	godot::Transform3D rest_;
};

// A creeping thorn vine spreading over the ground from its nest. Brushing against it hurts (jump
// over it, or burn it); when its nest is destroyed it withers and burns away.
class VineTendril : public godot::Node3D, public Damageable {
	GDCLASS(VineTendril, godot::Node3D)

public:
	void init(MonsterWorld *world, const std::vector<godot::Vector3> &pts, float width, uint64_t seed);
	void _process(double delta) override;
	godot::Vector3 target_point() const override;
	float target_radius() const override { return width_ * 0.6f; }
	float surface_distance(const godot::Vector3 &p) const override;
	float aim_weight() const override { return 2.5f; }
	bool target_alive() const override { return !burned_ && !hidden_; }
	bool take_hit(float damage, const godot::Vector3 &from) override;
	// The nest died: burn away after `delay` seconds (no reward).
	void wither(float delay);
	void preset_burned();
	bool burned() const { return burned_; }
	void set_hidden(bool on) {
		hidden_ = on;
		set_visible(!on);
	}
	std::function<void(VineTendril *)> on_burned;

protected:
	static void _bind_methods();

private:
	float nearest(const godot::Vector3 &p, godot::Vector3 &at) const;
	void start_burning(bool reward);
	MonsterWorld *world_ = nullptr;
	std::vector<godot::Vector3> pts_; // world
	float width_ = 0.5f, hp_ = 3.0f, flash_t_ = 0.0f, burn_t_ = -1.0f, wither_in_ = -1.0f;
	bool burned_ = false, hidden_ = false;
	godot::MeshInstance3D *mesh_ = nullptr;
	Rng rng_;
};

struct GenContext;

// Where a settlement's travel gate, candy cart, monster nests, thorn nests and their vines go
// (settlement-local), drawn from `rng` in the order Infestation::build consumes it, so saves (per-index
// nest state) line up from one load to the next. Pure: no nodes, so the --sweep can call it. `origin`
// is the area's world origin (the game's local -> world -> local round trips are kept bit for bit).
//
// Nest rules (Stage 1d): monster nests on lawns, sidewalks, service yards and on the asphalt (0-2.5 m off
// a road's centreline, 15-85% along its built stretch, >= 10 m from junctions and the spawn); thorn
// hearts anywhere a player can reach (lawns, backyards, service yards, squares and parks, sidewalks,
// roads), at most one on a road. One spacing rule across all of them: heart-heart 18 m, heart-nest
// 12 m, nest-nest 14 m, relaxed by 15% (compounding: x0.85, x0.7225) at most twice when the draws run dry.
struct InfestationLayout {
	godot::Vector3 gate; // the gate pad
	godot::Transform3D cart; // the shop cart; its front (+Z) faces the middle of the side street
	std::vector<int> kinds; // the area's monster mix (MonsterType), nest i is kinds[i % size]
	std::vector<godot::Vector3> nests;
	std::vector<uint32_t> nest_seeds;
	std::vector<godot::Vector3> hearts; // thorn nests
	std::vector<float> heart_yaw;
	std::vector<uint32_t> heart_seeds;
	std::vector<char> nest_on_road, heart_on_road; // on a road's asphalt
	// Thorn vines creeping out of the hearts (ground points), and the thorn knots blocking front doors.
	struct Tendril {
		std::vector<godot::Vector3> pts;
		int nest = 0; // heart index
	};
	std::vector<Tendril> tendrils;
	std::vector<std::pair<godot::Vector3, int>> knots;
	int want_nests = 0, want_hearts = 0, nest_candidates = 0, heart_candidates = 0;
	int road_nest_candidates = 0, road_heart_candidates = 0;
	int relax_hearts = 0, relax = 0; // spacing relax steps in force after the hearts / at the end (0-2)
	int tries = 0; // whole-layout picks made (a jammed pick starts over, up to 4)
};
InfestationLayout plan_infestation(const GenContext &ctx, const MonsterArtKit &art, const godot::Vector3 &origin, bool peaceful, Rng &rng);

// One settlement's infestation: nests, vines, the monsters out roaming, and the travel gate.
class Infestation {
public:
	// peaceful (Trick or Treat mode): just the travel gate and the shop cart, awake from the start;
	// no nests, thorn nests, vines or monsters.
	void build(Area &area, MonsterWorld *world, godot::Node3D *root, bool peaceful = false);
	// Area preloading: build()'s pure-data half (walk grid, nest layout and the draws they take) from the
	// settlement's plan, safe on a worker thread; a build() with the same `peaceful` then starts from it.
	void prepare(const GenContext &ctx, const RegionPlan &plan, const MonsterArtKit &art, bool peaceful);
	// build() in slices: build_begin() makes the gate and the cart, build_step() the nests, thorn nests,
	// tendrils and knots in order until `deadline_us` (NeighborhoodGenerator::build_clock_us(); 0: none)
	// passes, after at least one; true when all are made. build() is the two together.
	void build_begin(Area &area, MonsterWorld *world, godot::Node3D *root, bool peaceful = false);
	bool build_step(uint64_t deadline_us);
	bool route(const godot::Vector3 &from, const godot::Vector3 &to, std::vector<godot::Vector3> &path) const;
	void update(float dt);
	void gather(std::vector<Damageable *> &out);
	int nests_total() const { return int(nests_.size()); }
	godot::Vector3 nest_position(int i) const { return i >= 0 && i < int(nests_.size()) ? nests_[i]->get_global_position() : godot::Vector3(); }
	int vines_total() const { return int(vines_.size()); }
	int nests_left() const;
	int vines_left() const;
	int hearts_total() const { return int(hearts_.size()); }
	godot::Vector3 heart_position(int i) const { return i >= 0 && i < int(hearts_.size()) ? hearts_[i]->get_global_position() : godot::Vector3(); }
	int hearts_left() const;
	bool freed() const { return freed_; }
	godot::Vector3 gate_position() const { return gate_pos_; }
	godot::Vector3 shop_position() const { return shop_pos_; } // the cart's doormat
	int monsters_out() const { return int(monsters_.size()); }
	// The area is cleared: monsters poof away, the gate lights up.
	void set_freed(bool celebrate);
	// Trailer shots: the nest nearest p sends out its full brood right away (its monsters around it),
	// so a nest on screen reads as a monster nest.
	void fill_nest_near(const godot::Vector3 &p);
	// How far p is from the nearest live thorn (vine clusters, thorn nests and creeping tendrils), in metres.
	float thorn_distance(const godot::Vector3 &p) const;
	// Trailer shots: hide the vine clusters and tendrils (never a thorn nest) that come within r of the
	// segment a-b, so a camera or the kid has room. Returns how many were hidden.
	int hide_thorns_near(const godot::Vector3 &a, const godot::Vector3 &b, float r);
	// Trailer shots: show or hide every thorn vine, tendril and thorn nest (they stay in play).
	void set_vines_visible(bool on) {
		for (ThornVine *v : vines_) v->set_hidden(!on);
		for (VineTendril *t : tendrils_) t->set_hidden(!on);
		for (ThornVine *h : hearts_) h->set_hidden(!on);
	}
	// --sweep nav probe: the walk grid alone (as build() makes it), and what the last route() did.
	void build_nav_only(const Area &area) { build_nav(area); }
	// (The walk grid lives in NavGrid since Defend Town Hall phase 0; this is its A* cap.)
	static int &route_cap;
	// The walk grid from the settlement's plan alone (plain data; plan_infestation's reachability test, Stage 3c).
	void build_nav(const GenContext &ctx, const RegionPlan &plan) { nav_.build(ctx, plan); }
	int last_route_expanded() const { return nav_.last_route_expanded(); }
	// Connected piece of the walk grid at p (nearest open cell within 4, as route() snaps; 0: none).
	int nav_label(const godot::Vector3 &p) const { return nav_.label(p); }
	bool last_route_capped() const { return nav_.last_route_capped(); }
	const NavGrid &nav() const { return nav_; }
	std::function<void()> on_freed;
	std::function<void(int index)> on_nest_down;
	std::function<void(int index)> on_vine_down;
	std::function<void(int index)> on_heart_down;
	~Infestation();

private:
	void spawn_from(MonsterNest *nest);
	void build_nav(const Area &area);
	bool prepared_ = false, prepared_peaceful_ = false;
	InfestationLayout prepared_layout_;
	InfestationLayout build_layout_; // build_begin() .. the last build_step()
	AreaState *build_state_ = nullptr;
	godot::Vector3 build_origin_;
	bool build_peaceful_ = false, building_ = false;
	size_t build_unit_ = 0;
	// Walk grid over the settlement (play/nav_grid.h).
	NavGrid nav_;
	void check_freed();

	MonsterWorld *world_ = nullptr;
	godot::Node3D *root_ = nullptr;
	Rng rng_;
	godot::Rect2 leash_;
	std::vector<MonsterNest *> nests_;
	std::vector<ThornVine *> vines_;
	std::vector<VineTendril *> tendrils_;
	std::vector<ThornVine *> hearts_; // thorn nests: every vine grows from one
	std::vector<int> vine_nest_, tendril_nest_; // owning thorn nest of each knot and tendril
	std::vector<Monster *> monsters_;
	godot::Vector3 gate_pos_, shop_pos_;
	godot::MeshInstance3D *gate_lantern_ = nullptr;
	godot::OmniLight3D *gate_light_ = nullptr;
	float gate_glow_ = 0.0f, gate_t_ = 0.0f;
	bool freed_ = false;
};

} // namespace tot
