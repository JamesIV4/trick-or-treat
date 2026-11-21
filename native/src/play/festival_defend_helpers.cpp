// Defend Town Hall phase 4: the NPC helpers (docs/design/defend-town-hall.md, section 7). Another translation unit
// of FestivalGame (the split-file pattern), next to festival_defend.cpp.
//
//   Hiring     Defend::hire(costume): pay the nth hire's price (80 .. 600), within the room (2, then 4 and 6 with
//              Bunk Beds), once per costume. The hall door swings open and the kid runs out across the porch, down
//              the steps, and follows. Every costume can be hired from the start (the user's rule).
//   Costumes   The kid's own costume in this mode (the Costumes tab, T / RB): past Dragon and Black Cat, gated by the
//              Defend profile's total waves cleared across every night (Bedsheet Ghost 5, Skeleton 12, Little Witch
//              22, Pumpkin 35), then unlocked for good with a one-time price (Defend::unlock; kept in the profile).
//   Roles      Follow: within 3 m of the kid, taking loose candy near them into the wallet; X on a turret with a
//              follower beside the kid sends it to man the turret. Crew: unjam a wrapped turret, reset a sprung trap,
//              else man the unmanned turret with the most monsters in range (the crew_* interface below, on
//              Defend::items), within 25 m of its post. Collect: loose candy into its bucket up to the carry cap,
//              banked at the hall door; home early when a monster comes close.
//   The spook  A monster's hit (MonsterSiege::hit_friend): half the bucket spills, a yelp, and it runs away from
//              the monster with its arms up for 8 s, steering away from every other monster too (staying within
//              about 15 m of where it was hit); then it stops, looks round, and walks back to its job. A new hit
//              restarts the run. It is never hurt and never leaves.
//   Interact   X by a helper cycles its role (tap) or opens the role radial (hold 0.35 s; the build loop's radial);
//              hiring is on the hall menu's Helpers tab. The whistle (LB / V) calls everyone to Follow; again sends
//              each back.

#include "play/festival_defend.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

#include "core/fonts.h"
#include "gen/neighborhood_generator.h"
#include "mesh/mesh_builder.h"
#include "play/dragon_controller.h"
#include "play/festival_camera.h"
#include "play/loose_candy.h"
#include "play/vfx.h"

using namespace godot;

namespace tot {

const HelperCostume HELPER_COSTUME[HELPER_COSTUMES] = {
	{ "dragon_kid", "Dragon", 0, 0, "Perk: a Blaster it mans hits 25% harder" },
	{ "kid_ghost", "Bedsheet Ghost", 5, 150, "Perk: monsters ignore it, never spooked" },
	{ "kid_cat", "Black Cat", 0, 0, "Perk: 20% faster, resets traps at once" },
	{ "kid_witch", "Little Witch", 22, 400, "Perk: Goop, Spark, Moonbeam: +25%" },
	{ "kid_skeleton", "Skeleton", 12, 250, "Perk: carries 50% more candy" },
	{ "kid_pumpkin", "Pumpkin", 35, 600, "Perk: turrets it mans reach 20% further" },
};

int FestivalGame::Defend::carry_cap_of(int i) const {
	const int cap = carry_cap();
	const bool skeleton = i >= 0 && i < int(helpers.size()) && helpers[size_t(i)].costume == "kid_skeleton";
	return skeleton ? int(std::lround(float(cap) * PERK_SKELETON_CARRY)) : cap; // (section 7: 30, 53, 75, 120)
}

String FestivalGame::Defend::crew_costume(const DefendItem &it) const {
	return it.crew >= 0 && it.crew < int(helpers.size()) ? helpers[size_t(it.crew)].costume : String();
}

const HelperCostume *helper_costume(const String &id) {
	for (const HelperCostume &c : HELPER_COSTUME) {
		if (id == c.id) {
			return &c;
		}
	}
	return nullptr;
}

int helper_hire_price(int nth) {
	static const int PRICE[6] = { 80, 140, 220, 320, 450, 600 };
	return PRICE[Math::clamp(nth, 0, 5)];
}

int helper_room(int bunk_level) {
	return 2 + 2 * Math::clamp(bunk_level, 0, 2);
}

int helper_carry_cap(int level) {
	static const int CAP[4] = { 20, 35, 50, 80 };
	return CAP[Math::clamp(level, 0, 3)];
}

namespace {
constexpr float HELPER_RESET_TIME = 2.0f; // section 5: a sprung Snap Trap takes a helper 2 s to reset (the kid 0.5 s)
constexpr float HELPER_UNJAM_TIME = 2.5f; // unwinding a wrapped turret's bandages (the kid's fix is at once)
constexpr float SEND_NEAR = 4.0f; // section 7: a follower this close to the kid is sent to the turret X is on
constexpr float FOLLOW_NEAR = 2.6f; // a follower closes in past this (section 7: within 3 m)
constexpr float CREW_RANGE = 25.0f;
constexpr float SPOOK_TIME = 8.0f, SPOOK_REACH = 15.0f, LOOK_TIME = 1.6f, WALK_BACK = 4.6f;
constexpr float HOME_EARLY = 6.0f; // a collector with candy heads for the door when a monster comes this close
constexpr float DOOR_OUT = 4.2f; // the forecourt spot on the door's axis, this far out from door_pos (past the steps)
const char *ROLE_NAME[HELPER_ROLE_COUNT] = { "Follow", "Crew", "Collect" };
const char *YELPS[] = { "Eek!", "Yikes!", "Aaah!", "Eep!" };

float flat_distance(const Vector3 &a, const Vector3 &b) {
	return Vector2(a.x - b.x, a.z - b.z).length();
}

// The nearest live wave monster within r of p (flat); null when none.
const Monster *monster_near(const std::vector<Monster *> &alive, const Vector3 &p, float r) {
	const Monster *best = nullptr;
	float bd = r;
	for (const Monster *m : alive) {
		if (!m->target_alive()) {
			continue;
		}
		const float d = flat_distance(m->get_global_position(), p);
		if (d < bd) {
			bd = d;
			best = m;
		}
	}
	return best;
}

String prompt_text(Node *from, const String &text) {
	Node *s = from->get_node_or_null(NodePath("/root/Settings"));
	return s && s->has_method("prompts") ? String(s->call("prompts", text)) : text;
}

// A dark, flat stand-in material: a locked costume shows as a silhouette in the Helpers panel.
void silhouette(Node *n, const Ref<Material> &m) {
	if (GeometryInstance3D *g = Object::cast_to<GeometryInstance3D>(n)) {
		g->set_material_override(m);
	}
	for (int i = 0; i < n->get_child_count(); ++i) {
		silhouette(n->get_child(i), m);
	}
}
} // namespace

// ---------------------------------------------------------------- the wallet
int FestivalGame::Defend::wallet() const {
	return game->wallet_;
}

bool FestivalGame::Defend::pay(int amount) {
	if (amount < 0 || game->wallet_ < amount) {
		return false;
	}
	game->wallet_ -= amount;
	Array w;
	w.push_back(game->wallet_);
	game->call_ui("set_candy", w);
	return true;
}

void FestivalGame::Defend::earn(int amount, const Vector3 &at, bool popup) {
	if (amount <= 0) {
		return;
	}
	game->wallet_ += amount;
	if (popup) {
		game->popup(at + Vector3(0, 2.2f, 0), vformat("+%d", amount), Color(1.0f, 0.85f, 0.35f), 1.2f, 1.4f);
	}
	Array w;
	w.push_back(game->wallet_);
	game->call_ui("set_candy", w);
}

// ---------------------------------------------------------------- crew work (section 7, on Defend::items)
// A job's id is its item's id x 4 + its kind (0 unjam, 1 reset, 2 man), so a helper's claim names both.
std::vector<CrewJob> FestivalGame::Defend::crew_jobs(Vector3 near, float radius, int asking) {
	std::vector<CrewJob> out;
	for (const DefendItem &it : items) {
		if (it.dead || flat_distance(it.pos, near) > radius + 2.0f) {
			continue;
		}
		if ((it.claimed >= 0 && it.claimed != asking) || (it.crew >= 0 && it.crew != asking)) {
			continue; // (another helper has it)
		}
		CrewJob j;
		if (it.turret() && it.wrapped) {
			j.kind = 0;
			Vector3 side = near - it.pos;
			side.y = 0.0f;
			side = side.length() > 0.1f ? side.normalized() : -Vector3(std::sin(it.yaw), 0, std::cos(it.yaw));
			j.pos = it.pos + side * (DEFENSE_BASE_R + 0.55f); // (beside its base, unwinding the bandages)
		} else if (it.kind == DefenseKind::SnapTrap && it.trap == DefendItem::SPRUNG) {
			j.kind = 1;
			j.pos = it.pos; // (traps lie flat: it stands on the tile and heaves the bail back)
		} else if (it.turret() && !it.manned && it.model.seat) {
			j.kind = 2;
			j.pos = it.model.seat->get_global_position();
			// (the monsters it could hit now: its range with the porch and a Porch Lantern, the mortar's minimum, flyers)
			for (const Monster *m : alive) {
				j.priority += game->defend_turret_can_hit(it, m) ? 1 : 0;
			}
		} else {
			continue;
		}
		j.id = it.id * 4 + j.kind;
		out.push_back(j);
	}
	return out;
}

bool FestivalGame::Defend::crew_claim(int id, Helper *h) {
	DefendItem *it = item(id / 4);
	int who = -1;
	for (size_t i = 0; i < helpers.size(); ++i) {
		who = helpers[i].node == h ? int(i) : who;
	}
	if (!it || who < 0 || (it->claimed >= 0 && it->claimed != who)) {
		return false;
	}
	const int kind = id % 4;
	const bool valid = kind == 0 ? it->turret() && it->wrapped : kind == 1 ? it->kind == DefenseKind::SnapTrap && it->trap == DefendItem::SPRUNG : it->turret() && !it->manned;
	if (!valid) {
		return false;
	}
	it->claimed = who;
	it->claimed_kind = kind;
	it->work_t = 0.0f;
	return true;
}

void FestivalGame::Defend::crew_release(int id) {
	DefendItem *it = item(id / 4);
	if (!it) {
		return;
	}
	const int kind = id % 4;
	if (kind == 2 && it->crew >= 0) {
		// Off the seat: it stands beside the turret.
		const int who = it->crew;
		it->crew = -1;
		if (who < int(helpers.size()) && helpers[size_t(who)].node) {
			DefendHelper &H = helpers[size_t(who)];
			H.crew_on = -1;
			Vector3 off = it->pos - Vector3(std::sin(it->aim), 0, std::cos(it->aim)) * (DEFENSE_BASE_R + 0.7f);
			off.y = game->defend_surface(off.x, off.z, it->pos.y);
			H.node->set_seated(false);
			H.node->place(off, it->aim);
		}
	}
	if (it->claimed_kind == kind) {
		it->claimed = -1;
		it->claimed_kind = -1;
		it->work_t = 0.0f;
	}
}

void FestivalGame::Defend::crew_work(int id, float dt) {
	DefendItem *it = item(id / 4);
	if (!it || it->claimed < 0 || it->claimed >= int(helpers.size())) {
		return;
	}
	DefendHelper &H = helpers[size_t(it->claimed)];
	const int kind = id % 4;
	it->work_t += dt;
	switch (kind) {
		case 0: // the bandages unwound
			H.node->face(it->pos);
			if (it->work_t >= HELPER_UNJAM_TIME) {
				game->defend_unjam(it->id, false);
			}
			break;
		case 1: // the bail heaved back (section 5: 2 s for a helper)
			H.node->face(it->pos + Vector3(std::sin(it->yaw), 0, std::cos(it->yaw)));
			if (it->work_t >= (H.costume == "kid_cat" ? 0.0f : HELPER_RESET_TIME)) { // (section 7: the Black Cat resets one at once)
				game->defend_reset_trap(it->id);
			}
			break;
		default: // on the seat: the turret fires at the boosted rate (festival_defend_build.cpp)
			if (it->model.seat) {
				if (it->crew != it->claimed) {
					it->crew = it->claimed;
					H.crew_on = it->id;
					game->call_audio("play_car_on");
				}
				H.node->set_seated(true);
				H.node->set_seat(it->model.seat->get_global_position(), it->aim);
			}
			break;
	}
}

// ---------------------------------------------------------------- hiring and unlocking
bool FestivalGame::Defend::hired(const String &costume) const {
	for (const DefendHelper &h : helpers) {
		if (h.costume == costume) {
			return true;
		}
	}
	return false;
}

bool FestivalGame::Defend::unlock(const String &costume, String *why) {
	const auto no = [&](const String &w) {
		if (why) {
			*why = w;
		}
		return false;
	};
	const HelperCostume *c = helper_costume(costume);
	if (!c) {
		return no("There is no such costume.");
	}
	if (unlocked(costume)) {
		return no(vformat("The %s is already unlocked.", c->name));
	}
	if (waves_total < c->waves) {
		return no(vformat("Clear %d more waves to unlock the %s.", c->waves - waves_total, c->name));
	}
	if (!pay(c->unlock)) {
		return no(vformat("Unlocking the %s takes %d candy.", c->name, c->unlock));
	}
	costumes.push_back(costume);
	game->defend_save_profile(); // (kept for good: the profile outlives the night)
	if (!snapshot.is_empty()) {
		// (and paid for good: a retry or a Continue back to this setup's start must not hand the price back, nor
		// charge it again: the unlock itself is kept in the profile, and unlocking twice is refused above)
		snapshot["wallet"] = Math::max(0, int(snapshot["wallet"]) - c->unlock);
		game->defend_resave_night(); // (mid-wave: still marked as a retry)
	}
	Array t;
	t.push_back(vformat("The %s costume is yours for good! Switch costumes with {next_costume}.", c->name));
	game->call_ui("toast", t);
	UtilityFunctions::print(vformat("DEFEND kid costume %s unlocked (%d candy; profile waves %d)", costume, c->unlock, waves_total));
	return true;
}

bool FestivalGame::Defend::hire(const String &costume, String *why) {
	const auto no = [&](const String &w) {
		if (why) {
			*why = w;
		}
		return false;
	};
	const HelperCostume *c = helper_costume(costume);
	if (!c) {
		return no("There is no such costume.");
	}
	if (!arena) {
		return no("The Town Hall isn't ready yet.");
	}
	// (the user's rule: every helper costume can be hired from the start; the wave and price gate is the kid's own
	// costumes' now: Defend::unlock, the Costumes tab)
	if (hired(costume)) {
		return no(vformat("The %s is already helping tonight.", c->name));
	}
	if (int(helpers.size()) >= room()) {
		return no(vformat("The hall only sleeps %d helpers. Bunk Beds make room for more.", room()));
	}
	if (!game->gen_->asset_published(costume)) {
		return no(vformat("The %s costume isn't available.", c->name));
	}
	const int price = hire_price();
	if (!pay(price)) {
		return no(vformat("Hiring the %s takes %d candy.", c->name, price));
	}
	add_helper(*c, costume);
	door_hold = 2.4f;
	game->defend_sfx("helper_hire");
	game->defend_sfx("hall_door"); // (the doors swing open for it)
	game->popup(layout.door_pos + Vector3(0, 3.2f, 0), vformat("%s joins you!", c->name), Color(1.0f, 0.9f, 0.6f), 1.3f, 1.8f);
	Array t;
	t.push_back(vformat("The %s joins you! Press {interact} by a helper to give them a job, {whistle} calls everyone.", c->name));
	game->call_ui("toast", t);
	UtilityFunctions::print(vformat("DEFEND helper %s hired (%d candy, %d of %d room)", costume, price, int(helpers.size()), room()));
	game->defend_roster(true);
	return true;
}

DefendHelper &FestivalGame::Defend::add_helper(const HelperCostume &c, const String &costume) {
	Helper *h = memnew(Helper);
	h->set_name(vformat("Helper_%s", costume));
	root->add_child(h);
	h->setup(game->gen_->instantiate_asset(costume), [this](const Vector3 &from, const Vector3 &to, std::vector<Vector3> &path) { return nav.route(from, to, path); },
			game->player_);
	DefendHelper d;
	d.node = h;
	d.costume = costume;
	d.name = c.name;
	d.role = HELPER_FOLLOW;
	d.mode = DefendHelper::OUT;
	d.slot = int(helpers.size());
	// Out through the door: from just inside the doorway, across the porch and down the steps.
	int coming = 0;
	for (const DefendHelper &o : helpers) {
		coming += o.mode == DefendHelper::OUT ? 1 : 0;
	}
	const Vector3 right(fwd.z, 0.0f, -fwd.x);
	const Vector3 doorway = layout.door_pos - fwd * 1.0f + right * (float(coming % 3) - 1.0f) * 0.55f * (coming > 0 ? 1.0f : 0.0f);
	h->place(doorway, layout.hall_yaw);
	h->set_role(HELPER_FOLLOW);
	// The costume's perks on the body, here so that a hire and a restored night (defend_flow_loaded) both get them:
	// the Black Cat's run (section 7: 20% faster); the Skeleton's bigger bucket (carry_cap_of, once it is listed).
	h->set_speed_scale(costume == "kid_cat" ? PERK_CAT_RUN : 1.0f);
	d.post = layout.door_pos + fwd * DOOR_OUT;
	helpers.push_back(d);
	h->set_carry(0, carry_cap_of(int(helpers.size()) - 1), false);
	return helpers.back();
}

void FestivalGame::Defend::set_role(int i, int role, bool by_whistle) {
	if (i < 0 || i >= int(helpers.size())) {
		return;
	}
	DefendHelper &H = helpers[size_t(i)];
	role = Math::clamp(role, 0, int(HELPER_ROLE_COUNT) - 1);
	if (H.job >= 0) {
		crew_release(H.job);
		H.job = -1;
	}
	if (!by_whistle) {
		H.whistle_role = -1;
		H.post = H.node->get_global_position(); // (a crew helper stays within 25 m of where this happened)
	}
	H.role = role;
	H.banking = false;
	H.think = 0.0f;
	if (H.mode == DefendHelper::LOOKING || H.mode == DefendHelper::RETURNING) {
		H.mode = DefendHelper::WORK;
	}
	H.node->set_role(role);
	H.node->halt();
}

// ---------------------------------------------------------------- the frame
void FestivalGame::defend_helpers_begin() {
	Defend &D = *defend_;
	D.game = this;
	// The monsters' friend targets (the siege brain's "swing at a nearby player" path, generalised): any helper not
	// still coming out through the door.
	D.siege.friend_engage = 5.0f;
	D.siege.friend_near = [this](const Vector3 &pos, float radius, int &id, Vector3 &at) {
		if (!defend_) {
			return false;
		}
		float best = radius;
		id = -1;
		for (size_t i = 0; i < defend_->helpers.size(); ++i) {
			const DefendHelper &H = defend_->helpers[i];
			if (H.mode == DefendHelper::OUT || !H.node || H.costume == "kid_ghost") {
				continue; // (section 7: monsters ignore the Bedsheet Ghost)
			}
			const Vector3 p = H.node->get_global_position();
			const float d = flat_distance(p, pos);
			if (d < best) {
				best = d;
				id = int(i);
				at = p;
			}
		}
		return id >= 0;
	};
	D.siege.friend_at = [this](int id, Vector3 &at) {
		if (!defend_ || id < 0 || id >= int(defend_->helpers.size()) || !defend_->helpers[size_t(id)].node || defend_->helpers[size_t(id)].mode == DefendHelper::OUT ||
				defend_->helpers[size_t(id)].costume == "kid_ghost") {
			return false;
		}
		at = defend_->helpers[size_t(id)].node->get_global_position();
		return true;
	};
	D.siege.hit_friend = [this](int id, const Vector3 &from) {
		if (defend_) {
			defend_helper_hit(id, from);
		}
	};
}

void FestivalGame::defend_helpers_step(float dt) {
	Defend &D = *defend_;
	if (!D.arena) {
		return;
	}
	if (!D.door_leaf[0]) {
		defend_make_door();
	}
	if (!menu_open_) {
		D.helpers_panel = false; // (the role radial is the build loop's: defend_radial_close owns radial_helper)
	}
	// The whistle (LB / V; the car's button, free in this mode).
	Input *in = Input::get_singleton();
	if (!menu_open_ && !in_menu_ && teleport_t_ < 0.0f && player_->get_input_enabled() && in->is_action_just_pressed("whistle")) {
		defend_whistle();
	}
	bool coming_out = false;
	for (size_t i = 0; i < D.helpers.size(); ++i) {
		if (defend_) {
			defend_helper_think(int(i), dt);
			coming_out = coming_out || D.helpers[i].mode == DefendHelper::OUT;
		}
	}
	// The door: swung out while a kid comes through, then shut again.
	if (coming_out) {
		D.door_hold = Math::max(D.door_hold, 0.6f);
	}
	D.door_hold -= dt;
	const float want = D.door_hold > 0.0f ? 1.0f : 0.0f;
	D.door_open = Math::move_toward(D.door_open, want, dt * (want > D.door_open ? 3.2f : 1.4f));
	const float s = D.door_open * D.door_open * (3.0f - 2.0f * D.door_open);
	for (int k = 0; k < 2; ++k) {
		if (D.door_leaf[k]) {
			const float sx = k == 0 ? -1.0f : 1.0f;
			Transform3D xf = D.door_leaf[k]->get_transform();
			xf.basis = Basis(Vector3(0, 1, 0), D.layout.hall_yaw + sx * 1.55f * s);
			D.door_leaf[k]->set_transform(xf);
		}
	}
	defend_roster(false);
}

void FestivalGame::defend_helper_think(int i, float dt) {
	Defend &D = *defend_;
	DefendHelper &H = D.helpers[size_t(i)];
	Helper *h = H.node;
	if (!h) {
		return;
	}
	const Vector3 pos = h->get_global_position();
	const Vector3 pp = player_->get_global_position();
	const Vector3 forecourt = D.layout.door_pos + D.fwd * DOOR_OUT;
	const int cap = D.carry_cap_of(i); // (the Skeleton's is half as big again)
	H.t += dt;
	switch (H.mode) {
		case DefendHelper::OUT:
			// Through the doorway, across the porch and down the steps to the forecourt, then to work.
			h->go(forecourt + Vector3(float(H.slot % 3 - 1) * 0.9f, 0, 0), Helper::RUN, true);
			if (h->flat_distance_to(forecourt) < 1.4f || H.t > 4.0f) {
				H.mode = DefendHelper::WORK;
				H.t = 0.0f;
				H.post = h->get_global_position();
			}
			break;
		case DefendHelper::SPOOKED: {
			H.spook_t -= dt;
			H.spooked_far = Math::max(H.spooked_far, flat_distance(pos, H.post));
			h->set_arms_up(H.t > 0.22f);
			if (H.t < 0.3f) {
				h->halt(); // (the flinch)
				break;
			}
			H.flee_pick -= dt;
			if (H.flee_pick <= 0.0f || h->flat_distance_to(H.flee_to) < 1.0f || h->stuck()) {
				H.flee_pick = 0.45f;
				// Away from the monster that hit it, and from every other one near; drawn back in when it has run
				// far from where it was hit (so the walk back to work stays short).
				Vector3 away = pos - H.spook_from;
				away.y = 0.0f;
				away = away.length() > 0.05f ? away.normalized() : -h->get_global_transform().basis.get_column(2);
				for (const Monster *m : D.alive) {
					if (!m->target_alive()) {
						continue;
					}
					Vector3 d = pos - m->get_global_position();
					d.y = 0.0f;
					const float l = d.length();
					if (l < 10.0f && l > 0.01f) {
						away += d / l * (4.0f / Math::max(l, 1.0f));
					}
				}
				const float out = flat_distance(pos, H.anchor);
				if (out > SPOOK_REACH * 0.6f) {
					Vector3 back = H.anchor - pos;
					back.y = 0.0f;
					away += back.normalized() * (2.5f * (out - SPOOK_REACH * 0.6f) / (SPOOK_REACH * 0.4f));
				}
				away.y = 0.0f;
				const Vector3 dir = away.length() > 0.01f ? away.normalized() : Vector3(0, 0, 1);
				Vector3 to = pos + dir * 2.0f;
				for (float a : { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.3f, -2.3f, 3.0f }) {
					const Vector3 cand = pos + dir.rotated(Vector3(0, 1, 0), a) * 5.0f;
					int cx, cz;
					if (D.nav.cell_of(cand, cx, cz) && !D.nav.blocked(cx, cz) && D.nav.line(pos, cand)) {
						to = cand;
						break;
					}
				}
				H.flee_to = to;
			}
			h->go(H.flee_to, Helper::RUN, true);
			if (H.spook_t <= 0.0f) {
				H.mode = DefendHelper::LOOKING;
				H.t = 0.0f;
				h->halt();
				h->set_arms_up(false);
			}
			break;
		}
		case DefendHelper::LOOKING: {
			// Stops, and looks round: the head sweeps one way and the other (the rig's look-at).
			h->halt();
			const float yaw = h->facing() + std::sin(H.t * 3.4f) * 1.1f;
			h->look(pos + Vector3(std::sin(yaw) * 3.0f, 0.9f, std::cos(yaw) * 3.0f), 1.0f);
			if (H.t > LOOK_TIME) {
				h->look(Vector3(), 0.0f);
				H.mode = DefendHelper::RETURNING;
				H.t = 0.0f;
			}
			break;
		}
		case DefendHelper::RETURNING: {
			// Walks back to its job: the crew post, the kid, or the hall door.
			const Vector3 to = H.role == HELPER_CREW ? H.post : H.role == HELPER_FOLLOW ? pp : forecourt;
			const float near = H.role == HELPER_FOLLOW ? FOLLOW_NEAR : 1.0f;
			h->go(to, WALK_BACK);
			if (h->flat_distance_to(to) < near || H.t > 25.0f) {
				H.mode = DefendHelper::WORK;
				H.t = 0.0f;
			}
			break;
		}
		case DefendHelper::WORK:
			switch (H.role) {
				case HELPER_FOLLOW: {
					// Loose candy near the kid goes into the kid's wallet.
					Vector3 at;
					if (loose_->nearest(pp, 3.5f, at, [&](const Vector3 &c) { return flat_distance(c, pos) < 5.5f; })) {
						if (flat_distance(pos, at) < 1.0f) {
							const int got = loose_->take_near(pos, 1.3f, 100000, true, pos + Vector3(0, 0.55f, 0));
							if (got > 0) {
								D.earn(got, pos, false);
								h->cheer(0);
							}
						} else {
							h->go(at, Helper::RUN);
						}
						break;
					}
					// Its place round the kid: behind, fanned out by slot.
					const Vector3 back = -player_->facing_dir();
					static const float FAN[6] = { -0.6f, 0.6f, -1.2f, 1.2f, -1.8f, 1.8f };
					const Vector3 spot = pp + back.rotated(Vector3(0, 1, 0), FAN[H.slot % 6]) * 1.7f;
					const float dk = flat_distance(pos, pp);
					if (dk > FOLLOW_NEAR) {
						h->go(spot, Helper::RUN);
					} else if (flat_distance(pos, spot) > 1.0f && player_->get_velocity().length() < 0.5f) {
						h->go(spot, 2.2f);
					} else if (!h->moving() || h->flat_distance_to(spot) < 0.4f || dk < 1.0f) {
						h->halt();
						h->face(pp);
					}
					break;
				}
				case HELPER_CREW: {
					H.think -= dt;
					if (H.think <= 0.0f) {
						H.think = 0.4f;
						// Section 7's priorities: unjam a turret, reset a sprung trap, then man the unmanned turret
						// with the most monsters in range; within about 25 m of its post.
						std::vector<CrewJob> jobs = D.crew_jobs(H.post, CREW_RANGE, i);
						jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [&](const CrewJob &j) { return flat_distance(j.pos, H.post) > CREW_RANGE; }), jobs.end());
						std::sort(jobs.begin(), jobs.end(), [&](const CrewJob &a, const CrewJob &b) {
							if (a.kind != b.kind) {
								return a.kind < b.kind;
							}
							if (a.priority != b.priority) {
								return a.priority > b.priority;
							}
							return flat_distance(a.pos, pos) < flat_distance(b.pos, pos);
						});
						const CrewJob *mine = nullptr;
						for (const CrewJob &j : jobs) {
							mine = j.id == H.job ? &j : mine;
						}
						if (H.job >= 0 && !mine) {
							D.crew_release(H.job); // (done, or gone)
							H.job = -1;
						}
						if (mine) {
							if (H.job_priority < 1000) {
								H.job_priority = mine->priority; // (how busy its own turret is now; one the kid sent it to is kept)
							}
							H.job_pos = mine->pos;
						}
						for (const CrewJob &j : jobs) {
							// The best job it can claim, if it beats the one it has: a more urgent kind, or (manning) a turret
							// with clearly more monsters in range.
							const bool better = j.id != H.job && (H.job < 0 || j.kind < H.job_kind || (j.kind == H.job_kind && j.priority > H.job_priority + 1));
							if (!better) {
								break; // (sorted: nothing after it is better either)
							}
							if (D.crew_claim(j.id, h)) {
								if (H.job >= 0) {
									D.crew_release(H.job);
								}
								H.job = j.id;
								H.job_kind = j.kind;
								H.job_priority = j.priority;
								H.job_pos = j.pos;
								break;
							}
						}
					}
					if (H.job >= 0) {
						// (a seat stands over the turret's solid base: close enough is beside the base, then it hops on)
						const float arrive = H.job_kind == 2 ? DEFENSE_BASE_R + 1.0f : 1.0f;
						if (!h->seated() && h->flat_distance_to(H.job_pos) > arrive) {
							h->go(H.job_pos, Helper::RUN);
						} else {
							h->halt();
							D.crew_work(H.job, dt);
						}
					} else if (h->flat_distance_to(H.post) > 0.8f) {
						h->go(H.post, 4.0f); // (nothing to do: back to its post)
					} else {
						h->halt();
						h->face(H.post + (H.post - D.hall).normalized() * 5.0f); // watching the way they come
					}
					break;
				}
				case HELPER_COLLECT: {
					const bool danger = monster_near(D.alive, pos, HOME_EARLY) != nullptr;
					if (!H.banking && H.carry > 0 && (H.carry >= cap || danger)) {
						H.banking = true; // full, or a monster close: home to the door
					}
					if (H.banking) {
						// Round to the forecourt by the walk grid, then straight up the steps to the door.
						if (h->flat_distance_to(D.layout.door_pos) > DOOR_OUT + 0.6f) {
							h->go(forecourt, Helper::RUN);
						} else {
							h->go(D.layout.door_pos, Helper::RUN, true);
						}
						if (h->flat_distance_to(D.layout.door_pos) < 1.3f || (h->stuck() && h->flat_distance_to(D.layout.door_pos) < 3.0f)) {
							D.earn(H.carry, D.layout.door_pos, true); // banked: into the wallet
							UtilityFunctions::print(vformat("DEFEND helper %s banked %d candy", H.costume, H.carry));
							H.banked += H.carry;
							H.carry = 0;
							H.banking = false;
							h->cheer(8);
							defend_sfx("helper_bank");
						}
						break;
					}
					// The nearest loose candy no monster is standing over.
					Vector3 at;
					const bool any = loose_->nearest(pos, 120.0f, at, [&](const Vector3 &c) { return monster_near(D.alive, c, 4.5f) == nullptr; });
					if (any && !(danger && H.carry == 0 && flat_distance(at, pos) > 3.0f)) {
						if (flat_distance(pos, at) < 1.0f) {
							const int got = loose_->take_near(pos, 1.3f, cap - H.carry, H.carry == 0, pos + Vector3(0, 0.55f, 0));
							if (got > 0) {
								H.carry += got;
								h->cheer(got >= 5 ? 8 : 0);
								Array tier;
								tier.push_back(0);
								call_audio("play_pickup", tier);
							}
							if (H.carry >= cap) {
								H.banking = true;
							}
						} else {
							h->go(at, Helper::RUN);
						}
					} else if (H.carry > 0) {
						H.banking = true; // nothing left out there: bank what it has
					} else {
						// Waiting by the door's foot for the next drop.
						const Vector3 wait = forecourt + Vector3(D.fwd.z, 0, -D.fwd.x) * (2.2f + 0.9f * float(H.slot % 3));
						if (h->flat_distance_to(wait) > 0.8f) {
							h->go(wait, 4.0f);
						} else {
							h->halt();
							h->face(wait + D.fwd * 5.0f);
						}
					}
					break;
				}
			}
			break;
	}
	// The bucket and the count over its head.
	if (H.carry != H.shown_carry || cap != H.shown_cap || H.role != H.shown_role) {
		H.shown_carry = H.carry;
		H.shown_cap = cap;
		H.shown_role = H.role;
		h->set_carry(H.carry, cap, H.role == HELPER_COLLECT);
	}
}

void FestivalGame::defend_helper_hit(int i, const Vector3 &from) {
	Defend &D = *defend_;
	if (i < 0 || i >= int(D.helpers.size())) {
		return;
	}
	DefendHelper &H = D.helpers[size_t(i)];
	if (H.costume == "kid_ghost") {
		return; // (section 7: the Bedsheet Ghost is never spooked; monsters ignore it anyway)
	}
	Helper *h = H.node;
	const Vector3 pos = h->get_global_position();
	// Half the bucket spills (as loose candy, 40 s on the ground: anyone may pick it up again).
	const int drop = (H.carry + 1) / 2;
	if (drop > 0) {
		loose_->spill(pos, drop, false);
		H.carry -= drop;
	}
	if (H.job >= 0) {
		D.crew_release(H.job);
		H.job = -1;
	}
	if (H.mode != DefendHelper::SPOOKED) {
		H.anchor = pos; // (a new hit while spooked keeps the first anchor)
	}
	H.mode = DefendHelper::SPOOKED;
	H.t = 0.0f;
	H.spook_t = SPOOK_TIME;
	H.spook_from = from;
	H.flee_pick = 0.0f;
	H.banking = false;
	H.spooks++;
	h->look(Vector3(), 0.0f);
	h->flinch(from);
	defend_sfx("helper_yelp", H.costume == "kid_skeleton" ? 0.9f : H.costume == "kid_ghost" ? 1.1f : 1.0f); // (a per-costume voice)
	popup(pos + Vector3(0, 2.3f, 0), YELPS[H.spooks % 4], Color(0.8f, 0.92f, 1.0f), 1.3f, 1.2f);
	if (Vfx *v = Vfx::get()) {
		v->sparkles(pos + Vector3(0, 1.0f, 0), Color(0.8f, 0.9f, 1.0f), 12, 2.5f, 0.8f, 1.0f);
	}
	UtilityFunctions::print(vformat("DEFEND helper %s spooked (dropped %d, carrying %d)", H.costume, drop, H.carry));
}

void FestivalGame::defend_whistle() {
	Defend &D = *defend_;
	if (D.helpers.empty()) {
		call_audio("play_denied");
		Array t;
		t.push_back(String("No helpers yet. Hire them at the Town Hall's door."));
		call_ui("toast", t);
		return;
	}
	D.whistled = !D.whistled;
	for (size_t i = 0; i < D.helpers.size(); ++i) {
		DefendHelper &H = D.helpers[i];
		if (D.whistled) {
			const int was = H.role;
			D.set_role(int(i), HELPER_FOLLOW, true);
			H.whistle_role = was;
		} else if (H.whistle_role >= 0) {
			const int back = H.whistle_role;
			D.set_role(int(i), back, true); // (its old post is kept)
			H.whistle_role = -1;
		}
	}
	defend_sfx("whistle");
	camera_->shake(0.05f);
	popup(player_->get_global_position() + Vector3(0, 2.0f, 0), D.whistled ? String("Everyone, to me!") : String("Back to work!"), Color(0.75f, 1.0f, 0.9f), 1.3f, 1.4f);
	if (Vfx *v = Vfx::get()) {
		v->ring(player_->get_global_position() + Vector3(0, 0.2f, 0), Color(0.6f, 1.0f, 0.9f), 6.0f, 0.6f);
	}
	defend_roster(true);
}

// ---------------------------------------------------------------- interact (section 10)
// festival_defend.cpp's defend_interact ranks the helpers (5th in the tie-break) with everything else; this shows
// what it picked: the helper's glow and bubble, the hall door's leaves.
void FestivalGame::defend_highlight_helpers(int hl, int helper) {
	Defend &D = *defend_;
	for (size_t i = 0; i < D.helpers.size(); ++i) {
		DefendHelper &H = D.helpers[i];
		const bool on = hl == Defend::HL_HELPER && int(i) == helper;
		H.node->set_highlight(on);
		H.node->set_prompt(on ? prompt_text(this, vformat("{interact}  %s: %s next  (hold: pick)", H.name, ROLE_NAME[(H.role + 1) % HELPER_ROLE_COUNT])) : String());
	}
	const bool door = hl == Defend::HL_DOOR;
	for (MeshInstance3D *m : D.door_mesh) {
		if (m) {
			m->set_instance_shader_parameter("rim_strength", door ? 0.55f : 0.12f);
		}
	}
}

// Section 7: X on a turret with a follower beside the kid sends it to man the turret.
int FestivalGame::defend_follower_for(int turret_id) {
	Defend &D = *defend_;
	const DefendItem *it = D.item(turret_id);
	if (!it || !it->turret() || it->wrapped || it->manned || it->crew >= 0 || !it->model.seat) {
		return -1;
	}
	const Vector3 pp = player_->get_global_position();
	int best = -1;
	float bd = SEND_NEAR;
	for (size_t i = 0; i < D.helpers.size(); ++i) {
		const DefendHelper &H = D.helpers[i];
		if (!H.node || H.role != HELPER_FOLLOW || H.mode != DefendHelper::WORK || H.crew_on >= 0) {
			continue;
		}
		const float d = flat_distance(H.node->get_global_position(), pp);
		if (d < bd) {
			bd = d;
			best = int(i);
		}
	}
	return best;
}

void FestivalGame::defend_send_to_turret(int i, int turret_id) {
	Defend &D = *defend_;
	DefendItem *it = D.item(turret_id);
	if (!it || i < 0 || i >= int(D.helpers.size())) {
		return;
	}
	// It becomes crew posted at the turret, holding the job of manning it (it keeps to it unless something there
	// needs fixing or resetting first, as any crew helper does).
	D.set_role(i, HELPER_CREW);
	DefendHelper &H = D.helpers[size_t(i)];
	H.post = it->pos;
	H.think = 0.4f;
	const int job = it->id * 4 + 2;
	if (D.crew_claim(job, H.node)) {
		H.job = job;
		H.job_kind = 2;
		H.job_priority = 1000; // (sent there by the kid: a busier turret elsewhere does not pull it away)
		H.job_pos = it->model.seat->get_global_position();
	}
	call_audio("play_purchase");
	popup(H.node->get_global_position() + Vector3(0, 2.4f, 0), vformat("%s: on it!", H.name), Color(0.75f, 1.0f, 0.9f), 1.1f, 1.2f);
	UtilityFunctions::print(vformat("DEFEND helper %s sent to man %s %d", H.costume, defense_def(it->kind).name, it->id));
	D.highlight = -1;
	defend_roster(true);
}

// ---------------------------------------------------------------- the hall door
// Two panelled leaves on hinges at the doorway's sides (the hall's static mesh leaves the opening dark for them):
// warm wood, a ring handle each, the shared palette and painted materials. A soft warm light inside shows as
// they swing out.
void FestivalGame::defend_make_door() {
	Defend &D = *defend_;
	const Ref<Material> toon = gen_->get_toon_material();
	const Basis hall_b(Vector3(0, 1, 0), D.layout.hall_yaw);
	const Vector3 plane = D.layout.door_pos - D.fwd * 1.4f; // the wall's face at the door (defend_map: door_pos is 1.4 m out)
	const Vector3 right = hall_b.xform(Vector3(1, 0, 0));
	const int wood = mat_cell(pal::WOOD_DARK, mat::WOOD), panel = mat_cell(pal::WOOD, mat::WOOD), gold = mat_cell(pal::FOIL_GOLD, mat::METAL);
	for (int k = 0; k < 2; ++k) {
		const float sx = k == 0 ? -1.0f : 1.0f;
		MeshBuilder m;
		m.rounded_box(Vector3(-sx * 0.59f, 1.45f, 0.05f), Vector3(0.58f, 1.45f, 0.05f), 0.02f, wood);
		for (float py : { 0.75f, 2.1f }) {
			m.box(Vector3(-sx * 0.59f, py, 0.1f), Vector3(0.38f, py < 1.0f ? 0.45f : 0.62f, 0.02f), panel);
		}
		m.blob(Vector3(-sx * 1.04f, 1.4f, 0.14f), Vector3(0.07f, 0.07f, 0.05f), gold, 0);
		m.cylinder(Vector3(-sx * 1.04f, 1.27f, 0.13f), 0.06f, 0.025f, 8, gold); // the ring hanging under its boss
		Node3D *hinge = memnew(Node3D);
		hinge->set_name(k == 0 ? "HallDoorLeft" : "HallDoorRight");
		D.root->add_child(hinge);
		hinge->set_global_transform(Transform3D(hall_b, plane + right * (sx * 1.18f)));
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_mesh(m.build());
		mi->set_material_override(toon);
		mi->set_instance_shader_parameter("rim_color", Color(1.0f, 0.75f, 0.35f));
		mi->set_instance_shader_parameter("rim_strength", 0.12f);
		hinge->add_child(mi);
		D.door_leaf[k] = hinge;
		D.door_mesh[k] = mi;
	}
	OmniLight3D *inside = memnew(OmniLight3D);
	inside->set_name("HallDoorGlow");
	inside->set_color(Color(1.0f, 0.7f, 0.4f));
	inside->set_param(Light3D::PARAM_RANGE, 4.0f);
	inside->set_param(Light3D::PARAM_ENERGY, 0.0f);
	D.root->add_child(inside);
	inside->set_global_position(plane + D.fwd * 0.5f + Vector3(0, 1.6f, 0));
	D.door_glow = inside;
}

// ---------------------------------------------------------------- the HUD
// The roster (section 11): each helper's name, role icon and carried candy. Sent when it changes.
void FestivalGame::defend_roster(bool force) {
	Defend &D = *defend_;
	if (D.door_glow) {
		D.door_glow->set_param(Light3D::PARAM_ENERGY, 1.6f * D.door_open); // (warm light from inside while the door is open)
	}
	Array list;
	String sig;
	for (size_t i = 0; i < D.helpers.size(); ++i) {
		const DefendHelper &H = D.helpers[i];
		const int cap = D.carry_cap_of(int(i)); // (the Skeleton's own)
		Dictionary d;
		d["name"] = H.name;
		d["role"] = H.role;
		d["carry"] = H.carry;
		d["cap"] = cap;
		d["spooked"] = H.mode == DefendHelper::SPOOKED || H.mode == DefendHelper::LOOKING;
		list.push_back(d);
		sig += vformat("%s:%d:%d:%d:%d;", H.costume, H.role, H.carry, cap, bool(d["spooked"]) ? 1 : 0);
	}
	if (!force && sig == D.roster_sent) {
		return;
	}
	D.roster_sent = sig;
	Array a;
	a.push_back(list);
	call_ui("set_helpers", a);
}

// The hall menu's Helpers tab (hud.gd open_shop's helpers panel): the six kids, each with its state (hire, full,
// hired: every costume from the start), its price, its perk and its button; the room line's numbers.
void FestivalGame::defend_helpers_data(Array &kids, Array &previews, Dictionary &info) {
	Defend &D = *defend_;
	const bool full = int(D.helpers.size()) >= D.room();
	for (const HelperCostume &c : HELPER_COSTUME) {
		const String id = c.id;
		Dictionary k;
		k["id"] = id;
		k["name"] = String(c.name);
		String state, status, desc;
		bool enabled = false;
		if (D.hired(id)) {
			state = "hired";
			for (const DefendHelper &H : D.helpers) {
				if (H.costume == id) {
					status = vformat("Helping: %s", ROLE_NAME[H.role]);
				}
			}
			desc = "With you tonight.";
		} else {
			// (every costume from the start, at the hire price: the user's rule)
			state = full ? "full" : "hire";
			status = vformat("Hire: %d candy", D.hire_price());
			desc = full ? vformat("No room: the hall sleeps %d. Bunk Beds make room.", D.room()) : String("Runs out of the hall door to help."); // (one line under the perk's: a third would sit on the tile's edge)
			enabled = !full && D.wallet() >= D.hire_price();
		}
		k["state"] = state;
		k["status"] = status;
		k["perk"] = String(c.perk); // (phase 6: section 7's costume perk, one line on the tile)
		k["desc"] = desc;
		k["enabled"] = enabled;
		kids.push_back(k);
		Node3D *prev = gen_->asset_published(id) ? gen_->instantiate_asset(id) : nullptr;
		if (prev) {
			set_instance_param_recursive(prev, "keep_visible", 1.0f);
		}
		previews.push_back(prev);
	}
	info["hired"] = int(D.helpers.size());
	info["room"] = D.room();
	info["price"] = D.hire_price();
	info["waves"] = D.waves_total;
	info["cap"] = D.carry_cap();
}

// ---------------------------------------------------------------- the kid's own costumes (the Costumes tab)
// The user's rule (overriding section 7's unlock table): helpers are all open, and the wave-and-price gate moves
// to the costume the kid wears in this mode. Dragon and Black Cat are open from the start; the others appear once
// enough waves have been cleared in total across every night (losses too), for a one-time price, and stay in the
// Defend profile (Defend::costumes, the profile's costumes_unlocked: the key the helper unlocks used, kept).
void FestivalGame::defend_costumes_data(Array &kids, Array &previews, Dictionary &info) {
	Defend &D = *defend_;
	Ref<StandardMaterial3D> dark;
	dark.instantiate();
	dark->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	dark->set_albedo(Color(0.2f, 0.17f, 0.36f)); // (a shade lighter than the stage, so the shape reads)
	const String worn = worn_costume();
	int open = 0;
	for (const HelperCostume &c : HELPER_COSTUME) {
		const String id = c.id;
		Dictionary k;
		k["id"] = id;
		k["name"] = String(c.name);
		String state, status, desc;
		bool enabled = false;
		if (D.unlocked(id)) {
			open++;
			state = id == worn ? "worn" : "wear";
			status = id == worn ? String("Wearing") : String("Wear it");
			desc = id == worn ? String("You're wearing it tonight.") : String("Yours for good. Wear it now.");
			enabled = id != worn;
		} else if (D.waves_total >= c.waves) {
			state = "unlock";
			status = vformat("Unlock: %d candy", c.unlock);
			desc = "Yours for good, every night after.";
			enabled = D.wallet() >= c.unlock;
		} else {
			state = "locked";
			status = vformat("Clear %d more waves", c.waves - D.waves_total);
			desc = vformat("Unlocks after %d waves cleared in total, across every night.", c.waves);
		}
		k["state"] = state;
		k["status"] = status;
		k["desc"] = desc;
		k["enabled"] = enabled;
		kids.push_back(k);
		Node3D *prev = gen_->asset_published(id) ? gen_->instantiate_asset(id) : nullptr;
		if (prev) {
			set_instance_param_recursive(prev, "keep_visible", 1.0f);
			if (state == "locked") {
				silhouette(prev, dark);
			}
		}
		previews.push_back(prev);
	}
	info["costumes"] = true;
	info["unlocked"] = open;
	info["count"] = HELPER_COSTUMES;
	info["waves"] = D.waves_total;
}

void FestivalGame::defend_costume_pick(const String &id) {
	Defend &D = *defend_;
	String why;
	bool ok = true;
	if (!D.unlocked(id)) {
		ok = D.unlock(id, &why); // (the wave total and the one-time price; kept in the profile)
	}
	if (ok && worn_costume() != id) {
		ok = wear_costume(id);
		if (ok) {
			if (!D.snapshot.is_empty()) {
				D.snapshot["costume"] = id; // (the look follows the kid: a retry or a Continue keeps it)
				defend_resave_night();
			}
			if (Vfx *v = Vfx::get()) {
				v->candy_sparkles(player_->get_global_position() + Vector3(0, 0.7f, 0), Color(0.8f, 0.6f, 1.0f), 40, 3.0f, 0.8f, 0.9f);
			}
		}
	}
	if (!ok) {
		call_audio("play_denied");
		Array t;
		t.push_back(why);
		call_ui("toast", t);
	} else {
		call_audio("play_purchase");
	}
	if (D.menu && D.menu_tab == 4) {
		shop_focus_ = id;
		defend_open_menu(); // (refreshed: states, prices)
	}
}

void FestivalGame::defend_cycle_costume() {
	Defend &D = *defend_;
	if (D.manning >= 0 || D.build || D.radial) {
		return; // (on a turret's seat, in build mode or the radial: as Save the Town keeps it while driving)
	}
	const String worn = worn_costume();
	int at = 0;
	for (int k = 0; k < HELPER_COSTUMES; ++k) {
		at = worn == HELPER_COSTUME[k].id ? k : at;
	}
	for (int i = 1; i < HELPER_COSTUMES; ++i) {
		const HelperCostume &c = HELPER_COSTUME[(at + i) % HELPER_COSTUMES];
		if (D.unlocked(c.id) && gen_->asset_published(c.id)) {
			wear_costume(c.id);
			if (!D.snapshot.is_empty()) {
				D.snapshot["costume"] = String(c.id); // (as defend_costume_pick)
				defend_resave_night();
			}
			if (Vfx *v = Vfx::get()) {
				v->candy_sparkles(player_->get_global_position() + Vector3(0, 0.7f, 0), Color(0.8f, 0.6f, 1.0f), 40, 3.0f, 0.8f, 0.9f);
			}
			call_audio("play_teleport");
			Array co;
			co.push_back(String(c.name));
			co.push_back(1);
			call_ui("callout", co);
			return;
		}
	}
	call_audio("play_denied");
	Array t;
	t.push_back(String("Unlock more costumes on the Town Hall's Costumes tab."));
	call_ui("toast", t);
}

// The hall menu, on its Helpers tab.
void FestivalGame::defend_open_helpers(const String &focus) {
	Defend &D = *defend_;
	D.menu_tab = 1;
	shop_focus_ = focus;
	defend_open_menu();
}

void FestivalGame::on_helper_pick(String id) {
	if (!defend_) {
		return;
	}
	Defend &D = *defend_;
	if (D.menu_tab == 4) {
		defend_costume_pick(id); // (the Costumes tab shares the panel and its signal)
		return;
	}
	String why;
	const bool ok = D.hire(id, &why);
	if (!ok) {
		call_audio("play_denied");
		Array t;
		t.push_back(why);
		call_ui("toast", t);
	} else {
		call_audio("play_purchase");
	}
	if (D.menu && D.menu_tab == 1) {
		defend_open_helpers(id); // (refreshed: prices, room, states)
	}
}

// A hold on a helper: the build loop's radial (festival_defend_build.cpp, defend_field_step) with the three jobs.
void FestivalGame::defend_open_radial(int helper) {
	Defend &D = *defend_;
	if (helper < 0 || helper >= int(D.helpers.size()) || !D.helpers[size_t(helper)].node) {
		return;
	}
	defend_radial_open(-1, true, helper);
}

} // namespace tot
