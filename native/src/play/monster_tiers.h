#pragma once
// Defend Town Hall (game mode 2): size tiers, bosses and siege roles as plain data
// (docs/design/defend-town-hall.md, section 3). No nodes: the wave director (defend_waves.cpp), the monsters
// (monsters.cpp) and the mode (festival_defend*.cpp) all read the same tables.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "play/monster_art.h"

namespace tot {

enum class MonsterTier : uint8_t { Normal, Big, Huge, Boss };

// Section 3, "Size tiers". The scale goes on a node between the body and the visual (never the physics
// body); the capsule, the reach and the attack ranges are multiplied at init.
struct MonsterTierStats {
	float scale; // of the visual and the capsule
	float hp_mult; // x the type's base HP (Boss: its own table)
	float speed_mult; // x the type's speed (Boss: its own table)
	float hall_damage; // per landed hit on the hall
	int drop; // candy when popped (Boss: its own table)
	int cost; // wave budget (Boss: a wave of its own)
	// The flinch rule (implemented in the hurt path by the defenses merge, section 3): a hit flinches the
	// monster only if it does at least flinch_min_damage (or comes from the player, for Big), and at most once
	// per flinch_interval seconds. Huge and Boss never flinch (both are huge numbers).
	float flinch_min_damage;
	float flinch_interval;
	bool player_always_flinches; // Big: the player's own hits flinch it whatever their damage
	float slow_resist; // 0: slows work in full; 0.5: at half strength (Boss)
	const char *name; // "" for Normal; as the preview line says it ("Big", "Huge", "Boss")
};

inline const MonsterTierStats &tier_stats(MonsterTier t) {
	static const MonsterTierStats table[] = {
		{ 1.0f, 1.0f, 1.0f, 2.0f, 3, 1, 0.0f, 1.0f, false, 0.0f, "" },
		{ 1.6f, 6.0f, 0.75f, 6.0f, 14, 5, 3.0f, 2.0f, true, 0.0f, "Big" },
		{ 2.4f, 20.0f, 0.55f, 15.0f, 40, 15, 1e9f, 1e9f, false, 0.0f, "Huge" },
		{ 4.5f, 1.0f, 1.0f, 50.0f, 150, 0, 1e9f, 1e9f, false, 0.5f, "Boss" },
	};
	return table[std::min(int(t), 3)];
}

// HP grows 6% a wave after the first. Rounded down to whole fireballs (one base fireball does 1), never below
// the wave-1 value: a 1 HP Gremlin stays a one-shot until the growth reaches x2 (wave 13), instead of
// needing two shots from wave 2 for the sake of 0.06 HP.
inline float defend_hp_growth(int wave) {
	return std::pow(1.06f, float(std::max(wave, 1) - 1));
}
inline float defend_tier_hp(float base_hp, MonsterTier tier, int wave) {
	const float start = base_hp * tier_stats(tier).hp_mult;
	return std::max(start, std::floor(start * defend_hp_growth(wave) + 1e-3f));
}

// Section 3, "Bosses": waves 5, 10, 15, then every fifth wave in Endless, 1.6 x the HP per cycle of three.
enum class DefendBoss : uint8_t { None, KingPumpkin, WrappedOne, Broodmother };
struct DefendBossStats {
	MonsterType type; // the monster it is based on (its model, animator and attack)
	float hp;
	float speed; // m/s (section 3: 0.6 to 1.1)
	int drop; // candy (section 3: 150 to 400)
	const char *name;
};
inline const DefendBossStats &boss_stats(DefendBoss b) {
	static const DefendBossStats table[] = {
		{ MonsterType::PumpkinHopper, 0.0f, 0.0f, 0, "" },
		{ MonsterType::PumpkinHopper, 300.0f, 1.1f, 150, "King Pumpkin" },
		{ MonsterType::Mummy, 800.0f, 0.6f, 250, "The Wrapped One" },
		{ MonsterType::Spider, 1500.0f, 0.8f, 400, "The Broodmother" },
	};
	return table[std::min(int(b), 3)];
}
// The boss on this wave (None off the boss waves).
inline DefendBoss defend_wave_boss(int wave) {
	if (wave < 5 || wave % 5 != 0) {
		return DefendBoss::None;
	}
	return DefendBoss(1 + (wave / 5 - 1) % 3);
}
// The user found the bosses too tough (section 14, item 17, 2026-11-21): every boss has this much of the table's HP
// (King Pumpkin 150, The Wrapped One 400, The Broodmother 750). The dev menu's Boss health multiplies on top.
constexpr float DEFEND_BOSS_HP_SCALE = 0.5f;
// Endless: each cycle of three bosses comes back with 1.6 x the HP (wave 20 is King Pumpkin at 240).
inline float defend_boss_hp(DefendBoss b, int wave) {
	const int cycle = std::max(0, (wave / 5 - 1) / 3);
	return boss_stats(b).hp * DEFEND_BOSS_HP_SCALE * std::pow(1.6f, float(cycle));
}
// Boss abilities (section 3).
constexpr float BOSS_SHOCKWAVE_RADIUS = 6.0f; // King Pumpkin: each landing springs every trap this close
constexpr float BOSS_WRAP_RADIUS = 8.0f, BOSS_WRAP_EVERY = 12.0f, BOSS_WRAP_SECS = 12.0f; // The Wrapped One
constexpr float BOSS_BROOD_EVERY = 10.0f; // The Broodmother: a pack of small spiders
constexpr int BOSS_BROOD_PACK = 3;

// Section 3, "Roles". Behaviours that need no defenses are built in monsters.cpp; the ones that act on
// defenses are flags read through the MonsterSiege hooks (monsters.h), filled in by the defenses merge.
enum class MonsterRole : uint8_t { Grunt, Flyer, Sniper, Infiltrator, Runner, Tank, Gummer, Breaker, Leaper, Healer };
struct MonsterRoleInfo {
	MonsterRole role;
	bool hops_barricades; // Hopper: hops over barricades (the flow field may treat them as open for it)
	bool ignores_traps; // Bat, Ghost: traps never trigger on it
	bool ignores_barricades; // Bat (flies over), Ghost (drifts through): barricades cost it nothing, it never attacks one
	bool ignores_hedges; // Ghost: drifts through hedges (the crescent map's hedge ring)
	bool targets_turrets; // Rattlebones (snipes the operator), Mummy (wraps), Slime (gums): see MonsterSiege::find_turret
	float turret_range; // how far it looks for a turret to go after
	float barricade_mult; // Scarecrow: x3 damage to barricades
	bool can_leap; // Spider: pounces over one trap tile or barricade (MonsterSiege::leap_over); never while slowed
	bool splits; // Slime: a Big (or Huge) one splits in two of the tier below when popped
	float heal_radius; // Toadstool: its spore puff heals monsters this close (0: none)
	bool slips_turrets; // Gremlin: fast and small; turrets may lead it less well (for the merge)
	float engage; // how close the kid must come before it turns to fight (m; the siege's 5 m by default)
};
inline const MonsterRoleInfo &role_info(MonsterType t) {
	using R = MonsterRole;
	static const MonsterRoleInfo table[] = {
		// role          hop    traps  barr   hedge  turret range  barr x leap   split  heal  slip   engage
		{ R::Grunt, true, false, false, false, false, 0.0f, 1.0f, false, false, 0.0f, false, 5.0f }, // pumpkin hopper
		{ R::Flyer, false, true, true, false, false, 0.0f, 1.0f, false, false, 0.0f, false, 5.0f }, // bat
		{ R::Sniper, false, false, false, false, true, 14.0f, 1.0f, false, false, 0.0f, false, 5.0f }, // rattlebones
		{ R::Infiltrator, false, true, true, true, false, 0.0f, 1.0f, false, false, 0.0f, false, 5.0f }, // ghost
		{ R::Runner, false, false, false, false, false, 0.0f, 1.0f, false, false, 0.0f, true, 2.5f }, // gremlin
		{ R::Tank, false, false, false, false, true, 6.0f, 1.0f, false, false, 0.0f, false, 5.0f }, // mummy
		{ R::Gummer, false, false, false, false, true, 10.0f, 1.0f, false, true, 0.0f, false, 5.0f }, // slime
		{ R::Breaker, false, false, false, false, false, 0.0f, 3.0f, false, false, 0.0f, false, 5.0f }, // scarecrow
		{ R::Leaper, false, false, false, false, false, 0.0f, 1.0f, true, false, 0.0f, false, 5.0f }, // spider
		{ R::Healer, false, false, false, false, false, 0.0f, 1.0f, false, false, 4.0f, false, 5.0f }, // toadstool
	};
	return table[int(t) % int(MonsterType::Count)];
}
constexpr float HEAL_FRACTION = 0.25f; // a spore puff heals this much of each monster's max HP (bosses: a fifth of it)

// Names for the next-wave line ("Next: Hoppers, Bats, 1 Big Mummy").
inline const char *monster_short_name(MonsterType t, bool plural) {
	static const char *one[] = { "Hopper", "Bat", "Rattlebones", "Ghost", "Gremlin", "Mummy", "Slime", "Scarecrow", "Spider", "Toadstool" };
	static const char *many[] = { "Hoppers", "Bats", "Rattlebones", "Ghosts", "Gremlins", "Mummies", "Slimes", "Scarecrows", "Spiders", "Toadstools" };
	const int i = int(t) % int(MonsterType::Count);
	return plural ? many[i] : one[i];
}

} // namespace tot
