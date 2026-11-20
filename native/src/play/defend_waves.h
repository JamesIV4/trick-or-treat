#pragma once
// Defend Town Hall (game mode 2): the wave director's numbers (docs/design/defend-town-hall.md, section 4).
// Pure logic, no nodes: festival_defend.cpp asks for a wave's plan and spawns what it lists.
//
// Phase 1 scope: Normal-tier monsters only (budget cost 1 each), the group-size / gap / spawn-point table,
// the threat budget, the unlock order by wave, the clear and early-start bonuses. Bosses, size tiers, the
// rush wave and double groups come with phase 5.

#include <cstdint>
#include <vector>

#include "play/monster_art.h"

namespace tot {

// One row of the group table (section 4, "Groups").
struct DefendWaveRow {
	int size_lo = 1, size_hi = 4; // monsters per group
	float gap = 8.0f; // seconds between groups
	int spawns = 3; // spawn points in use
};
DefendWaveRow defend_wave_row(int wave);
// The threat budget: 8 + 6(w - 1) + 0.5(w - 1)^2.
float defend_wave_budget(int wave);
// Monster types unlocked by this wave (the "New this wave" column; boss waves add no type).
std::vector<MonsterType> defend_wave_types(int wave);
// Paid into the wallet when a wave is cleared: 20 + 4 x wave.
int defend_clear_bonus(int wave);
// Starting the wave early from the flag: 1 candy per second skipped x (1 + wave / 10).
int defend_early_bonus(int wave, float seconds_skipped);
constexpr float DEFEND_SETUP_TIME = 60.0f; // seconds of setup before waves 2 and up (wave 1 waits for the flag)
constexpr float DEFEND_CLEAR_TIME = 5.0f;
constexpr int DEFEND_MAX_ALIVE = 40;
constexpr float DEFEND_HALL_HP = 300.0f;
constexpr float DEFEND_FREE_REPAIR = 0.10f; // of max HP after every cleared wave
constexpr float DEFEND_LOOT_TTL = 40.0f; // loose candy lies this long in this mode
constexpr int DEFEND_NORMAL_DROP = 3; // candy from a Normal monster
constexpr float DEFEND_NORMAL_HALL_DAMAGE = 2.0f;
constexpr int DEFEND_START_CANDY = 120;

struct DefendGroup {
	std::vector<MonsterType> members;
	int spawn = 0; // index into the arena's spawn points
	float at = 0.0f; // seconds into the wave
};

struct DefendWavePlan {
	int wave = 1;
	int budget = 0, monsters = 0;
	std::vector<int> active; // the spawn points in use this wave
	std::vector<DefendGroup> groups; // in spawn order
};
// The wave's groups, drawn from `seed` (the same night and wave give the same plan). `spawn_points`: how
// many the arena has.
DefendWavePlan defend_plan_wave(int wave, int spawn_points, uint64_t seed);

} // namespace tot
