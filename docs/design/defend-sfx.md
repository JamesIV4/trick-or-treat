# Defend Town Hall: sound effects

The 40 Defend Town Hall sounds, and where the integration should fire each one from C++.

The sounds are rendered by `art/tools/make_sfx.py` into `game/assets/sfx/<name>.wav` and listed in
`game/scripts/audio.gd` (`SFX`) and in `game/assets/sfx/sounds.json`, which feeds the Sound Board.
To rebuild them, run `python art/tools/make_sfx.py`. To rebuild only some, run
`python art/tools/make_sfx.py goop_lob goop_splat`. The existing 40 sounds come out byte-identical.

## How to call them

None of these sounds needs its own `play_*` wrapper. `audio.gd` has three public entry points:

| Call | Use |
| --- | --- |
| `play_sfx(name, pitch = 1.0, volume_db = 0.0)` | Use this for nearly everything. It applies the sound's defaults from `SFX_DEFAULTS`: volume, random pitch jitter and a **minimum gap per name** across every source. C++ can fire it on every event without its own throttling. `pitch` multiplies the jitter and `volume_db` adds to the default. |
| `play_limited(name, min_gap, pitch = 1.0, volume_db = 0.0)` | The same, but with an explicit gap in place of the default one. |
| `set_loop(name, on, volume_db = 0.0)` | Starts or stops a loop. It is idempotent, so pass the current state every frame. There is one player per name however many sources ask for it. It sits outside the voice pool, so it is never stolen, and it fades out over 0.4 s when stopped. |
| `stop_loops()` | Fades out every loop. A loop keeps playing until something stops it, so **call this when a night ends (won or lost) and when leaving the mode**. Otherwise the alarm rings on into the results screen. |

From C++ (`FestivalGame::call_audio` takes an `Array` of arguments):

```cpp
// A tiny helper for festival_defend.cpp
void FestivalGame::defend_sfx(const char *name, float pitch = 1.0f) {
	Array a;
	a.push_back(String(name));
	a.push_back(pitch);
	call_audio("play_sfx", a);
}
// Loops: pass the state every frame (or whenever it is re-evaluated)
Array l;
l.push_back(String("hall_alarm"));
l.push_back(D.hall_hp < 0.25f * D.hall_max);
call_audio("set_loop", l);
```

All of these are non-positional, like every other sound in the game. `play_sfx` works for any name
in `SFX`, including the old ones. For example, `play_sfx("night_bell")` plays the bell without the
music stop that `play_bell()` does.

**Voices.** The pool has 40 voices. `PRIORITY` and `MAX_SAME` are set so that turret fire,
footfalls and chewing (priority 0) give way to the moments that matter (priority 3).
`blaster_shot`, `spark_zap`, `boss_step`, the stomps and `hall_hit` have both a low `MAX_SAME` and a
minimum gap. `MAX_SAME` alone only restarts the oldest copy, so it would not thin out ten Blasters.

## The sounds

"Gap" is the default minimum time between plays, per name, from any source.

### Building

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `def_place` | A poof and a thunk | A kit item lands (section 6, Placing, step 5) | `play_sfx` | 0.05 s |
| `def_upgrade` | A rising chime-bar arpeggio with a sparkle | Upgrade bought from the radial menu | `play_sfx` | 0.1 s |
| `def_sell` | Coins tumbling out | Sell chosen (refund paid) | `play_sfx` | 0.1 s |
| `def_invalid` | A soft bonk | The ghost turns teal to red, or interact is pressed on a red ghost | `play_sfx` | 0.25 s |

### Turrets

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `blaster_shot` | A small fireball pop, quiet | Every Jack-o'-Blaster shot (unmanned or manned) | `play_sfx` | 0.07 s |
| `goop_lob` | A bloop arcing up | A Goop Cauldron lobs | `play_sfx` | 0.1 s |
| `goop_splat` | A wet splat and bubbles | The goop lands and the puddle forms | `play_sfx` | 0.1 s |
| `spark_zap` | A snap, crackle and short buzz | A Spark Coil fires (once per discharge, not per arc) | `play_sfx` | 0.12 s |
| `mortar_thump` | A tube "thoomp" | A Gumball Mortar fires | `play_sfx` | 0.1 s |
| `mortar_burst` | A boom and gumballs pinging | The shell bursts. Tier 3's three bursts can each call it, and the gap thins them. | `play_sfx` | 0.1 s |
| `moonbeam_hum` | A 2 s seamless A-major shimmer **loop** | While **any** Moonbeam beam is on: `set_loop("moonbeam_hum", any_beam_active)` | `set_loop` | |
| `turret_jam` | A sputter slowing into a sticky blorp | A turret becomes jammed (Mummy wrap, Slime goo, boss wrap) | `play_sfx` | 0.2 s |
| `turret_unjam` | A pop, a spring-back glide and a ready "ding" | A helper or the player clears the jam | `play_sfx` | 0.1 s |

### Traps

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `trap_click` | A click-clack catch | A Snap Trap triggers, at the start of its click-then-slam wind-up | `play_sfx` | 0.05 s |
| `trap_slam` | A heavy whack with a ringing spring "thwang" | The slam lands (damage frame). This includes King Pumpkin's ring springing traps. | `play_sfx` | 0.05 s |
| `trap_reset` | A ratchet, then the catch clacks home | A sprung trap is reset by a helper or the player, or by itself at tier 3 | `play_sfx` | 0.1 s |
| `taffy_squelch` | A sticky, stretchy squelch | A monster steps onto a Taffy Patch (on entry, not every frame) | `play_sfx` | 0.25 s |
| `boing` | A springy "boy-oy-oing" | A Boing Pad flings a monster. The kid bouncing on it keeps the existing `play_bounce`. | `play_sfx` | 0.1 s |
| `mine_boom` | A cork-like pop, then a round boom | A Pumpkin Mine goes off | `play_sfx` | 0.05 s |
| `barricade_chew` | Three crunchy bites | A monster's attack lands on a barricade or decoy | `play_sfx` | 0.3 s |
| `barricade_break` | A crack, a collapse, straw and clatter | A barricade or Scarecrow Decoy is destroyed, or flattened by a boss | `play_sfx` | 0.1 s |

### Devices

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `boo_shout` | A synthesized cartoony "BOO!" | A Boo Balloon shouts (every 10 s or 8 s) | `play_sfx` | 0.5 s |
| `lantern_aura` | A soft music-box chime | A Porch Lantern is placed or upgraded, as its aura ring pulses on. Not continuous. | `play_sfx` | 0.3 s |

### The Town Hall

| Name | Sound | Fire it when | Call | Gap | Replaces |
| --- | --- | --- | --- | --- | --- |
| `hall_hit` | A wooden knock and an iron clang | Every hit on the hall. The 1 s gap does the "one a second" rule, so `D.clang_t` can go. | `play_sfx` | 1.0 s | `play_hit(0)` in `festival_defend.cpp` |
| `hall_alarm` | **Unused since 2026-11-21** (the user asked for the persistent ding to go: defend-town-hall.md, section 14, item 18). A slow alarm bell, a 2.4 s seamless **loop**, quiet so it sits under the music | `set_loop("hall_alarm", hp < 25% of max)` every frame, so a repair stops it. Call `stop_loops()` when the night is won or lost. | `set_loop` | | |
| `hall_bell` | A big deep bell with a slow beat | The Town Hall bell rope is pulled (the stun) | `play_sfx` | 1.0 s | |
| `hall_door` | The double doors creaking open, then a bump | The hall doors swing open (a hired helper runs out) | `play_sfx` | 0.5 s | |

The first hit of a wave should still play the existing bell twice (section 9). Call
`play_sfx("night_bell")` for it, not `play_bell()`. `play_bell()` also stops the music, which is
what it does at the end of a night in the main game.

### Waves

| Name | Sound | Fire it when | Call | Gap | Replaces |
| --- | --- | --- | --- | --- | --- |
| `wave_start` | A spooky horn call | A wave begins (timer or flag) | `play_sfx` | 1.0 s | `play_telegraph` in `defend_start_wave` |
| `flag_start` | A cloth snap, a flutter and a whoosh | The start flag is used to start early. Play it just before `wave_start`. | `play_sfx` | 0.3 s | `play_purchase` on the flag |
| `wave_clear` | A short horn fanfare with sparkles (dips the music for 2 s) | A wave cleared (the 5 s clear phase) | `play_sfx` | 1.0 s | `play_freed` in the clear code |
| `boss_arrive` | A deep rumble, a hit and a tritone horn stinger (dips the music) | A boss spawns, or its wave starts. Play it after `wave_start` or in its place. | `play_sfx` | 2.0 s | |
| `night_won` | A 3.4 s sunrise fanfare: a pad swell, a climbing horn, a bell (dips the music for 4 s) | The night is won | `play_sfx` | 2.0 s | |
| `night_lost` | A cute sad trombone, "wah wah wah waaah" plus a "bwomp" (dips the music) | The hall falls | `play_sfx` | 2.0 s | `play_denied` in the loss code |

### Helpers

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `helper_hire` | A cheerful bell jingle | A helper is hired. Play `hall_door` with it, as the doors open. | `play_sfx` | 0.2 s |
| `helper_yelp` | A short startled "eep!" with ±18% pitch at play time | A monster hits a helper and it is spooked. Pass a per-costume `pitch` if wanted (Skeleton 0.9, Ghost 1.1). | `play_sfx` | 0.12 s |
| `whistle` | A two-note "come here" whistle | The whistle button calls all helpers, or sends them back | `play_sfx` | 0.3 s |
| `helper_bank` | Candy patter into a box, a rustle and a plink | A collector banks candy at the hall door | `play_sfx` | 0.3 s |

### Heavy monsters

| Name | Sound | Fire it when | Call | Gap |
| --- | --- | --- | --- | --- |
| `stomp_big` | A low footfall thud with a little grit | A Big monster's foot plants (from its walk cycle). Normals keep no footsteps. | `play_sfx` | 0.08 s |
| `stomp_huge` | Deeper and heavier, with debris | A Huge monster's foot plants | `play_sfx` | 0.12 s |
| `boss_step` | Very deep, with a 300 Hz body and debris so it reads on small speakers | A boss's foot plants. King Pumpkin's landings can use it too, with `pitch` 0.85 and `volume_db` +2. | `play_sfx` | 0.25 s |

## Notes for integration

- **Import.** The new `.wav` files have no `.import` files yet, because `--import` was not run. Until
  the editor next opens the project and imports them, `sound_stream()` loads them raw with
  `AudioStreamWAV.load_from_file`. This works in headless tests and editor runs. Commit the
  `.wav.import` files the editor creates before exporting a build.
- **Levels** were matched to the existing set by short-term (100 ms) RMS (the loudest 100 ms
  window). The repeaters (`blaster_shot`, `barricade_chew`) and the two loops are set deliberately
  quieter, at about -25 to -28 dBFS after their default volume. Nothing has been auditioned by ear
  yet. Trim any of them in the Sound Board
  (`sfx_custom/mix.json`) without code changes. A file dropped in `sfx_custom/` replaces a sound, and
  loops replaced this way still loop.
- **Headless check:** every name in `SFX` (80 in all) resolves through `sound_stream()`. All 40 new
  sounds play through `play_sfx`. A second `blaster_shot` inside its gap is skipped. The loops play
  with `LOOP_FORWARD` over the whole file and fade out on `set_loop(name, false)`.
