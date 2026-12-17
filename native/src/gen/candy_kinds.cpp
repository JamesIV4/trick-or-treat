#include "gen/candy_kinds.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <vector>

#include "gen/asset_library.h"
#include "gen/types.h"

using namespace godot;

namespace tot {

namespace {
struct Kind {
	std::string id;
	int tier;
	Color glow;
	int value;
};

constexpr int TIER_VALUE[4] = { 1, 5, 25, 100 };

// The nine classics come first, always, as the tier markers placement works with (CandyKind): a
// placed piece names one of them, and build_candy swaps it for a kind from that tier's pool.
std::vector<Kind> &kinds() {
	static std::vector<Kind> k = {
		{ "candy_wrapped_pink", 0, Color(1.0f, 0.45f, 0.75f), 1 },
		{ "candy_wrapped_mint", 0, Color(0.4f, 1.0f, 0.8f), 1 },
		{ "candy_wrapped_grape", 0, Color(0.7f, 0.5f, 1.0f), 1 },
		{ "candy_wrapped_lemon", 0, Color(1.0f, 0.9f, 0.35f), 1 },
		{ "candy_wrapped_orange", 0, Color(1.0f, 0.6f, 0.25f), 1 },
		{ "candy_corn", 0, Color(1.0f, 0.78f, 0.3f), 1 },
		{ "candy_chocolate_bar", 1, Color(1.0f, 0.55f, 0.35f), 5 },
		{ "candy_lollipop", 2, Color(1.0f, 0.4f, 0.45f), 25 },
		{ "candy_golden_bar", 3, Color(1.0f, 0.82f, 0.3f), 100 },
	};
	return k;
}

// Without a candy config: the variety candies in play alongside the nine classics (a missing or
// unpublished one is skipped).
const char *ICONIC[] = { "candy_gummy_bear_red", "candy_gummy_worm", "candy_peppermint", "candy_swedish_fish", "candy_jellybean_trio",
	"candy_caramel_apple", "candy_pb_cups", "candy_cane_giant", "candy_lolly_jack", "candy_golden_twist" };

// Written by the candy picker (tools/candy_picker.py): every candy model, whether it is in play, its
// tier (where it is placed: 0 everyday runs, 1 chocolate spots, 2 lollipop spots, 3 golden summits)
// and its point value.
const char *CONFIG_PATH = "res://assets/candy_config.json";

std::vector<int> by_tier[4];
bool registered = false;

int classic_index(const std::string &id) {
	for (int i = 0; i < CANDY_KIND_COUNT; ++i) {
		if (kinds()[i].id == id) {
			return i;
		}
	}
	return -1;
}

// The pools from the candy config. False when there is none (or it cannot be read).
bool load_config(AssetLibrary &lib) {
	if (!FileAccess::file_exists(CONFIG_PATH)) {
		return false;
	}
	const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(CONFIG_PATH));
	if (parsed.get_type() != Variant::DICTIONARY || Dictionary(parsed).get("candies", Variant()).get_type() != Variant::ARRAY) {
		UtilityFunctions::push_error("Trick or Treat: ", CONFIG_PATH, " is not a candy config; using the default candy.");
		return false;
	}
	const Array list = Dictionary(parsed)["candies"];
	std::vector<Kind> &k = kinds();
	for (int i = 0; i < list.size(); ++i) {
		if (list[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary e = list[i];
		if (!bool(e.get("enabled", false))) {
			continue;
		}
		const std::string id = String(e.get("id", "")).utf8().get_data();
		const AssetInfo *a = lib.get(id);
		if (!a->published) {
			continue;
		}
		const int tier = Math::clamp(int(e.get("tier", 0)), 0, 3);
		const int value = Math::max(int(e.get("value", TIER_VALUE[tier])), 1);
		const int classic = classic_index(id);
		k.push_back({ id, tier, classic >= 0 ? k[classic].glow : a->glow, value });
		by_tier[tier].push_back(int(k.size()) - 1);
	}
	UtilityFunctions::print(vformat("Candy in play (%s): %d everyday, %d chocolate, %d lollipop, %d golden", CONFIG_PATH,
			int(by_tier[0].size()), int(by_tier[1].size()), int(by_tier[2].size()), int(by_tier[3].size())));
	return true;
}
} // namespace

int candy_tier(int kind) {
	const std::vector<Kind> &k = kinds();
	return kind >= 0 && kind < int(k.size()) ? k[kind].tier : 0;
}

int candy_value(int kind) {
	const std::vector<Kind> &k = kinds();
	return kind >= 0 && kind < int(k.size()) ? k[kind].value : 1;
}

void register_candy_kinds(AssetLibrary &lib) {
	if (registered) {
		return;
	}
	registered = true;
	if (load_config(lib)) {
		return;
	}
	std::vector<Kind> &k = kinds();
	for (const char *iconic : ICONIC) {
		const std::string id = iconic;
		const AssetInfo *a = lib.get(id);
		if (a->candy_tier < 0 || !a->published) {
			continue;
		}
		bool known = false;
		for (const Kind &e : k) {
			known = known || e.id == id;
		}
		if (!known) {
			const int tier = Math::clamp(a->candy_tier, 0, 3);
			k.push_back({ id, tier, a->glow, TIER_VALUE[tier] });
		}
	}
	for (int i = 0; i < int(k.size()); ++i) {
		by_tier[k[i].tier].push_back(i);
	}
}

int candy_kind_count() {
	return int(kinds().size());
}

const std::string &candy_kind_id(int kind) {
	const std::vector<Kind> &k = kinds();
	return k[Math::clamp(kind, 0, int(k.size()) - 1)].id;
}

Color candy_glow(int kind) {
	const std::vector<Kind> &k = kinds();
	return k[Math::clamp(kind, 0, int(k.size()) - 1)].glow;
}

int candy_kind_of_tier(int tier, uint64_t r) {
	tier = Math::clamp(tier, 0, 3);
	const std::vector<int> &list = by_tier[tier];
	if (list.empty()) {
		static const int base[4] = { CANDY_PINK, CANDY_CHOCOLATE, CANDY_LOLLIPOP, CANDY_GOLDEN };
		return base[tier];
	}
	return list[size_t(r % list.size())];
}

} // namespace tot
