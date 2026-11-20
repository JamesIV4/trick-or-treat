#pragma once
// The monsters' walk grid over a settlement (moved out of Infestation unchanged, Defend Town Hall phase 0):
// 0.6 m cells, every solid thing standing on the ground (house bodies, fences, hedges, porches, big props)
// blocked and grown by a monster's radius, so routes go round them instead of shoving into fences or
// through houses. Plain data from the settlement's plan: area preloading builds it on a worker thread.
//
// FlowField (Defend Town Hall phase 1): walking distances over a NavGrid from a goal ring (the cells round
// the Town Hall) to every open cell, so any number of marching monsters find their way with one lookup.

#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <cstdint>
#include <vector>

namespace tot {

struct GenContext;
struct RegionPlan;

class NavGrid {
public:
	static constexpr float CELL = 0.6f;
	static int route_cap; // A* expansions per search (nav_grid.cpp)

	// Plain data from the settlement's plan (area preloading runs it on a worker thread).
	void build(const GenContext &ctx, const RegionPlan &plan);
	bool empty() const { return cells_.empty(); }
	int width() const { return w_; }
	int height() const { return h_; }
	int cell_count() const { return int(cells_.size()); }
	int open_count() const;
	bool blocked(int x, int z) const { return x < 0 || z < 0 || x >= w_ || z >= h_ || cells_[z * w_ + x]; }
	// The cell under p (floor); false when outside the grid.
	bool cell_of(const godot::Vector3 &p, int &x, int &z) const;
	godot::Vector3 centre(int x, int z, float y) const { return godot::Vector3(x0_ + (x + 0.5f) * CELL, y, z0_ + (z + 0.5f) * CELL); }
	// Nothing blocked on the straight line a -> b (sampled every half cell).
	bool line(const godot::Vector3 &a, const godot::Vector3 &b) const;
	// Connected piece of the walk grid at p (nearest open cell within 4, as route() snaps; 0: none).
	int label(const godot::Vector3 &p) const;
	// Walkable route from `from` to `to` (waypoints, last = goal); false when `from` is off the grid.
	bool route(const godot::Vector3 &from, const godot::Vector3 &to, std::vector<godot::Vector3> &path) const;
	int last_route_expanded() const { return route_expanded_; }
	bool last_route_capped() const { return route_capped_; }
	// Defend Town Hall phase 3: solid defense bases stamped into the grid as walls, on top of what build() made
	// (nothing calls these elsewhere, so every other grid is exactly as built). block_disc marks the cells whose
	// centres lie within r of c (flat); clear_overlay puts the built grid back.
	void block_disc(const godot::Vector3 &c, float r);
	void clear_overlay();
	// The cells a disc would block (the route check stamps a ghost base into a scratch copy).
	void disc_cells(const godot::Vector3 &c, float r, std::vector<int> &out) const;
	int index(int x, int z) const { return z * w_ + x; }
	// Defend Town Hall: these cells (grid indices) open, as on a Ghost's copy of the grid (it drifts through the
	// hedges). Nothing else calls it.
	void open_cells(const std::vector<int> &cells);
	bool blocked_index(int i) const { return cells_[i] != 0; }

private:
	void ensure_labels() const; // connected pieces of the walk grid (built with it)
	// 1 = blocked (houses, fences, hedges, big props).
	std::vector<uint8_t> cells_;
	std::vector<uint8_t> built_; // cells_ as build() made them (only kept once an overlay is stamped)
	int w_ = 0, h_ = 0;
	float x0_ = 0.0f, z0_ = 0.0f, y_ = 0.0f;
	mutable std::vector<int> labels_;
	mutable int route_expanded_ = 0;
	mutable bool route_capped_ = false;
};

class FlowField {
public:
	// Walking distance (metres) to the goal ring: the open cells between r_in and r_out of `centre`
	// (flat distance). The ring grows until it holds an open cell. half (x, z): the centre is an axis-aligned
	// rectangle of these half extents instead of a point (the Town Hall's porch), the ring measured from its edge.
	// cost (per grid cell, optional): what a metre walked into the cell counts (the crescent map's footpaths count
	// less than the grass, so the marchers keep to them); distance() then returns that weighted walk.
	// extra (per grid cell, optional, in cells): added on stepping into the cell (Defend Town Hall's barricades:
	// monsters chew through or go round). A step costs length * cost + extra.
	void build(const NavGrid &nav, const godot::Vector3 &centre, float r_in, float r_out, godot::Vector2 half = godot::Vector2(),
			const std::vector<float> *cost = nullptr, const std::vector<float> *extra = nullptr);
	// Defend Town Hall's route check: every point in `from` reaches the goal ring (the same ring build() seeds,
	// rectangle and all; a plain flood, no distances) over `nav` with `blocked` cells (grid indices) also shut.
	static bool all_reach(const NavGrid &nav, const godot::Vector3 &centre, float r_in, float r_out, godot::Vector2 half, const std::vector<int> &blocked,
			const std::vector<godot::Vector3> &from, int *cut_off = nullptr);
	bool empty() const { return dist_.empty(); }
	// Metres to walk from p (its cell, or the nearest open one within 4); a huge value when p is off the
	// grid or cut off from the goal.
	float distance(const godot::Vector3 &p) const;
	// Where to head next from p: the furthest of the next few downhill cells that p can see in a straight
	// line (y from p). `fallback` when p is off the grid or cut off.
	godot::Vector3 next(const godot::Vector3 &p, const godot::Vector3 &fallback) const;
	int goal_cells() const { return goals_; }
	int reachable_cells() const { return reachable_; }
	static constexpr float UNREACHED = 1e9f;

private:
	bool snap(const godot::Vector3 &p, int &x, int &z) const;
	const NavGrid *nav_ = nullptr;
	std::vector<float> dist_; // cells, per grid cell (UNREACHED: blocked or cut off)
	int goals_ = 0, reachable_ = 0;
};

} // namespace tot
