#pragma once
// Every kind of candy in the game: the nine classic kinds (CandyKind) first, the tier markers placement
// works with, then the candies in play. Those come from res://assets/candy_config.json (the candy
// picker, tools/candy_picker.py: which models, each one's tier and point value) or, without it, are the
// classics plus ten iconic variety candies from the catalog. The tier says where a candy is placed and
// how big a fuss its pickup makes: 0 everyday, 1 chocolate-class, 2 lollipop-class, 3 golden.
// Placement picks the tier; the kind within the tier is chosen per piece.

#include <godot_cpp/variant/color.hpp>

#include <cstdint>
#include <string>

namespace tot {

class AssetLibrary;

// Reads the variety candies from the loaded catalog (once; later calls are no-ops).
void register_candy_kinds(AssetLibrary &lib);
int candy_kind_count();
const std::string &candy_kind_id(int kind);
godot::Color candy_glow(int kind);
// A kind of the given tier, chosen by `r` (any well-mixed random number).
int candy_kind_of_tier(int tier, uint64_t r);

} // namespace tot
