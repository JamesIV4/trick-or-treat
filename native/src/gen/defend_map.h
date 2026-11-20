#pragma once
// Defend Town Hall's arena (game mode 2; docs/design/defend-town-hall.md, sections 2 and 9): one fixed layout
// after the user's sketch, the same every night; the seed changes only the dressing (which shops stand in the
// arc, their colours and props, the trees).
//
// North is +z. The Town Hall stands at the settlement origin, its door facing north across the fields; Main
// Street runs east-west 22 m south of it. The crescent is two ordinary town roads branching north off Main
// Street (stock T junctions, fillets and curb cuts at both mouths) that meet end to end at the apex, so the
// road net stays a tree. Outside the crescent an arc of boarded-up shops (the town shop builder), with alleys
// between them; the spawn points are behind the shops at the backs of the alleys. Inside it: the fields, the
// footpaths and three avenues, the hedge ring with its gates, the paved plaza and the hall on its stepped porch.
//
// DefendLayout is plain data (no nodes) for the rest of the mode: the siege, the wave director and the
// placement phase. defend_layout() is settlement-local; defend_layout_at() moves it into the world.

#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <vector>

#include "gen/types.h"

namespace tot {

struct GenContext;
class MeshBuilder;
using godot::Rect2;
using godot::Vector2;

// A rectangle in xz: centre, half extents along its own x / z, turned by yaw about +y (Basis(up, yaw)).
struct DefendBox {
	Vector2 c, half;
	float yaw = 0.0f;
	bool contains(const Vector2 &p, float grow = 0.0f) const;
};

// A footpath (xz polyline, in walking order from the crescent toward the hall) and its width.
struct DefendPath {
	std::vector<Vector2> pts;
	float width = 3.0f;
	bool avenue = false; // one of the three 6 m avenues (the bosses' lanes)
	int gate = -1; // the hedge gate it runs through (DefendLayout::gates)
};

// A gap in the hedge ring: its centre on the ground, the way through toward the hall, its width.
struct DefendGate {
	Vector3 pos;
	Vector2 dir;
	float width = 3.0f;
	bool avenue = false;
};

struct DefendLayout {
	Vector3 hall_center; // on the ground (the porch deck stands porch_height above it)
	float hall_yaw = 0.0f; // the door faces (sin yaw, cos yaw): 0 = north (+z)
	Vector2 hall_half_extents; // the hall's body (x, z): solid
	Vector3 door_pos, flag_pos; // the door's and the start flag's clearance centres
	float clearance = 3.0f; // no building within this of door_pos or flag_pos
	Rect2 porch_rect; // xz, the raised deck round the body (turrets and devices there get the height bonus)
	float porch_height = 0.6f;
	Rect2 steps_rect; // xz, the deck with its treads: the hall's footprint as the monsters attack it
	std::vector<Vector3> columns; // the colonnade's solid cores (on the deck)
	float column_radius = 0.34f;
	std::vector<DefendBox> hedges; // solid: the hedge blocks and the stone piers at their ends
	std::vector<DefendPath> footpaths; // the footpaths and the avenues, through the gates to the plaza (trap path-snap)
	std::vector<DefendGate> gates;
	std::vector<Vector2> build_zone; // polygon: the crescent's inner sidewalk edge, closed along Main Street's
	Rect2 plaza; // xz, the paved inner plaza (its corners rounded by plaza_round)
	float plaza_round = 3.0f;
	std::vector<Vector3> spawns; // the 12 spawn points, behind the shops at the backs of the alleys
	std::vector<Vector3> alley_mouths; // where each spawn's alley meets the crescent's sidewalk (same order)
	// The bosses' lanes: from behind the shops (the central alley for the north one, the wide side alleys for west
	// and east), across the crescent, down the avenue and through its gate to the porch steps. Order: N, W, E.
	std::vector<std::vector<Vector3>> avenues;
	Vector3 kid_pos; // where the kid starts (north of the flag, facing it)
	float kid_yaw = 0.0f;
	Rect2 boundary; // xz: the soft wall, about 25 m behind the shops ("the woods are too dark")
	void translate(const Vector3 &by);
};

// The fixed layout, settlement-local (the same for every seed; worked out once, safe from any thread).
const DefendLayout &defend_layout();
// The layout moved by `origin` (Area::to_world: the region's origin, its level ground height included).
DefendLayout defend_layout_at(const Vector3 &origin);
// Inside the build zone and clear of the hall's body, the hedges and piers, the columns, and the door's and
// the flag's clearance. The porch deck counts (turrets and devices stand there).
bool defend_in_build_zone(const DefendLayout &L, Vector2 xz);
// On a footpath or an avenue: true, and *dir (may be null) the unit direction along it there.
bool defend_path_dir(const DefendLayout &L, Vector2 xz, Vector2 *dir);
bool defend_in_polygon(const std::vector<Vector2> &poly, Vector2 p);

// Plan stage (no assets; WorldPlan::base, plan_settlement and the sweep): the roads, the shop lots and their
// plans, the flat ground, the footprint, the kid's spawn. Sets ctx.defend.
void plan_defend_map(GenContext &ctx);
// Build stage (plan_settlement, after build_shop and build_street): the hall, porch, colonnade and clock tower,
// the hedges and gate piers, the plaza and footpaths, the boarding over every shop, the dressing behind the
// shops and along Main Street.
void build_defend_map(GenContext &ctx);
// After scatter_dressing: no grass tufts on the plaza, the paths or the hall's porch.
void trim_defend_scatter(GenContext &ctx);

// The mode's overlay on the hall (festival_defend_flow.cpp), settlement-local with the hall at the origin and its
// door facing +z, from the same bays build_hall lays out (nothing here changes the map itself): a pane a hair in
// front of every glowing window (the arched heads and the door's fanlight too) and a sleeve over each door
// lantern, all in one cell (a dark one: lights out; a bright one: the first hit's flash).
void defend_hall_panes(MeshBuilder &m, int cell);
// The shutter leaves on the end walls' windows (the long walls' bays stand too close to their pilasters for
// any): each leaf's top hinge on the wall (+x along the wall away from its window when side is 1, toward -x when
// it is -1; +y up; +z out of the wall), its width and height.
struct DefendShutterSpot {
	godot::Transform3D hinge;
	float side = 1.0f, width = 0.6f, height = 2.0f;
};
std::vector<DefendShutterSpot> defend_hall_shutters();

} // namespace tot
