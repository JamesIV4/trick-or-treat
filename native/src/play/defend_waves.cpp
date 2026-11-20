#include "play/defend_waves.h"

#include <algorithm>
#include <cmath>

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
		{ 1, MonsterType::PumpkinHopper },
		{ 2, MonsterType::Gremlin },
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

int defend_clear_bonus(int wave) {
	return 20 + 4 * wave;
}

int defend_early_bonus(int wave, float seconds_skipped) {
	return int(std::floor(std::max(0.0f, seconds_skipped) * (1.0f + float(wave) / 10.0f)));
}

DefendWavePlan defend_plan_wave(int wave, int spawn_points, uint64_t seed) {
	DefendWavePlan p;
	p.wave = wave;
	p.budget = int(std::floor(defend_wave_budget(wave))); // (section 4's table: wave 2 is 14, wave 4 is 30)
	const DefendWaveRow row = defend_wave_row(wave);
	Rng rng(sub_seed(seed, 0xDEF3D, uint64_t(wave)), 41);
	// The spawn points in use: a fresh few each wave.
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
	// Normal tier only for now: every monster costs 1 from the budget. Each group is one kind (a pack reads
	// clearly), the newest kind twice as likely.
	const std::vector<MonsterType> types = defend_wave_types(wave);
	std::vector<float> weight(types.size(), 1.0f);
	if (!weight.empty() && types.size() > 1) {
		weight.back() = 2.0f;
	}
	int left = p.budget;
	float at = 0.0f;
	while (left > 0) {
		DefendGroup g;
		const int size = std::min(left, rng.irange(row.size_lo, row.size_hi));
		const MonsterType type = types.empty() ? MonsterType::PumpkinHopper : types[rng.weighted(weight)];
		g.members.assign(size, type);
		g.spawn = p.active[rng.irange(0, int(p.active.size()) - 1)];
		g.at = at;
		at += row.gap;
		left -= size;
		p.monsters += size;
		p.groups.push_back(g);
	}
	return p;
}

} // namespace tot
