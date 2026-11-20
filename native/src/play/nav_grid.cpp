#include "play/nav_grid.h"

#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>
#include <queue>

#include "gen/context.h"
#include "world/world_plan.h"

using namespace godot;

namespace tot {

// ---------------------------------------------------------------- NavGrid
// (Moved verbatim from Infestation: the --sweep nav probe's route counts must not change.)
void NavGrid::build(const GenContext &ctx, const RegionPlan &plan) {
	constexpr float PAD = 14.0f, R = 0.45f;
	x0_ = plan.x0 - PAD;
	z0_ = plan.z0 - PAD;
	y_ = plan.origin.y;
	w_ = int((plan.x1 - plan.x0 + PAD * 2.0f) / CELL) + 1;
	h_ = int((plan.z1 - plan.z0 + PAD * 2.0f) / CELL) + 1;
	cells_.assign(size_t(w_) * h_, 0);
	for (const OBox &b : ctx.boxes) {
		const float g = ctx.ground(b.xf.origin.x, b.xf.origin.z); // Stage 3b: heights above the ground under it
		const float bottom = b.xf.origin.y - b.half.y - g, top = b.xf.origin.y + b.half.y - g;
		if (top < 0.35f || bottom > 1.3f) {
			continue; // paths, mats and steps; awnings and roofs overhead
		}
		const Transform3D world(b.xf.basis, b.xf.origin + plan.origin); // Area::to_world
		const Transform3D inv = world.affine_inverse();
		const float ext = Math::max(b.half.x, b.half.z) * 1.42f + R;
		const int cx0 = int((world.origin.x - ext - x0_) / CELL), cx1 = int((world.origin.x + ext - x0_) / CELL);
		const int cz0 = int((world.origin.z - ext - z0_) / CELL), cz1 = int((world.origin.z + ext - z0_) / CELL);
		for (int z = std::max(cz0, 0); z <= std::min(cz1, h_ - 1); ++z) {
			for (int x = std::max(cx0, 0); x <= std::min(cx1, w_ - 1); ++x) {
				const Vector3 p(x0_ + (x + 0.5f) * CELL, world.origin.y, z0_ + (z + 0.5f) * CELL);
				const Vector3 l = inv.xform(p);
				// The local frame may be scaled; measure in world units.
				const Vector3 sc = b.xf.basis.get_scale();
				const float lx = std::abs(l.x) * sc.x, lz = std::abs(l.z) * sc.z;
				const bool inside = b.cylinder ? Vector2(l.x * sc.x, l.z * sc.z).length() < b.half.x + R
											   : (lx < b.half.x + R && lz < b.half.z + R);
				if (inside) {
					cells_[z * w_ + x] = 1;
				}
			}
		}
	}
	labels_.clear();
	ensure_labels();
}

void NavGrid::disc_cells(const Vector3 &c, float r, std::vector<int> &out) const {
	out.clear();
	if (cells_.empty()) {
		return;
	}
	const int x0 = std::max(0, int(std::floor((c.x - r - x0_) / CELL))), x1 = std::min(w_ - 1, int(std::floor((c.x + r - x0_) / CELL)));
	const int z0 = std::max(0, int(std::floor((c.z - r - z0_) / CELL))), z1 = std::min(h_ - 1, int(std::floor((c.z + r - z0_) / CELL)));
	for (int z = z0; z <= z1; ++z) {
		for (int x = x0; x <= x1; ++x) {
			const float dx = x0_ + (x + 0.5f) * CELL - c.x, dz = z0_ + (z + 0.5f) * CELL - c.z;
			if (dx * dx + dz * dz <= r * r) {
				out.push_back(z * w_ + x);
			}
		}
	}
}

void NavGrid::block_disc(const Vector3 &c, float r) {
	if (built_.empty()) {
		built_ = cells_;
	}
	std::vector<int> cells;
	disc_cells(c, r, cells);
	for (int i : cells) {
		cells_[i] = 1;
	}
	labels_.clear();
}

void NavGrid::clear_overlay() {
	if (!built_.empty()) {
		cells_ = built_;
		labels_.clear();
	}
}

void NavGrid::open_cells(const std::vector<int> &cells) {
	for (int i : cells) {
		if (i >= 0 && i < int(cells_.size())) {
			cells_[size_t(i)] = 0;
		}
	}
	labels_.clear();
}

int NavGrid::open_count() const {
	int n = 0;
	for (uint8_t c : cells_) {
		n += c ? 0 : 1;
	}
	return n;
}

bool NavGrid::cell_of(const Vector3 &p, int &x, int &z) const {
	x = int(std::floor((p.x - x0_) / CELL));
	z = int(std::floor((p.z - z0_) / CELL));
	return x >= 0 && z >= 0 && x < w_ && z < h_;
}

bool NavGrid::line(const Vector3 &a, const Vector3 &b) const {
	const float len = Vector2(b.x - a.x, b.z - a.z).length();
	const int steps = std::max(1, int(len / (CELL * 0.5f)));
	for (int i = 1; i <= steps; ++i) {
		const Vector3 p = a.lerp(b, float(i) / steps);
		if (blocked(int((p.x - x0_) / CELL), int((p.z - z0_) / CELL))) {
			return false;
		}
	}
	return true;
}

// Stage 2a: the bigger neighbourhoods need longer searches (the --sweep nav probe: at 9000 about 1 in 30 chases and 1 in 6
// walks home from past the leash between connected cells were cut short; at 40000 none, worst ~6 ms in a debug build).
// A search with no way through (the target in a fenced-off pocket) keeps the old cap: it only wants the nearest approach.
// Stage 2b (2-3x the houses): at 40000 about 1 in 8 walks home from past the leash was still cut short; 100000.
int NavGrid::route_cap = 100000;
namespace {
constexpr int HOPELESS_CAP = 9000;
}

void NavGrid::ensure_labels() const {
	if (labels_.size() != cells_.size()) {
		// Flood fill with route()'s moves (8 neighbours, no corner cutting).
		labels_.assign(cells_.size(), 0);
		int next = 0;
		std::vector<int> stack;
		for (int i = 0; i < int(cells_.size()); ++i) {
			if (cells_[i] || labels_[i]) {
				continue;
			}
			labels_[i] = ++next;
			stack.push_back(i);
			while (!stack.empty()) {
				const int c = stack.back();
				stack.pop_back();
				const int cx = c % w_, cz = c / w_;
				for (int dz = -1; dz <= 1; ++dz) {
					for (int dx = -1; dx <= 1; ++dx) {
						if ((dx == 0 && dz == 0) || blocked(cx + dx, cz + dz) || (dx && dz && (blocked(cx + dx, cz) || blocked(cx, cz + dz)))) {
							continue;
						}
						const int ni = (cz + dz) * w_ + cx + dx;
						if (!labels_[ni]) {
							labels_[ni] = next;
							stack.push_back(ni);
						}
					}
				}
			}
		}
	}
}

int NavGrid::label(const Vector3 &p) const {
	if (cells_.empty()) {
		return 0;
	}
	ensure_labels();
	const int x = int(std::floor((p.x - x0_) / CELL)), z = int(std::floor((p.z - z0_) / CELL));
	for (int r = 0; r <= 4; ++r) {
		for (int dz = -r; dz <= r; ++dz) {
			for (int dx = -r; dx <= r; ++dx) {
				if ((std::abs(dx) == r || std::abs(dz) == r) && !blocked(x + dx, z + dz)) {
					return labels_[(z + dz) * w_ + x + dx];
				}
			}
		}
	}
	return 0;
}

bool NavGrid::route(const Vector3 &from, const Vector3 &to, std::vector<Vector3> &path) const {
	if (cells_.empty()) {
		return false;
	}
	auto cell = [&](const Vector3 &p, int &x, int &z) {
		x = int(std::floor((p.x - x0_) / CELL));
		z = int(std::floor((p.z - z0_) / CELL));
		return x >= 0 && z >= 0 && x < w_ && z < h_;
	};
	int sx, sz, gx, gz;
	route_expanded_ = 0;
	route_capped_ = false;
	if (!cell(from, sx, sz)) {
		return false;
	}
	path.clear();
	const float y = to.y;
	auto centre = [&](int x, int z) { return Vector3(x0_ + (x + 0.5f) * CELL, y, z0_ + (z + 0.5f) * CELL); };
	if (!cell(to, gx, gz) || line(from, to)) {
		path.push_back(to);
		return true;
	}
	// Nearest open cell (a monster squeezed against a fence, a goal inside a hedge).
	auto nearest_open = [&](int &x, int &z) {
		for (int r = 0; r <= 4; ++r) {
			for (int dz = -r; dz <= r; ++dz) {
				for (int dx = -r; dx <= r; ++dx) {
					if ((std::abs(dx) == r || std::abs(dz) == r) && !blocked(x + dx, z + dz)) {
						x += dx;
						z += dz;
						return true;
					}
				}
			}
		}
		return false;
	};
	if (!nearest_open(sx, sz) || !nearest_open(gx, gz)) {
		path.push_back(to);
		return true;
	}
	// A* over 8 neighbours (no corner cutting), capped so a hopeless search can't stall a frame.
	ensure_labels();
	const int n = w_ * h_;
	const int cap = labels_[sz * w_ + sx] == labels_[gz * w_ + gx] ? route_cap : Math::min(route_cap, HOPELESS_CAP);
	static thread_local std::vector<float> g;
	static thread_local std::vector<int> parent;
	static thread_local std::vector<uint32_t> stamp;
	static thread_local uint32_t gen = 0;
	if (int(g.size()) < n) {
		g.assign(n, 0.0f);
		parent.assign(n, -1);
		stamp.assign(n, 0);
	}
	++gen;
	struct Node {
		float f;
		int i;
		bool operator<(const Node &o) const { return f > o.f; }
	};
	std::priority_queue<Node> open;
	const int start = sz * w_ + sx, goal = gz * w_ + gx;
	auto h = [&](int i) {
		const float dx = float(std::abs(i % w_ - gx)), dz = float(std::abs(i / w_ - gz));
		return (dx + dz) + (1.4142f - 2.0f) * std::min(dx, dz);
	};
	g[start] = 0.0f;
	parent[start] = -1;
	stamp[start] = gen;
	open.push({ h(start), start });
	int best = start, expanded = 0;
	float best_h = h(start);
	while (!open.empty() && expanded < cap) {
		const Node cur = open.top();
		open.pop();
		if (cur.i == goal) {
			best = goal;
			break;
		}
		const float gc = g[cur.i];
		if (cur.f - h(cur.i) > gc + 1e-3f) {
			continue; // stale entry
		}
		++expanded;
		const int cx = cur.i % w_, cz = cur.i / w_;
		if (h(cur.i) < best_h) {
			best_h = h(cur.i);
			best = cur.i;
		}
		for (int dz = -1; dz <= 1; ++dz) {
			for (int dx = -1; dx <= 1; ++dx) {
				if ((dx == 0 && dz == 0) || blocked(cx + dx, cz + dz) || (dx && dz && (blocked(cx + dx, cz) || blocked(cx, cz + dz)))) {
					continue;
				}
				const int ni = (cz + dz) * w_ + cx + dx;
				const float ng = gc + ((dx && dz) ? 1.4142f : 1.0f);
				if (stamp[ni] != gen || ng < g[ni]) {
					stamp[ni] = gen;
					g[ni] = ng;
					parent[ni] = cur.i;
					open.push({ ng + h(ni), ni });
				}
			}
		}
	}
	route_expanded_ = expanded;
	route_capped_ = best != goal && expanded >= cap;
	// Walk back (to the goal, or as close as the search got), then pull the string tight.
	std::vector<Vector3> cells;
	for (int i = best; i >= 0 && stamp[i] == gen; i = parent[i]) {
		cells.push_back(centre(i % w_, i / w_));
		if (i == start) {
			break;
		}
	}
	std::reverse(cells.begin(), cells.end());
	if (best == goal) {
		cells.push_back(to);
	}
	Vector3 at = from;
	size_t k = 0;
	while (k < cells.size()) {
		size_t far = k;
		for (size_t j = cells.size(); j-- > k;) {
			if (line(at, cells[j])) {
				far = j;
				break;
			}
		}
		path.push_back(cells[far]);
		at = cells[far];
		k = far + 1;
	}
	if (path.empty()) {
		path.push_back(to);
	}
	return true;
}

// ---------------------------------------------------------------- FlowField
namespace {
// The goal ring, the one build() and all_reach() both seed: the open cells (shut(x, z) false) whose centres lie
// between r_in and r_out of `centre` (from the rectangle's edge when half is set: a point when it is zero), the
// ring grown by 1.5 m at a time until it holds one (the hall may stand in a tight spot). seed(x, z) per cell.
template <class Shut, class Seed>
void seed_goal_ring(const NavGrid &nav, const Vector3 &centre, float r_in, float r_out, Vector2 half, const Shut &shut, const Seed &seed) {
	int seeded = 0;
	for (int grow = 0; grow < 8 && seeded == 0; ++grow) {
		const float lo = r_in, hi = r_out + float(grow) * 1.5f;
		int cx, cz;
		nav.cell_of(centre, cx, cz);
		const int span_x = int((hi + half.x) / NavGrid::CELL) + 2, span_z = int((hi + half.y) / NavGrid::CELL) + 2;
		for (int z = cz - span_z; z <= cz + span_z; ++z) {
			for (int x = cx - span_x; x <= cx + span_x; ++x) {
				if (shut(x, z)) {
					continue;
				}
				const Vector3 c = nav.centre(x, z, centre.y);
				const float d = Vector2(Math::max(0.0f, std::abs(c.x - centre.x) - half.x), Math::max(0.0f, std::abs(c.z - centre.z) - half.y)).length();
				if (d >= lo && d <= hi) {
					seed(x, z);
					++seeded;
				}
			}
		}
	}
}
} // namespace

bool FlowField::all_reach(const NavGrid &nav, const Vector3 &centre, float r_in, float r_out, Vector2 half, const std::vector<int> &blocked, const std::vector<Vector3> &from,
		int *cut_off) {
	const int w = nav.width(), h = nav.height();
	if (nav.empty()) {
		return true;
	}
	// 0 open, 1 blocked, 2 reached.
	static thread_local std::vector<uint8_t> mark;
	mark.assign(size_t(w) * h, 0);
	for (int i = 0; i < w * h; ++i) {
		mark[i] = nav.blocked_index(i) ? 1 : 0;
	}
	for (int i : blocked) {
		if (i >= 0 && i < w * h) {
			mark[i] = 1;
		}
	}
	auto shut = [&](int x, int z) { return x < 0 || z < 0 || x >= w || z >= h || mark[size_t(z) * w + x] == 1; };
	std::vector<int> stack;
	seed_goal_ring(nav, centre, r_in, r_out, half, [&](int x, int z) { return shut(x, z) || mark[size_t(z) * w + x] != 0; }, [&](int x, int z) {
		mark[size_t(z) * w + x] = 2;
		stack.push_back(z * w + x);
	});
	while (!stack.empty()) {
		const int c = stack.back();
		stack.pop_back();
		const int cx = c % w, cz = c / w;
		for (int dz = -1; dz <= 1; ++dz) {
			for (int dx = -1; dx <= 1; ++dx) {
				if ((dx == 0 && dz == 0) || shut(cx + dx, cz + dz) || (dx && dz && (shut(cx + dx, cz) || shut(cx, cz + dz)))) {
					continue;
				}
				const int ni = (cz + dz) * w + cx + dx;
				if (mark[ni] == 0) {
					mark[ni] = 2;
					stack.push_back(ni);
				}
			}
		}
	}
	int cut = 0;
	for (const Vector3 &p : from) {
		int x, z;
		bool ok = false;
		if (nav.cell_of(p, x, z)) {
			// (as FlowField::snap: any reached cell within 4)
			for (int dz = -4; dz <= 4 && !ok; ++dz) {
				for (int dx = -4; dx <= 4 && !ok; ++dx) {
					ok = !shut(x + dx, z + dz) && mark[size_t(z + dz) * w + x + dx] == 2;
				}
			}
		}
		cut += ok ? 0 : 1;
	}
	if (cut_off) {
		*cut_off = cut;
	}
	return cut == 0;
}

void FlowField::build(const NavGrid &nav, const Vector3 &centre, float r_in, float r_out, Vector2 half, const std::vector<float> *cost, const std::vector<float> *extra) {
	nav_ = &nav;
	const int w = nav.width(), h = nav.height();
	dist_.assign(size_t(w) * h, UNREACHED);
	goals_ = reachable_ = 0;
	if (nav.empty()) {
		return;
	}
	struct Node {
		float d;
		int i;
		bool operator<(const Node &o) const { return d > o.d; }
	};
	std::priority_queue<Node> open;
	seed_goal_ring(nav, centre, r_in, r_out, half, [&](int x, int z) { return nav.blocked(x, z); }, [&](int x, int z) {
		dist_[size_t(z) * w + x] = 0.0f;
		open.push({ 0.0f, z * w + x });
		++goals_;
	});
	// Dijkstra outward over route()'s moves (8 neighbours, no corner cutting).
	std::vector<uint8_t> done(dist_.size(), 0);
	while (!open.empty()) {
		const Node cur = open.top();
		open.pop();
		if (done[cur.i] || cur.d > dist_[cur.i] + 1e-4f) {
			continue;
		}
		done[cur.i] = 1;
		++reachable_;
		const int cx = cur.i % w, cz = cur.i / w;
		for (int dz = -1; dz <= 1; ++dz) {
			for (int dx = -1; dx <= 1; ++dx) {
				if ((dx == 0 && dz == 0) || nav.blocked(cx + dx, cz + dz) || (dx && dz && (nav.blocked(cx + dx, cz) || nav.blocked(cx, cz + dz)))) {
					continue;
				}
				const int ni = (cz + dz) * w + cx + dx;
				const float nd = cur.d + ((dx && dz) ? 1.4142f : 1.0f) * (cost ? (*cost)[size_t(ni)] : 1.0f) + (extra ? (*extra)[size_t(ni)] : 0.0f);
				if (nd < dist_[ni]) {
					dist_[ni] = nd;
					open.push({ nd, ni });
				}
			}
		}
	}
}

bool FlowField::snap(const Vector3 &p, int &x, int &z) const {
	if (!nav_ || dist_.empty() || !nav_->cell_of(p, x, z)) {
		return false;
	}
	const int w = nav_->width();
	for (int r = 0; r <= 4; ++r) {
		for (int dz = -r; dz <= r; ++dz) {
			for (int dx = -r; dx <= r; ++dx) {
				if ((std::abs(dx) == r || std::abs(dz) == r) && !nav_->blocked(x + dx, z + dz) && dist_[size_t(z + dz) * w + x + dx] < UNREACHED) {
					x += dx;
					z += dz;
					return true;
				}
			}
		}
	}
	return false;
}

float FlowField::distance(const Vector3 &p) const {
	int x, z;
	if (!snap(p, x, z)) {
		return UNREACHED;
	}
	return dist_[size_t(z) * nav_->width() + x] * NavGrid::CELL;
}

Vector3 FlowField::next(const Vector3 &p, const Vector3 &fallback) const {
	int x, z;
	if (!snap(p, x, z)) {
		return fallback;
	}
	const int w = nav_->width();
	// Downhill a few cells, then the furthest of them in plain sight (the string pulled tight).
	constexpr int AHEAD = 14;
	int path_x[AHEAD], path_z[AHEAD], n = 0;
	for (int step = 0; step < AHEAD; ++step) {
		const float here = dist_[size_t(z) * w + x];
		if (here <= 0.0f) {
			break;
		}
		int bx = x, bz = z;
		float best = here;
		for (int dz = -1; dz <= 1; ++dz) {
			for (int dx = -1; dx <= 1; ++dx) {
				if ((dx == 0 && dz == 0) || nav_->blocked(x + dx, z + dz) || (dx && dz && (nav_->blocked(x + dx, z) || nav_->blocked(x, z + dz)))) {
					continue;
				}
				const float d = dist_[size_t(z + dz) * w + x + dx];
				if (d < best) {
					best = d;
					bx = x + dx;
					bz = z + dz;
				}
			}
		}
		if (bx == x && bz == z) {
			break;
		}
		x = bx;
		z = bz;
		path_x[n] = x;
		path_z[n] = z;
		++n;
	}
	if (n == 0) {
		return dist_[size_t(z) * w + x] <= 0.0f ? fallback : nav_->centre(x, z, p.y);
	}
	for (int k = n - 1; k > 0; --k) {
		const Vector3 c = nav_->centre(path_x[k], path_z[k], p.y);
		if (nav_->line(p, c)) {
			return c;
		}
	}
	return nav_->centre(path_x[0], path_z[0], p.y);
}

} // namespace tot
