// Defend Town Hall's arena: the fixed crescent map after the user's sketch (gen/defend_map.h; the design is
// docs/design/defend-town-hall.md, sections 2 and 9). Plan-side only (no engine calls, no shared state but the
// layout, worked out once): WorldPlan::base and the area preloading run it on worker threads.

#include "gen/defend_map.h"

#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

#include "gen/context.h"

using namespace godot;

namespace tot {

namespace {

// ---------------------------------------------------------------- the plan's numbers (section 2)
constexpr float MAIN_Z = -22.0f; // Main Street's centreline, south of the hall
constexpr float MAIN_X = 110.0f; // ... from x = -MAIN_X to MAIN_X (the E / W ports one metre further)
constexpr float CRES_A = 55.0f, CRES_B = 46.0f; // the crescent: half an ellipse round the hall (E-W, north)
constexpr float SHOP_FROM = 10.6f; // the first shop on each side starts here (station from Main Street's centreline)
constexpr float SHOP_DEPTH = 14.0f;
constexpr float FIRST_SHOP_W = 11.5f;
constexpr float WIDE_ALLEY = 6.0f; // the side alleys facing the W / E avenues (a boss fits)
constexpr float ALLEY = 3.5f;
constexpr float CENTRE_ALLEY = 6.0f; // at the apex, facing the N avenue (the bosses' own way in)
constexpr float SPAWN_BEHIND = 3.0f; // spawn points stand this far behind the shops' back line

// The Town Hall (section 9): a 16 x 10 m body on a porch deck 2.4 m deep all round, 0.6 m up, two treads down.
constexpr float HALL_HX = 8.0f, HALL_HZ = 5.0f;
constexpr float PORCH = 2.4f, DECK_H = 0.6f, TREAD = 0.45f;
constexpr float PHX = HALL_HX + PORCH, PHZ = HALL_HZ + PORCH;
constexpr float STOREY = 4.5f;
constexpr float EAVE = DECK_H + 2.0f * STOREY;
constexpr float COL_IN = 0.5f; // column centres in from the deck's edge
constexpr float CX = PHX - COL_IN, CZ = PHZ - COL_IN;
constexpr float COL_TOP = 4.92f; // the abacus's top
constexpr float ENT_TOP = 6.17f; // the entablature's top
constexpr float TOWER_H = 1.9f; // the clock tower's half width

// The hedge ring (section 2): the north row at z = 19, the side columns at x = +-21.
constexpr float HEDGE_N = 19.0f, HEDGE_S = 21.0f, HEDGE_T = 1.2f, HEDGE_H = 1.4f;
constexpr float HEDGE_TOP = 16.5f; // the side columns' north ends
constexpr float HEDGE_LOW = -9.5f; // ... and south ends
constexpr float PIER = 0.4f; // the stone piers at the hedge ends (half width)

// The plaza and the paths.
constexpr float PLAZA_HX = 16.3f, PLAZA_Z0 = -13.2f, PLAZA_Z1 = 13.3f;

// The town shop builder's storeys (town.cpp), for the boarding over the shop windows.
constexpr float GROUND_STOREY = 3.6f, UPPER_STOREY = 3.1f;

const char *TREES[] = { "tree_maple_red", "tree_maple_orange", "tree_maple_gold" };
const char *JACKS[] = { "jackolantern_happy", "jackolantern_wink", "jackolantern_surprised", "jackolantern_toothy", "jackolantern_sleepy" };

void town_road(Road &R) {
	R.half_road = 4.0f;
	R.curb = 0.3f;
	R.walk = 4.4f; // (the town's wide paved sidewalks: street.cpp town_dims)
	R.verge = 1.1f;
}

Vector2 xz(const Vector3 &p) {
	return Vector2(p.x, p.z);
}

// Main Street (road 0, W port to E port) and the crescent's two halves (roads 1 west and 2 east), each a
// branch off Main Street's north side that runs north, then round a quarter of the ellipse to the apex, where
// the two meet end to end (their cross-sections there coincide: the halves are mirror images).
RoadNet defend_roads() {
	RoadNet net;
	Road M;
	road_from_points(M, { Vector3(-MAIN_X - 1.0f, 0.0f, MAIN_Z), Vector3(MAIN_X + 1.0f, 0.0f, MAIN_Z) });
	town_road(M);
	M.lots_s0 = 1.0f;
	M.lots_s1 = M.s_end() - 1.0f;
	M.start_kind = M.end_kind = RoadEnd::Port;
	net.roads.push_back(M);
	for (float sx : { -1.0f, 1.0f }) {
		std::vector<Vector3> pts;
		for (float z = MAIN_Z; z < -0.01f; z += 0.5f) {
			pts.push_back(Vector3(sx * CRES_A, 0.0f, z));
		}
		const int n = 480;
		for (int i = 0; i <= n; ++i) {
			const float th = float(Math_PI) * 0.5f * float(i) / float(n);
			pts.push_back(Vector3(sx * CRES_A * std::cos(th), 0.0f, CRES_B * std::sin(th)));
		}
		Road B;
		road_from_points(B, pts);
		town_road(B);
		B.parent = 0;
		B.parent_s = sx * CRES_A + MAIN_X + 1.0f; // (Main Street's stations are x + 111)
		B.parent_side = 1; // north
		B.start_kind = RoadEnd::Junction;
		B.end_kind = RoadEnd::Junction; // (the apex: the other half carries on)
		B.lots_s0 = M.edge();
		B.lots_s1 = B.s_end();
		net.roads.push_back(B);
	}
	finish_road_net(net);
	return net;
}

// The outer sidewalk edge of a crescent half, by arc length from SHOP_FROM to the apex.
struct Frontage {
	const Road *R = nullptr;
	int side = 1;
	std::vector<float> s, arc;
	Frontage(const Road &road, int o) :
			R(&road), side(o) {
		Vector3 prev;
		for (float st = SHOP_FROM;; st += 0.25f) {
			st = Math::min(st, road.s_end());
			const Vector3 p = road.point(st, float(o) * road.edge());
			s.push_back(st);
			arc.push_back(arc.empty() ? 0.0f : arc.back() + Vector2(p.x - prev.x, p.z - prev.z).length());
			prev = p;
			if (st >= road.s_end()) {
				break;
			}
		}
	}
	float length() const { return arc.back(); }
	float station(float a) const {
		const size_t k = std::lower_bound(arc.begin(), arc.end(), a) - arc.begin();
		if (k == 0) {
			return s.front();
		}
		if (k >= arc.size()) {
			return s.back();
		}
		const float t = (a - arc[k - 1]) / Math::max(arc[k] - arc[k - 1], 1e-6f);
		return Math::lerp(s[k - 1], s[k], t);
	}
};

struct Alley {
	int road = 1, side = 1;
	float s = 0.0f; // its centre's station on the road
	float width = ALLEY;
};

// The shop lots, 7 a side from Main Street to the apex: the first, a wide alley (facing the side avenue), then six
// more with alleys between them, a half of the centre alley left at the apex. Lot frames as the town placer
// makes them (Road::frontage_frame: origin on the sidewalk's outer edge, +Z toward the road); on the outside of
// the bend the lots fan out behind.
void defend_lots(const RoadNet &net, std::vector<Lot> &lots, std::vector<Alley> &alleys) {
	lots.clear();
	alleys.clear();
	for (int r : { 1, 2 }) {
		const Road &R = net.roads[r];
		const int o = r == 1 ? 1 : -1; // the outer side (road 1's left is west / north; road 2 runs mirrored)
		const Frontage F(R, o);
		const float A = F.length();
		const float rest = A - CENTRE_ALLEY * 0.5f - (FIRST_SHOP_W + WIDE_ALLEY);
		const float w = (rest - 5.0f * ALLEY) / 6.0f;
		auto add = [&](float a0, float width) {
			Lot L;
			L.road = r;
			L.side = o;
			L.width = width;
			L.depth = SHOP_DEPTH;
			L.s = F.station(a0 + width * 0.5f);
			L.xf = R.frontage_frame(L.s, o);
			L.index = int(lots.size());
			lots.push_back(L);
		};
		add(0.0f, FIRST_SHOP_W);
		alleys.push_back({ r, o, F.station(FIRST_SHOP_W + WIDE_ALLEY * 0.5f), WIDE_ALLEY });
		float a = FIRST_SHOP_W + WIDE_ALLEY;
		for (int i = 0; i < 6; ++i) {
			add(a, w);
			a += w;
			if (i < 5) {
				alleys.push_back({ r, o, F.station(a + ALLEY * 0.5f), ALLEY });
				a += ALLEY;
			}
		}
	}
}

// ---------------------------------------------------------------- the layout
Vector2 bezier(const Vector2 &p0, const Vector2 &p1, const Vector2 &p2, const Vector2 &p3, float t) {
	const float u = 1.0f - t;
	return p0 * (u * u * u) + p1 * (3.0f * u * u * t) + p2 * (3.0f * u * t * t) + p3 * (t * t * t);
}

// Inside the plaza's rounded rectangle (grown by g).
bool in_plaza(const DefendLayout &L, const Vector2 &p, float g = 0.0f) {
	const Rect2 &P = L.plaza;
	const float r = L.plaza_round;
	const Vector2 c = P.get_center(), h = P.size * 0.5f;
	const float qx = std::abs(p.x - c.x) - (h.x - r), qz = std::abs(p.y - c.y) - (h.y - r);
	return Vector2(Math::max(qx, 0.0f), Math::max(qz, 0.0f)).length() + Math::min(Math::max(qx, qz), 0.0f) < r + g;
}

DefendLayout make_layout() {
	DefendLayout L;
	const RoadNet net = defend_roads();
	std::vector<Lot> lots;
	std::vector<Alley> alleys;
	defend_lots(net, lots, alleys);
	L.hall_center = Vector3();
	L.hall_yaw = 0.0f;
	L.hall_half_extents = Vector2(HALL_HX, HALL_HZ);
	L.porch_rect = Rect2(-PHX, -PHZ, 2.0f * PHX, 2.0f * PHZ);
	L.porch_height = DECK_H;
	L.steps_rect = Rect2(-PHX - TREAD, -PHZ - TREAD, 2.0f * (PHX + TREAD), 2.0f * (PHZ + TREAD));
	L.door_pos = Vector3(0.0f, DECK_H, HALL_HZ + 1.4f); // on the porch before the door (its 3 m reach the top of the steps)
	L.flag_pos = Vector3(3.6f, 0.0f, PHZ + 2.0f * TREAD + 3.2f); // in the forecourt, beside the door's axis
	L.kid_pos = Vector3(2.2f, 0.0f, L.flag_pos.z + 2.6f);
	L.kid_yaw = std::atan2(L.flag_pos.x - L.kid_pos.x, L.flag_pos.z - L.kid_pos.z);
	// The colonnade: the north and south rows leave a wide bay at the door, four columns up each side between.
	for (float sz : { -1.0f, 1.0f }) {
		for (float x : { -CX, -7.15f, -4.4f, -1.8f, 1.8f, 4.4f, 7.15f, CX }) {
			L.columns.push_back(Vector3(x, DECK_H, sz * CZ));
		}
	}
	for (float sx : { -1.0f, 1.0f }) {
		for (float z : { -4.14f, -1.38f, 1.38f, 4.14f }) {
			L.columns.push_back(Vector3(sx * CX, DECK_H, z));
		}
	}
	L.plaza = Rect2(-PLAZA_HX, PLAZA_Z0, 2.0f * PLAZA_HX, PLAZA_Z1 - PLAZA_Z0);
	L.plaza_round = 3.0f;

	// The heads across the crescent from each alley (on the inner sidewalk's edge), the spawn points behind them.
	struct Head {
		Vector2 p, in; // the head, the way into the fields
	};
	std::vector<Head> heads;
	for (const Alley &al : alleys) {
		const Road &R = net.roads[al.road];
		const Vector3 out = R.left_at(al.s) * float(al.side);
		const Vector3 mouth = R.point(al.s, float(al.side) * R.edge());
		const Vector3 spawn = mouth + out * (SHOP_DEPTH + SPAWN_BEHIND);
		L.spawns.push_back(Vector3(spawn.x, 0.0f, spawn.z));
		L.alley_mouths.push_back(Vector3(mouth.x, 0.0f, mouth.z));
		const Vector3 h = R.point(al.s, -float(al.side) * R.edge());
		heads.push_back({ xz(h), Vector2(-out.x, -out.z).normalized() });
	}
	// Spawn order round the hall: the west half from Main Street to the apex, then the east half back down.
	{
		std::vector<int> order = { 0, 1, 2, 3, 4, 5, 11, 10, 9, 8, 7, 6 };
		std::vector<Vector3> s, m;
		std::vector<Head> h;
		for (int k : order) {
			s.push_back(L.spawns[k]);
			m.push_back(L.alley_mouths[k]);
			h.push_back(heads[k]);
		}
		L.spawns = s;
		L.alley_mouths = m;
		heads = h;
	}
	const float zw = heads[0].p.y; // the W / E avenues run straight in from the wide alleys' heads

	// The hedge ring: 4 blocks along the north row and 2 down each side, a stone pier inside each end.
	auto block = [&](Vector2 a, Vector2 b) {
		const Vector2 c = (a + b) * 0.5f;
		const bool along_x = std::abs(b.x - a.x) > std::abs(b.y - a.y);
		const float len = (b - a).length();
		DefendBox h;
		h.c = c;
		h.half = along_x ? Vector2(len * 0.5f, HEDGE_T) : Vector2(HEDGE_T, len * 0.5f);
		L.hedges.push_back(h);
		const Vector2 d = (b - a) / len;
		for (const Vector2 &e : { a + d * PIER, b - d * PIER }) {
			DefendBox p;
			p.c = e;
			p.half = Vector2(PIER, PIER);
			L.hedges.push_back(p);
		}
	};
	for (float sx : { -1.0f, 1.0f }) {
		block(Vector2(sx * 16.0f, HEDGE_N), Vector2(sx * 11.0f, HEDGE_N));
		block(Vector2(sx * 8.0f, HEDGE_N), Vector2(sx * 3.0f, HEDGE_N));
		block(Vector2(sx * HEDGE_S, HEDGE_TOP), Vector2(sx * HEDGE_S, zw + 3.0f));
		block(Vector2(sx * HEDGE_S, zw - 3.0f), Vector2(sx * HEDGE_S, HEDGE_LOW));
	}
	// The nine gates: SW, W avenue, NW corner, N-left, N avenue, N-right, NE corner, E avenue, SE.
	const float main_walk = MAIN_Z + net.roads[0].edge();
	auto gate = [&](Vector2 p, Vector2 dir, float w, bool avenue) {
		DefendGate g;
		g.pos = Vector3(p.x, 0.0f, p.y);
		g.dir = dir.normalized();
		g.width = w;
		g.avenue = avenue;
		L.gates.push_back(g);
	};
	const Vector2 corner_w = (Vector2(-16.0f, HEDGE_N) + Vector2(-HEDGE_S, HEDGE_TOP)) * 0.5f;
	const Vector2 corner_dir = Vector2(HEDGE_N - HEDGE_TOP, HEDGE_S - 16.0f).normalized() * Vector2(1.0f, -1.0f); // across the gap, toward the hall
	gate(Vector2(-HEDGE_S, (HEDGE_LOW + main_walk) * 0.5f), Vector2(1, 0), HEDGE_LOW - main_walk, false);
	gate(Vector2(-HEDGE_S, zw), Vector2(1, 0), 6.0f, true);
	gate(corner_w, corner_dir, 3.6f, false);
	gate(Vector2(-9.5f, HEDGE_N), Vector2(0, -1), 3.0f, false);
	gate(Vector2(0.0f, HEDGE_N), Vector2(0, -1), 6.0f, true);
	gate(Vector2(9.5f, HEDGE_N), Vector2(0, -1), 3.0f, false);
	gate(Vector2(-corner_w.x, corner_w.y), Vector2(-corner_dir.x, corner_dir.y), 3.6f, false);
	gate(Vector2(HEDGE_S, zw), Vector2(-1, 0), 6.0f, true);
	gate(Vector2(HEDGE_S, (HEDGE_LOW + main_walk) * 0.5f), Vector2(-1, 0), HEDGE_LOW - main_walk, false);

	// The footpaths: each head curves in to its gate (leaving the sidewalk square-on, arriving through the gate
	// square-on), then runs on through the gate onto the plaza. The avenues are straight.
	auto into_plaza = [&](DefendPath &P, const DefendGate &g) {
		Vector2 q = xz(g.pos) + g.dir * (HEDGE_T + 0.4f);
		P.pts.push_back(q);
		for (int k = 0; k < 40 && !in_plaza(L, q, -1.0f); ++k) {
			q += g.dir * 0.5f;
		}
		P.pts.push_back(q);
	};
	auto curved = [&](const Head &h, int gi, float width, Vector2 from_off = Vector2()) {
		const DefendGate &g = L.gates[gi];
		DefendPath P;
		P.width = width;
		P.gate = gi;
		const Vector2 p0 = h.p + from_off, p3 = xz(g.pos) - g.dir * (HEDGE_T + 0.4f);
		// (short tangents, the arriving one shortest: the paths fan in toward their gates without overshooting
		// and crossing their neighbours)
		const float len = (p3 - p0).length();
		const Vector2 p1 = p0 + h.in * (len * 0.28f), p2 = p3 - g.dir * Math::min(3.0f, len * 0.12f);
		const int n = Math::max(8, int((p3 - p0).length()));
		for (int i = 0; i <= n; ++i) {
			P.pts.push_back(bezier(p0, p1, p2, p3, float(i) / float(n)));
		}
		into_plaza(P, g);
		L.footpaths.push_back(P);
	};
	auto straight = [&](const Vector2 &from, int gi) {
		const DefendGate &g = L.gates[gi];
		DefendPath P;
		P.width = g.width;
		P.avenue = true;
		P.gate = gi;
		P.pts.push_back(from);
		P.pts.push_back(xz(g.pos) - g.dir * (HEDGE_T + 0.4f));
		into_plaza(P, g);
		L.footpaths.push_back(P);
	};
	// West half (heads 0-5 from Main Street to the apex), then the east half mirrored (heads 11-6).
	const int to_gate[6] = { 1, 2, 2, 3, 3, 4 };
	for (int side = 0; side < 2; ++side) {
		const auto gi = [&](int west) { return side == 0 ? west : 8 - west; };
		for (int k = 0; k < 6; ++k) {
			const Head &h = heads[side == 0 ? k : 11 - k];
			if (k == 0) {
				straight(h.p, gi(1)); // the side avenue
				curved(h, gi(0), 3.0f, Vector2(0.0f, -4.0f)); // and its fork to the gate by Main Street
			} else {
				curved(h, gi(to_gate[k]), 3.0f);
			}
		}
	}
	const Road &R1 = net.roads[1];
	const Vector3 apex_in = R1.point(R1.s_end(), -R1.edge());
	straight(xz(apex_in), 4); // the north avenue, from the apex (across from the centre alley)

	// The bosses' lanes (N, W, E): from behind the shops, through the alley, across the crescent and down the
	// avenue to the porch's steps.
	{
		const Vector3 apex_out = R1.point(R1.s_end(), R1.edge());
		const Vector3 behind = apex_out + Vector3(0.0f, 0.0f, SHOP_DEPTH + SPAWN_BEHIND);
		L.avenues.push_back({ behind, apex_out, Vector3(0.0f, 0.0f, apex_in.z), Vector3(0.0f, 0.0f, HEDGE_N), Vector3(0.0f, 0.0f, PHZ + 2.0f * TREAD) });
		for (int side = 0; side < 2; ++side) {
			const int k = side == 0 ? 0 : 11;
			const float sx = side == 0 ? -1.0f : 1.0f;
			const Vector3 head(heads[k].p.x, 0.0f, heads[k].p.y);
			L.avenues.push_back({ L.spawns[k], L.alley_mouths[k], head, Vector3(sx * HEDGE_S, 0.0f, zw), Vector3(sx * (PHX + 2.0f * TREAD), 0.0f, zw) });
		}
	}

	// The build zone: the crescent's inner sidewalk edge (both halves, from the junction corners up to the apex),
	// closed along Main Street's north sidewalk.
	{
		const float in = 0.3f;
		for (int r : { 1, 2 }) {
			const Road &R = net.roads[r];
			const int o = r == 1 ? 1 : -1;
			std::vector<Vector2> half;
			for (float st = R.asphalt_s + 0.5f; st < R.s_end(); st += 1.0f) {
				half.push_back(xz(R.point(st, -float(o) * (R.edge() + in))));
			}
			half.push_back(xz(R.point(R.s_end(), -float(o) * (R.edge() + in))));
			if (r == 2) {
				std::reverse(half.begin(), half.end());
				half.erase(half.begin()); // (the apex: road 1's last point)
			}
			L.build_zone.insert(L.build_zone.end(), half.begin(), half.end());
		}
		const float zs = main_walk + in;
		const float xe = CRES_A - net.roads[1].edge() - 1.5f; // (the junction corners round off inside this)
		L.build_zone.push_back(Vector2(xe, zs));
		L.build_zone.push_back(Vector2(-xe, zs));
	}

	// The soft wall: about 25 m behind the shops all round, 15 m south of Main Street.
	{
		float x1 = 0.0f, z1 = 0.0f;
		for (const Lot &lot : lots) {
			for (float sx : { -0.5f, 0.5f }) {
				const Vector3 c = lot.to_world(sx * lot.width, 0.0f, -lot.depth);
				x1 = Math::max(x1, std::abs(c.x));
				z1 = Math::max(z1, c.z);
			}
		}
		const float z0 = MAIN_Z - net.roads[0].edge() - 14.0f;
		L.boundary = Rect2(-(x1 + 25.0f), z0, 2.0f * (x1 + 25.0f), z1 + 25.0f - z0);
	}
	return L;
}

// ---------------------------------------------------------------- mesh helpers
// A rounded rectangle's outline (counter-clockwise seen from above, n points per corner).
std::vector<Vector2> rounded_rect(const Rect2 &R, float r, int n = 5) {
	std::vector<Vector2> out;
	const Vector2 c = R.get_center(), h = R.size * 0.5f;
	const Vector2 corners[4] = { Vector2(h.x - r, h.y - r), Vector2(-(h.x - r), h.y - r), Vector2(-(h.x - r), -(h.y - r)), Vector2(h.x - r, -(h.y - r)) };
	for (int k = 0; k < 4; ++k) {
		for (int i = 0; i <= n; ++i) {
			const float a = float(Math_PI) * 0.5f * (float(k) + float(i) / float(n));
			out.push_back(c + corners[k] + Vector2(std::cos(a), std::sin(a)) * r);
		}
	}
	return out;
}

// A convex outline laid flat at height y (a fan from its centre), and a band of `border` round its edge.
void lay_convex(MeshBuilder &m, const std::vector<Vector2> &poly, float y, int cell, float border, int border_cell) {
	Vector2 c;
	for (const Vector2 &p : poly) {
		c += p;
	}
	c /= float(poly.size());
	const size_t n = poly.size();
	for (size_t i = 0; i < n; ++i) {
		const Vector2 &a = poly[i], &b = poly[(i + 1) % n];
		Vector2 ia = a, ib = b;
		if (border > 0.0f) {
			ia = a + (c - a).normalized() * border;
			ib = b + (c - b).normalized() * border;
			m.quad_out(Vector3(a.x, y - 0.004f, a.y), Vector3(b.x, y - 0.004f, b.y), Vector3(ib.x, y - 0.004f, ib.y), Vector3(ia.x, y - 0.004f, ia.y), border_cell,
					Vector3((a.x + b.x) * 0.5f, y - 1.0f, (a.y + b.y) * 0.5f));
		}
		m.tri_out(Vector3(c.x, y, c.y), Vector3(ia.x, y, ia.y), Vector3(ib.x, y, ib.y), cell, Vector3(c.x, y - 1.0f, c.y));
	}
}

// A footpath: a darker kerb band under a paved strip, following the polyline.
void lay_path(MeshBuilder &m, const DefendPath &P, float y, int cell, int edge_cell) {
	std::vector<Vector3> c, l;
	const size_t n = P.pts.size();
	for (size_t i = 0; i < n; ++i) {
		const Vector2 a = P.pts[i > 0 ? i - 1 : 0], b = P.pts[i + 1 < n ? i + 1 : n - 1];
		const Vector2 t = (b - a).normalized();
		c.push_back(Vector3(P.pts[i].x, 0.0f, P.pts[i].y));
		l.push_back(Vector3(-t.y, 0.0f, t.x));
	}
	const float hw = P.width * 0.5f;
	m.ribbon(c, l, -hw - 0.22f, hw + 0.22f, y - 0.004f, edge_cell);
	m.ribbon(c, l, -hw, hw, y, cell);
}

// A face frame for the hall's walls: origin on the wall's face at (along, y), local +Z out of the wall.
// face: 0 north (+z), 1 south, 2 east (+x), 3 west.
Transform3D wall_frame(int face, float along, float y) {
	static const float yaw[4] = { 0.0f, float(Math_PI), float(Math_PI) * 0.5f, -float(Math_PI) * 0.5f };
	const Basis b(Vector3(0, 1, 0), yaw[face]);
	const float d = face < 2 ? HALL_HZ : HALL_HX;
	return Transform3D(b, b.xform(Vector3(along, y, d)));
}

std::vector<Vector2> arch(float r, float y0, int n = 8) {
	std::vector<Vector2> out;
	for (int i = 0; i <= n; ++i) {
		const float a = float(Math_PI) * float(i) / float(n);
		out.push_back(Vector2(std::cos(a) * r, y0 + std::sin(a) * r));
	}
	return out;
}

// ---------------------------------------------------------------- the Town Hall
void build_hall(GenContext &ctx, const DefendLayout &L) {
	MeshBuilder &m = ctx.boundary_mesh;
	// Smooth dressed stone (stucco) for the walls, columns and mouldings; only the stepped base is rusticated.
	const int stone = mat_cell(pal::STONE_LIGHT, mat::STUCCO);
	const int stone_mid = mat_cell(pal::STONE, mat::STUCCO);
	const int rustic = mat_cell(pal::STONE, mat::STONE);
	const int marble = mat_cell(pal::BONE, mat::STUCCO);
	const int marble_lt = mat_cell(pal::IVORY, mat::STUCCO);
	const int deck = mat_cell(pal::BONE, mat::PAVERS);
	const int glow = pal::GLOW_WINDOW_WARM;
	const int slate = mat_cell(pal::ROOF_SLATE, mat::SHINGLES);
	const int copper = mat_cell(pal::ROOF_TEAL, mat::METAL);
	const int gold = mat_cell(pal::FOIL_GOLD, mat::METAL);
	const int iron = mat_cell(pal::IRON, mat::METAL);
	const int wood = mat_cell(pal::WOOD_DARK, mat::WOOD);
	auto solid = [&](Vector3 c, Vector3 h, bool walkable) { ctx.add_box(-1, c, h, walkable); };

	// ---- the stepped base: two treads all round, the deck on top (paved), walkable everywhere.
	m.set_ground_ao(true);
	m.rounded_box(Vector3(0, 0.1f, 0), Vector3(PHX + 2.0f * TREAD, 0.1f, PHZ + 2.0f * TREAD), 0.03f, rustic, mat_cell(pal::STONE_LIGHT, mat::STONE));
	m.rounded_box(Vector3(0, 0.2f, 0), Vector3(PHX + TREAD, 0.2f, PHZ + TREAD), 0.03f, rustic, mat_cell(pal::STONE_LIGHT, mat::STONE));
	m.rounded_box(Vector3(0, DECK_H * 0.5f, 0), Vector3(PHX, DECK_H * 0.5f, PHZ), 0.03f, rustic, deck);
	m.set_ground_ao(false);
	solid(Vector3(0, 0.1f, 0), Vector3(PHX + 2.0f * TREAD, 0.1f, PHZ + 2.0f * TREAD), true);
	solid(Vector3(0, 0.2f, 0), Vector3(PHX + TREAD, 0.2f, PHZ + TREAD), true);
	solid(Vector3(0, DECK_H * 0.5f, 0), Vector3(PHX, DECK_H * 0.5f, PHZ), true);
	// A capping course round the deck's edge.
	for (float sz : { -1.0f, 1.0f }) {
		m.box(Vector3(0, DECK_H - 0.02f, sz * (PHZ - 0.12f)), Vector3(PHX, 0.035f, 0.12f), marble);
	}
	for (float sx : { -1.0f, 1.0f }) {
		m.box(Vector3(sx * (PHX - 0.12f), DECK_H - 0.02f, 0), Vector3(0.12f, 0.035f, PHZ - 0.24f), marble);
	}

	// ---- the body: two storeys of ashlar, a plinth, a string course, a dentilled cornice and a balustrade.
	const float body_h = (EAVE - DECK_H) * 0.5f;
	m.set_ground_ao(true);
	m.rounded_box(Vector3(0, DECK_H + body_h, 0), Vector3(HALL_HX, body_h, HALL_HZ), 0.04f, stone);
	m.rounded_box(Vector3(0, DECK_H + 0.32f, 0), Vector3(HALL_HX + 0.08f, 0.32f, HALL_HZ + 0.08f), 0.03f, rustic);
	m.set_ground_ao(false);
	solid(Vector3(0, (EAVE + 0.12f + DECK_H) * 0.5f, 0), Vector3(HALL_HX, (EAVE + 0.12f - DECK_H) * 0.5f, HALL_HZ), true);
	m.rounded_box(Vector3(0, DECK_H + STOREY, 0), Vector3(HALL_HX + 0.1f, 0.12f, HALL_HZ + 0.1f), 0.03f, marble);
	m.rounded_box(Vector3(0, EAVE - 0.08f, 0), Vector3(HALL_HX + 0.32f, 0.2f, HALL_HZ + 0.32f), 0.05f, marble, mat_cell(pal::STONE_DARK, mat::CONCRETE));
	for (int face = 0; face < 4; ++face) {
		const float half = face < 2 ? HALL_HX : HALL_HZ;
		for (float a = -half + 0.25f; a <= half - 0.2f; a += 0.5f) {
			m.set_transform(wall_frame(face, a, EAVE - 0.38f));
			m.box(Vector3(0, 0, 0.12f), Vector3(0.1f, 0.08f, 0.12f), marble_lt); // dentils
		}
	}
	m.set_transform(Transform3D());
	// The flat roof inside the balustrade (walkable: the body's box), and the balustrade itself.
	m.quad_out(Vector3(-HALL_HX, EAVE + 0.125f, -HALL_HZ), Vector3(HALL_HX, EAVE + 0.125f, -HALL_HZ), Vector3(HALL_HX, EAVE + 0.125f, HALL_HZ),
			Vector3(-HALL_HX, EAVE + 0.125f, HALL_HZ), mat_cell(pal::STONE_DARK, mat::CONCRETE), Vector3(0, EAVE - 1.0f, 0));
	{
		const float bx = HALL_HX + 0.12f, bz = HALL_HZ + 0.12f, y0 = EAVE + 0.12f;
		for (float sz : { -1.0f, 1.0f }) {
			m.box(Vector3(0, y0 + 0.07f, sz * bz), Vector3(bx, 0.07f, 0.14f), marble);
			m.rounded_box(Vector3(0, y0 + 0.82f, sz * bz), Vector3(bx + 0.04f, 0.07f, 0.17f), 0.02f, marble_lt);
			solid(Vector3(0, y0 + 0.45f, sz * bz), Vector3(bx, 0.45f, 0.17f), true);
			for (float x = -bx + 0.3f; x < bx - 0.2f; x += 0.42f) {
				m.cylinder(Vector3(x, y0 + 0.14f, sz * bz), 0.075f, 0.61f, 6, marble, 0.055f);
			}
		}
		for (float sx : { -1.0f, 1.0f }) {
			m.box(Vector3(sx * bx, y0 + 0.07f, 0), Vector3(0.14f, 0.07f, bz), marble);
			m.rounded_box(Vector3(sx * bx, y0 + 0.82f, 0), Vector3(0.17f, 0.07f, bz + 0.04f), 0.02f, marble_lt);
			solid(Vector3(sx * bx, y0 + 0.45f, 0), Vector3(0.17f, 0.45f, bz), true);
			for (float z = -bz + 0.3f; z < bz - 0.2f; z += 0.42f) {
				m.cylinder(Vector3(sx * bx, y0 + 0.14f, z), 0.075f, 0.61f, 6, marble, 0.055f);
			}
		}
		for (float sx : { -1.0f, 1.0f }) {
			for (float sz : { -1.0f, 1.0f }) {
				m.rounded_box(Vector3(sx * bx, y0 + 0.5f, sz * bz), Vector3(0.24f, 0.5f, 0.24f), 0.03f, marble_lt); // pedestals at the corners
				m.blob(Vector3(sx * bx, y0 + 1.18f, sz * bz), Vector3(0.2f, 0.17f, 0.2f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1); // a pumpkin on each
			}
		}
	}
	// Pilasters between the bays, and the windows: tall arched ones below, pedimented ones above.
	struct Bay {
		int face;
		float along;
		bool door;
	};
	std::vector<Bay> bays;
	for (int face : { 0, 1 }) {
		for (float x : { -6.3f, -3.7f, 0.0f, 3.7f, 6.3f }) {
			bays.push_back({ face, x, face == 0 && x == 0.0f });
		}
	}
	for (int face : { 2, 3 }) {
		for (float z : { -2.4f, 2.4f }) {
			bays.push_back({ face, z, false });
		}
	}
	for (int face = 0; face < 4; ++face) {
		const float half = face < 2 ? HALL_HX : HALL_HZ;
		std::vector<float> at = face < 2 ? std::vector<float>{ -half + 0.25f, -5.0f, -2.4f, 2.4f, 5.0f, half - 0.25f } : std::vector<float>{ -half + 0.25f, 0.0f, half - 0.25f };
		for (float a : at) {
			m.set_transform(wall_frame(face, a, 0.0f));
			m.rounded_box(Vector3(0, DECK_H + 0.64f + (EAVE - 0.3f - DECK_H - 0.64f) * 0.5f, 0.06f), Vector3(0.25f, (EAVE - 0.3f - DECK_H - 0.64f) * 0.5f, 0.08f), 0.02f, marble);
			m.rounded_box(Vector3(0, EAVE - 0.42f, 0.1f), Vector3(0.32f, 0.1f, 0.12f), 0.02f, marble_lt); // its capital
		}
	}
	for (const Bay &b : bays) {
		// Ground storey: a round-headed window (or the door).
		if (!b.door) {
			m.set_transform(wall_frame(b.face, b.along, 0.0f));
			m.box(Vector3(0, 2.62f, 0.0f), Vector3(0.82f, 1.12f, 0.03f), marble);
			m.box(Vector3(0, 2.62f, 0.035f), Vector3(0.64f, 0.98f, 0.03f), glow);
			m.box(Vector3(0, 2.62f, 0.07f), Vector3(0.04f, 0.98f, 0.03f), marble);
			m.box(Vector3(0, 2.62f, 0.07f), Vector3(0.64f, 0.035f, 0.03f), marble);
			m.rounded_box(Vector3(0, 1.45f, 0.1f), Vector3(0.9f, 0.07f, 0.13f), 0.02f, marble_lt); // the sill
			m.set_transform(wall_frame(b.face, b.along, 3.6f));
			m.prism_xy(arch(0.82f, 0.0f), 0.015f, 0.03f, marble);
			m.prism_xy(arch(0.64f, 0.0f), 0.05f, 0.03f, glow);
			m.box(Vector3(0, 0.82f, 0.08f), Vector3(0.13f, 0.16f, 0.06f), marble_lt); // the keystone
		}
		if (b.door) {
			continue; // (the portico's pediment stands in front of the bay over the door)
		}
		// Upper storey: a tall window under a little pediment.
		m.set_transform(wall_frame(b.face, b.along, 0.0f));
		m.box(Vector3(0, 7.1f, 0.0f), Vector3(0.74f, 1.16f, 0.03f), marble);
		m.box(Vector3(0, 7.1f, 0.035f), Vector3(0.58f, 1.02f, 0.03f), glow);
		m.box(Vector3(0, 7.1f, 0.07f), Vector3(0.035f, 1.02f, 0.03f), marble);
		m.box(Vector3(0, 7.45f, 0.07f), Vector3(0.58f, 0.035f, 0.03f), marble);
		m.rounded_box(Vector3(0, 5.85f, 0.1f), Vector3(0.82f, 0.07f, 0.13f), 0.02f, marble_lt);
		m.rounded_box(Vector3(0, 8.36f, 0.1f), Vector3(0.9f, 0.08f, 0.14f), 0.02f, marble_lt);
		m.set_transform(wall_frame(b.face, b.along, 8.44f));
		m.prism_xy({ Vector2(-0.92f, 0.0f), Vector2(0.92f, 0.0f), Vector2(0.0f, 0.42f) }, 0.1f, 0.22f, marble_lt);
	}
	m.set_transform(Transform3D());

	// ---- the door: tall panelled double doors under a fanlight, an architrave and a cornice hood, lanterns
	// either side on iron brackets.
	{
		m.set_transform(wall_frame(0, 0.0f, 0.0f));
		m.box(Vector3(0, DECK_H + 1.75f, 0.0f), Vector3(1.32f, 1.75f, 0.03f), pal::SHADOW_NAVY); // the dark doorway
		// (The two leaves are their own nodes, built by the mode on hinges at x = +-1.18 so they can swing out as a
		// hired helper comes through: festival_defend_helpers.cpp, defend_make_door.)
		(void)wood;
		for (float sx : { -1.0f, 1.0f }) {
			m.rounded_box(Vector3(sx * 1.48f, DECK_H + 2.0f, 0.08f), Vector3(0.18f, 2.0f, 0.1f), 0.02f, marble_lt); // the architrave
		}
		m.box(Vector3(0, DECK_H + 2.98f, 0.06f), Vector3(1.32f, 0.07f, 0.06f), marble_lt);
		m.rounded_box(Vector3(0, DECK_H + 4.12f, 0.16f), Vector3(1.75f, 0.11f, 0.2f), 0.03f, marble_lt);
		m.set_transform(wall_frame(0, 0.0f, DECK_H + 3.05f));
		m.prism_xy(arch(1.18f, 0.0f, 10), 0.02f, 0.03f, marble);
		m.prism_xy(arch(1.02f, 0.0f, 10), 0.05f, 0.03f, glow);
		for (int k = 1; k < 5; ++k) {
			const float a = float(Math_PI) * float(k) / 5.0f;
			m.beam(Vector3(0, 0, 0.08f), Vector3(std::cos(a) * 1.02f, std::sin(a) * 1.02f, 0.08f), 0.04f, 0.03f, marble, Vector3(0, 0, 1)); // fanlight glazing bars
		}
		for (float sx : { -1.0f, 1.0f }) {
			m.set_transform(wall_frame(0, sx * 1.95f, DECK_H + 2.7f));
			m.beam(Vector3(0, 0.1f, 0.0f), Vector3(0, 0.1f, 0.42f), 0.05f, 0.05f, iron);
			m.cylinder(Vector3(0, -0.32f, 0.45f), 0.16f, 0.06f, 6, iron);
			m.cylinder(Vector3(0, -0.26f, 0.45f), 0.12f, 0.36f, 6, pal::GLOW_LANTERN, 0.14f);
			m.cylinder(Vector3(0, 0.1f, 0.45f), 0.19f, 0.16f, 6, iron, 0.04f);
			LightSpec ls;
			ls.pos = wall_frame(0, sx * 1.95f, DECK_H + 2.6f).xform(Vector3(0, 0, 0.6f));
			ls.color = Color(1.0f, 0.68f, 0.36f);
			ls.energy = 1.5f;
			ls.range = 7.5f;
			ls.kind = LIGHT_PORCH; // (lot -1: kept ahead of the street lamps in the light budget)
			ctx.lights.push_back(ls);
		}
		m.set_transform(Transform3D());
	}

	// ---- the colonnade: Doric columns round the deck's edge, a continuous entablature on them (architrave,
	// triglyph frieze, cornice), stone beams from it to the wall over the walkway (open to the sky).
	const int shaft = mat_cell(pal::BONE, mat::STUCCO);
	for (const Vector3 &c : L.columns) {
		m.set_ground_ao(true);
		m.box(c + Vector3(0, 0.06f, 0), Vector3(0.44f, 0.06f, 0.44f), marble_lt);
		m.set_ground_ao(false);
		m.cylinder(c + Vector3(0, 0.12f, 0), 0.4f, 0.12f, 12, marble_lt, 0.35f);
		m.cylinder(c + Vector3(0, 0.24f, 0), 0.32f, COL_TOP - DECK_H - 0.24f - 0.3f, 12, shaft, 0.275f);
		m.cylinder(c + Vector3(0, COL_TOP - DECK_H - 0.36f, 0), 0.29f, 0.05f, 12, stone_mid);
		m.cylinder(c + Vector3(0, COL_TOP - DECK_H - 0.3f, 0), 0.28f, 0.18f, 12, marble_lt, 0.4f);
		m.box(c + Vector3(0, COL_TOP - DECK_H - 0.06f, 0), Vector3(0.46f, 0.06f, 0.46f), marble_lt);
		OBox b;
		b.xf = Transform3D(Basis(), Vector3(c.x, (DECK_H + COL_TOP) * 0.5f, c.z));
		b.half = Vector3(L.column_radius, (COL_TOP - DECK_H) * 0.5f, L.column_radius);
		b.cylinder = true;
		ctx.boxes.push_back(b);
	}
	auto entablature = [&](Vector3 c, Vector3 half_len, bool along_x) {
		const float lx = along_x ? half_len.x : 0.42f, lz = along_x ? 0.42f : half_len.z;
		m.box(Vector3(c.x, 5.17f, c.z), Vector3(lx, 0.25f, lz), marble);
		m.box(Vector3(c.x, 5.66f, c.z), Vector3(along_x ? lx - 0.03f : 0.38f, 0.24f, along_x ? 0.38f : lz - 0.03f), stone);
		m.rounded_box(Vector3(c.x, 6.0f, c.z), Vector3(along_x ? lx + 0.18f : 0.56f, 0.1f, along_x ? 0.56f : lz + 0.18f), 0.03f, marble_lt);
		m.box(Vector3(c.x, 6.13f, c.z), Vector3(along_x ? lx + 0.1f : 0.48f, 0.04f, along_x ? 0.48f : lz + 0.1f), marble);
		solid(Vector3(c.x, (COL_TOP + ENT_TOP) * 0.5f, c.z), Vector3(along_x ? lx + 0.18f : 0.56f, (ENT_TOP - COL_TOP) * 0.5f, along_x ? 0.56f : lz + 0.18f), true);
	};
	for (float sz : { -1.0f, 1.0f }) {
		entablature(Vector3(0, 0, sz * CZ), Vector3(CX + 0.45f, 0, 0), true);
		for (float x = -CX; x <= CX + 0.01f; x += (2.0f * CX) / 16.0f) {
			m.box(Vector3(x, 5.66f, sz * (CZ + 0.4f)), Vector3(0.17f, 0.22f, 0.03f), stone_mid); // triglyphs
		}
	}
	for (float sx : { -1.0f, 1.0f }) {
		entablature(Vector3(sx * CX, 0, 0), Vector3(0, 0, CZ + 0.45f), false);
		for (float z = -CZ; z <= CZ + 0.01f; z += (2.0f * CZ) / 10.0f) {
			m.box(Vector3(sx * (CX + 0.4f), 5.66f, z), Vector3(0.03f, 0.22f, 0.17f), stone_mid);
		}
	}
	for (const Vector3 &c : L.columns) {
		const bool row = std::abs(std::abs(c.z) - CZ) < 0.01f, side = std::abs(std::abs(c.x) - CX) < 0.01f;
		if (row && side) {
			continue; // (the corners)
		}
		if (row) {
			const float z0 = std::copysign(CZ - 0.38f, c.z), z1 = std::copysign(HALL_HZ, c.z);
			m.box(Vector3(c.x, 5.62f, (z0 + z1) * 0.5f), Vector3(0.15f, 0.2f, std::abs(z1 - z0) * 0.5f), stone_mid);
		} else {
			const float x0 = std::copysign(CX - 0.38f, c.x), x1 = std::copysign(HALL_HX, c.x);
			m.box(Vector3((x0 + x1) * 0.5f, 5.62f, c.z), Vector3(std::abs(x1 - x0) * 0.5f, 0.2f, 0.15f), stone_mid);
		}
	}

	// ---- the portico: a pediment over the door's three bays, its gabled roof back to the wall, a pumpkin
	// medallion in a gilt wreath in the tympanum, gilt acroteria; TOWN HALL lettered on the frieze below.
	{
		const float pw = 4.4f + 0.6f, rise = std::tan(Math::deg_to_rad(20.0f)) * pw;
		const float zf = CZ + 0.56f, depth = zf - HALL_HZ;
		m.set_transform(Transform3D(Basis(), Vector3(0, ENT_TOP, HALL_HZ + depth * 0.5f)));
		m.prism_xy({ Vector2(-pw, 0.0f), Vector2(pw, 0.0f), Vector2(0.0f, rise) }, 0.0f, depth, stone, marble);
		m.set_transform(Transform3D());
		for (float sx : { -1.0f, 1.0f }) {
			m.beam(Vector3(sx * (pw + 0.25f), ENT_TOP + 0.02f, zf + 0.06f), Vector3(0.0f, ENT_TOP + rise + 0.22f, zf + 0.06f), 0.32f, 0.28f, marble_lt, Vector3(0, 0, 1));
			const Vector3 a(sx * (pw + 0.3f), ENT_TOP + 0.1f, zf + 0.25f), b(0.0f, ENT_TOP + rise + 0.33f, zf + 0.25f);
			const Vector3 a2(a.x, a.y, HALL_HZ - 0.05f), b2(b.x, b.y, HALL_HZ - 0.05f);
			m.quad_out(a, b, b2, a2, slate, Vector3(0.0f, ENT_TOP, (zf + HALL_HZ) * 0.5f));
			m.blob(Vector3(sx * (pw + 0.05f), ENT_TOP + 0.32f, zf + 0.05f), Vector3(0.2f, 0.16f, 0.2f), gold, 1); // corner acroteria
		}
		m.blob(Vector3(0.0f, ENT_TOP + rise + 0.62f, zf + 0.02f), Vector3(0.3f, 0.25f, 0.3f), gold, 1);
		m.cylinder(Vector3(0.0f, ENT_TOP + rise + 0.82f, zf + 0.02f), 0.04f, 0.16f, 5, pal::STEM_GREEN);
		const Vector3 med(0.0f, ENT_TOP + rise * 0.42f, zf + 0.03f);
		m.blob(med, Vector3(0.5f, 0.42f, 0.12f), mat_cell(pal::PUMPKIN, mat::PUMPKIN), 1);
		m.cylinder(med + Vector3(0.0f, 0.36f, 0.0f), 0.05f, 0.14f, 5, pal::STEM_GREEN);
		for (int k = 0; k < 14; ++k) {
			const float a = float(Math_PI) * (0.1f + 0.8f * float(k % 7) / 6.0f) * (k < 7 ? 1.0f : -1.0f) - float(Math_PI) * 0.5f;
			m.blob(med + Vector3(std::cos(a) * 0.72f, std::sin(a) * 0.6f + 0.05f, 0.02f), Vector3(0.11f, 0.07f, 0.05f), gold, 0);
		}
		SignSpec s;
		s.text = "TOWN HALL";
		s.xf = Transform3D(Basis(), Vector3(0.0f, 5.66f, CZ + 0.44f));
		s.color = Color(1.0f, 0.86f, 0.5f);
		s.size = 1.2f;
		s.width = 7.4f;
		s.height = 0.4f;
		ctx.signs.push_back(s);
	}

	// ---- the clock tower: an ashlar stage with a glowing clock on each face (a few minutes to midnight), a
	// belfry with a bronze bell and a lantern, an octagonal drum, a verdigris dome and a gilt pumpkin finial.
	{
		const float y0 = EAVE + 0.12f, y1 = 14.3f, T = TOWER_H;
		m.set_ground_ao(true);
		m.rounded_box(Vector3(0, (y0 + y1) * 0.5f, 0), Vector3(T, (y1 - y0) * 0.5f, T), 0.04f, stone);
		m.set_ground_ao(false);
		solid(Vector3(0, (y0 + y1) * 0.5f, 0), Vector3(T, (y1 - y0) * 0.5f, T), true);
		for (float sx : { -1.0f, 1.0f }) {
			for (float sz : { -1.0f, 1.0f }) {
				m.rounded_box(Vector3(sx * (T - 0.12f), (y0 + y1) * 0.5f, sz * (T - 0.12f)), Vector3(0.24f, (y1 - y0) * 0.5f, 0.24f), 0.02f, marble);
			}
		}
		m.rounded_box(Vector3(0, y1 + 0.05f, 0), Vector3(T + 0.25f, 0.15f, T + 0.25f), 0.04f, marble_lt);
		m.rounded_box(Vector3(0, y0 + 0.2f, 0), Vector3(T + 0.1f, 0.2f, T + 0.1f), 0.03f, stone_mid);
		for (int face = 0; face < 4; ++face) {
			static const float yaw[4] = { 0.0f, float(Math_PI), float(Math_PI) * 0.5f, -float(Math_PI) * 0.5f };
			const Basis b(Vector3(0, 1, 0), yaw[face]);
			const Transform3D T0(b, Vector3(0, 12.55f, 0) + b.xform(Vector3(0, 0, T)));
			m.set_transform(T0 * Transform3D(Basis(Vector3(1, 0, 0), float(Math_PI) * 0.5f), Vector3()));
			// (in this frame +y is out of the wall and -z is up the clock face)
			m.cylinder(Vector3(), 1.32f, 0.12f, 20, marble_lt);
			m.cylinder(Vector3(0, 0.1f, 0), 1.12f, 0.06f, 20, pal::GLOW_MOON);
			for (int k = 0; k < 12; ++k) {
				const float a = float(Math_TAU) * float(k) / 12.0f;
				const Vector3 p(std::sin(a) * 0.94f, 0.17f, -std::cos(a) * 0.94f);
				if (k % 3 == 0) {
					m.box(p, (k % 6 == 0) ? Vector3(0.05f, 0.015f, 0.13f) : Vector3(0.13f, 0.015f, 0.05f), pal::INK);
				} else {
					m.box(p, Vector3(0.045f, 0.015f, 0.045f), pal::INK);
				}
			}
			const float hour = float(Math_TAU) * (11.0f + 55.0f / 60.0f) / 12.0f, minute = float(Math_TAU) * 55.0f / 60.0f;
			m.beam(Vector3(0, 0.2f, 0), Vector3(std::sin(hour) * 0.58f, 0.2f, -std::cos(hour) * 0.58f), 0.1f, 0.03f, pal::INK, Vector3(0, 1, 0));
			m.beam(Vector3(0, 0.23f, 0), Vector3(std::sin(minute) * 0.9f, 0.23f, -std::cos(minute) * 0.9f), 0.07f, 0.03f, pal::INK, Vector3(0, 1, 0));
			m.blob(Vector3(0, 0.26f, 0), Vector3(0.07f, 0.04f, 0.07f), gold, 0);
			m.set_transform(T0);
			m.prism_xy({ Vector2(-1.0f, 1.45f), Vector2(1.0f, 1.45f), Vector2(0.0f, 1.62f) }, 0.08f, 0.16f, marble_lt); // a little cap over the clock
		}
		m.set_transform(Transform3D());
		// The belfry: four piers on a floor, a frieze over the openings, the bell and a lantern inside.
		const float b0 = y1 + 0.2f, b1 = b0 + 2.3f;
		m.box(Vector3(0, b0 - 0.05f, 0), Vector3(T, 0.08f, T), marble);
		for (float sx : { -1.0f, 1.0f }) {
			for (float sz : { -1.0f, 1.0f }) {
				m.rounded_box(Vector3(sx * (T - 0.32f), (b0 + b1) * 0.5f, sz * (T - 0.32f)), Vector3(0.32f, (b1 - b0) * 0.5f, 0.32f), 0.03f, marble);
			}
		}
		for (int face = 0; face < 4; ++face) {
			static const float yaw[4] = { 0.0f, float(Math_PI), float(Math_PI) * 0.5f, -float(Math_PI) * 0.5f };
			const Basis b(Vector3(0, 1, 0), yaw[face]);
			// The arch heads: a stone spandrel panel above the springline, an archivolt and the dark arch in it.
			const float spring = b1 - 1.2f;
			m.set_transform(Transform3D(b, b.xform(Vector3(0, spring, T - 0.32f))));
			m.box(Vector3(0, 0.6f, 0.0f), Vector3(T - 0.62f, 0.6f, 0.08f), marble);
			m.prism_xy(arch(1.12f, 0.0f, 10), 0.1f, 0.04f, marble_lt);
			m.prism_xy(arch(0.98f, 0.0f, 10), 0.13f, 0.04f, pal::SHADOW_NAVY);
		}
		m.set_transform(Transform3D());
		m.rounded_box(Vector3(0, b1 + 0.12f, 0), Vector3(T + 0.12f, 0.18f, T + 0.12f), 0.04f, marble_lt);
		m.cylinder(Vector3(0, b0 + 1.35f, 0), 0.08f, 0.6f, 6, iron);
		m.cylinder(Vector3(0, b0 + 0.55f, 0), 0.62f, 0.85f, 10, mat_cell(pal::BURNT_AMBER, mat::METAL), 0.36f); // the bell
		m.cylinder(Vector3(0, b0 + 0.48f, 0), 0.66f, 0.1f, 10, mat_cell(pal::BURNT_AMBER, mat::METAL));
		m.blob(Vector3(0, b0 + 1.38f, 0), Vector3(0.36f, 0.22f, 0.36f), mat_cell(pal::BURNT_AMBER, mat::METAL), 1);
		m.blob(Vector3(0, b0 + 0.3f, 0), Vector3(0.14f, 0.14f, 0.14f), pal::GLOW_LANTERN, 0);
		LightSpec bell;
		bell.pos = Vector3(0, b0 + 0.6f, 0);
		bell.color = Color(1.0f, 0.62f, 0.3f);
		bell.energy = 1.4f;
		bell.range = 7.0f;
		bell.kind = LIGHT_PORCH;
		ctx.lights.push_back(bell);
		// The drum, the dome (stacked rings, verdigris copper), the lantern and the finial.
		const float d0 = b1 + 0.3f;
		m.cylinder(Vector3(0, d0, 0), 1.55f, 0.55f, 8, stone);
		m.cylinder(Vector3(0, d0 + 0.55f, 0), 1.65f, 0.12f, 8, marble_lt);
		const float rings[5][2] = { { 1.5f, 0.42f }, { 1.38f, 0.38f }, { 1.12f, 0.34f }, { 0.74f, 0.28f }, { 0.34f, 0.18f } };
		float y = d0 + 0.67f;
		for (int k = 0; k < 5; ++k) {
			const float r_top = k + 1 < 5 ? rings[k + 1][0] : 0.12f;
			m.cylinder(Vector3(0, y, 0), rings[k][0], rings[k][1], 12, copper, r_top);
			y += rings[k][1];
		}
		m.cylinder(Vector3(0, y, 0), 0.16f, 0.4f, 8, marble_lt, 0.13f);
		m.blob(Vector3(0, y + 0.62f, 0), Vector3(0.3f, 0.24f, 0.3f), gold, 1);
		m.cylinder(Vector3(0, y + 0.82f, 0), 0.04f, 0.18f, 5, pal::STEM_GREEN);
	}
}

// ---------------------------------------------------------------- the hedges, piers and gates
void build_hedges(GenContext &ctx, const DefendLayout &L, Rng &rng) {
	MeshBuilder &m = ctx.boundary_mesh;
	const int stone = mat_cell(pal::STONE_LIGHT, mat::STONE);
	const int marble = mat_cell(pal::BONE, mat::STONE);
	for (const DefendBox &h : L.hedges) {
		const bool pier = h.half.x <= PIER + 0.01f && h.half.y <= PIER + 0.01f;
		if (pier) {
			// A stone gate pier with a jack-o'-lantern on its cap.
			m.set_ground_ao(true);
			m.rounded_box(Vector3(h.c.x, 0.1f, h.c.y), Vector3(PIER + 0.06f, 0.1f, PIER + 0.06f), 0.02f, mat_cell(pal::STONE, mat::STONE));
			m.set_ground_ao(false);
			m.rounded_box(Vector3(h.c.x, 0.95f, h.c.y), Vector3(PIER - 0.04f, 0.78f, PIER - 0.04f), 0.03f, stone);
			m.rounded_box(Vector3(h.c.x, 1.78f, h.c.y), Vector3(PIER + 0.06f, 0.07f, PIER + 0.06f), 0.02f, marble);
			ctx.add_prop(-1, JACKS[rng.irange(0, 4)], Vector3(h.c.x, 1.85f, h.c.y), rng.range(-0.4f, 0.4f) + (std::abs(h.c.x) > 18.0f ? (h.c.x > 0.0f ? 1.0f : -1.0f) * float(Math_PI) * 0.5f : 0.0f), 0.62f); // (facing out over the fields)
			ctx.props.back().collide = false;
			ctx.add_box(-1, Vector3(h.c.x, 0.93f, h.c.y), Vector3(PIER + 0.06f, 0.93f, PIER + 0.06f), true);
			continue;
		}
		// A clipped hedge: a rounded green block, its top softened by a row of leafy domes.
		const bool along_x = h.half.x > h.half.y;
		m.set_ground_ao(true);
		m.rounded_box(Vector3(h.c.x, HEDGE_H * 0.5f, h.c.y), Vector3(h.half.x, HEDGE_H * 0.5f, h.half.y), 0.3f, mat_cell(pal::HEDGE, mat::HEDGE), mat_cell(pal::HEDGE, mat::HEDGE));
		m.set_ground_ao(false);
		const float len = along_x ? h.half.x : h.half.y;
		for (float a = -len + 0.7f; a <= len - 0.6f; a += rng.range(0.9f, 1.15f)) {
			// (kept inside the block's bevelled sides: only the domes' tops show, above its top)
			const Vector3 p = along_x ? Vector3(h.c.x + a, HEDGE_H - 0.04f, h.c.y) : Vector3(h.c.x, HEDGE_H - 0.04f, h.c.y + a);
			const float r = rng.range(0.45f, 0.55f);
			m.blob(p, along_x ? Vector3(r, 0.24f, HEDGE_T - 0.42f) : Vector3(HEDGE_T - 0.42f, 0.24f, r), mat_cell(rng.chance(0.3f) ? pal::HEDGE_DARK : pal::HEDGE, mat::HEDGE), 1);
		}
		ctx.add_box(-1, Vector3(h.c.x, HEDGE_H * 0.5f, h.c.y), Vector3(h.half.x, HEDGE_H * 0.5f, h.half.y), true);
		// Section 5: hedges block walking but not shots (fireballs and turret shots pass over), like yard fences: the
		// "Fences" body, which a Ghost also drifts through (Defend::hedge_body).
		ctx.boxes.back().shot_through = true;
	}
	// A light over each avenue gate (the jack-o'-lanterns on the piers glow by themselves).
	for (const DefendGate &g : L.gates) {
		if (!g.avenue) {
			continue;
		}
		LightSpec ls;
		ls.pos = g.pos + Vector3(0, 2.4f, 0);
		ls.color = Color(1.0f, 0.6f, 0.25f);
		ls.energy = 1.3f;
		ls.range = 8.0f;
		ls.kind = LIGHT_PORCH;
		ctx.lights.push_back(ls);
	}
}

// ---------------------------------------------------------------- boarded-up shops
// Planks over the display windows and the door (a CLOSED board on them), and over some of the upper windows: the
// town's shops are shut for the night (section 2: no doorbells, no candy).
void board_up(GenContext &ctx, Lot &lot, Rng &rng) {
	MeshBuilder &m = ctx.lot_mesh[lot.index];
	const HouseSpec &h = lot.house;
	const float W = h.width, x0 = -W * 0.5f, x1 = W * 0.5f, zf = h.front_z;
	const int planks[3] = { mat_cell(pal::PLANK, mat::PLANKS), mat_cell(pal::WOOD, mat::PLANKS), mat_cell(pal::WOOD_LIGHT, mat::PLANKS) };
	auto plank = [&](Vector3 a, Vector3 b, float wide) {
		m.beam(a, b, wide, 0.045f, planks[rng.irange(0, 2)], Vector3(0, 0, 1));
		const Vector3 d = (b - a).normalized();
		for (const Vector3 &e : { a + d * 0.1f, b - d * 0.1f }) {
			m.box(e + Vector3(0, 0, 0.03f), Vector3(0.022f, 0.022f, 0.012f), pal::IRON); // nail heads
		}
	};
	// The display windows either side of the door (as build_shop lays them out).
	const float wx0 = x0 + 0.6f, wx1 = x1 - 0.6f, dx0 = h.door_x - 0.75f, dx1 = h.door_x + 0.75f;
	const float z = zf + 0.24f;
	for (int side = 0; side < 2; ++side) {
		const float a = side == 0 ? wx0 : dx1 + 0.15f, b = side == 0 ? dx0 - 0.15f : wx1;
		if (b - a < 0.6f) {
			continue;
		}
		for (float y : { 0.9f, 1.32f, 1.78f, 2.15f }) {
			if (rng.chance(0.12f)) {
				continue; // a gap in the boards (the warm glow shows through)
			}
			const float t = rng.range(-0.06f, 0.06f), over = rng.range(0.05f, 0.2f);
			plank(Vector3(a - over, y - t, z), Vector3(b + over, y + t, z), 0.24f);
		}
		const bool up = rng.chance(0.5f);
		plank(Vector3(a + 0.1f, up ? 0.78f : 2.3f, z + 0.05f), Vector3(b - 0.1f, up ? 2.3f : 0.78f, z + 0.05f), 0.2f); // a brace across
	}
	// The door: two boards in a cross and one across, and the CLOSED board.
	const float dz = zf + 0.22f;
	plank(Vector3(h.door_x - 0.72f, 0.25f, dz), Vector3(h.door_x + 0.72f, 2.2f, dz), 0.22f);
	plank(Vector3(h.door_x + 0.72f, 0.25f, dz + 0.05f), Vector3(h.door_x - 0.72f, 2.2f, dz + 0.05f), 0.22f);
	plank(Vector3(h.door_x - 0.85f, 1.05f, dz + 0.1f), Vector3(h.door_x + 0.85f, 1.1f, dz + 0.1f), 0.24f);
	m.rounded_box(Vector3(h.door_x, 1.68f, dz + 0.13f), Vector3(0.5f, 0.17f, 0.025f), 0.015f, mat_cell(pal::CREAM, mat::WOOD));
	m.beam(Vector3(h.door_x - 0.3f, 1.86f, dz + 0.12f), Vector3(h.door_x, 2.08f, dz + 0.12f), 0.02f, 0.02f, pal::ROPE, Vector3(0, 0, 1));
	m.beam(Vector3(h.door_x + 0.3f, 1.86f, dz + 0.12f), Vector3(h.door_x, 2.08f, dz + 0.12f), 0.02f, 0.02f, pal::ROPE, Vector3(0, 0, 1));
	SignSpec s;
	s.text = "CLOSED";
	s.xf = lot.xf * Transform3D(Basis(), Vector3(h.door_x, 1.68f, dz + 0.16f));
	s.color = Color(0.85f, 0.18f, 0.12f);
	s.size = 0.6f;
	s.width = 0.85f;
	s.height = 0.24f;
	ctx.signs.push_back(s);
	// About half the upper windows boarded too.
	const int count = std::max(2, int(W / 2.6f));
	for (int st = 1; st < h.storeys; ++st) {
		const float wy = GROUND_STOREY + UPPER_STOREY * float(st - 1) + 1.55f;
		for (int i = 0; i < count; ++i) {
			if (!rng.chance(0.5f)) {
				continue;
			}
			const float wx = Math::lerp(x0 + 1.3f, x1 - 1.3f, count == 1 ? 0.5f : float(i) / (count - 1));
			for (float dy : { -0.42f, 0.0f, 0.42f }) {
				if (rng.chance(0.2f)) {
					continue;
				}
				const float t = rng.range(-0.05f, 0.05f);
				plank(Vector3(wx - 0.62f, wy + dy - t, zf + 0.26f), Vector3(wx + 0.62f, wy + dy + t, zf + 0.26f), 0.2f);
			}
		}
	}
	lot.doorbell = lot.to_world(h.door_x, -50.0f, zf); // (no doorbell: out of reach under the ground)
}

// ---------------------------------------------------------------- the dressing round the edges (seeded)
void dress_edges(GenContext &ctx, const DefendLayout &L, Rng &rng) {
	// Clear of the spawn points and the alleys (the monsters' ways in), the roads and the shops.
	auto clear = [&](const Vector3 &p, float r) {
		if (!L.boundary.grow(-1.5f).has_point(xz(p))) {
			return false;
		}
		if (ctx.roads.zone(p) != RoadZone::Off) {
			return false;
		}
		for (size_t k = 0; k < L.spawns.size(); ++k) {
			const Vector2 a = xz(L.alley_mouths[k]), b = xz(L.spawns[k]) + (xz(L.spawns[k]) - a).normalized() * 8.0f;
			const Vector2 ab = b - a, q = xz(p);
			const float t = Math::clamp((q - a).dot(ab) / ab.length_squared(), 0.0f, 1.0f);
			if ((a + ab * t).distance_to(q) < 4.5f + r) {
				return false;
			}
		}
		for (const std::vector<Vector3> &av : L.avenues) {
			if (xz(av.front()).distance_to(xz(p)) < 7.0f + r) {
				return false;
			}
		}
		for (const Lot &lot : ctx.lots) {
			const Vector3 l = lot.to_local(p);
			if (std::abs(l.x) < lot.width * 0.5f + r + 0.5f && l.z < r + 0.5f && l.z > -lot.depth - r - 0.5f) {
				return false;
			}
		}
		for (int k = 0; k <= 8; ++k) {
			const float a = float(Math_TAU) * float(k) / 8.0f, rr = k == 8 ? 0.0f : r + 0.6f;
			if (defend_in_polygon(L.build_zone, xz(p) + Vector2(std::cos(a), std::sin(a)) * rr)) {
				return false; // (nothing of it in the build zone)
			}
		}
		for (const PropPlacement &pp : ctx.props) {
			if (pp.lot < 0 && pp.id.rfind("tree_", 0) == 0 && Vector2(pp.xf.origin.x - p.x, pp.xf.origin.z - p.z).length() < 3.2f + r) {
				return false;
			}
		}
		return true;
	};
	auto tree = [&](const Vector3 &p, bool pine) {
		const std::string id = pine ? (rng.chance(0.5f) ? "tree_pine_a" : "tree_pine_b") : TREES[rng.irange(0, 2)];
		ctx.add_prop(-1, id, p, rng.range(0.0f, float(Math_TAU)), rng.range(0.85f, 1.15f), 1.0f);
	};
	// Behind the shops: autumn trees thinning into pines toward the soft wall, a few hay bales and pumpkin piles.
	const Rect2 B = L.boundary;
	for (int k = 0; k < 900; ++k) {
		const Vector3 p(rng.range(B.position.x + 2.0f, B.get_end().x - 2.0f), 0.0f, rng.range(B.position.y + 2.0f, B.get_end().y - 2.0f));
		const float edge = Math::min(Math::min(p.x - B.position.x, B.get_end().x - p.x), Math::min(p.z - B.position.y, B.get_end().y - p.z));
		const bool near_wall = edge < 9.0f;
		if (!rng.chance(near_wall ? 0.9f : 0.32f) || !clear(p, 1.2f)) {
			continue;
		}
		tree(p, near_wall ? rng.chance(0.75f) : rng.chance(0.2f));
	}
	for (int k = 0; k < 60; ++k) {
		const Vector3 p(rng.range(B.position.x + 4.0f, B.get_end().x - 4.0f), 0.0f, rng.range(B.position.y + 4.0f, B.get_end().y - 4.0f));
		if (!clear(p, 0.8f)) {
			continue;
		}
		if (rng.chance(0.5f)) {
			ctx.add_prop(-1, "hay_bale", p, rng.range(0.0f, float(Math_TAU)));
		} else {
			ctx.add_prop(-1, rng.chance(0.5f) ? "pumpkin_round" : "gourd_cluster", p, rng.range(0.0f, float(Math_TAU)));
		}
	}
}

} // namespace

// ---------------------------------------------------------------- public
bool DefendBox::contains(const Vector2 &p, float grow) const {
	const Vector2 d = p - c;
	const float cs = std::cos(yaw), sn = std::sin(yaw);
	// Basis(up, yaw) turns local x to (cos, -sin) and local z to (sin, cos) in xz.
	const float lx = d.x * cs - d.y * sn, lz = d.x * sn + d.y * cs;
	return std::abs(lx) < half.x + grow && std::abs(lz) < half.y + grow;
}

void DefendLayout::translate(const Vector3 &by) {
	const Vector2 b2(by.x, by.z);
	hall_center += by;
	door_pos += by;
	flag_pos += by;
	kid_pos += by;
	porch_rect.position += b2;
	steps_rect.position += b2;
	plaza.position += b2;
	boundary.position += b2;
	for (Vector3 &c : columns) {
		c += by;
	}
	for (DefendBox &h : hedges) {
		h.c += b2;
	}
	for (DefendPath &p : footpaths) {
		for (Vector2 &q : p.pts) {
			q += b2;
		}
	}
	for (DefendGate &g : gates) {
		g.pos += by;
	}
	for (Vector2 &q : build_zone) {
		q += b2;
	}
	for (Vector3 &s : spawns) {
		s += by;
	}
	for (Vector3 &s : alley_mouths) {
		s += by;
	}
	for (std::vector<Vector3> &a : avenues) {
		for (Vector3 &q : a) {
			q += by;
		}
	}
}

const DefendLayout &defend_layout() {
	static const DefendLayout layout = make_layout(); // (C++11: made once, thread-safe)
	return layout;
}

DefendLayout defend_layout_at(const Vector3 &origin) {
	DefendLayout L = defend_layout();
	L.translate(origin);
	return L;
}

bool defend_in_polygon(const std::vector<Vector2> &poly, Vector2 p) {
	bool in = false;
	const size_t n = poly.size();
	for (size_t i = 0, j = n - 1; i < n; j = i++) {
		const Vector2 &a = poly[i], &b = poly[j];
		if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
			in = !in;
		}
	}
	return in;
}

bool defend_in_build_zone(const DefendLayout &L, Vector2 p) {
	if (!defend_in_polygon(L.build_zone, p)) {
		return false;
	}
	DefendBox body;
	body.c = Vector2(L.hall_center.x, L.hall_center.z);
	body.half = L.hall_half_extents;
	body.yaw = L.hall_yaw;
	if (body.contains(p, 0.05f)) {
		return false;
	}
	for (const DefendBox &h : L.hedges) {
		if (h.contains(p)) {
			return false;
		}
	}
	for (const Vector3 &c : L.columns) {
		if (Vector2(c.x - p.x, c.z - p.y).length() < L.column_radius) {
			return false;
		}
	}
	return Vector2(L.door_pos.x - p.x, L.door_pos.z - p.y).length() >= L.clearance && Vector2(L.flag_pos.x - p.x, L.flag_pos.z - p.y).length() >= L.clearance;
}

bool defend_path_dir(const DefendLayout &L, Vector2 p, Vector2 *dir) {
	float best = 1e9f;
	Vector2 bd;
	for (const DefendPath &P : L.footpaths) {
		for (size_t i = 0; i + 1 < P.pts.size(); ++i) {
			const Vector2 a = P.pts[i], ab = P.pts[i + 1] - a;
			const float l2 = ab.length_squared();
			if (l2 < 1e-6f) {
				continue;
			}
			const float t = Math::clamp((p - a).dot(ab) / l2, 0.0f, 1.0f);
			const float d = (a + ab * t).distance_to(p);
			if (d <= P.width * 0.5f && d < best) {
				best = d;
				bd = ab / std::sqrt(l2);
			}
		}
	}
	if (best > 1e8f) {
		return false;
	}
	if (dir) {
		*dir = bd;
	}
	return true;
}

void plan_defend_map(GenContext &ctx) {
	ctx.defend = true;
	ctx.kind = SettlementKind::Town;
	ctx.town_template = TownTemplate::HighStreet; // (reports only: the layout is the fixed one)
	ctx.town_size = TownSize::Large;
	ctx.town_ports = 0;
	ctx.square = TownSquare();
	ctx.roads = defend_roads();
	std::vector<Alley> alleys;
	defend_lots(ctx.roads, ctx.lots, alleys);
	link_lot_neighbours(ctx);
	ctx.occupied.assign(ctx.lots.size(), {});
	ctx.lot_mesh.assign(ctx.lots.size(), MeshBuilder());
	assign_shops(ctx); // (the seed: which shops stand in the arc)
	for (Lot &lot : ctx.lots) {
		plan_shop(ctx, lot); // (their colours, awnings, storeys)
	}
	const DefendLayout &L = defend_layout();
	// The footprint: the soft wall and Main Street out to its ports.
	ctx.bound_x0 = Math::min(L.boundary.position.x, -MAIN_X) - 1.0f;
	ctx.bound_x1 = Math::max(L.boundary.get_end().x, MAIN_X) + 1.0f;
	ctx.bound_z0 = L.boundary.position.y - 1.0f;
	ctx.bound_z1 = L.boundary.get_end().y + 1.0f;
	// Level ground everywhere (section 2: defenses sit level wherever they go), on the terrain lattice and flat
	// past it too (no relief: scale 0).
	auto terrain = std::make_shared<HoodTerrain>();
	terrain->x0 = std::floor((ctx.bound_x0 - 40.0f) / TERRAIN_LATTICE) * TERRAIN_LATTICE;
	terrain->z0 = std::floor((ctx.bound_z0 - 40.0f) / TERRAIN_LATTICE) * TERRAIN_LATTICE;
	terrain->nx = int((ctx.bound_x1 + 40.0f - terrain->x0) / TERRAIN_LATTICE) + 2;
	terrain->nz = int((ctx.bound_z1 + 40.0f - terrain->z0) / TERRAIN_LATTICE) + 2;
	terrain->seed = ctx.seed;
	terrain->scale = 0.0f;
	terrain->bias = 0.0f;
	terrain->h.assign(size_t(terrain->nx) * size_t(terrain->nz), 0.0f);
	ctx.terrain = terrain;
	ctx.spawn = L.kid_pos + Vector3(0, 0.1f, 0);
	ctx.spawn_yaw = L.kid_yaw;
	// The moon over the clock tower, as the kid looks at the hall from the forecourt.
	ctx.moon_dir = Vector3(0.18f, 0.36f, -0.92f).normalized();
	ctx.hood_lots_ready = true;
}

void build_defend_map(GenContext &ctx) {
	const DefendLayout &L = defend_layout();
	Rng rng = ctx.rng(STAGE_RHYTHM, 0xDEF3);
	build_hall(ctx, L);
	build_hedges(ctx, L, rng);
	// The plaza and the paths (flat on the level ground, the plaza on top where they meet it).
	MeshBuilder &m = ctx.boundary_mesh;
	lay_convex(m, rounded_rect(L.plaza, L.plaza_round), 0.045f, mat_cell(pal::BONE, mat::PAVERS), 0.4f, mat_cell(pal::STONE, mat::STONE));
	for (const DefendPath &P : L.footpaths) {
		if (!P.avenue) {
			lay_path(m, P, 0.03f, mat_cell(pal::STONE_LIGHT, mat::PAVERS), mat_cell(pal::STONE, mat::CONCRETE));
		}
	}
	for (const DefendPath &P : L.footpaths) {
		if (P.avenue) {
			lay_path(m, P, 0.037f, mat_cell(pal::BONE, mat::PAVERS), mat_cell(pal::STONE_DARK, mat::STONE));
		}
	}
	for (Lot &lot : ctx.lots) {
		board_up(ctx, lot, rng);
	}
	dress_edges(ctx, L, rng);
}

void trim_defend_scatter(GenContext &ctx) {
	const DefendLayout &L = defend_layout();
	std::vector<ScatterItem> keep;
	keep.reserve(ctx.scatter.size());
	for (const ScatterItem &s : ctx.scatter) {
		const Vector2 p(s.xf.origin.x, s.xf.origin.z);
		if (s.lot < 0 && s.kind != 1) {
			if (in_plaza(L, p, 0.3f) || L.steps_rect.grow(TREAD + 0.3f).has_point(p)) {
				continue;
			}
			bool on_path = false;
			for (const DefendPath &P : L.footpaths) {
				for (size_t i = 0; i + 1 < P.pts.size() && !on_path; ++i) {
					const Vector2 a = P.pts[i], ab = P.pts[i + 1] - a;
					const float t = Math::clamp((p - a).dot(ab) / Math::max(ab.length_squared(), 1e-6f), 0.0f, 1.0f);
					on_path = (a + ab * t).distance_to(p) < P.width * 0.5f + 0.35f;
				}
				if (on_path) {
					break;
				}
			}
			if (on_path) {
				continue;
			}
		}
		keep.push_back(s);
	}
	ctx.scatter.swap(keep);
}

// ---------------------------------------------------------------- the mode's overlay on the hall
// (build_hall's bays: five on each long wall, the door in the north one's middle; two on each end wall.)
void defend_hall_panes(MeshBuilder &m, int cell) {
	struct Bay {
		int face;
		float along;
		bool door;
	};
	std::vector<Bay> bays;
	for (int face : { 0, 1 }) {
		for (float x : { -6.3f, -3.7f, 0.0f, 3.7f, 6.3f }) {
			bays.push_back({ face, x, face == 0 && x == 0.0f });
		}
	}
	for (int face : { 2, 3 }) {
		for (float z : { -2.4f, 2.4f }) {
			bays.push_back({ face, z, false });
		}
	}
	constexpr float Z = 0.072f, T = 0.006f; // in front of the glass (its face at 0.065), behind the glazing bars' faces
	for (const Bay &b : bays) {
		if (b.door) {
			continue;
		}
		m.set_transform(wall_frame(b.face, b.along, 0.0f));
		m.box(Vector3(0, 2.62f, Z), Vector3(0.64f, 0.98f, T), cell); // the ground storey's window
		m.box(Vector3(0, 7.1f, Z), Vector3(0.58f, 1.02f, T), cell); // the upper storey's
		m.set_transform(wall_frame(b.face, b.along, 3.6f));
		m.prism_xy(arch(0.64f, 0.0f), Z, 2.0f * T, cell); // the round head
	}
	// The door's fanlight, and a sleeve over each of its lanterns.
	m.set_transform(wall_frame(0, 0.0f, DECK_H + 3.05f));
	m.prism_xy(arch(1.02f, 0.0f, 10), 0.072f, 0.012f, cell);
	for (float sx : { -1.0f, 1.0f }) {
		m.set_transform(wall_frame(0, sx * 1.95f, DECK_H + 2.7f));
		m.cylinder(Vector3(0, -0.27f, 0.45f), 0.128f, 0.37f, 6, cell, 0.148f);
	}
	m.set_transform(Transform3D());
}

std::vector<DefendShutterSpot> defend_hall_shutters() {
	std::vector<DefendShutterSpot> out;
	for (int face : { 2, 3 }) {
		for (float along : { -2.4f, 2.4f }) {
			for (int storey = 0; storey < 2; ++storey) {
				const float edge = storey == 0 ? 0.86f : 0.78f; // just outside the window's stone surround
				const float top = storey == 0 ? 3.92f : 8.12f, h = storey == 0 ? 2.3f : 2.04f;
				for (float s : { -1.0f, 1.0f }) {
					DefendShutterSpot sp;
					sp.hinge = wall_frame(face, along + s * edge, top);
					sp.hinge.origin += sp.hinge.basis.get_column(2) * 0.06f; // (off the wall's face, clear of the pilasters' plinths)
					sp.side = s;
					sp.width = 0.6f;
					sp.height = h;
					out.push_back(sp);
				}
			}
		}
	}
	return out;
}

} // namespace tot
