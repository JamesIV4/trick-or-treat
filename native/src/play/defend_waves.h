#pragma once
// Defend Town Hall (game mode 2): the wave director's numbers (docs/design/defend-town-hall.md, section 4).
// Pure logic, no nodes: festival_defend.cpp asks for a wave's plan and spawns what it lists.
//
// Waves 1 to 15 and Endless: the group-size / gap / spawn-point table, the threat budget, the unlock order by
// wave, size tiers bought from the budget (section 3's costs: Normal 1, Big 5, Huge 15; the "Largest tier"
// column; bigger tiers instead of bodies whenever the wave would put more than the alive cap on the field),
// the bosses on waves 5, 10 and 15 (the boss plus escorts worth half the budget), the rush on wave 12, double
// groups on wave 14, and Endless after 15 (the budget keeps growing, a boss every fifth wave at 1.6 x the HP
// each cycle of three, a rush and a double wave in every five). The clear and early-start bonuses.

#include <cstdint>
#include <string>
#include <vector>

#include "play/monster_art.h"
#include "play/monster_tiers.h"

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
// The largest tier the wave may buy (section 4's table): Normal to wave 3, Big from 4, Huge from 8.
MonsterTier defend_wave_max_tier(int wave);
// Wave 12 (and every fifth wave from 17): groups come twice as fast for the first 30 s.
bool defend_wave_rush(int wave);
// Wave 14 (and every fifth wave from 19): two groups at once, down two lanes.
bool defend_wave_double(int wave);
// Paid into the wallet when a wave is cleared: 20 + 4 x wave.
int defend_clear_bonus(int wave);
// Starting the wave early from the flag: 1 candy per second skipped x (1 + wave / 10).
int defend_early_bonus(int wave, float seconds_skipped);
constexpr float DEFEND_SETUP_TIME = 60.0f; // seconds of setup before waves 2 and up (wave 1 waits for the flag)
constexpr float DEFEND_CLEAR_TIME = 5.0f;
constexpr int DEFEND_MAX_ALIVE = 40;
// The director plans a wave to put at most this many on the field at once (a little under the hard cap, which
// the spawner also enforces by holding groups back), counting each monster alive for DEFEND_PLAN_LIFETIME s.
constexpr int DEFEND_PLAN_ALIVE = 36;
constexpr float DEFEND_PLAN_LIFETIME = 35.0f;
constexpr float DEFEND_BOSS_AT = 8.0f; // seconds into a boss wave the boss arrives (its escorts lead)
constexpr float DEFEND_HALL_HP = 300.0f;
constexpr float DEFEND_FREE_REPAIR = 0.10f; // of max HP after every cleared wave
constexpr float DEFEND_LOOT_TTL = 40.0f; // loose candy lies this long in this mode
constexpr int DEFEND_NORMAL_DROP = 3; // candy from a Normal monster (tier_stats has every tier's)
constexpr float DEFEND_NORMAL_HALL_DAMAGE = 2.0f;
constexpr int DEFEND_START_CANDY = 120;

struct DefendGroup {
	std::vector<MonsterType> members;
	std::vector<MonsterTier> tiers; // parallel to members; empty (or short): Normal
	int spawn = 0; // index into the arena's spawn points
	float at = 0.0f; // seconds into the wave
	DefendBoss boss = DefendBoss::None; // a boss group: members[0] is the boss, walking avenue `avenue`
	int avenue = -1;
	MonsterTier tier(size_t k) const { return k < tiers.size() ? tiers[k] : MonsterTier::Normal; }
};

struct DefendWavePlan {
	int wave = 1;
	int budget = 0, monsters = 0; // budget spent; monsters = bodies (a boss counts one)
	std::vector<int> active; // the spawn points in use this wave
	std::vector<DefendGroup> groups; // in spawn order
	DefendBoss boss = DefendBoss::None;
	int boss_avenue = -1;
	float boss_hp = 0.0f;
	bool rush = false, double_groups = false;
	int by_tier[4] = {}; // bodies per tier
	int peak = 0; // the most alive at once the plan expects (DEFEND_PLAN_LIFETIME each)
	int upgrades = 0; // bigger tiers bought to stay under DEFEND_PLAN_ALIVE
};
// The wave's groups, drawn from `seed` (the same night and wave give the same plan). `spawn_points`: how
// many the arena has; `avenues`: how many boss avenues (a boss wave picks one); `budget_scale`: the
// difficulty's budget multiplier (section 12: Cozy 0.75, Spooky 1, Nightmare 1.3).
DefendWavePlan defend_plan_wave(int wave, int spawn_points, uint64_t seed, int avenues = 3, float budget_scale = 1.0f);

// ---- Section 12: the night, its difficulty and its stars.
constexpr int DEFEND_NIGHT_WAVES = 15; // a Night; clearing wave 15 wins it (then Endless, if wanted)
constexpr int DEFEND_DIFFICULTIES = 3; // 0 Cozy, 1 Spooky (as written), 2 Nightmare (after a first win)
constexpr int DEFEND_SPOOKY = 1;
const char *defend_difficulty_name(int difficulty); // "Cozy", "Spooky", "Nightmare"
float defend_difficulty_hall(int difficulty); // the hall's hit points x this (Cozy 2)
float defend_difficulty_budget(int difficulty); // every wave's threat budget x this (Cozy 0.75, Nightmare 1.3)
// Stars for a night: 1 for reaching wave 5, 2 for clearing wave 15, 3 for clearing it with the hall never below
// half. Using "Try this wave again" caps the night at 2.
int defend_stars(int reached_wave, bool won, float lowest_hall_fraction, bool retried);
// The next-wave line (section 4, "Preview"): "Hoppers, Bats, 1 Big Mummy", a boss first ("King Pumpkin!").
std::string defend_wave_summary(const DefendWavePlan &plan);

} // namespace tot
