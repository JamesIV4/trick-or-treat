# Defend Town Hall: design plan

Status: reviewed by the user (2026-11-20). Their answers are folded in and listed in section 14.
The mode is built (phases 0 to 6). Section 13 ends with an "As built" file map.
Concept sketch: [defend-town-hall-concept.png](defend-town-hall-concept.png)

This is the plan for a third game mode, a wave-defense night around a Town Hall. It is written to be
reviewed first and built from second. Every number is a first-pass value to tune in play.

## How to read this

- Unmarked text is your idea, grounded in what the code can do today.
- **[NEW]** marks something I added.
- **[CHANGED]** marks a place where I altered what you described.
- **[USER]** marks a decision from the user's review answers (section 14).
- Section 14 lists the decisions that most change the build. Section 13 is for the orchestrator.

### All additions and changes at a glance

| # | Tag | What | Section |
| --- | --- | --- | --- |
| 1 | CHANGED | Turrets fire on their own at a base rate. Manning one (you or a helper) boosts it instead of being required. | 5 |
| 2 | CHANGED | Monsters never destroy turrets or traps. Some monsters jam them, and a helper or the player fixes them. Barricades and decoys do have hit points. | 3, 5 |
| 3 | CHANGED | Helpers are never hurt. A hit spooks them: they drop candy, run away from the monster for a while, then come back to their job. | 7 |
| 4 | CHANGED | X is contextual, but tail spin wins in the air, and wins when a monster is in reach unless the thing highlighted is urgent (a sprung trap, a jammed turret, the bell). | 10 |
| 5 | NEW | A night starts fresh with 120 candy and its own Hero upgrades at this mode's prices. Nothing carries in from Save the Town. | 8 |
| 6 | CHANGED | The first wave has no timer. It starts when you press the flag. | 4 |
| 7 | CHANGED | Bosses do not squeeze through the normal paths. They march down one of three wide avenues. | 2, 3 |
| 8 | NEW | A "Night" is 15 waves with bosses on 5, 10 and 15. Endless continues after that. | 12 |
| 9 | NEW | Early-start bonus: candy for every second of setup time you skip. | 4 |
| 10 | NEW | Next-wave preview: beacons on the spawn points that will be used, and a line in the HUD listing what is coming. | 4, 11 |
| 11 | NEW | Hedge gates as chokepoints: 8 hedge blocks around the hall leave 9 gates, each one trap tile wide. | 2 |
| 12 | NEW | Turrets placed on the hall's raised walkway, between its stone columns, get extra range from the height (the blue circles in the sketch are Greco-Roman stone columns). | 2, 6 |
| 13 | USER | The shops in the arc are boarded up for the night. They give no candy. Defeating monsters is the main source of candy. | 2, 8 |
| 14 | NEW | Per-monster siege roles (wrap a turret, leap a trap, heal the pack, and so on). | 3 |
| 15 | NEW | Nine defenses beyond your four examples, and an unlock order by wave. | 5 |
| 16 | NEW | A carried kit: purchases go into a kit of up to 3 items, placed from a build mode in the field. | 6 |
| 17 | NEW | Costume perks: each of the six costumes gives its helper one small bonus. | 7 |
| 18 | NEW | Whistle: one button calls every helper to follow you, and again sends them back to their jobs. | 7, 10 |
| 19 | NEW | Assign by pointing: with a follower beside you, X on a turret sends that helper to man it. | 7 |
| 20 | NEW | Town Hall bell: a hall upgrade that stuns every monster for 3 seconds, on a long cooldown. | 9 |
| 21 | NEW | "Try this wave again" after a loss, from a snapshot taken when the setup phase began. | 12 |
| 22 | NEW | The kid can bounce on Boing Pads. | 5 |
| 23 | NEW | Each costume can be hired once. Helper room starts at 2 and grows to 6 with the Bunk Beds upgrade. **[USER]** All helper costumes are hireable from the start. The kid's own costumes are gated instead: two are open, and the rest unlock for a price once enough waves have been cleared in total across every night, so progress counts even when you lose. | 7, 12 |
| 24 | NEW | Loose candy lasts 40 seconds in this mode, so collecting it is a real job. | 8 |
| 25 | NEW | Three difficulty settings: Cozy, Spooky, Nightmare. | 12 |
| 26 | NEW | Limits for frame rate: 40 placed objects, 40 monsters alive. | 4, 6 |
| 27 | NEW | Tap X to interact, hold X for a radial menu (upgrade, move, sell; or pick a helper's role). | 6, 10 |
| 28 | NEW | Wave 12 is a rush wave, and wave 14 sends double groups down two lanes at once. | 4 |
| 29 | CHANGED | The Pumpkin Cruiser is not in this mode. Its button becomes the whistle. | 10 |
| 30 | USER | The hall's door, flag and shop face out toward the town: north, across the fields to the crescent and the arc of shops. Monsters only ever come from the crescent. | 2 |
| 31 | USER | Free placement: defenses go anywhere on open ground inside the crescent, at any angle, as long as they don't overlap and still leave monsters a route to the hall. There is no slot grid. | 2, 6 |

---

## 1. Pitch and core loop

**Pitch.** The monsters are coming for the Town Hall, where all the town's candy is kept for the
night. You are one kid with a fire wand, a bucket of candy, and a growing gang of costumed friends.
Lay traps on the footpaths, park turrets on the lawns, and hold the hall until sunrise.

**Minute to minute (during a wave).** You are a roaming hero, not a cursor. You:

- shoot what the turrets miss, and tail-spin what gets close;
- run out to scoop candy before it blinks away, or let collectors do it;
- hop onto a turret to supercharge it when a big one comes down its lane;
- reset sprung traps and unjam turrets, or let crew helpers do it;
- run to wherever the hall alarm is ringing.

**Wave to wave (during setup).** You have about a minute and never quite enough candy. Each setup is
one or two real choices: a new turret or an upgrade, a helper or a trap, repair the hall or gamble.
The beacons show where the next wave comes from, so you can respond to it.

**Why the player keeps going.**

- **Escalation.** Groups grow, new monster types arrive every wave or two, bigger size tiers appear,
  and a boss lands every fifth wave.
- **Economy tension.** Candy drops where monsters die, out in the field. It expires. Getting it home
  costs you time or costs you a helper.
- **Risk for reward.** Starting early pays a bonus. Candy comes from monsters you defeat, so it drops
  out where the fighting is, and going out to fetch it is a risk.
- **Visible growth.** By wave 10 the lawn is your own contraption, run by a gang you picked.

**What stays true to the game.** The kid's full moveset still matters. Candy is still the only
currency. Nobody dies: monsters pop into candy, helpers get spooked, and losing means the monsters
throw a party in the hall.

---

## 2. Map layout

### The call: one topology, seeded dressing

The layout follows your sketch and is the same every game: the hall, the gates, the paths and the
spawn points never move. That is what lets the player learn lanes and lets us balance. The seed
changes only the dressing: which shops stand in the arc, their colours, props, and trees.

### Dimensions

North is "up" in the sketch. The hall is at the origin. The built arena is about 165 m by 100 m,
which fits inside the generator's existing 270 m settlement envelope with the boundary included.

```
                    shops (12 to 14) with alleys between them
              .-----------------------------------------------.
           S  S    S    S    S    S    S    S    S    S    S  S     S = spawn (12)
         .----------------- crescent road -------------------.      r = 50 m
        /   grass fields with 12 footpath heads              \
       |      \    \    |    ||    |    /    /                |     || = avenue (3)
       |       \    \   |    ||    |   /    /                 |
       |     [hedge][hedge][hedge][hedge]   9 gates           |     hedge ring 19 to 24 m out
       |                flag  forecourt                       |
       |   [hedge]  .o--o--door--o--o.  [hedge]               |     o = stone column
       |            o porch walkway  o                        |
       |   [hedge]  |   TOWN HALL    |  [hedge]               |
       |            'o--o--------o--o'                        |
       |                                                      |
  =====+==================== Main Street =====================+=====
```

| Piece | Size and position | Notes |
| --- | --- | --- |
| Town Hall | 16 x 10 m body, two storeys, clock tower | Built in C++ like houses and shops. Greco-Roman: a stone colonnade, a pediment over the door, broad steps. |
| Porch walkway | 2.4 m deep, all four sides, deck 0.6 m up | Steps on every side. Walkable. Ringed by stone columns (the blue circles in the sketch). Turrets can be placed on the deck between the columns. **[NEW]** |
| Front door, flag, forecourt | North side, facing out toward the town and the fields | Shop, hiring and the start flag are here, in the inner plaza. |
| Inner plaza | Paved ring out to 14 m | Monsters stand here to attack the hall. No building. |
| Hedge ring | 8 blocks, each 5 x 2.4 m, 1.4 m tall, in a U round the west, north and east sides, 19 m out to the north and 24 m to each side | About 76 m of ring: 40 m of hedge and 36 m of gates. Leaves 9 gates. **[NEW]** |
| Gates | 6 gates 3 m wide, 3 avenue gates 6 m wide | The best trap spots on the map. |
| Grass fields | From the hedges out to the crescent road | Turrets and devices go here. |
| Footpaths | 3 m wide. 12 heads at the road merge into the 9 gates. | Traps go here. Three are 6 m avenues. |
| Crescent road | Half an ellipse centred on the hall, reaching 55 m east and west and 46 m north. Each end then runs 22 m straight south to Main Street. 8 m of asphalt plus sidewalks. | Monster territory. No building. |
| Arc of shops | 12 to 14 storefronts outside the crescent, with 3 to 4 m alleys | Reuses the town shop builder. **[USER]** Boarded up for the night: planks over the windows and doors, no doorbells, no candy. |
| Spawn points | 12, at the back end of the alleys and behind the shops | Monsters walk out through the alleys. |
| Main Street | Straight, east-west, 22 m south of the hall | Joins the open world's country roads at both ends. |
| Boundary | About 25 m behind the shops | A soft wall. The woods beyond are too dark. |

**[USER]** The front door faces out toward the town, north across the fields. The door, the flag and
the forecourt sit in the inner plaza, so the shop is a short run from the lawn but is also where
leaking monsters arrive. Monsters do not stand in the forecourt to attack; they spread round the
plaza ring and hit the walls. Hired helpers step out of the door straight onto the field side.
Main Street, behind the hall, stays quiet.

### Walk times from a spawn to the porch

Spawn to porch is 55 to 65 m. At each monster's real speed from the tuning table:

| Monster | Speed (m/s) | Normal | Big (x0.75) | Huge (x0.55) |
| --- | --- | --- | --- | --- |
| Bat | 3.6 | 17 s | 22 s | 30 s |
| Pumpkin Hopper | 3.2 | 19 s | 25 s | 34 s |
| Candy-Corn Gremlin | 2.8 | 21 s | 29 s | 39 s |
| Spider | 2.4 | 25 s | 33 s | 45 s |
| Rattlebones | 1.9 | 32 s | 42 s | 57 s |
| Goo Slime | 1.7 | 35 s | 47 s | 64 s |
| Ghost | 1.6 | 38 s | 50 s | 68 s |
| Toadstool Imp | 1.5 | 40 s | 53 s | 73 s |
| Scarecrow | 1.4 | 43 s | 57 s | 78 s |
| Mummy | 1.3 | 46 s | 62 s | 84 s |

Bosses walk at 0.6 to 1.1 m/s, so a boss march lasts about 55 to 100 seconds.

### Where you can build

**[USER] Free placement.** There are no slots. Any defense can go anywhere in the build zone, at any
angle, on grass or on a path, if it passes the checks in section 6.

| Area | Can build? | Notes |
| --- | --- | --- |
| Fields, footpaths, gates | Yes | **[CHANGED, USER 2026-11-21]** Monsters cross the fields their own ways; the hedges funnel them to the gates, so traps by the gates get the most use. |
| Inner plaza | Yes | Except a 3 m clearance round the door and the flag. |
| Porch deck | Turrets and devices | **[NEW]** +2 m height gives +15% range. |
| Hall, hedges, columns | No | Solid. |
| Crescent road, sidewalks, alleys, shops, Main Street | No | Monster territory. The build zone ends at the crescent's inner curb. |

A trap is 3 m square, the width of a footpath, so it covers "a whole sidewalk-sized square" as you
asked. An avenue gate is 6 m wide and needs two traps side by side to close.

### How it reuses the generator

- The arena is the home region of the streamed world, so terrain, areas, collision, lights, props,
  doors and the walk grid all come from existing code.
- Shops in the arc come from `plan_shop`, `build_shop` and `dress_shopfront` in `gen/town.cpp`, with
  a boarded-up dressing (planks over windows and doors) and no doorbell or treat spawns.
- Main Street is an ordinary town trunk road, so country roads still meet it.
- The hall, hedges, footpaths and the crescent are new, written in one new file.
- The ground is flat, so defenses sit level wherever they go.
- In this mode every other region is woods. Nothing else streams in, and the monsters come out of
  the trees.

Section 13 covers the one real risk here: the road network is a tree, and the sketch's crescent
joins Main Street at both ends.

---

## 3. Enemies

All ten existing monsters are used, with their existing models, animators and attacks.

### What changes in how they think

Today every monster wanders near its nest and chases the player. In this mode a monster:

1. walks from its spawn toward the hall, preferring footpaths over grass;
2. attacks a barricade or decoy that is in its way;
3. takes a swing at the player or a helper only if they come within about 5 m, then carries on;
4. stops in the inner plaza and attacks the hall with its normal wind-up and attack.

Flyers (Bat) go in a straight line over everything. The Ghost drifts through hedges and barricades.

### Roles **[NEW]**

| Monster | Role | What it does here | Good counters |
| --- | --- | --- | --- |
| Pumpkin Hopper | Grunt | Hops in groups. Hops over barricades. | Anything. Goop stops the hopping. |
| Candy-Corn Gremlin | Runner | Fast, 1 HP. Slips past slow turrets. | Snap Trap, Goop, Spark Coil |
| Bat | Flyer | Ignores traps, barricades and paths. | Blaster, Spark Coil, the player |
| Rattlebones | Sniper | Stops at range and throws bones at a manned turret. A hit knocks the operator off. | Mortar, the player |
| Ghost | Infiltrator | Floats over traps and through hedges and barricades. Slow. | Turrets, Moonbeam |
| Mummy | Tank | Slow, tough. Its grab wraps a turret in bandages until someone unwraps it. | Moonbeam, Snap Trap, Decoy |
| Goo Slime | Gummer | Lobs goo that halves a turret's fire rate for 8 s. Big ones split in two when popped. | Mortar, Spark Coil |
| Scarecrow | Breaker | Charges in a straight line. Does triple damage to barricades. Dizzy afterwards. | Bait with a barricade, then burst it |
| Spider | Leaper | Pounces over one trap tile or barricade. Cannot leap while slowed. | Goop or Taffy in front of the trap |
| Toadstool Imp | Healer | Its spore puff heals monsters within 4 m. | Kill it first: Mortar, the player |

If scope is tight, every one of these special behaviours can be cut to plain stats (see the cut list).

### Size tiers

| Tier | Scale | HP | Speed | Hall damage per hit | Candy drop | Wave budget cost | Flinch |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Normal | x1 | base (1 to 5) | x1 | 2 | 3 | 1 | As today, at most once a second |
| Big | x1.6 | x6 | x0.75 | 6 | 14 | 5 | Only from hits of 3+ or from the player, at most once every 2 s |
| Huge | x2.4 | x20 | x0.55 | 15 | 40 | 15 | Never |
| Boss | x4.5 | Fixed table | 0.6 to 1.1 m/s | 50 | 150 to 400 | A wave of its own | Never. Slows work at half strength. |

- All HP also grows 6% per wave after the first.
- "Base HP" is the existing table: Bat and Gremlin 1; Hopper, Ghost and Spider 2; Rattlebones, Slime
  and Toadstool 3; Scarecrow 4; Mummy 5. One base fireball does 1.
- **Why the flinch rule matters.** Today every hit stops a monster for 0.28 s and knocks it back at
  5 m/s. A rapid-fire turret would freeze a whole lane. Turret hits therefore knock back at 2 m/s,
  and each tier has the limit above.

### Bosses

| Wave | Boss | Based on | HP | What makes it different |
| --- | --- | --- | --- | --- |
| 5 | King Pumpkin | Pumpkin Hopper | 150 **[CHANGED, USER 2026-11-21]** (was 300) | Each landing sends out a ring that springs every trap near it. |
| 10 | The Wrapped One | Mummy | 400 (was 800) | Wraps every turret within 8 m every 12 s. |
| 15 | The Broodmother | Spider | 750 (was 1,500) | Drops a pack of small spiders every 10 s. |

Boss HP is half the original table (section 14, item 17).

Bosses are very large and very slow, as you asked. They walk down one of three avenues, announced
during setup by a tall beacon. They step over barricades and flatten them. In Endless the three
bosses repeat with 1.6 times the HP each cycle.

### Health bars

- Big, Huge and Boss always show a bar over their head.
- A Normal monster shows a bar only while it is hurt and still alive.
- The boss also gets a wide bar across the top of the HUD.
- Barricades, decoys and the hall use the same bar.

### What monsters can and cannot attack

| Target | Attacked? | Result |
| --- | --- | --- |
| Town Hall | Yes, always the goal | Loses HP |
| Barricade, Decoy | Yes, when in the way or taunting | Loses HP, can be destroyed |
| Turrets | Only by Mummy, Slime and Rattlebones | Jammed, never destroyed **[CHANGED]** |
| Traps | No | |
| Helpers | Only when close | Spooked, never hurt **[CHANGED]** |
| Player | Only when close | Spills candy, as today |

---

## 4. Waves

### Phases

| Phase | Length | What happens |
| --- | --- | --- |
| Setup | 60 s (wave 1: no timer) | Buy, place, hire, repair. Beacons show the next spawns. |
| Wave | 60 to 150 s | Groups arrive. Ends when the last monster pops. |
| Clear | 5 s | Fanfare, candy fountain from the hall, bonus paid. |

**Start flag.** A flag stands on the forecourt. Press interact on it during setup to start the wave
now. **[NEW]** Starting early pays 1 candy per second skipped, times (1 + wave / 10).

### Groups

A wave is a list of groups. Each group picks one active spawn point, appears there together, and
walks in. Group sizes start at 1 to 4 as you asked.

| Waves | Group size | Gap between groups | Active spawn points |
| --- | --- | --- | --- |
| 1 to 3 | 1 to 4 | 8 s | 3 |
| 4 to 6 | 2 to 5 | 7 s | 5 |
| 7 to 9 | 2 to 6 | 6 s | 7 |
| 10 to 12 | 3 to 7 | 5 s | 9 |
| 13 to 15 | 3 to 8 | 4 s | 12 |

### Composition

Each wave has a threat budget: `8 + 6(w - 1) + 0.5(w - 1)^2`. The director spends it on groups,
drawing from the types unlocked so far. Tier costs are in the table in section 3. No more than 40
monsters are alive at once. When the budget would need more bodies than that, it buys bigger tiers
instead.

| Wave | Budget | New this wave | Largest tier |
| --- | --- | --- | --- |
| 1 | 8 | Gremlin **[CHANGED, USER 2026-11-21]** | Normal |
| 2 | 14 | Pumpkin Hopper (the harder of the two, so second) | Normal |
| 3 | 22 | Bat | Normal |
| 4 | 30 | Rattlebones | Big (one) |
| 5 | 40 | **Boss: King Pumpkin** | Big |
| 6 | 50 | Spider, Mummy | Big |
| 7 | 62 | Ghost | Big |
| 8 | 74 | Goo Slime | Huge (one) |
| 9 | 88 | Scarecrow | Huge |
| 10 | 102 | **Boss: The Wrapped One** | Huge |
| 11 | 118 | Toadstool Imp | Huge |
| 12 | 134 | Rush: groups arrive twice as fast for the first 30 s **[NEW]** | Huge |
| 13 | 152 | All ten types | Huge |
| 14 | 170 | Double groups on two lanes at once | Huge |
| 15 | 190 | **Boss: The Broodmother** | Huge |

A boss wave is the boss plus about half that wave's budget in escorts.

### Preview **[NEW]**

During setup the spawn points for the next wave glow with the existing nest beacon. The HUD shows
one line, for example "Next: Hoppers, Bats, 1 Big Mummy".

---

## 5. Defenses catalogue

Three families: turrets shoot, traps sit on paths, devices change how monsters behave.

- **Damage unit.** One base player fireball is 1. The player does about 2.2 a second before upgrades.
- **Upgrades.** Every defense has three tiers. Tier 2 costs 1.25 times the base price and tier 3
  costs 2.5 times. Fully upgrading costs 4.75 times the base in total.
- **Manning.** **[CHANGED]** Turrets fire unmanned at the rate shown. A helper on it gives x1.75.
  The player on it gives x1.75 plus manual aim with the existing aim assist.
- **Footprint.** **[USER]** Placement is free (section 6). Traps are 3 m squares lying flat. Turrets
  and devices stand on a solid round base about 1.6 m across. A Hay Barricade is 3 m by 1 m. An
  avenue gate is 6 m wide, so it takes two traps to close.

### What blocks what

| Thing | Blocks walking | Blocks shots |
| --- | --- | --- |
| Town Hall, shops | Yes | Yes |
| Hedges | Yes, for the kid, helpers and ground monsters | No. Fireballs and turret shots pass over. |
| Hay Barricade | Yes | No |
| Turrets and devices | Yes, a small solid base | No. Friendly shots pass through every friendly thing. |
| Traps | No, they lie flat | No |
| Helpers | No | No |

The existing `shot_through` flag on collision boxes, used today for yard fences, does this.

### Turrets

| Turret | Cost | Unlocks | Range | Unmanned | Hits flyers | Tier 2 | Tier 3 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **Jack-o'-Blaster** (rapid fireballs) | 60 | Wave 1 | 14 m | 1 damage, 1.5 shots a second | Yes | 2.2 a second, 16 m | 3.5 a second, every fifth shot bursts (2 m) |
| **Goop Cauldron** (goop) | 80 | Wave 2 | 12 m | A lob every 2.5 s. Puddle 2.5 m wide for 4 s, 45% slow. | No | 55% slow, 6 s | Sticky: 1 damage a second, stops hops and leaps |
| **Spark Coil** (arcing electricity) | 140 | Wave 4 | 9 m | 2 damage every 1.6 s, arcs to 3 monsters | Yes | Arcs to 5 | 3 damage, 0.4 s stun on Normals |
| **Gumball Mortar** | 180 | Wave 6 | 10 to 30 m | 5 damage in a 3 m burst every 3.5 s. Poor aim unmanned. | No | 7 damage | Splits into three bursts |
| **Moonbeam Lantern** | 220 | Wave 10 | 16 m | A steady beam on one target, growing from 1 to 5 a second over 4 s | Yes | Grows to 7 | Slows its target 30% |

Counters: the Blaster is weak against Huge. Goop does nothing to Bats and Ghosts. The Spark Coil has
short range. The Mortar cannot hit anything close or airborne. The Moonbeam is wasted on swarms.

### Traps (best by the gates, where the hedges funnel everyone: section 14, item 14)

| Trap | Cost | Unlocks | What it does | Reset | Tier 2 | Tier 3 |
| --- | --- | --- | --- | --- | --- | --- |
| **Snap Trap** (your spike-slam mousetrap) | 40 | Wave 1 | Covers the whole tile. Clicks, then slams: 6 damage to everything on it and a 1 s stun. | Sprung until reset: 2 s for a helper, 0.5 s for the player | 10 damage | 14 damage, resets itself after 12 s |
| **Taffy Patch** | 30 | Wave 2 | 50% slow while on the tile | Wears out after 25 monsters | 60 monsters | Also roots hoppers and leapers |
| **Boing Pad** | 60 | Wave 4 | Flings Normal and Big monsters 10 m back up the path. 1 damage on landing. | Recharges in 4 s | 14 m, 2.5 s | 3 damage on landing |
| **Pumpkin Mine** | 25 | Wave 6 | One use. 8 damage in a 3 m burst. | Gone when used | | |
| **Hay Barricade** | 20 | Wave 1 | Blocks the tile. 30 HP. Monsters chew through or walk round. | Rebuy when destroyed | Crate wall, 60 HP | 100 HP, 1 damage to attackers |

Flyers and Ghosts ignore every trap. Hoppers and Spiders leap barricades. Barricades can go on grass
too, so a lawn can be fenced.

**[NEW]** The Boing Pad uses the existing trampoline model and bounce code. The kid can bounce on it
too.

### Devices

| Device | Cost | Unlocks | What it does | Tier 2 | Tier 3 |
| --- | --- | --- | --- | --- | --- |
| **Scarecrow Decoy** | 70 | Wave 6 | Ground monsters within 8 m attack it instead of marching. 40 HP. Not bosses. | 80 HP | Bursts into straw when destroyed: 2 s stun |
| **Boo Balloon** | 120 | Wave 8 | Every 10 s it shouts "BOO!". Normals within 6 m run back 2.5 s, Bigs 1 s. | Every 8 s | 8 m |
| **Porch Lantern** | 150 | Wave 8 | Turrets within 7 m fire 25% faster | 35%, and 10% more range | 50% |

The Scarecrow Decoy, Boo Balloon and Hay Barricade reuse existing models (`scarecrow`,
`inflatable_ghost`, `hay_bale`). The Goop Cauldron starts from `cauldron`.

### Build order

| Tier | Defenses | Why |
| --- | --- | --- |
| First four | Jack-o'-Blaster, Snap Trap, Goop Cauldron, Hay Barricade | One of each kind of decision: damage, burst, slow, block. |
| Second five | Spark Coil, Gumball Mortar, Taffy Patch, Boing Pad, Scarecrow Decoy | Covers flyers, swarms, range and taunt. |
| Last four | Moonbeam Lantern, Pumpkin Mine, Boo Balloon, Porch Lantern | Nice to have. First on the cut list. |

---

## 6. Building and placement

### Buying

- Stand at the hall's front door and press interact, or press the shop button within 6 m of it.
- The menu is the existing shop screen with new tabs: **Defenses**, **Helpers**, **Hall**, **Hero**.
- Each defense tile shows its model turning in the existing preview stage, its price, and one line
  on what it does. Locked ones show "Unlocks at wave N".

### The kit **[NEW]**

A purchase goes into your kit. The kit holds 3 items (5 with a hall upgrade). You then run out and
place them. This keeps "buy at the hall, place in the field" without a trip per item.

### Placing

**[USER] Free placement.**

1. Enter build mode (hold LT, or press B on the keyboard). The kid holds the crate up.
2. The item's ghost floats on the ground 3 m in front of the kid and follows as you walk. Right stick
   or mouse pushes it out to 8 m away.
3. Rotate it with D-pad up and down (G and H, or Shift with the mouse wheel). A trap dropped on a
   footpath snaps to line up with the path, and pressing rotate overrides the snap.
4. Cycle kit items with D-pad left and right.
5. Press interact to place. It lands with a poof, at once. There are no build timers.
6. Leave build mode by releasing LT, or with roll.

| Preview | Meaning |
| --- | --- |
| Teal ghost | Valid |
| Red ghost, short reason in a bubble | Invalid: "Overlaps", "Too steep", "Outside the town grounds", "Keep the door clear", "Blocks every path" |
| Range ring on the ground | Turret range, the trap's square, or the device's radius |

**Checks.** A spot is valid when:

- the footprint is inside the build zone (section 2) and on ground no steeper than 10 degrees;
- **[USER] the overlap check is very forgiving.** Only solid cores count: a 0.5 m radius at the
  centre of a turret or device, the hall, hedges, columns and the door and flag clearance. Traps and
  barricades have no core for this check. They may overlap each other, tuck against a turret's base,
  and hang over a path edge or a hedge. Two items are refused only when their centres are closer than
  1 m, or when two solid cores touch. If the ghost is only slightly off, it slides to the nearest
  free spot within 1 m and stays teal instead of turning red;
- every spawn point still has a walking route to the hall. Solid bases (turrets, devices) count as
  walls. Barricades do not, because monsters chew through them. This stops players walling off the
  hall completely, which would break the monsters' pathing.

The route check reruns the flow field with the ghost's base added. It runs only when the ghost moves
to a new 0.6 m walk-grid cell, so the cost stays low.

### In the field

Hold interact on a placed defense for a small radial menu:

| Choice | Rule |
| --- | --- |
| Upgrade | Pays from the wallet. Instant. Works during a wave. |
| Move | Setup phase only. Free. The item goes back into the kit. |
| Sell | Full refund in the same setup phase it was placed (an undo). Otherwise 70% of everything spent on it. |
| Man | Turrets only. Same as a tap. |

Limit: 40 placed objects in total, for frame rate.

---

## 7. NPC helpers

### Hiring

- **Helpers** tab at the hall. It shows the six costume kids on the preview stage: Dragon, Bedsheet
  Ghost, Black Cat, Little Witch, Skeleton, Pumpkin.
- Pick one and pay. The hall door swings open and the kid runs out and joins you as a follower.
- Each costume can be hired once, so a full gang is all six.
- **[USER]** All six helper costumes can be hired from the start, at the hire price below.

### Player costumes **[USER]**

Nothing carries over from Save the Town. The costume the kid wears in this mode (T / RB) is unlocked
inside this mode. Dragon and Black Cat are open from the start. The others appear in the hall menu's
**Costumes** tab once enough waves have been cleared **in total across every night**, wins and
losses alike. You then pay a one-time candy price during a night, and the costume is yours to wear
for good. T / RB cycles only through unlocked costumes.

| Costume | Waves cleared in total | Unlock price (once, kept forever) |
| --- | --- | --- |
| Dragon | Open | |
| Black Cat | Open | |
| Bedsheet Ghost | 5 | 150 |
| Skeleton | 12 | 250 |
| Little Witch | 22 | 400 |
| Pumpkin | 35 | 600 |

Locked costumes show in the Costumes tab as a silhouette with "Clear N more waves". The wave total
and the unlocked player costumes are saved between nights in the Defend profile (section 12).

| Hire | Cost |
| --- | --- |
| 1st | 80 |
| 2nd | 140 |
| 3rd | 220 |
| 4th | 320 |
| 5th | 450 |
| 6th | 600 |

You start with room for 2. The "Bunk Beds" hall upgrade raises that to 4, then 6. There is no upkeep.

### Roles

Press interact near a helper to cycle its role: Follow, then Crew, then Collect, then Follow. An
icon over its head shows the role. Holding interact opens a radial to pick one directly.

| Role | Icon | What the helper does |
| --- | --- | --- |
| **Follow** | Footprints | Stays within 3 m of you. Picks up candy near you into your wallet. **[NEW]** Press interact on a turret and this helper mans it. |
| **Crew** | Wrench | Mans turrets and resets traps. Priorities: unjam a turret, reset a sprung trap, then man the unmanned turret with the most monsters in range. Stays within about 25 m of where you set the role. |
| **Collect** | Bucket | Runs to loose candy, picks it up to its carry cap, and brings it to the hall door. Banked candy goes to the wallet. Returns early when a monster is close. |

### Carry cap

| Level | Cap | Cost |
| --- | --- | --- |
| Start | 20 | |
| 1 | 35 | 100 |
| 2 | 50 | 220 |
| 3 | 80 | 400 |

The upgrade is bought once at the hall and applies to every collector. The helper's bucket visibly
fills.

### When a monster hits a helper **[CHANGED]**

The helper is spooked. It drops half of what it carries, yelps, and runs away from the monster with
its arms up for about 8 seconds, steering away from any other monster it passes. It then stops,
looks round, and walks back to its job. A helper hit again while spooked starts the timer again. It
never loses health and never leaves.

### Costume perks **[NEW]**

| Costume | Perk |
| --- | --- |
| Dragon | A Blaster it mans does 25% more damage. |
| Bedsheet Ghost | Monsters ignore it. It is never spooked. |
| Black Cat | Runs 20% faster and resets traps instantly. |
| Little Witch | A Goop Cauldron, Spark Coil or Moonbeam it mans is 25% stronger. |
| Skeleton | Carries 50% more candy. |
| Pumpkin | A turret it mans has 20% more range. |

### Whistle **[NEW]**

One button calls every helper to Follow. Pressing it again sends each back to the role it had.

### How they move and look

Helpers run at 6.5 m/s (the kid runs at 7.9). They use the same animation rig as the player, so
every costume already walks, runs, sits, celebrates and flinches correctly.

---

## 8. Economy

### A night is its own game **[NEW]**

A Defend night starts with 120 candy and no upgrades. This is how the game already works: candy and
upgrades belong to one game, and choosing a mode from the main menu starts a new one from nothing.
There is no profile that outlives a game today. Carrying Save the Town candy or upgrades in would
need one to be built, and balance would not survive a player arriving with 5,000 candy and Triple
Flame.

### Sources

| Source | Amount |
| --- | --- |
| Monster pops | Normal 3, Big 14, Huge 40, Boss 150 / 250 / 400. Dropped on the ground where it died. |
| Wave cleared | 20 + 4 x wave, paid into the wallet |
| Early start **[NEW]** | 1 per second skipped x (1 + wave / 10) |
| Selling | See section 6 |

**[USER]** Defeating monsters is the main source. The shops are boarded up and give nothing.

Loose candy lasts 40 seconds here, then blinks and vanishes. Candy the player picks up goes straight
to the wallet. Candy a collector picks up counts when it reaches the hall door. Getting hit still
spills some of your candy, as in the main game.

### Income per wave, and what it buys

All prices were set against this curve, assuming most dropped candy is collected.

| After wave | Earned that wave | Running total (with the starting 120) | Roughly affords |
| --- | --- | --- | --- |
| Start | | 120 | A Blaster and a Snap Trap |
| 1 | 46 | 166 | A barricade or two |
| 2 | 69 | 235 | A first helper, or a Goop Cauldron |
| 3 | 94 | 329 | A second Blaster and an upgrade |
| 5 | 246 (with the boss) | 696 | 3 turrets, 3 traps, 2 helpers, one tier-2 |
| 8 | 261 | 1,364 | 5 turrets, 3 helpers, several tier-2 |
| 10 | 453 (with the boss) | 2,119 | 6 or 7 turrets, 4 helpers, a tier-3 |
| 15 | 746 (with the boss) | 4,755 | A full lawn, but not everything at tier 3 |

How a row is worked out: monsters drop about 2.8 candy per budget point, plus the wave-clear bonus.
A boss wave is the boss's own drop plus escorts worth half that wave's budget. Early-start candy
comes on top, at most about 10% more.

A fully upgraded turret costs 285 to 1,045. The player cannot max everything, which is the point.

### Other prices

| Item | Cost |
| --- | --- |
| Hall repair | 1 candy per 2 HP, setup phase only |
| Reinforce the hall (+100 max HP), three levels | 150 / 300 / 500 |
| Town Hall bell | 200 |
| Bunk Beds (helper room 2, then 4, then 6) | 150 / 350 |
| Bigger kit (3, then 5) | 120 |
| Hero: Hotter Flames, three levels | 100 / 250 / 500 |
| Hero: Quick Breath, two levels | 120 / 300 |
| Hero: Bigger Blast, two levels | 150 / 350 |
| Hero: Candy Magnet | 120 |
| Hero: Triple Flame | 800 |

The Hero tab reuses the main game's upgrade effects at prices that fit this mode's income.

---

## 9. Town Hall

| Property | Value |
| --- | --- |
| HP | 300, up to 600 with Reinforce |
| Free repair | 10% of max HP after every cleared wave |
| Paid repair | 1 candy per 2 HP, between waves |
| Loss | HP reaches 0 |

Ten Normal monsters at the hall do about 8 damage a second, so an undefended breach ends the night
in about 40 seconds. A few leaks hurt but do not end it.

### Warnings

| When | Screen | Sound | World and camera |
| --- | --- | --- | --- |
| First hit of a wave | Toast: "The Town Hall is under attack!" The hall bar flashes. | The existing bell sound, twice | Hall windows flash |
| Being hit, hall off screen | An arrow at the screen edge points to it | A clang per hit, limited to one a second | |
| Being hit, player within 25 m | Bar shakes | | A small camera shake |
| Below 50% | Bar turns orange | | Shutters hang loose, a little smoke |
| Below 25% | Bar turns red and pulses | None **[CHANGED, USER 2026-11-21]** (the alarm loop is gone: section 14, item 18) | Lights flicker |

The camera is never taken away from the player.

### Town Hall bell **[NEW]**

A hall upgrade. Interact with the bell rope on the porch to stun every monster for 3 seconds. It
recharges over 90 seconds. Bosses are slowed instead of stunned.

### Losing

The hall's lights go out, the monsters bounce in celebration, and the screen fades to the results:
"The monsters are throwing a party in Town Hall." Nothing is destroyed.

---

## 10. Controls and contextual interact

### Bindings

| Action | Gamepad | Keyboard | Notes |
| --- | --- | --- | --- |
| Interact (new) | X | E | Shares its button with tail spin |
| Tail spin | X | E or J | J is always tail spin, never interact |
| Build mode (new) | Hold LT | B (toggle) | Free today |
| Cycle kit item (new) | D-pad left / right | Z / X, or mouse wheel | Free today |
| Rotate (new) | D-pad up / down | G / H, or Shift + mouse wheel | Any item in build mode |
| Push the ghost out (new) | Right stick in build mode | Mouse | Out to 8 m |
| Whistle (new) | LB | V | The car is not in this mode, so its button is free |
| Shop | Start | Tab | Opens the hall menu within 6 m of the door. Elsewhere it shows a hint. |
| Pause | Back | Esc | Unchanged |
| Everything else | Unchanged | Unchanged | Jump, fire, roll, camera, costume switch |

New actions are rebindable in Options, and prompts use the existing button-glyph system.

### What X does, in priority order

| # | Situation | X does |
| --- | --- | --- |
| 1 | A menu is open | Nothing in the world |
| 2 | Build mode is on | Places the item |
| 3 | The kid is on a turret | Gets off (B and jump also get off) |
| 4 | The kid is in the air | Tail spin, always |
| 5 | Something urgent is highlighted: a sprung trap, a jammed turret, the charged bell rope | Interacts with it, even with monsters close |
| 6 | A live monster is within 2.5 m | Tail spin **[CHANGED]** |
| 7 | Something else is highlighted | Interacts with it |
| 8 | None of the above | Tail spin |

The urgent three are exactly the things you need while monsters are on top of you, so they beat the
danger rule. Everything else (helpers, manning, the flag, the door) gives way to tail spin when a
monster is in reach. On the keyboard, J is always tail spin whatever is highlighted.

"Highlighted" means the nearest interactable within 2.2 m and roughly in front of the kid. It gets
an outline glow and a prompt bubble, for example "X Reset trap". When several are in reach, this
order breaks the tie:

1. a sprung trap (reset)
2. a jammed turret (fix)
3. the bell rope (when charged)
4. the start flag (setup phase only)
5. a helper (cycle role)
6. a turret (man it, or send your follower to it)
7. the hall door (shop)

**Tap and hold.** With something highlighted, a tap interacts on release and a hold of 0.35 s opens
the radial menu. With nothing highlighted, tail spin fires on press, exactly as today, with no added
delay.

### On a turret

**[CHANGED, USER 2026-11-21]** The camera goes over the kid's shoulder, with a crosshair in the
middle of the screen (section 14, item 16). The mouse, either stick or WASD aims, and shots go where
the crosshair points. Fire shoots at the boosted rate. The kid uses the existing seated pose from
the car.

---

## 11. HUD and UI

```
 [candy 235]  [kit: Blaster, Trap, -]                [Wave 4 of 15]  [monsters left: 9]
                         [ Town Hall  ==========------  212 / 300 ]
                         [ Setup 0:42   X at the flag: start now (+58) ]
                         [ Next: Hoppers, Bats, 1 Big Mummy ]

                                    (play area)
 <-- Town Hall!                                                      [boss bar on boss waves]

 [helpers: Witch (wrench)  Cat (bucket 12/20)  Skeleton (footprints)]
```

| Element | When shown |
| --- | --- |
| Candy counter | Always. The existing one. |
| Kit strip | Always. Highlights the selected item in build mode. |
| Wave counter and monsters left | Always |
| Town Hall bar | Always. Colour and pulse as in section 9. |
| Setup timer, flag prompt and bonus | Setup phase |
| Next-wave line | Setup phase |
| Helper roster with role icon and carried candy | Once a helper is hired |
| Edge arrow to the hall | While the hall is hit off screen |
| Boss bar | Boss waves |
| Prompt bubble in the world | On the highlighted interactable |
| Role icon over each helper | Always |
| Health bars | See section 3 |
| "New at the hall" toast | When a wave unlocks a defense |
| Wave banner | Start and end of each wave. The existing banner. |

The main menu gets a third card beside Trick or Treat and Save the Town: **Defend Town Hall**,
"Monsters are marching on the Town Hall. Build traps, hire friends, hold the line!"

---

## 12. Win, lose and progression

| Topic | Call |
| --- | --- |
| Length | **[NEW]** A Night is 15 waves, about 30 to 35 minutes. |
| Win | Clear wave 15. Sunrise fanfare and results. Then "Keep going" starts Endless. |
| Endless | Budget keeps growing. A boss every 5 waves at 1.6 times the HP each cycle. |
| Lose | Hall HP reaches 0. |
| Retry **[NEW]** | "Try this wave again" restores the snapshot from the start of that setup phase. Using it caps the night at 2 stars. |
| Score | Waves cleared, hall HP left, candy banked, monsters popped |
| Stars | 1: reached wave 5. 2: cleared wave 15. 3: cleared wave 15 with the hall never below 50%. |
| Unlocks inside a night | Defenses unlock by wave number (section 5). |
| Unlocks between nights | **[USER]** A small Defend profile saved apart from any game: total waves cleared across every night (wins and losses), which costumes are unlocked, best wave and stars. Total waves gate the costume unlocks (section 7). A first win unlocks Endless from the menu and a harder setting. |
| Difficulty | Cozy (hall HP x2, budget x0.75), Spooky (as written), Nightmare (budget x1.3, after a first win) |
| Saving | No saving in the middle of a wave. A night saves at the start of each setup phase. |

---

## 13. Implementation plan for the orchestrator

### Ground rules

- **Do not change Trick or Treat or Save the Town.** After every phase, `--sweep` and `--door-test`
  must pass exactly as before.
- **Use PowerShell, not Bash.** Build with `native\BuildNative.ps1`.
- **The user's editor locks `game/native/totnative*.dll`.** Rename the locked DLL aside before
  building. Never kill the editor. Do not run `--import` at the same time.
- **Run the game in the background** with `tools\godot_bg.ps1`: off screen, muted, no focus.
- **Batch changes and look in-game once per batch.** Every phase below has a headless check, so most
  verification needs no window.
- **Art direction.** Polished textured low poly, a soft painterly highlight on everything (only eyes
  and cavities matte), outline glow on things to interact with. Add polish. Do not restyle or remove
  anything that exists. Write new techniques back to `S:\Repos\art-pipeline`.
- **Animation.** Reuse `KidRig` and the monster animators unchanged. Never steady the head against
  the body. No white eye rims. Big monsters must read as heavy, not as slow motion: feed the
  animator the real velocity.
- **Follow the split-file pattern.** `festival_game.cpp` is 3,222 lines. Add `festival_defend.cpp`
  as another translation unit of `FestivalGame`, holding a `struct Defend; Defend *defend_`, the way
  `festival_showcase.cpp` holds `Showcase *showcase_` and `festival_doortest.cpp` holds
  `DoorTest *door_test_`.

### Facts found in the code that shape the build

| Fact | Where | Consequence |
| --- | --- | --- |
| Modes are binary. `on_start_mode` and `load_state` clamp to 0..1. | `festival_game.cpp` 1407, 1559 | Widen to 0..2. Add `peaceful()` and `defend()` helpers. |
| Every `mode_ == 0` fork would give mode 2 nests, vines and wild monsters. | `festival_game.cpp` 408, 525, 981, 1089, 1420, 1648 | Audit each one. Mode 2 wants no nests, no vines, no wild monsters, no travel gate. |
| The frame loop runs main-game behaviour with no mode check. | `festival_game.cpp` 2793 (`new_night` on N wipes the world), 2855 to 2861 (shop, car, costume), 2972 to 2988 ("you can afford an upgrade" toast), 3007 on (idle wisp nudge toward candy), `update_area_hud` and the area banners | Each needs a mode 2 branch: N disabled, shop redirected to the hall menu, car off, toast off, nudge off, area goals hidden. |
| Autosave writes a slot every 180 s whenever `is_playing()` is true, and `MODE_NAMES` has two entries. | `saves.gd` 9, 11, 23 to 32 | From phase 0, refuse saves and autosaves in mode 2 and keep Continue from loading one. Saving a night arrives in phase 6. |
| Candy and upgrades belong to one game. Leaving to the main menu calls `reset_progress()`. | `festival_game.cpp` 1432 to 1439, 1445 | A fresh wallet per night is the default. There is no persistent profile to carry anything in from. |
| The two menu cards are hand-wired, with focus neighbours. | `hud.gd` 801 to 806, 845 to 850 | A third card needs the neighbour wiring redone. |
| Region (0,0) is forced to Neighborhood, and `start_world` spawns from it. | `world_plan.cpp` 66 and 158; `festival_game.cpp` 587 | Add a defend flag to `WorldPlan`. In mode 2, (0,0) is the arena and every other region is Woods. |
| Settlement planning is duplicated in three places. | `WorldPlan::base`, `plan_settlement`, `sweep.cpp` 1785 | A new layout must be reachable from all three, or the footprint and ports will not match. |
| Settlements load within 95 m and drop at 175 m. | `world_streamer.cpp` 41 | Keep the player inside the arena with a soft boundary so it never unloads. |
| A monster's brain is wired to the player. | `monsters.cpp`: `physics_step` 355, `pick_goal` 221, `begin_attack` 235, `attack_step` 292 | Add a target abstraction: where to walk, what to hit, and what a landed hit does. About a dozen call sites. |
| Monsters not chasing move at half speed and wander round their nest. | `monsters.cpp` 425 to 443 | The siege brain must use full speed and no leash. |
| Every hit sets the Hurt state and a 5 m/s knock. | `monsters.cpp` 682 | Implement the per-tier flinch rule from section 3 before any turret. |
| Reach and attack ranges are metre constants. The capsule comes from the art. | `monsters.cpp` 139 to 160, 448 to 472 | Size tiers scale the capsule at `init`, multiply reach, and add a scaled node between the body and `visual_`. Do not scale the physics body. |
| The walk grid is 0.6 m cells padded for a 0.45 m radius, private to `Infestation`. | `monsters.cpp` 872, 980 | Move it into a small `NavGrid` class, behaviour unchanged. Bosses use their own avenue polyline instead of the grid. |
| A peaceful `Infestation` still builds the walk grid, the travel gate and the shop cart. | `monsters.cpp` 2160 to 2232 | Mode 2 builds no `Infestation`. It owns a `NavGrid` directly. |
| Thrown bones and goo only test the player. | `combat.cpp` 691 to 703 | Add a second target list for the hall, turrets, decoys and helpers. |
| Player fireballs auto-aim at everything in `gather_targets`. | `festival_game.cpp` 1112 | Wave monsters go in. Defenses, helpers and the hall must not, or the kid shoots his own turrets. Give them their own interface. |
| Each fireball has a light, particles and a ribbon. | `combat.h` `Shot` | Eight Blasters need a cheaper shot with no light. |
| Loose candy flies only to the player. A kill drops 3 to 5. | `loose_candy.cpp` 136; `monsters.cpp` 719 | Add a take-near call for collectors, a longer lifetime, and a drop amount per tier. |
| Wild monsters are the pattern for monsters with no nest. | `festival_game.cpp` 1642 to 1690 | Copy it: null home, own list, `on_gone`, added to `gather_targets`. |
| Tail spin is read inside the controller's physics step. | `dragon_controller.cpp` 1165 | The game sets a level flag each frame to hold spin back. Do not consume the input event. |
| Input lives in `boot.gd`. Options rows and glyphs live in `settings.gd`. | `boot.gd` `KEYS` / `BUTTONS`; `settings.gd` `rows`, `glyph`, `prompts` | A new action needs all three. D-pad, LT and stick clicks are free in play. |
| `KidRig` is a plain class that poses any costume from a `KidAnimInput`. | `kid_rig.h` | A helper is a `CharacterBody3D` plus its own `KidRig`. No new animation. |
| The car already seats the kid with `set_mounted`. | `festival_game.cpp` 2865 to 2870 | Manning a turret reuses it. |
| The shop screen takes any item list, tabs and 3D previews. | `festival_game.cpp` 1730; `hud.gd` 425 | The hall menu reuses it with new tabs. |
| New `.cpp` files are picked up automatically. New node classes are not. | `native/SConstruct` 8; `register_types.cpp` | Add a `GDREGISTER_CLASS` line for each new node class. |
| The nest beacon, the bell sound, candy fountains, popups and the `scarecrow`, `cauldron`, `hay_bale`, `inflatable_ghost` and trampoline models already exist. | Various | Reuse them. |

### The map risk, and how to settle it

**The problem.** A settlement's roads are a tree: every road branches off a parent at one end. The
sketch's crescent joins Main Street at both ends, which is a loop.

**Recommended approach.** Keep the road network to Main Street alone, and author the rest by hand in
a new `gen/defend_map.cpp`:

- Main Street is the trunk road with east and west ports, so `WorldPlan`, country roads and terrain
  grading need no changes.
- The crescent is drawn as its own ribbon meshes (asphalt, curb, sidewalk) with the street's own
  palette and material cells. Its two mouths use the existing `BandCut` to open Main Street's curb.
- Shop lots are placed by hand along the outside of the arc (each `Lot::xf` is a frontage frame on
  the arc), then handed to `plan_shop`, `build_shop` and `dress_shopfront`.
- The ground is a `HoodTerrain` filled with one height, so every existing ground query agrees.
- The layout is flagged on the context (`GenContext::defend`, with `kind` left as `Town` so every
  existing town check still applies). The flag can probably ride in `port_side`, the way
  `TOWN_PORTS` does, so the streamer needs no new parameter. Confirm this in the spike.

I read the shop builder's entry points but not all of its body. Whether `build_shop` is happy on a
lot whose frontage is not on a road in the network is the main thing the spike has to prove.

**Fallback.** Use a stock generated town with the `HighStreet` template, which already bows a main
street round a square, and put the Town Hall where the gazebo stands. The layout is then generated
rather than fixed, and the hall sits outside the bow instead of inside it. It works, but it is not
the sketch.

**Spike, in phase 0, one day.** Pass if all of these hold on three seeds:

1. An overview capture shows the crescent meeting Main Street with no gaps or overlapping curbs.
2. Twelve shops built by `build_shop` stand on the hand-made lots, doors facing the crescent.
3. `WorldPlan::height` and the settlement's ground agree everywhere (an autopilot walk never floats
   or sinks).
4. A route exists from all 12 spawn points to the hall.
5. `--sweep` output for neighborhoods and towns is unchanged.

If the spike fails, stop and ask the user before taking the fallback.

### Phases

Each phase ends playable and has a headless check in the `--door-test` style, run as
`--defend-test=<name>` from a new `festival_defend_test.cpp`.

**Phase 0: mode plumbing and the map spike**

- Third menu card; modes widened to 0..2; `--defend`, `--defend-wave=N`, `--defend-candy=N`.
- `WorldPlan` defend flag. For now the arena is a stock town and the player spawns in its square.
- Mode 2 builds no nests, vines, wild monsters, travel gate or shop cart.
- Mode 2 branches for the unforked frame-loop behaviour in the facts table (N, shop, car, the
  afford toast, the wisp nudge, area goals).
- Saves and autosaves refused in mode 2. A separate small Defend profile (total waves cleared,
  unlocked costumes, best wave, stars) is written to its own file, never the game save. It is
  updated after every cleared wave so it survives a loss or a quit.
- Extract `NavGrid` from `Infestation`.
- Run the map spike.
- Playable: walk round a quiet town in the new mode.
- Check `plumbing`: mode is 2, the area loaded, the walk grid has cells, after 30 s there are no
  monsters, nests or vines, and no save file was written. `--sweep` and `--door-test` unchanged.
- Files: `festival_game.cpp/.h`, new `festival_defend.cpp`, new `play/nav_grid.cpp/.h`,
  `monsters.cpp`, `world_plan.cpp/.h`, `hud.gd`, `saves.gd`.

**Phase 1: siege core, on the stock town, fireballs only**

- Monster target abstraction and siege brain. Flow field over the `NavGrid` from the hall outward.
- The gazebo stands in as the hall. Hall HP, attack ring, loss.
- Wave director: groups of 1 to 4 from the town's road ends, the budget formula, setup timer.
- Start flag, the new `interact` action, and holding tail spin back when something is highlighted.
- Minimal HUD: wave, timer, hall bar.
- Playable: hold the gazebo for five waves with fire, spin and ground pound.
- Check `siege`: with no player input, wave 1's monsters all reach the hall within 60 s, its HP
  falls, and the loss fires. With the autopilot bot, wave 1 clears.
- Files: `monsters.cpp/.h`, new `play/defend_waves.cpp/.h`, `festival_defend.cpp`, `combat.cpp`,
  `dragon_controller.cpp/.h`, `boot.gd`, `settings.gd`, `hud.gd`.

**Phase 2: the crescent map and the Town Hall**

- `gen/defend_map.cpp`: hall (Greco-Roman, stone columns round the porch, door facing north),
  porch, hedges, gates, paths, avenues, crescent, boarded-up shop arc, alleys, spawn points,
  boundary, and the build-zone outline with its no-build areas (section 2).
- Wire it into `WorldPlan::base`, `plan_settlement` and the sweep.
- Playable: the same five waves, now on the real map.
- Check `map`: on 20 seeds, every spawn routes to the hall, every gate is reachable, the build zone
  is level open ground, no shop lots overlap. Overview captures for review.
- Files: new `gen/defend_map.cpp`, `gen/context.h`, `gen/types.h`,
  `gen/neighborhood_generator.cpp`, `world_plan.cpp`, `sweep.cpp`.

**Phase 3: the build loop and the first four defenses**

- Free placement (section 6): kit, build mode, ghost preview with rotation and path snap, the
  overlap, slope, zone and route checks, place, sell, move.
- Hall menu on the existing shop screen. Separate wallet. Hero tab.
- Jack-o'-Blaster, Snap Trap, Goop Cauldron, Hay Barricade, with three tiers each.
- Trap reset and the radial menu. Flow field recomputed when a barricade is placed.
- The per-tier flinch rule. A light-free turret shot.
- Playable: the full loop through wave 6, solo.
- Check `build`: a script places a Blaster and a Snap Trap on lane 0 and runs wave 1. Asserts that
  defenses popped monsters, the trap sprang and reset, and the wallet matches the arithmetic. It
  also asserts that a placement that would wall off every route is refused, and an overlapping one is
  refused.
- Files: new `play/defenses.cpp/.h`, new `play/placement.cpp/.h`, `festival_defend.cpp`,
  `combat.cpp/.h`, `hud.gd`, `register_types.cpp`.

**Phase 4: helpers**

- `Helper` node with its own `KidRig`. Hire flow and the door. Three roles, role icons, role cycle.
- Collector carry, banking at the door, carry cap upgrade. Loose-candy take-near call.
- Manning for the player and for helpers. Spooked state: run away for about 8 s, then return.
  Whistle. Assign by pointing.
- Costume unlocks (section 7): the Defend profile's wave total, locked silhouettes with "Clear N more
  waves", the one-time unlock price, and the unlock kept in the profile.
- Playable: hire three kids and run a lawn with them.
- Check `helpers`: a collector banks a known amount of spilled candy; a crew helper resets a sprung
  trap within 6 s; a spooked helper runs off and comes back to work; with the profile's wave total
  at 5, Bedsheet Ghost can be unlocked and the unlock is still there after a restart.
- Files: new `play/helper.cpp/.h`, `loose_candy.cpp/.h`, `festival_defend.cpp`, `hud.gd`,
  `register_types.cpp`.

**Phase 5: tiers, bosses, roles and the rest of the catalogue**

- Size tiers, health bars, the three bosses, avenue pathing.
- Monster roles from section 3. Friendly targets for thrown bones and goo.
- Spark Coil, Gumball Mortar, Taffy Patch, Boing Pad, Scarecrow Decoy. Then the last four.
- Waves 1 to 15 and Endless. Unlocks by wave. Next-wave preview.
- Playable: a whole Night.
- Check `night`: a scripted fixed build with the bot runs waves 1 to 15 at 4x speed and prints, per
  wave, the time, leaks, hall HP and candy. This is the balance tool.
- Files: `monsters.cpp/.h`, `defenses.cpp`, `defend_waves.cpp`, new `play/health_bar.h`,
  `festival_defend.cpp`.

**Phase 6: polish**

- Full HUD, warnings, results screen, stars, retry, saving at setup, difficulty.
- New sound effects through `art/tools/make_sfx.py` and `audio.gd`.
- Art pass: Blender models for the hall details, turrets and traps through the art pipeline.
- The bell, costume perks.
- README section and a trailer shot.

### Art for new things

First pass: build the hall, turrets and traps in C++ with `MeshBuilder` and the shared palette, the
way houses, the car and the nests are built. That keeps every phase playable without waiting on art.
Second pass in phase 6: replace turrets and traps with Blender kit models where it helps.

### Risks

| Risk | Likelihood | Mitigation |
| --- | --- | --- |
| The crescent does not sit cleanly against Main Street | Medium | The phase 0 spike and the fallback |
| The monster refactor changes Save the Town behaviour | Medium | Default targets are the player, exactly as now. `--sweep` nav probe and the showcase clips must match before and after. |
| 40 monsters, each a physics body with a full animator, cost too much | Medium | The animators already have distance LOD. Cap alive at 40. Measure in phase 1 with a 40-monster test. |
| Scaled monsters clip, float or look robotic | Medium | Scale a parent node, never the physics body. Review each tier with the showcase tool. |
| Barricades trap monsters with no route | Low | Barricades are a cost in the flow field, never a wall. A monster next to one attacks it. |
| Free placement walls off the hall, or crowds the walk grid | Medium | The route check refuses any placement that leaves a spawn with no route. Solid bases are small. Measure the flow-field rebuild time in phase 3. |
| The contextual X feels unreliable | Medium | The danger rule with its three urgent exceptions, the air rule, the outline glow and the prompt bubble. Test with the user early in phase 1. |
| Balance is off | Certain at first | The `night` check prints a table per wave. Tune from that, not by feel. |
| Scope | High | The cut list |

### Cut list, in the order to cut

1. Difficulty settings, and the first-win unlocks (Endless from the menu, Nightmare)
2. Costume perks
3. The last four defenses: Moonbeam Lantern, Pumpkin Mine, Boo Balloon, Porch Lantern
4. Monster roles (each becomes plain stats), then unique boss abilities
5. Saving a night, and retry
6. Move (sell and rebuy instead)
7. The bell, the whistle, assign by pointing
8. The porch height bonus
9. Endless

Not cuttable, because the user asked for them: the Defend profile with cumulative costume unlocks,
free placement, boarded-up shops, the fixed map, and the run-away spook.

What is left after every cut is still the mode you described: waves, a hall with a health bar, four
defenses with upgrades, helpers with three roles, size tiers and bosses.

### As built

The real file map. It differs from the phase plans above: there is no `placement.*` (free placement
lives in `festival_defend_build.cpp`), and the health bar has a `.cpp`.

| File | What |
| --- | --- |
| `native/src/play/festival_defend.h` | `FestivalGame::Defend` (the mode's state) and the plain data the files below share |
| `native/src/play/festival_defend.cpp` | Lifecycle, the arena and flow field, the wave director, the hall's HP and loss, the start flag, the Defend profile, contextual X, the HUD, sound hooks |
| `native/src/play/festival_defend_build.cpp` | The hall menu and wallet, the kit, build mode and free placement, the first four defenses, trap resets, the radial menu, manning |
| `native/src/play/festival_defend_catalogue.cpp` | The other nine defenses in the field, and every turret's range and rate |
| `native/src/play/festival_defend_monsters.cpp` | The one spawn path (tiers, bosses, health bars), role and boss hooks, avenues, the next-wave preview, the boss bar, the per-wave tally |
| `native/src/play/festival_defend_helpers.cpp` | Hiring, the three roles, crew work, the spook, the whistle, the hall door, the roster, the Helpers tab; the kid's own costumes (the Costumes tab, unlocks, T cycling) |
| `native/src/play/festival_defend_perks.cpp` | The costume perks on the turrets, and the Town Hall bell (rope, bell-cote, ring, recharge, HUD pip) |
| `native/src/play/festival_defend_aim.cpp` | The turret view (section 14, item 16): aiming from the mouse and the sticks, the crosshair's point and target; the camera side is `FestivalCamera::set_aim_view` |
| `native/src/play/festival_defend_dev.cpp` | The dev menu's values (section 14, item 15); the panel itself is in `hud.gd` (Ctrl+Alt+D) |
| `native/src/play/festival_defend_flow.cpp` | The night's flow: difficulty, Endless, win and loss, results and stars, the setup snapshot (it also carries the bell, the kid's costume and each helper's load), retry, the night's save and Continue, section 9's warnings, the sunrise |
| `native/src/play/defenses.cpp`, `defenses.h` | The 13 defenses' catalogue and per-tier numbers, the overlap rules, the `MeshBuilder` models |
| `native/src/play/helper.cpp`, `helper.h` | The `Helper` node: a `CharacterBody3D` with its own `KidRig`, routes, seat, role icon, bucket |
| `native/src/play/monster_tiers.h` | Size tiers, roles and bosses: the tables |
| `native/src/play/health_bar.cpp`, `health_bar.h` | The monsters' health bars |
| `native/src/play/nav_grid.cpp`, `nav_grid.h` | The walk grid and the flow field (taken out of `Infestation`) |
| `native/src/play/defend_waves.cpp`, `defend_waves.h` | Wave plans: budget, groups, bosses, rush and double-group waves, Endless |
| `native/src/gen/defend_map.cpp`, `defend_map.h` | The fixed crescent map and the Town Hall, and the `DefendLayout` the mode reads |
| `native/src/play/festival_defend_test.cpp` | `--defend-test=<name>`: plumbing, siege, map, build, tiers, roles, night, march, helpers, crew, hooks, sfx, flow, and the windowed look and capture scripts |
| `native/src/play/festival_defend_catalogue_test.cpp` | `--defend-test=catalogue` (and `catalogue_look`, `busy_look`) |
| `native/src/play/festival_defend_perks_test.cpp` | `--defend-test=perks` (and `perks_look`) |
| `native/src/play/festival_defend_spread_test.cpp` | `--defend-test=spread` and `aim` (and `aim_look`, windowed stills): section 14, items 14 to 16 |
| `tools/defend_test.ps1` | Builds and runs the headless checks: `tools\defend_test.ps1 -Build -Tests plumbing,siege,...` |

The thin hooks the mode needs live in `festival_game.cpp`/`.h`, `monsters.cpp`/`.h`,
`loose_candy.cpp`/`.h`, `dragon_controller.cpp`/`.h`, `world/world_plan.cpp`/`.h`,
`world/world_streamer.cpp`/`.h`, `gen/context.h`, `gen/neighborhood_generator.cpp`, `gen/street.cpp`,
`sweep.cpp`, `register_types.cpp`, and in `hud.gd`, `boot.gd`, `settings.gd`, `audio.gd`, `saves.gd` and
`game/assets/sfx/sounds.json`.

The bell as built: the rope hangs from a pulley under the portico, 2.7 m east of the door. That puts
it inside the door's no-build clearance and beyond the 2.2 m interact reach. The bell hangs in a small
four-column bell-cote on the portico's ridge, behind the pediment's gilt finial. The belfry's own bell
and the tympanum's pumpkin medallion are unchanged.

---

## 14. Open questions

1. **Map.** Is a fixed layout with seeded dressing right, or do you want the layout itself to vary
   from night to night? If the spike fails, is the stock-town fallback acceptable?
2. **Economy.** A night starts fresh with 120 candy, the way every game does today. Do you want Save
   the Town candy or upgrades to carry in? That would need a persistent profile, which does not
   exist yet, and a rebalance.
3. **Turrets.** Should they fire on their own and be boosted by manning (my call), or need an
   operator to fire at all? The second makes helpers mandatory rather than valuable.
4. **Destruction.** Are you happy that turrets and traps are jammed but never destroyed, and helpers
   spooked but never hurt?
5. **Length.** A 15-wave Night of about half an hour, then Endless. Shorter, longer, or endless only?
6. **Hall door.** I put the door, flag and shop on the Main Street side, away from the fight. Would
   you rather it face the fields?
7. **Blue circles.** I read the blue circles on the walkway in your sketch as turret mounts on the
   porch. What were they meant to be?
8. **Costumes.** All six are hireable here even if not yet found in Save the Town. Should hiring
   need the costume to be found first?
9. **Car.** The Pumpkin Cruiser is left out of this mode. Do you want it in?

### The user's answers (2026-11-20)

1. Fixed layout is right for now. It is a separate mode.
2. Nothing carries in from Save the Town.
3. Turrets fire on their own; manning boosts them.
4. Jam-not-destroy and spook-not-hurt are right. Spooked helpers run away for a while, then come back.
5. 15 waves plus Endless.
6. The door faces out toward the town (north, across the fields).
7. The blue circles are stone columns, Greco-Roman architecture.
8. No carry-over. Costumes are unlocked in this mode for a price, gated by waves cleared in total
   across every night, so progress is kept through losses.
9. No car in this mode.
10. Defeating monsters is the main candy source. The shops are boarded up.
11. Free placement instead of slots.
12. The overlap check is very forgiving.
13. All helper costumes are hireable from the start. Only the kid's own costumes in this mode are
    gated by total waves cleared plus a price (section 7, "Player costumes").

### The user's asks (2026-11-21) **[USER]**

14. **Monsters spread out.** They should not walk single file, when they spawn or on the march.
    - The footpaths are not the only way in. Monsters end up near them only because the hedges
      funnel everyone to the gates, which is where the footpaths lead. This replaces section 2's
      "monsters prefer the footpaths": the footpaths now cost the same as the grass.
    - **As built:** each monster walks one of several lane fields. Each lane is the flow field with a
      smooth random cost laid over the grass, so lanes take different ways across the fields and
      sometimes through different gates.
    - On its lane, each monster also weaves gently from side to side, and marchers that crowd each
      other step apart.
    - A group spawns scattered round its spawn point behind the shops, with members up to a few
      metres apart, instead of in a tight ring on the point.
15. **A dev menu, toggled by Ctrl+Alt+D.**
    - **Enemy count multiplier:** multiplies every wave's non-boss monsters from the next group
      spawned. The alive cap grows with it, up to 160.
    - **Enemy health multiplier:** for monsters and bosses separately. It applies to monsters
      spawned from then on.
    - **Spawns per health:** the ratio from item 17.
    - The values last for the session and are never saved.
16. **Manning a turret is an over-the-shoulder view with a crosshair**, as in a third-person
    shooter.
    - **Aiming:** the mouse aims (captured while seated), and so do the right stick, the left stick
      and WASD.
    - **Firing:** shots go where the crosshair points. A Blaster's ember flies at that point and hits
      whatever it meets on the way. Goop and the Mortar land on it. The Spark Coil and the Moonbeam
      take the monster under the crosshair, with a small aim assist.
    - **The crosshair** turns red over a monster in reach and dims when the point is out of range.
    - This replaces section 10's "left stick aims, the camera pulls back a little".
17. **Bosses have too much health; spawns follow health.**
    - **Boss HP is halved** in the table (section 3): King Pumpkin 150, The Wrapped One 400, The
      Broodmother 750. The dev menu's Boss health multiplier applies on top.
    - **Spawns to health:** each Normal pack comes `(wave's mean HP / kind's HP / health setting)^ratio`
      times as big, clamped to x0.25..x4. The wave's mean is the plain mean of the base HP of the
      kinds unlocked so far.
      - So weaker kinds come in bigger packs, and a lower health setting brings more bodies.
      - The ratio never takes a pack below one body. Big, Huge and bosses are left as they are.
      - A wave of one kind (wave 1) comes as planned.
    - **The ratio is a setting** in the dev menu ("Spawns per health": 0 off up to 3). At 1, half the
      health means twice the bodies. The default is 1 (item 21). The alive cap grows with the health
      part.
    - It applies at spawn time. The wave plans and their budgets are unchanged, but the preview counts
      are pre-ratio.
18. **No alarm loop when the hall is low.** The persistent bell below 25% is gone. The red pulsing bar
    and the flickering lights stay.
19. **Waves 1 and 2 swap their new kind:** Gremlins on wave 1, Pumpkin Hoppers on wave 2, because the
    pumpkins are harder.
20. **A wave editor**, to set the number and kinds of enemies in each wave. It opens from the dev menu
    (Ctrl+Alt+D, then "Wave editor...").
    - **What you can set:** for waves 1 to 30, the boss (or none) and a list of rows. Each row is an
      enemy kind, a size (Normal, Big or Huge) and how many.
    - **Waves you haven't written** show the director's plan for this night, as a place to start.
      Changing anything writes the wave, and "Back to the director's plan" undoes it.
    - **How a written wave plays:** it replaces the director's plan on every night. It uses that
      wave's usual spawn points, gaps, rush and double groups.
      - Normal rows come in packs of the wave's usual sizes, shuffled so the kinds take turns. Big and
        Huge come one at a time.
      - The counts are for Spooky. Cozy and Nightmare scale them (x0.75, x1.3), never below one.
      - The dev count multiplier still applies. The spawns-per-health ratio (item 17) does not, so what
        you write is what comes.
    - **Saving:** every change is saved at once to `game/data/defend_waves.json`, or
      `user://defend_waves.json` where the game folder can't be written. Kinds, sizes and bosses are
      named in words, so the file can be edited by hand.
    - Tests ignore the file unless they are given `--defend-waves=<path>`.
    - If you change the coming wave during setup, its beacons and "Next:" line update straight away.
21. **The dev menu's defaults are the user's picks:** enemy count x5, enemy health x1, boss health x0.5
    and spawns per health 1. The user first picked 0.25, then chose 1 once the ratio was explained.
    - The boss multiplier applies on top of item 17's halved table, so King Pumpkin has 75 HP.
    - At x5 the alive cap is 160.
    - "Reset all" goes back to these values, not to x1.
    - The "Next:" line shows the dev values only when they differ from these defaults.
    - Tests start from x1, x1, x1 with the ratio at 1, because their checks count bodies and HP as
      written. `--defend-dev=defaults` keeps the shipped values.
