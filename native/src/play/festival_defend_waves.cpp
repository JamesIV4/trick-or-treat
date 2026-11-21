// Defend Town Hall's wave editor (docs/design/defend-town-hall.md, section 14, item 20). Another translation unit of
// FestivalGame. hud.gd's editor (opened from the Ctrl+Alt+D dev menu) reads and writes waves through
// defend_waves_get / defend_waves_set / defend_waves_reset:
//
//   - a written wave is its boss and so many of each kind and tier (defend_waves.h's DefendWaveCustom); it replaces
//     the director's plan for that wave on every night (defend_plan_custom: the same spawn points, gaps, rush and
//     double groups; the counts are Spooky's, the difficulty scales them; the spawns-to-health ratio leaves them be);
//   - a wave nobody wrote is planned as before (defend_plan_wave), and the editor shows that plan for this night to
//     start from;
//   - every change is saved at once to res://data/defend_waves.json (user://defend_waves.json where res:// cannot be
//     written, as in an exported game), and read back the first time a plan is asked for. The file names the kinds,
//     tiers and bosses in words, so it can be read and edited by hand:
//       { "version": 1, "waves": { "3": { "boss": "None", "entries": [ { "type": "Bat", "tier": "Normal", "count": 6 } ] } } }
//   - a test reads none and saves none, unless it is given --defend-waves=<path>.

#include "play/festival_defend.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace tot {

namespace {
const char *const RES_PATH = "res://data/defend_waves.json";
const char *const USER_PATH = "user://defend_waves.json";
constexpr int MAX_WAVE = 30; // (the editor's reach: the night's 15 and Endless's first 15)
constexpr int MAX_COUNT = 200;

const char *tier_word(MonsterTier t) {
	return t == MonsterTier::Big ? "Big" : t == MonsterTier::Huge ? "Huge" : "Normal";
}
const char *boss_word(DefendBoss b) {
	return b == DefendBoss::None ? "None" : boss_stats(b).name;
}
// A kind from its number or its name (the full name, or the preview's short one).
int parse_type(const Variant &v) {
	if (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) {
		const int i = int(v);
		return i >= 0 && i < int(MonsterType::Count) ? i : -1;
	}
	const String s = String(v).strip_edges().to_lower();
	for (int i = 0; i < int(MonsterType::Count); ++i) {
		const MonsterType t = MonsterType(i);
		if (s == String(monster_name(t)).to_lower() || s == String(monster_short_name(t, false)).to_lower() || s == String(monster_short_name(t, true)).to_lower()) {
			return i;
		}
	}
	return -1;
}
int parse_tier(const Variant &v) {
	if (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) {
		return Math::clamp(int(v), 0, 2);
	}
	const String s = String(v).strip_edges().to_lower();
	return s == "big" ? 1 : s == "huge" ? 2 : s == "normal" || s.is_empty() ? 0 : -1;
}
int parse_boss(const Variant &v) {
	if (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) {
		return Math::clamp(int(v), 0, 3);
	}
	const String s = String(v).strip_edges().to_lower();
	for (int b = 1; b <= 3; ++b) {
		const String n = String(boss_stats(DefendBoss(b)).name).to_lower();
		if (s == n || s == n.trim_prefix("the ")) {
			return b;
		}
	}
	return 0;
}

// A wave's data, as the game keeps it ({boss: int, entries: [{type: int, tier: int, count: int}]}), from what the editor
// or the file gave (numbers or words); entries that name no kind are dropped.
Dictionary clean_wave(const Dictionary &in) {
	Dictionary out;
	out["boss"] = parse_boss(in.get("boss", 0));
	Array entries;
	const Array src = in.get("entries", Array());
	for (int64_t i = 0; i < src.size(); ++i) {
		if (src[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary e = src[i];
		const int type = parse_type(e.get("type", -1)), tier = parse_tier(e.get("tier", 0));
		if (type < 0 || tier < 0) {
			UtilityFunctions::push_warning("Defend wave editor: an entry with no kind or tier I know, left out: ", JSON::stringify(e));
			continue;
		}
		Dictionary c;
		c["type"] = type;
		c["tier"] = tier;
		c["count"] = Math::clamp(int(e.get("count", 0)), 0, MAX_COUNT);
		entries.push_back(c);
	}
	out["entries"] = entries;
	return out;
}

DefendWaveCustom to_custom(const Dictionary &w) {
	DefendWaveCustom c;
	c.boss = DefendBoss(Math::clamp(int(w.get("boss", 0)), 0, 3));
	const Array entries = w.get("entries", Array());
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary e = entries[i];
		c.entries.push_back({ MonsterType(Math::clamp(int(e.get("type", 0)), 0, int(MonsterType::Count) - 1)), MonsterTier(Math::clamp(int(e.get("tier", 0)), 0, 2)),
				int(e.get("count", 0)) });
	}
	return c;
}

Array entries_array(const std::vector<DefendWaveEntry> &v) {
	Array a;
	for (const DefendWaveEntry &e : v) {
		Dictionary d;
		d["type"] = int(e.type);
		d["tier"] = int(e.tier);
		d["count"] = e.count;
		a.push_back(d);
	}
	return a;
}
} // namespace

String FestivalGame::defend_waves_file() const {
	if (!defend_waves_path_.is_empty()) {
		return defend_waves_path_;
	}
	return FileAccess::file_exists(RES_PATH) || !FileAccess::file_exists(USER_PATH) ? String(RES_PATH) : String(USER_PATH);
}

void FestivalGame::defend_waves_load() {
	defend_waves_loaded_ = true;
	defend_waves_.clear();
	if (defend_test_ && defend_waves_path_.is_empty()) {
		return; // (a test plays the director's waves, whatever the player wrote)
	}
	const String path = defend_waves_file();
	if (!FileAccess::file_exists(path)) {
		return;
	}
	const String text = FileAccess::get_file_as_string(path);
	const Variant v = JSON::parse_string(text);
	if (v.get_type() != Variant::DICTIONARY) {
		UtilityFunctions::push_warning("Defend wave editor: ", path, " is not a JSON object; the director plans every wave");
		return;
	}
	const Dictionary waves = Dictionary(v).get("waves", Dictionary());
	const Array keys = waves.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const int wave = String(keys[i]).to_int();
		if (wave >= 1 && wave <= MAX_WAVE && waves.get(keys[i], Variant()).get_type() == Variant::DICTIONARY) {
			defend_waves_[wave] = clean_wave(waves.get(keys[i], Dictionary()));
		}
	}
	UtilityFunctions::print(vformat("DEFEND waves: %d written in %s", int(defend_waves_.size()), path));
}

bool FestivalGame::defend_waves_save() {
	if (defend_test_ && defend_waves_path_.is_empty()) {
		return true; // (a test's waves stay in memory)
	}
	Dictionary waves;
	const Array keys = defend_waves_.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary w = defend_waves_.get(keys[i], Dictionary());
		Dictionary o;
		o["boss"] = boss_word(DefendBoss(int(w.get("boss", 0))));
		Array entries;
		const Array src = w.get("entries", Array());
		for (int64_t k = 0; k < src.size(); ++k) {
			const Dictionary e = src[k];
			Dictionary d;
			d["type"] = monster_name(MonsterType(int(e.get("type", 0))));
			d["tier"] = tier_word(MonsterTier(int(e.get("tier", 0))));
			d["count"] = int(e.get("count", 0));
			entries.push_back(d);
		}
		o["entries"] = entries;
		waves[String::num_int64(int(keys[i]))] = o;
	}
	Dictionary file;
	file["version"] = 1;
	file["note"] = "Defend Town Hall waves written in the wave editor (Ctrl+Alt+D, Wave editor). Waves not listed are planned by the director. Counts are for Spooky; Cozy and Nightmare scale them.";
	file["waves"] = waves;
	const String text = JSON::stringify(file, "\t");
	String path = defend_waves_file();
	if (path.begins_with("res://")) {
		DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(path.get_base_dir()));
	}
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
	if (f.is_null() && path == String(RES_PATH)) {
		path = USER_PATH; // (res:// is read-only in an exported game)
		f = FileAccess::open(path, FileAccess::WRITE);
	}
	if (f.is_null()) {
		UtilityFunctions::push_warning("Defend wave editor: could not write ", path);
		return false;
	}
	f->store_string(text);
	f->close();
	UtilityFunctions::print(vformat("DEFEND waves: saved %d written to %s", int(defend_waves_.size()), path));
	return true;
}

DefendWavePlan FestivalGame::defend_plan(int wave) {
	if (!defend_waves_loaded_) {
		defend_waves_load();
	}
	const Defend *D = defend_;
	const int spawns = D && !D->spawns.empty() ? int(D->spawns.size()) : 12;
	const uint64_t seed = D ? D->seed : 0;
	const int avenues = D && !D->avenues.empty() ? int(D->avenues.size()) : 3;
	const float scale = defend_difficulty_budget(D ? D->difficulty : DEFEND_SPOOKY);
	if (defend_waves_.has(wave)) {
		return defend_plan_custom(to_custom(defend_waves_.get(wave, Dictionary())), wave, spawns, seed, avenues, scale);
	}
	return defend_plan_wave(wave, spawns, seed, avenues, scale);
}

Dictionary FestivalGame::defend_waves_get(int wave) {
	if (!defend_waves_loaded_) {
		defend_waves_load();
	}
	wave = Math::clamp(wave, 1, MAX_WAVE);
	Dictionary d;
	d["wave"] = wave;
	d["max_wave"] = MAX_WAVE;
	d["max_count"] = MAX_COUNT;
	d["night_waves"] = DEFEND_NIGHT_WAVES;
	d["custom"] = defend_waves_.has(wave);
	d["path"] = (defend_test_ && defend_waves_path_.is_empty()) ? String("(this test's memory)") : defend_waves_file();
	// The director's plan for this night (what a fresh edit starts from).
	const Defend *D = defend_;
	const DefendWavePlan gen = defend_plan_wave(wave, D && !D->spawns.empty() ? int(D->spawns.size()) : 12, D ? D->seed : 0, D && !D->avenues.empty() ? int(D->avenues.size()) : 3, 1.0f);
	d["generated_boss"] = int(gen.boss);
	d["generated_entries"] = entries_array(defend_plan_entries(gen));
	d["generated_bodies"] = gen.monsters;
	if (defend_waves_.has(wave)) {
		const Dictionary w = defend_waves_.get(wave, Dictionary());
		d["boss"] = w.get("boss", 0);
		d["entries"] = w.get("entries", Array());
	} else {
		d["boss"] = d["generated_boss"];
		d["entries"] = d["generated_entries"];
	}
	// What the wave will be (on Spooky; this night's difficulty scales a written one): its line and its bodies.
	const DefendWavePlan p = defend_waves_.has(wave) ? defend_plan_custom(to_custom(defend_waves_.get(wave, Dictionary())), wave, 12, 0, 3, 1.0f) : gen;
	d["summary"] = String(defend_wave_summary(p).c_str());
	d["bodies"] = p.monsters;
	d["budget"] = p.budget;
	d["generated_budget"] = gen.budget;
	d["peak"] = p.peak;
	d["rush"] = p.rush;
	d["double"] = p.double_groups;
	Array types, tiers, bosses;
	for (int i = 0; i < int(MonsterType::Count); ++i) {
		types.push_back(String(monster_name(MonsterType(i))));
	}
	for (int t = 0; t < 3; ++t) {
		tiers.push_back(String(tier_word(MonsterTier(t))));
	}
	for (int b = 0; b <= 3; ++b) {
		bosses.push_back(String(boss_word(DefendBoss(b))));
	}
	d["types"] = types;
	d["tiers"] = tiers;
	d["bosses"] = bosses;
	d["current"] = D ? D->wave : 0;
	return d;
}

void FestivalGame::defend_waves_set(int wave, const Dictionary &wave_data) {
	if (!defend_waves_loaded_) {
		defend_waves_load();
	}
	if (wave < 1 || wave > MAX_WAVE) {
		return;
	}
	defend_waves_[wave] = clean_wave(wave_data);
	defend_waves_save();
	defend_waves_changed(wave);
}

void FestivalGame::defend_waves_reset(int wave) {
	if (!defend_waves_loaded_) {
		defend_waves_load();
	}
	if (!defend_waves_.has(wave)) {
		return;
	}
	defend_waves_.erase(wave);
	defend_waves_save();
	defend_waves_changed(wave);
}

void FestivalGame::defend_waves_changed(int wave) {
	const Dictionary w = defend_waves_.get(wave, Dictionary());
	UtilityFunctions::print(vformat("DEFEND waves: wave %d %s", wave, defend_waves_.has(wave) ? String("written: ") + JSON::stringify(w) : String("back to the director's")));
	// The coming wave's preview (its beacons and "Next:" line), while it is still to come; a wave under way keeps its plan.
	if (defend_ && defend_->arena && defend_->phase == Defend::SETUP && defend_->wave == wave) {
		defend_preview();
		defend_hud(true);
	}
}

} // namespace tot
