#pragma once
// The game: an endless Halloween night across a streamed world of neighborhoods, towns and woods.
// Settlements are infested; destroying every monster nest and burning every thorn vine frees an
// area and wakes its travel gate, and freed gates link up for teleporting. Candy from doorbells,
// platforming runs and defeated monsters fills the bucket; getting hit spills some of it (grab it
// before it blinks away), and candy buys upgrades: hotter, quicker, triple fire, a bigger
// ground-pound blast, a bucket lid, a stronger magnet and the Pumpkin Cruiser ride-on car.
// Also hosts the command-line capture / seed-sweep / preview / autopilot review modes.

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/cpu_particles3d.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/rng.h"
#include "play/monster_art.h"
#include "play/monsters.h"

namespace tot {

class NeighborhoodGenerator;
class DragonController;
class FestivalCamera;
class StormSky;
class WorldStreamer;
class Combat;
class LooseCandy;
class RideOnCar;
struct Area;
struct DefendGroup;
struct DefendWavePlan;
struct DefendItem;
struct DefendShot;
struct DefendKitItem;

class FestivalGame : public godot::Node3D {
	GDCLASS(FestivalGame, godot::Node3D)

public:
	void _ready() override;
	void _process(double delta) override;
	void _exit_tree() override;
	// Defend Town Hall's turret view only: mouse motion while the kid is seated (nothing else reads it).
	void _input(const godot::Ref<godot::InputEvent> &event) override;

	void start_world(int64_t seed);
	void set_seed(int64_t s) { seed_ = s; }
	int64_t get_seed() const { return seed_; }
	void set_lightning(bool on);
	bool get_lightning() const { return lightning_; }
	godot::Dictionary get_stats() const { return stats_; }
	int get_wallet() const { return wallet_; }
	// Saved games (scripts/saves.gd writes them to disk): everything the night has achieved, and
	// where the kid stands. load_state rebuilds the world from the save's seed with that progress.
	godot::Dictionary save_state();
	bool load_state(const godot::Dictionary &d);
	int save_version() const; // the save format this build writes and loads (older saves are refused: saves.gd)
	// A night is under way, with no menu up (play time and autosaves count only then).
	bool is_playing() const { return started_ && !in_menu_ && !menu_open_ && teleport_t_ < 0.0f && cine_mode_.is_empty(); }
	// The game mode: 0 Trick or Treat, 1 Save the Town, 2 Defend Town Hall.
	int get_mode() const { return mode_; }
	// A save can be made now (Defend Town Hall nights are not saved: scripts/saves.gd asks).
	bool can_save_now() const { return !defend(); }

protected:
	static void _bind_methods();

private:
	struct Upgrades {
		int fire = 0, quick = 0, triple = 0, blast = 0, lid = 0, magnet = 0, car = 0;
		int *level(const godot::String &id);
	};
	struct FreedArea {
		uint64_t key = 0;
		std::string name;
		godot::Vector3 gate;
	};

	void call_ui(const char *method, const godot::Array &args = godot::Array());
	void call_audio(const char *method, const godot::Array &args = godot::Array());
	// Signals.
	void on_candy(int kind, int value, int lot, godot::Vector3 pos, int id, int64_t key);
	void on_house_cleared(int lot, int64_t key); // the announcement only
	void on_lot_emptied(int lot, int64_t key);
	// Houses: cleared = trick-or-treated + all of its placed candy collected (either order, announced once).
	int lot_candy_left(const Area *a, int lot) const;
	void try_clear_house(Area *a, int lot);
	// Area goals (nests, thorn nests, houses trick-or-treated, houses cleared): all done = all clear.
	bool goals_done(const Area *a) const;
	void check_complete(Area *a);
	void bump_combo();
	int fire_lead() const;
	int combo_ = 0;
	float combo_t_ = 0.0f;
	void on_sequence(int size, godot::Vector3 pos, int64_t key);
	void on_pounded(godot::Vector3 pos);
	void on_landed(float impact);
	void on_jumped();
	void on_flapped();
	void on_bounced();
	void on_spun();
	void on_fired();
	void on_lightning(float strength);
	void on_stepped(int parity);
	void on_purchase(godot::String id);
	void on_start_mode(int mode);
	void on_pause_choice(godot::String choice);
	void on_shop_tab(int dir);
	void on_travel(int index);
	void on_menu_closed();
	// World.
	void area_loaded(Area &a);
	void area_unloading(Area &a);
	void area_freed(uint64_t key);
	void update_area_hud(bool force);
	void hurt_player(const godot::Vector3 &from);
	void monster_event(const char *event, const godot::Vector3 &pos);
	void gather_targets(std::vector<Damageable *> &out);
	void toggle_car();
	void cycle_costume(); // wear the next costume found (next_costume: RB, or T)
	void open_shop();
	// Shop tabs: 0 upgrades, 1 car paint, 2 costumes (switched with the bumpers / Q and E).
	int shop_tab_ = 0;
	godot::String shop_focus_; // keep this item focused when the shop refreshes
	int car_paint_ = 0;
	std::vector<char> paint_owned_;
	int costume_ = 0;
	std::vector<char> costume_found_;
	// Hidden costumes: one floats high above a rooftop in some settlements until it's found.
	struct CostumePickup {
		godot::Node3D *node = nullptr;
		int costume = 0;
		uint64_t key = 0;
		godot::Vector3 pos;
	};
	std::vector<CostumePickup> costume_pickups_;
	float costume_t_ = 0.0f;
	void place_costume(Area &a);
	// Wild monsters: a few roam the woods around the player (no nests), coming and going with them.
	std::vector<Monster *> wild_;
	godot::Node3D *wild_root_ = nullptr;
	float wild_t_ = 0.0f;
	Rng wild_rng_;
	void update_wild(float dt);
	void clear_wild();
	void update_costume_pickups(float dt);
	void begin_teleport(const godot::Vector3 &to);
	godot::Vector3 player_point() const;
	float fire_damage() const;
	// Juice: floating score text, speech bubbles, confetti and fireworks.
	void popup(const godot::Vector3 &pos, const godot::String &text, const godot::Color &color, float size = 1.0f, float life = 0.9f);
	void burst_fx(const godot::Vector3 &pos, bool firework);
	void update_popups(float dt);
	void update_wisps(float dt);
	struct Popup {
		godot::Label3D *node = nullptr;
		godot::Vector3 from;
		float t = 1.0f, size = 1.0f, life = 0.9f;
		godot::Color color;
	};
	std::vector<Popup> popups_;
	int next_popup_ = 0;
	std::vector<godot::CPUParticles3D *> fx_;
	int next_fx_ = 0;
	bool fx_test_ = false, review_car_ = false, review_shop_ = false, review_free_ = false, review_travel_ = false, review_accept_ = false;
	float fly_test_ = 0.0f, fly_t_ = 0.0f, fly_worst_ = 0.0f;
	int stairs_lot_ = -1, mantle_lot_ = -1;
	float stairs_best_ = 0.0f;
	int ledge_lot_ = -1, ledge_frame_ = -1; // --ledge-test: jump at a roof edge, hang, climb
	godot::Vector3 ledge_target_, ledge_dir_;
	float ledge_top_ = 0.0f;
	bool drop_pressed_ = false;
	float drop_test_ = -1.0f, drop_base_ = 0.0f, drop_peak_ = 0.0f; // --drop-test with prop:ID
	// Cinematic director (festival_cine.cpp): --cine=reel plays scripted showcase shots back to back
	// (for Godot's movie writer, with captions); --cine=NAME plays one; --cine-out=DIR saves a still
	// of each shot; --cine-clean leaves out the captions.
	struct CineShot {
		std::string name, caption, sub;
		float duration = 5.0f;
		float still_at = 0.5f; // fraction of the shot where its still is taken
		bool avoid = true; // keep the camera out of walls (pull in in front of anything between it and the kid)
		bool play_only = false; // a menu screenshot: only in --cine-play runs
		int64_t seed = 0; // a world of its own (0: the reel's seed); the world reloads when it changes
		bool gameplay = false; // seen as the player sees it: the normal camera and HUD, no caption
		bool trailer = true; // part of the trailer reel (false: screenshots only)
		bool face_camera = false; // gameplay camera: look at the kid's front (lineups), not from behind
		bool vines = true; // false: the thorn vines are hidden (shots where the kid or the car travels, so nobody passes through them)
		bool caption_top = false; // the caption at the top of the frame (a menu fills the middle)
		bool cutout = false; // the gameplay camera's occluder cutout: anything between the camera and the kid dithers away
		std::function<void()> setup;
		std::function<void(float t)> tick; // t: seconds into the shot
		std::function<godot::Transform3D(float t, float &fov)> cam;
	};
	std::vector<CineShot> cine_;
	godot::String cine_mode_, cine_out_;
	bool cine_clean_ = false, cine_still_ = false, cine_fading_ = false;
	bool cine_play_ = false; // --cine-play: the same action, seen through the normal game camera and HUD
	int cine_i_ = -1;
	float cine_t_ = 0.0f, cine_fire_ = 0.0f;
	godot::Vector3 cine_a_, cine_b_, cine_c_, cine_d_; // per-shot anchors
	godot::Vector3 cine_town_, cine_town_dir_;
	bool cine_town_found_ = false;
	void cine_build();
	void cine_begin(int i);
	void cine_step(float dt);
	void cine_reset_player();
	void cine_home(godot::Vector3 &spawn, godot::Vector3 &street); // the current home area's spawn and street direction
	int64_t cine_base_seed_ = 0, cine_bounce_seed_ = 0;
	int64_t cine_seed_override_ = 0; // --cine-seed: try a single shot in another world
	int cine_wait_ = 0; // frames left before a shot that just loaded its own world is set up
	bool cine_aim_on_ = false; // shots that fire at a set point instead of the auto-aim's pick
	godot::Vector3 cine_aim_;
	float cine_cut_at_ = -1.0f; // a shot that ends early (once its action is done)
	// Ship: --cine-check: per shot, frames with the camera under the ground or inside something solid, frames with the
	// kid (or the car) hidden from it, and the same at the still; printed as "CINE check" when the shot ends.
	bool cine_check_ = false;
	bool save_test_ = false; // Ship: --save-version-test
	int cc_frames_ = 0, cc_under_ = 0, cc_inside_ = 0, cc_hidden_ = 0;
	float cc_low_ = 1e9f; // the camera's lowest height over the ground
	godot::String cc_still_, cc_inside_what_, cc_hidden_what_;
	void cine_check_frame(const godot::Transform3D &xf, bool rig);
	void cine_check_end();
	std::vector<godot::Node3D *> cine_props_; // extra models a shot places (the costume lineup), freed at the next shot
	bool cine_aggro_ = false; // gameplay segments: monsters come for the kid as usual (who can't be hurt)
	bool cine_clear(const godot::Vector3 &a, const godot::Vector3 &b); // nothing solid between a and b
	// The first camera offset (side, back) with a clear view of every target from both ends of its move.
	// (Ship: *found says whether one was clear; else the first offset comes back.)
	godot::Vector2 cine_lane(const godot::Vector3 &anchor, const godot::Vector3 &back_dir, std::initializer_list<float> sides, std::initializer_list<float> backs, float push, float height, std::initializer_list<godot::Vector3> targets, bool *found = nullptr);
	bool cine_spot_free(const godot::Vector3 &feet); // Ship: a kid standing here is inside nothing solid
	// Character showcase recorder (festival_showcase.cpp): --showcase=<id> walks one character (a player
	// costume or a monster) through a fixed timeline of beats on the home street, for Godot's movie
	// writer; --showcase-out=<dir> gets <id>.beats.json. Driven by tools/showcase.ps1.
	struct Showcase;
	Showcase *showcase_ = nullptr;
	godot::String showcase_id_, showcase_out_;
	void showcase_step(float dt);
	bool showcase_setup();
	bool showcase_check_size(int attempt);
	void showcase_player(int beat, int f);
	void showcase_monster(int beat, int f);
	void showcase_view(const godot::Vector3 &feet, float look_h, float azimuth, float dist);
	void showcase_spawn(uint64_t seed);
	void showcase_finish();
	void showcase_free();
	// --door-test (festival_doortest.cpp): doorbells, house clearing and the area goals, headless.
	struct DoorTest;
	DoorTest *door_test_ = nullptr;
	void start_door_test();
	void door_test_step();
	void door_test_announced(uint64_t key, int lot);
	void door_test_completed(uint64_t key);
	// Defend Town Hall (festival_defend.cpp): the arena, the hall, the wave director, the start flag and the
	// interact button; its headless checks (--defend-test=<name>) in festival_defend_test.cpp.
	struct Defend;
	Defend *defend_ = nullptr;
	bool defend_flag_ = false; // --defend (applied after the mode is picked in _ready)
	int defend_first_wave_ = 1; // --defend-wave=N
	int defend_candy_ = -1; // --defend-candy=N (-1: the mode's 120)
	godot::String defend_profile_path_; // --defend-profile=<path> (default user://defend_profile.cfg)
	bool defend_restart_ = false; // a lost night starts again (after the frame's defend step)
	// The dev menu (Ctrl+Alt+D, hud.gd; section 14, item 15): kept here, not in Defend, so they last through retries and
	// new nights; never saved. count: every wave's non-boss monsters x this; hp, boss_hp: hit points x these (new spawns).
	// The defaults are the user's picks of 2026-11-21 (section 14, item 21); Reset all goes back to them, and a test starts
	// from x1 / x1 / x1 (with the ratio's default) unless given --defend-dev=defaults.
	static constexpr float DEFEND_DEV_COUNT = 5.0f, DEFEND_DEV_HP = 1.0f, DEFEND_DEV_BOSS_HP = 0.5f;
	// The spawns-to-health ratio (section 14, item 17): a Normal pack comes (wave's mean HP / its kind's HP / hp)^this
	// times as big, so the weaker the monster, the more of them. 0: off; 1: half the health, twice the bodies.
	static constexpr float DEFEND_SPAWN_RATIO = 0.25f;
	float defend_dev_count_ = DEFEND_DEV_COUNT, defend_dev_hp_ = DEFEND_DEV_HP, defend_dev_boss_hp_ = DEFEND_DEV_BOSS_HP;
	float defend_dev_ratio_ = DEFEND_SPAWN_RATIO;
	bool defend_dev_panel_ = false; // the panel is open (the mouse is not captured on a turret meanwhile)
	// Defend::spread for each new night (tests staged on the main flow field's exact walk turn it off).
	bool defend_spread_ = true;
	godot::Dictionary defend_dev_get() const;
	void defend_dev_set(const godot::String &key, const godot::Variant &value);
	int defend_dev_cap() const; // the alive cap for the count multiplier and the ratio (40, up to 160)
	// The wave editor (section 14, item 20; festival_defend_waves.cpp): waves written by hand, wave number -> {boss,
	// entries}, read from and saved to defend_waves_file() (a test reads none and saves none unless given
	// --defend-waves=<path>). defend_plan: a wave's plan, the written one if there is one.
	godot::Dictionary defend_waves_;
	bool defend_waves_loaded_ = false;
	godot::String defend_waves_path_; // --defend-waves=<path>
	godot::String defend_waves_file() const;
	void defend_waves_load();
	bool defend_waves_save();
	godot::Dictionary defend_waves_get(int wave);
	void defend_waves_set(int wave, const godot::Dictionary &wave_data);
	void defend_waves_reset(int wave);
	void defend_waves_changed(int wave);
	DefendWavePlan defend_plan(int wave);
	float defend_dev_ratio_mult(const DefendGroup &g, int wave) const; // a group's size x this for the ratio (1: a Big, Huge or boss)
	float defend_group_bodies(const DefendGroup &g, int wave) const; // a group's bodies wanted: count x ratio (a boss group: its size)
	// The turret view (section 14, item 16): mouse motion while seated, summed until the next frame reads it.
	godot::Vector2 aim_mouse_;
	void defend_begin(int64_t seed);
	void defend_stop();
	void defend_area_loaded(Area &a);
	void defend_area_unloading(Area &a);
	void defend_step(float dt);
	void defend_gather(std::vector<Damageable *> &out);
	void defend_shop(); // the shop button in this mode (the hall menu comes with the build loop)
	void defend_start_wave(bool early);
	void defend_hall_hit(const godot::Vector3 &from, float damage, MonsterType type);
	void defend_spawn_group(const DefendGroup &g);
	void defend_wave_cleared();
	void defend_lost();
	void defend_interact(float dt);
	void defend_hud(bool force);
	void defend_load_profile();
	bool defend_save_profile();
	godot::Node3D *defend_make_flag();
	godot::Vector3 defend_spawn_point() const; // where the kid starts (the square, by the hall)
	float defend_spawn_yaw() const;
	// Phase 3 (festival_defend_build.cpp): the hall menu and its wallet, the kit, build mode and the ghost, the
	// defenses in the field (turrets, the Snap Trap, goop, barricades), trap resets, the radial menu, manning.
	void defend_open_menu();
	void defend_menu_tab(int dir);
	void defend_purchase(const godot::String &id);
	void defend_menu_closed();
	void defend_picked(int candy); // loose candy the kid picked up (into the wallet)
	bool defend_manning() const; // the kid is on a turret (its fire replaces the wand's)
	void defend_build_step(float dt);
	void defend_build_enter(bool on);
	void defend_items_step(float dt);
	void defend_field_step(float dt); // manning, the radial menu
	// Section 6's checks for `kind` wanted at `want` facing `yaw`: the zone, slope, overlap (and the slide), the
	// count limit and (route) the route check. `at` is where it would go; `why` the reason when refused.
	bool defend_validate(int kind, const godot::Vector3 &want, float yaw, bool route, godot::Vector3 &at, godot::String &why, bool &slid);
	DefendItem *defend_place(const DefendKitItem &k, const godot::Vector3 &at, float yaw, bool quiet = false); // quiet: a restore (no poof, no nav rebuild)
	bool defend_place_kit(int kit_index, const godot::Vector3 &want, float yaw, godot::String *why = nullptr);
	void defend_remove(int id);
	bool defend_upgrade(int id);
	bool defend_move(int id);
	int defend_sell(int id); // the refund (-1: refused)
	void defend_man(int id, bool on);
	// The turret view (section 14, item 16): the seated kid's aim from the mouse and sticks, the camera over the
	// shoulder, the crosshair's point and the monster under it (festival_defend_aim.cpp).
	void defend_aim_step(DefendItem &it, float dt);
	void defend_aim_end(); // the view back to the usual camera, the mouse freed, the crosshair hidden
	bool defend_aim_pick(const godot::Vector3 &from, const godot::Vector3 &dir, float max_t, Monster *&hit, float &hit_t) const;
	bool defend_spread_test(const godot::String &name, float dt, const std::function<void(bool, const godot::String &)> &check);
	bool defend_reset_trap(int id);
	void defend_rebuild_nav();
	void defend_ghost_refresh();
	void defend_radial_open(int id, bool held, int helper = -1); // a defense's (id), or a helper's (id -1)
	void defend_radial_close();
	void defend_radial_choose(int option);
	bool defend_blocker(const godot::Vector3 &pos, const godot::Vector3 &wp, int &id, godot::Vector3 &point);
	void defend_blocker_hit(int id, float damage, MonsterType type, const godot::Vector3 &from);
	void defend_fire(DefendItem &it);
	void defend_forget(Monster *m);
	float defend_surface(float x, float z, float y);
	godot::Node3D *defend_preview(int kind, int tier);
	void defend_set_glow(DefendItem &it, bool on);
	// Helpers (phase 4, festival_defend_helpers.cpp): hiring through the hall door, the three roles, the spook,
	// the whistle, the Helpers panel and the role radial (hud.gd), the roster.
	void defend_helpers_begin(); // the monsters' friend hooks (MonsterSiege::friend_*)
	void defend_helpers_step(float dt);
	void defend_helper_think(int i, float dt);
	void defend_helper_hit(int i, const godot::Vector3 &from);
	void defend_highlight_helpers(int hl, int helper);
	void defend_whistle();
	void defend_open_helpers(const godot::String &focus = godot::String()); // the hall menu on its Helpers tab
	void defend_helpers_data(godot::Array &kids, godot::Array &previews, godot::Dictionary &info); // that tab's panel
	void defend_open_radial(int helper); // the build loop's radial, with the three roles
	// Crew and the turrets (section 7): the follower X on a turret would send (-1: none), sending it, the kid's (or a
	// crew helper's) fix of a wrapped turret, the looks of a wrap and of goo.
	int defend_follower_for(int turret_id);
	void defend_send_to_turret(int helper, int turret_id);
	void defend_unjam(int id, bool by_player);
	void defend_jam_looks(DefendItem &it);
	void defend_wrap(DefendItem &it, float secs); // (secs < 0: until fixed)
	void defend_ghost_pass(Monster *m); // a Ghost: through the hedges and barricades (collision exceptions)
	void defend_make_door();
	void defend_roster(bool force);
	void on_helper_pick(godot::String id); // hud.gd: a kid's button in the Helpers panel (hire or unlock)
	// Phase 5 (festival_defend_catalogue.cpp): the other nine defenses in the field (Spark Coil, Gumball Mortar,
	// Moonbeam Lantern, Taffy Patch, Boing Pad, Pumpkin Mine, Scarecrow Decoy, Boo Balloon, Porch Lantern).
	void defend_catalogue_init(DefendItem &it, bool quiet = false); // after placing or upgrading (the Boing Pad's bounce, the lantern's ring); quiet: a restore (no chime)
	void defend_catalogue_fx(float dt); // before the items: Porch Lantern buffs, arcs, flung monsters landing
	void defend_lantern_buffs(); // each turret's best Porch Lantern in reach (worked out, never saved)
	void defend_catalogue_step(DefendItem &it, float dt); // one of the nine, each frame
	bool defend_turret_track(DefendItem &it, float dt, bool sticky); // pick, aim; true: fire now
	float defend_turret_range(const DefendItem &it) const; // with the porch's and a Porch Lantern's bonus
	float defend_turret_rate(const DefendItem &it) const; // shots a second: manned (kid or crew), Porch Lantern, goo
	bool defend_turret_can_hit(const DefendItem &it, const Monster *m) const;
	void defend_spark_discharge(DefendItem &it);
	void defend_mortar_fire(DefendItem &it);
	bool defend_mortar_step(DefendShot &s, float dt); // a shell in flight: true when it burst
	void defend_decoy_hit(DefendItem &it, float damage, const godot::Vector3 &from);
	bool defend_taunt(const godot::Vector3 &pos, int &id, godot::Vector3 &point);
	godot::Vector3 defend_up_path(const godot::Vector3 &from, float metres) const; // back up the path (the flow field uphill)
	void defend_arc(const godot::Vector3 &a, const godot::Vector3 &b);
	// Sound (docs/design/defend-sfx.md; festival_defend.cpp): every Defend sound goes through these. audio.gd's play_sfx
	// (its default gap and jitter), play_limited (an explicit gap), set_loop (called on a change of state), stop_loops.
	// Under a --defend-test each name is also counted in defend_sfx_heard_ (the whole run, every night of it).
	godot::Dictionary defend_sfx_heard_;
	void defend_sfx(const char *name, float pitch = 1.0f, float volume_db = 0.0f);
	void defend_sfx_limited(const char *name, float min_gap, float pitch = 1.0f, float volume_db = 0.0f);
	void defend_loop(const char *name, bool on);
	void defend_stop_loops();
	void defend_sound_step(float dt); // the hall alarm and moonbeam loops; Big, Huge and boss footfalls
	// --defend-test=catalogue and catalogue_look (festival_defend_catalogue_test.cpp): true when finished.
	bool defend_catalogue_test(const godot::String &name, float dt, const std::function<void(bool, const godot::String &)> &check);
	// Phase 6 (festival_defend_perks.cpp): the costume perks on the turrets, and the Town Hall bell.
	float defend_crew_power(const DefendItem &it) const; // x1.25: a Dragon on a Blaster, a Witch on Goop / Spark / Moonbeam
	bool defend_crew_pumpkin(const DefendItem &it) const; // a Pumpkin on its seat (defend_range's perk)
	void defend_buy_bell(); // the Hall tab's upgrade: the rope and the bell go up, charged
	void defend_make_bell();
	void defend_clear_bell(); // the rope and the cote taken down (a restored night with no bell)
	void defend_bell_step(float dt); // the recharge, the glow, the swing
	bool defend_ring_bell(); // the rope pulled: every monster stunned (bosses slowed); false when not charged
	void defend_bell_hud(godot::Dictionary &d); // the HUD's bell pip
	// The kid's costumes in this mode (festival_defend_helpers.cpp; the user's rule, overriding section 7's table):
	// worn from the hall menu's Costumes tab or T / RB, gated by the Defend profile (wave total, a one-time price).
	godot::String worn_costume() const; // the costume id the kid wears (festival_game.cpp)
	bool wear_costume(const godot::String &id); // (festival_game.cpp: the visual and the tail)
	void defend_costumes_data(godot::Array &kids, godot::Array &previews, godot::Dictionary &info); // the Costumes tab
	void defend_costume_pick(const godot::String &id); // a tile: wear it, or unlock it (and wear it)
	void defend_cycle_costume(); // T / RB: the next unlocked one
	// --defend-test=perks and perks_look (festival_defend_perks_test.cpp): true when finished.
	bool defend_perks_test(const godot::String &name, float dt, const std::function<void(bool, const godot::String &)> &check);
	struct DefendTest;
	DefendTest *defend_test_ = nullptr;
	void defend_test_start(const godot::String &name);
	void defend_test_step(float dt);
	void defend_test_bot(float dt);
	void defend_test_done(); // the summary, the test's files gone, quit
	void defend_test_flow(float dt); // flow and flowshots (phase 6)
	void defend_test_card_shot(); // flowshots' last shot (a timer: the title screen does not step tests)
	// Defend Town Hall phase 5 (festival_defend_monsters.cpp): tiers, bosses, roles and the next-wave preview.
	// One spawn path for every monster of a night (groups, bosses, slime splits, brood packs): it holds the
	// alive cap (null when the night is full) and keeps the tallies.
	Monster *defend_spawn_monster(MonsterType type, MonsterTier tier, const godot::Vector3 &at, DefendBoss boss = DefendBoss::None, int avenue = -1);
	void defend_monsters_begin(); // the siege's role and boss hooks, the bar material (from defend_begin)
	void defend_avenues(); // the boss avenues (from defend_area_loaded)
	void defend_preview(); // the next wave's plan, beacons and HUD line (each setup)
	void defend_preview_clear();
	void defend_monsters_step(float dt); // the boss bar, tallies
	void defend_hud_extra(godot::Dictionary &d); // the HUD's next-wave line and boss bar
	void defend_tally(float took); // at a wave's clear: one DEFEND_WAVE line (time, spawns by type and tier, leaks, hall, candy)
	// Defend Town Hall phase 6 (festival_defend_flow.cpp): the night's flow. The difficulty and Endless (the menu
	// card, --defend-difficulty=, --defend-endless) live here, since a Defend is made afresh for every night; a
	// night state waiting to come back (retry, Continue) waits in defend_restore_ until the next defend_begin.
	int defend_difficulty_ = 1; // Cozy 0, Spooky 1, Nightmare 2
	bool defend_endless_ = false;
	godot::Dictionary defend_restore_;
	int64_t defend_restart_seed_ = 0; // the next restart's seed (0: a fresh one)
	void defend_flow_begin(); // (defend_begin) the difficulty, a restored night's numbers, the sky's colours
	void defend_flow_loaded(Area &a); // (defend_area_loaded) the hall's lights and overlay; a restored night's defenses and helpers
	void defend_flow_stop(); // (defend_stop) the sky as it was
	void defend_flow_step(float dt); // the warnings, the sunrise, the results' timing
	void defend_flow_hit(const godot::Vector3 &from); // (defend_hall_hit) the warnings' triggers
	void defend_flow_cleared(); // (defend_wave_cleared) the win, the profile's bests
	void defend_flow_lost(); // (defend_lost) lights out, the profile, the save marked
	void defend_flow_hud(godot::Dictionary &d);
	void defend_next_setup(); // a cleared wave's clear phase ends: the next wave's setup
	void defend_setup_began(); // the snapshot, the save, "New at the hall"
	void defend_resave_night(); // the snapshot changed since (a costume unlocked or worn): written again
	void defend_show_results();
	void defend_record_night(); // the profile's best wave and stars for this difficulty
	godot::Dictionary defend_state() const; // the night as plain data (the snapshot, the save)
	godot::String defend_profile_file() const;
	godot::String defend_night_path() const; // the night's own save, beside the profile (never a game slot)
	bool defend_save_night(const godot::Dictionary &state);
	bool defend_load_night(godot::Dictionary &state) const;
	void defend_build_hall_fx();
	void defend_find_hall_lights(Area &a);
	godot::Dictionary defend_menu_info(); // hud.gd's Defend card: the profile, a saved night
	void on_defend_start(godot::String choice, int difficulty); // hud.gd's Defend card: "new", "endless", "continue"
	void on_defend_choice(godot::String id); // hud.gd's results: endless, retry_wave, retry_night, new_night, main_menu
	void parse_cmdline();
	void capture_and_maybe_quit();

	NeighborhoodGenerator *gen_ = nullptr; // material/asset template; also the single-neighborhood sweep
	WorldStreamer *streamer_ = nullptr;
	Combat *combat_ = nullptr;
	LooseCandy *loose_ = nullptr;
	RideOnCar *car_ = nullptr;
	DragonController *player_ = nullptr;
	FestivalCamera *camera_ = nullptr;
	StormSky *sky_ = nullptr;
	godot::DirectionalLight3D *moon_ = nullptr;
	godot::DirectionalLight3D *flash_ = nullptr;
	godot::WorldEnvironment *env_ = nullptr;
	godot::Node *hud_ = nullptr;
	godot::Node *audio_ = nullptr;

	MonsterArtKit art_;
	MonsterWorld mworld_;
	std::unordered_map<uint64_t, std::unique_ptr<Infestation>> infest_;
	std::vector<FreedArea> freed_;
	std::vector<uint64_t> travel_keys_;
	Upgrades up_;
	// Game modes: 0 Trick or Treat (no monsters or vines, every gate awake), 1 Save the Town, 2 Defend Town
	// Hall (festival_defend.cpp: one arena in the woods, monsters march on its hall in waves; no nests, vines,
	// wild monsters, travel gates, candy carts, car or saving).
	int mode_ = 1;
	static constexpr int MODE_COUNT = 3;
	bool peaceful() const { return mode_ == 0; }
	bool defend() const { return mode_ == 2; }
	bool in_menu_ = false; // the main menu is up over the live world
	bool started_ = false; // a mode has been picked since the world last loaded
	uint64_t menu_closed_frame_ = 0;
	void show_main_menu();
	void reset_progress(); // a new game: no candy, upgrades, paints or found costumes
	godot::Dictionary pending_states_; // a loading save's area progress, handed to the streamer in start_world

	int64_t seed_ = 0;
	bool lightning_ = true;
	godot::Dictionary stats_;
	int wallet_ = 0, bonus_ = 0;
	int fill_wallet_ = -1; // the wallet the bucket's candy heap last showed
	float invuln_ = 0.0f, since_pickup_ = 0.0f, nudge_cooldown_ = 0.0f, hud_t_ = 0.0f;
	bool menu_open_ = false, gate_armed_ = true, shop_armed_ = true, told_shop_ = false;
	uint64_t current_area_ = 0;
	bool in_area_ = false;
	std::string current_region_;
	float teleport_t_ = -1.0f;
	godot::Vector3 teleport_to_;
	bool visual_set_ = false;

	struct Wisp {
		godot::MeshInstance3D *node;
		godot::Vector3 from, to;
		float t;
	};
	std::vector<Wisp> wisps_;

	// Command line review modes.
	godot::String capture_path_;
	int capture_frames_ = 0;
	int frame_ = 0;
	godot::String capture_view_ = "play";
	int sweep_ = 0;
	godot::String sweep_dump_, sweep_dump_detail_; // --sweep-dump=<file>, --sweep-dump-detail=<category>
	bool quit_after_capture_ = false;

	// Asset preview (review pipeline): one asset on a lawn plot, four views stitched into one image.
	void setup_preview();
	void step_preview();
	godot::String preview_path_;
	godot::Node3D *preview_root_ = nullptr;
	godot::Ref<godot::Image> preview_sheet_;
	godot::AABB preview_box_;
	int preview_view_ = 0, preview_wait_ = 0;
	bool preview_icon_ = false, preview_icon_white_ = false, preview_icon_studio_ = false;
	godot::DirectionalLight3D *studio_ = nullptr;

	// Autopilot review bot: chases candy (and fights), reports collection rate and stuck time.
	void drive_bot(float dt);
	float autopilot_ = 0.0f;
	float bot_time_ = 0.0f, bot_retarget_ = 0.0f, bot_stuck_ = 0.0f, bot_stuck_total_ = 0.0f;
	float bot_escape_ = 0.0f, bot_log_ = 0.0f;
	int bot_doorbells_ = 0, bot_hits_ = 0, bot_kills_ = 0;
	godot::Vector3 bot_target_;
	bool bot_has_target_ = false;
	float bot_target_age_ = 0.0f, bot_last_pickup_ = 0.0f;
	int bot_last_count_ = 0;
	std::vector<std::pair<godot::Vector3, float>> bot_blacklist_;
};

} // namespace tot
