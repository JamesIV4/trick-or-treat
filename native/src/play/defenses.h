#pragma once
// Defend Town Hall's defenses (docs/design/defend-town-hall.md, sections 5 and 6), phase 3: the first four
// (Jack-o'-Blaster, Snap Trap, Goop Cauldron, Hay Barricade) with three tiers each. Three parts:
//   - the catalogue: prices, unlocks and per-tier numbers (pure data);
//   - the placement rules (pure: the forgiving overlap check and its slide, section 6);
//   - the models: procedural MeshBuilder props in the shared palette, with the parts that move (a turret's
//     head, the trap's spiked bail, the cauldron's goo and catapult spoon) as their own nodes.
// The game side (buying, the kit, build mode, the ghost, firing, traps and the radial menu) lives in
// festival_defend_build.cpp.

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <functional>
#include <vector>

namespace tot {

enum class DefenseKind : int { Blaster, SnapTrap, Goop, Barricade, Count };
constexpr int DEFENSE_KINDS = int(DefenseKind::Count);
enum class DefenseFamily { Turret, Trap, Device };

struct DefenseDef {
	const char *id, *name, *blurb;
	int cost; // base price (tier 1)
	int unlock; // wave it unlocks at
	DefenseFamily family;
	bool solid; // stands on a solid round base (a wall on the walk grid, a 0.5 m core for the overlap check)
	bool hits_flyers;
	const char *tier_blurb[3]; // what tiers 2 and 3 add ([0]: the base)
};
const DefenseDef &defense_def(DefenseKind k);
// Section 5: tier 2 costs 1.25x the base price, tier 3 2.5x (4.75x in all).
int defense_upgrade_cost(DefenseKind k, int to_tier);
int defense_total_cost(DefenseKind k, int tier); // the base plus every upgrade up to `tier`
// Section 6: everything spent back when sold in the setup phase it was bought in (an undo), else 70% (rounded
// down).
int defense_refund(int spent, bool same_setup);

// Per-tier numbers (tier 1..3).
struct BlasterStats {
	float range, rate, damage;
	bool burst; // tier 3: every fifth shot bursts
	float burst_r;
};
BlasterStats blaster_stats(int tier);
struct SnapStats {
	float damage, stun, self_reset; // self_reset: seconds until it re-arms by itself (0: never)
};
SnapStats snap_stats(int tier);
struct GoopStats {
	float range, every, radius, life, slow; // slow: the share of speed taken away
	bool sticky; // tier 3: no hops or leaps, and it burns
	float dps;
};
GoopStats goop_stats(int tier);
float barricade_hp(int tier);
float barricade_thorns(int tier); // damage back to each attacker per hit (tier 3)

constexpr float DEFENSE_BASE_R = 0.8f; // a turret's or device's solid round base (1.6 m across)
constexpr float DEFENSE_CORE_R = 0.5f; // its core for the overlap check
constexpr float DEFENSE_MIN_GAP = 1.0f; // two items' centres at least this far apart
constexpr float DEFENSE_SLIDE = 1.0f; // a slightly-off ghost slides this far to a free spot
constexpr float TRAP_HALF = 1.5f; // traps are 3 m squares
constexpr float BARRICADE_HALF_X = 1.5f, BARRICADE_HALF_Z = 0.5f; // 3 m by 1 m
constexpr float BARRICADE_H = 1.05f;
constexpr float MANNED_BOOST = 1.75f; // a turret's fire rate with someone on it
constexpr int DEFEND_MAX_PLACED = 40;
constexpr int DEFEND_KIT = 3, DEFEND_KIT_BIG = 5;
constexpr int DEFEND_KIT_COST = 120;
constexpr float DEFEND_SLOPE_MAX = 10.0f; // degrees
constexpr float TURRET_KNOCK = 2.0f; // m/s (section 3: the player's hits knock at 5)

// ---------------------------------------------------------------- placement rules (section 6)
// What an item occupies for the overlap check: its centre, and a 0.5 m core if it stands on a solid base.
struct Footprint {
	godot::Vector2 c;
	bool core = false;
};
// The very forgiving overlap rule: refused only when centres are closer than 1 m, or two cores touch (with
// 0.5 m cores that is the same 1 m). Traps and barricades have no core: they may overlap each other, tuck
// against a turret's base and hang over an edge.
bool footprint_overlaps(const std::vector<Footprint> &placed, const godot::Vector2 &c, bool core);
// Slide: the nearest spot within DEFENSE_SLIDE of `want` that passes `ok` (want itself first), on rings every
// 0.2 m with 16 directions. False when none does.
bool footprint_slide(const godot::Vector2 &want, const std::function<bool(const godot::Vector2 &)> &ok, godot::Vector2 &out);

// ---------------------------------------------------------------- models
// The parts that move. Every MeshInstance3D is in `meshes` (rim glow, the ghost's tint).
struct DefenseModel {
	godot::Node3D *root = nullptr;
	godot::Node3D *head = nullptr; // turrets: turns to aim (yaw), its front is +Z
	godot::Node3D *muzzle = nullptr; // under head: where shots leave
	godot::Node3D *bail = nullptr; // Snap Trap: the spiked bail, turned about the hinge (x): 0 slammed, pi set
	godot::Node3D *spoon = nullptr; // Goop Cauldron: the catapult spoon (x: 0 at rest, flung forward)
	godot::Node3D *goo = nullptr; // Goop Cauldron: the bubbling goo surface
	godot::Node3D *seat = nullptr; // turrets: where the kid sits to man it (+Z its facing)
	std::vector<godot::MeshInstance3D *> meshes;
};
// `asset` instantiates a published model by id (the cauldron, the hay bale), or null.
DefenseModel build_defense_model(DefenseKind k, int tier, const godot::Ref<godot::Material> &toon, const std::function<godot::Node3D *(const godot::String &)> &asset);
// A ground ring (radius r, line width w) or a square outline (half size h) for the ghost's range marker, at y 0.
godot::Ref<godot::Mesh> range_ring_mesh(float r, float w);
godot::Ref<godot::Mesh> range_square_mesh(float hx, float hz, float w);

} // namespace tot
