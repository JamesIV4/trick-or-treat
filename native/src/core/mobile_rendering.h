#pragma once

#include <godot_cpp/classes/project_settings.hpp>

namespace tot {
// Settings decides once at startup, including for iPads reporting a desktop user agent.
inline bool mobile_rendering() {
	return godot::ProjectSettings::get_singleton()->get_setting("game/mobile_rendering", false);
}
}
