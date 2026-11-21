#include "play/defend_waves.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "core/rng.h"

namespace tot {

DefendWaveRow defend_wave_row(int wave) {
	if (wave <= 3) {
		return { 1, 4, 8.0f, 3 };
	}
	if (wave <= 6) {
		return { 2, 5, 7.0f, 5 };
	}
	if (wave <= 9) {
		return { 2, 6, 6.0f, 7 };
	}
	if (wave <= 12) {
		return { 3, 7, 5.0f, 9 };
	}
	return { 3, 8, 4.0f, 12 };
}

float defend_wave_budget(int wave) {
	const float k = float(std::max(wave, 1) - 1);
	return 8.0f + 6.0f * k + 0.5f * k * k;
}

std::vector<MonsterType> defend_wave_types(int wave) {
	struct Unlock {
		int wave;
		MonsterType type;
	};
	static const Unlock order[] = {
		// (section 14, item 19: Gremlins first, Hoppers second; the user found the pumpkins the harder of the two)
		{ 1, MonsterType::Gremlin },
		{ 2, MonsterType::PumpkinHopper },
		{ 3, MonsterType::Bat },
		{ 4, MonsterType::Skeleton }, // Rattlebones
		{ 6, MonsterType::Spider },
		{ 6, MonsterType::Mummy },
		{ 7, MonsterType::Ghost },
		{ 8, MonsterType::Slime },
		{ 9, MonsterType::Scarecrow },
		{ 11, MonsterType::Toadstool },
	};
	std::vector<MonsterType> out;
	for (const Unlock &u : order) {
		if (u.wave <= wave) {
			out.push_back(u.type);
		}
	}
	return out;
}

MonsterTier defend_wave_max_tier(int wave) {
	return wave >= 8 ? MonsterTier::Huge : wave >= 4 ? MonsterTier::Big : MonsterTier::Normal;
}

bool defend_wave_rush(int wave) {
	return wave == 12 || (wave > 15 && wave % 5 == 2);
}

bool defend_wave_double(int wave) {
	return wave == 14 || (wave > 15 && wave % 5 == 4);
}

int defend_clear_bonus(int wave) {
	return 20 + 4 * wave;
}

int defend_early_bonus(int wave, float seconds_skipped) {
	return int(std::floor(std::max(0.0f, seconds_skipped) * (1.0f + float(wave) / 10.0f)));
}

namespace {
// The groups for a set of tier counts, and when each comes: Normal packs of one kind (lo..hi), each Big or Huge
// on its own, spread through the wave rather than first. Drawn from a fresh rng each time it is asked, so a
// recount (more big tiers) changes the plan only where it has to.
struct Counts {
	int normal = 0, big = 0, huge = 0;
};

void schedule_groups(DefendWavePlan &p, const std::vector<DefendGroup> &packs, const std::vector<DefendGroup> &bigs, const DefendWaveRow &row, Rng &rng);

void build_groups(DefendWavePlan &p, const Counts &c, const std::vector<MonsterType> &types, const std::vector<float> &weight, const DefendWaveRow &row, uint64_t seed) {
	Rng rng(seed, 43);
	p.groups.clear();
	std::vector<DefendGroup> packs, bigs;
	int left = c.normal;
	while (left > 0) {
		DefendGroup g;
		const int size = std::min(left, rng.irange(row.size_lo, row.size_hi));
		g.members.assign(size, types.empty() ? MonsterType::PumpkinHopper : types[rng.weighted(weight)]);
		left -= size;
		packs.push_back(g);
	}
	for (int k = 0; k < c.huge + c.big; ++k) {
		DefendGroup g;
		// (a big tier of the older kinds as often as the newest: the newest is already twice as common in packs)
		g.members.push_back(types.empty() ? MonsterType::PumpkinHopper : types[rng.irange(0, int(types.size()) - 1)]);
		g.tiers.push_back(k < c.huge ? MonsterTier::Huge : MonsterTier::Big);
		bigs.push_back(g);
	}
	rng.shuffle(bigs);
	schedule_groups(p, packs, bigs, row, rng);
}

// Interleave the packs and the big ones, then say when each comes and from where (build_groups and a custom wave's).
void schedule_groups(DefendWavePlan &p, const std::vector<DefendGroup> &packs, const std::vector<DefendGroup> &bigs, const DefendWaveRow &row, Rng &rng) {
	// Interleave: a big one after every few packs, never the first group.
	std::vector<DefendGroup> order;
	const size_t every = bigs.empty() ? 0 : std::max<size_t>(1, packs.size() / (bigs.size() + 1));
	size_t bi = 0;
	for (size_t i = 0; i < packs.size(); ++i) {
		order.push_back(packs[i]);
		if (every && (i + 1) % every == 0 && bi < bigs.size()) {
			order.push_back(bigs[bi++]);
		}
	}
	while (bi < bigs.size()) {
		order.push_back(bigs[bi++]);
	}
	// When each group comes: one per gap (rush: twice as fast for the first 30 s), or two at once down two lanes.
	float at = 0.0f;
	for (size_t i = 0; i < order.size(); ++i) {
		DefendGroup &g = order[i];
		g.spawn = p.active[rng.irange(0, int(p.active.size()) - 1)];
		if (p.double_groups && i % 2 == 1) {
			g.at = order[i - 1].at; // the pair's second group, down another lane
			if (p.active.size() > 1 && g.spawn == order[i - 1].spawn) {
				const auto it = std::find(p.active.begin(), p.active.end(), g.spawn);
				g.spawn = p.active[(size_t(it - p.active.begin()) + 1) % p.active.size()];
			}
		} else {
			g.at = at;
			at += p.rush && at < 30.0f ? row.gap * 0.5f : row.gap;
		}
		p.groups.push_back(g);
	}
}

// The most monsters alive at once, if each lives DEFEND_PLAN_LIFETIME seconds from its group's arrival.
int peak_alive(const DefendWavePlan &p) {
	int peak = 0;
	for (const DefendGroup &a : p.groups) {
		int n = 0;
		for (const DefendGroup &b : p.groups) {
			n += b.at <= a.at && b.at > a.at - DEFEND_PLAN_LIFETIME ? int(b.members.size()) : 0;
		}
		peak = std::max(peak, n);
	}
	return peak;
}
} // namespace

const char *defend_difficulty_name(int difficulty) {
	static const char *NAMES[DEFEND_DIFFICULTIES] = { "Cozy", "Spooky", "Nightmare" };
	return NAMES[std::clamp(difficulty, 0, DEFEND_DIFFICULTIES - 1)];
}

float defend_difficulty_hall(int difficulty) {
	return difficulty == 0 ? 2.0f : 1.0f;
}

float defend_difficulty_budget(int difficulty) {
	return difficulty == 0 ? 0.75f : difficulty >= 2 ? 1.3f : 1.0f;
}

int defend_stars(int reached_wave, bool won, float lowest_hall_fraction, bool retried) {
	int stars = 0;
	if (reached_wave >= 5) {
		stars = 1;
	}
	if (won) {
		stars = lowest_hall_fraction >= 0.5f ? 3 : 2;
	}
	return retried ? std::min(stars, 2) : stars;
}

namespace {
// The spawn points in use (a fresh few each wave), the rush and the double groups: every plan's start.
void plan_head(DefendWavePlan &p, int wave, int spawn_points, const DefendWaveRow &row, Rng &rng) {
	p.wave = wave;
	std::vector<int> all;
	for (int i = 0; i < spawn_points; ++i) {
		all.push_back(i);
	}
	rng.shuffle(all);
	const int use = std::max(1, std::min(row.spawns, spawn_points));
	p.active.assign(all.begin(), all.begin() + std::min(use, int(all.size())));
	if (p.active.empty()) {
		p.active.push_back(0);
	}
	p.rush = defend_wave_rush(wave);
	p.double_groups = defend_wave_double(wave);
}

// The boss's group (DEFEND_BOSS_AT into the wave, its escorts leading), then the plan's counts: every plan's end.
void plan_tail(DefendWavePlan &p) {
	if (p.boss != DefendBoss::None) {
		DefendGroup g;
		g.members.push_back(boss_stats(p.boss).type);
		g.tiers.push_back(MonsterTier::Boss);
		g.boss = p.boss;
		g.avenue = p.boss_avenue;
		g.at = DEFEND_BOSS_AT;
		auto it = std::find_if(p.groups.begin(), p.groups.end(), [](const DefendGroup &x) { return x.at > DEFEND_BOSS_AT; });
		p.groups.insert(it, g);
	}
	p.budget = 0;
	p.monsters = 0;
	for (int &n : p.by_tier) {
		n = 0;
	}
	for (const DefendGroup &g : p.groups) {
		for (size_t k = 0; k < g.members.size(); ++k) {
			const MonsterTier t = g.tier(k);
			p.by_tier[int(t)]++;
			p.budget += t == MonsterTier::Boss ? 0 : tier_stats(t).cost;
			p.monsters++;
		}
	}
}
} // namespace

DefendWavePlan defend_plan_wave(int wave, int spawn_points, uint64_t seed, int avenues, float budget_scale) {
	DefendWavePlan p;
	// (section 4's table: wave 2 is 14, wave 4 is 30; the difficulty scales it)
	const int budget = std::max(1, int(std::floor(defend_wave_budget(wave) * budget_scale)));
	const DefendWaveRow row = defend_wave_row(wave);
	Rng rng(sub_seed(seed, 0xDEF3D, uint64_t(wave)), 41);
	plan_head(p, wave, spawn_points, row, rng);
	// A boss wave: the boss, and escorts worth half the budget.
	p.boss = defend_wave_boss(wave);
	int spend = budget;
	if (p.boss != DefendBoss::None) {
		p.boss_avenue = rng.irange(0, std::max(1, avenues) - 1);
		p.boss_hp = defend_boss_hp(p.boss, wave);
		spend = budget / 2;
	}
	// Each pack is one kind (it reads clearly), the newest kind twice as likely.
	const std::vector<MonsterType> types = defend_wave_types(wave);
	std::vector<float> weight(types.size(), 1.0f);
	if (!weight.empty() && types.size() > 1) {
		weight.back() = 2.0f;
	}
	// Tiers: the table's first Big (wave 4) and first Huge (wave 8) come one at a time; after that a growing share
	// of the budget goes on them.
	const MonsterTier top = defend_wave_max_tier(wave);
	const int big_cost = tier_stats(MonsterTier::Big).cost, huge_cost = tier_stats(MonsterTier::Huge).cost;
	Counts c;
	if (top >= MonsterTier::Big) {
		c.big = wave == 4 ? 1 : int(std::floor(float(spend) * std::min(0.3f, 0.12f + 0.02f * float(wave - 5)) / float(big_cost)));
	}
	if (top >= MonsterTier::Huge) {
		c.huge = wave == 8 ? 1 : int(std::floor(float(spend) * std::min(0.3f, 0.18f + 0.02f * float(wave - 9)) / float(huge_cost)));
	}
	while (c.big * big_cost + c.huge * huge_cost > spend && (c.big > 0 || c.huge > 0)) {
		if (c.big > 0) {
			c.big--;
		} else {
			c.huge--;
		}
	}
	c.normal = spend - c.big * big_cost - c.huge * huge_cost;
	const uint64_t gseed = sub_seed(seed, 0x6A0E5, uint64_t(wave));
	const int room = DEFEND_PLAN_ALIVE - (p.boss != DefendBoss::None ? 1 : 0);
	for (int guard = 0; guard < 200; ++guard) {
		build_groups(p, c, types, weight, row, gseed);
		p.peak = peak_alive(p);
		if (p.peak <= room) {
			break;
		}
		// Too many bodies at once: buy bigger tiers instead (section 4). Packs become Bigs, and Bigs become Huges
		// whenever there are three Bigs for every Huge (the wave keeps a mix rather than turning all Huge).
		if (top >= MonsterTier::Huge && c.big >= 3 && c.big >= 3 * (c.huge + 1)) {
			c.big -= 3;
			c.huge++;
		} else if (top >= MonsterTier::Big && c.normal >= big_cost) {
			c.normal -= big_cost;
			c.big++;
		} else if (top >= MonsterTier::Huge && c.big >= 3) {
			c.big -= 3;
			c.huge++;
		} else {
			break; // (nothing bigger to buy: the spawner holds groups back at the cap)
		}
		p.upgrades++;
	}
	plan_tail(p);
	if (p.boss != DefendBoss::None) {
		p.budget = budget; // (the boss is the other half)
	}
	return p;
}

DefendWavePlan defend_plan_custom(const DefendWaveCustom &c, int wave, int spawn_points, uint64_t seed, int avenues, float budget_scale) {
	DefendWavePlan p;
	p.custom = true;
	const DefendWaveRow row = defend_wave_row(wave);
	Rng rng(sub_seed(seed, 0xDEF3D, uint64_t(wave)), 41);
	plan_head(p, wave, spawn_points, row, rng);
	p.boss = c.boss;
	if (p.boss != DefendBoss::None) {
		p.boss_avenue = rng.irange(0, std::max(1, avenues) - 1);
		p.boss_hp = defend_boss_hp(p.boss, wave);
	}
	// Each Normal entry in packs of its kind (the row's sizes), each Big or Huge on its own; the packs shuffled so the
	// kinds take turns, then timed and placed as a generated wave's are. The counts are for Spooky: the difficulty's
	// budget scale goes on each (rounded, never below one for an entry that asks for any).
	Rng grng(sub_seed(seed, 0x6A0E5, uint64_t(wave)), 43);
	std::vector<DefendGroup> packs, bigs;
	for (const DefendWaveEntry &e : c.entries) {
		if (e.count <= 0 || e.tier == MonsterTier::Boss) {
			continue;
		}
		int left = std::max(1, int(std::lround(float(e.count) * budget_scale)));
		while (left > 0) {
			DefendGroup g;
			const int size = e.tier == MonsterTier::Normal ? std::min(left, grng.irange(row.size_lo, row.size_hi)) : 1;
			g.members.assign(size, e.type);
			if (e.tier != MonsterTier::Normal) {
				g.tiers.push_back(e.tier);
			}
			left -= size;
			(e.tier == MonsterTier::Normal ? packs : bigs).push_back(g);
		}
	}
	grng.shuffle(packs);
	grng.shuffle(bigs);
	if (packs.empty() && !bigs.empty()) {
		packs.push_back(bigs.back()); // (a wave of big ones only: one of them leads)
		bigs.pop_back();
	}
	for (DefendGroup &g : packs) {
		g.exact = true;
	}
	for (DefendGroup &g : bigs) {
		g.exact = true;
	}
	schedule_groups(p, packs, bigs, row, grng);
	p.peak = peak_alive(p);
	plan_tail(p);
	return p;
}

std::vector<DefendWaveEntry> defend_plan_entries(const DefendWavePlan &plan) {
	// (in the order each kind and tier first comes)
	std::vector<DefendWaveEntry> out;
	for (const DefendGroup &g : plan.groups) {
		if (g.boss != DefendBoss::None) {
			continue;
		}
		for (size_t k = 0; k < g.members.size(); ++k) {
			const MonsterTier t = g.tier(k);
			auto it = std::find_if(out.begin(), out.end(), [&](const DefendWaveEntry &e) { return e.type == g.members[k] && e.tier == t; });
			if (it == out.end()) {
				out.push_back({ g.members[k], t, 1 });
			} else {
				it->count++;
			}
		}
	}
	return out;
}

std::string defend_wave_summary(const DefendWavePlan &plan) {
	// Normal kinds in the order they first come, then the big ones counted: "Hoppers, Bats, 1 Big Mummy".
	std::vector<MonsterType> kinds;
	std::map<std::pair<int, int>, int> big; // (tier, type) -> count
	for (const DefendGroup &g : plan.groups) {
		if (g.boss != DefendBoss::None) {
			continue;
		}
		for (size_t k = 0; k < g.members.size(); ++k) {
			const MonsterTier t = g.tier(k);
			if (t == MonsterTier::Normal) {
				if (std::find(kinds.begin(), kinds.end(), g.members[k]) == kinds.end()) {
					kinds.push_back(g.members[k]);
				}
			} else {
				big[{ int(t), int(g.members[k]) }]++;
			}
		}
	}
	std::string out;
	const auto add = [&](const std::string &s) {
		out += out.empty() ? s : ", " + s;
	};
	for (MonsterType t : kinds) {
		add(monster_short_name(t, true));
	}
	for (int tier = int(MonsterTier::Huge); tier >= int(MonsterTier::Big); --tier) {
		for (const auto &kv : big) {
			if (kv.first.first == tier) {
				add(std::to_string(kv.second) + " " + tier_stats(MonsterTier(tier)).name + " " + monster_short_name(MonsterType(kv.first.second), kv.second > 1));
			}
		}
	}
	if (plan.boss != DefendBoss::None) {
		// "King Pumpkin, with Hoppers, Bats"
		out = std::string(boss_stats(plan.boss).name) + (out.empty() ? "" : ", with " + out);
	}
	return out;
}

} // namespace tot
