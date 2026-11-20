#pragma once
// A reusable health bar: a rounded pill billboarded over something's head (docs/design/defend-town-hall.md,
// section 3, "Health bars"). Monsters in Defend Town Hall use it today; the Town Hall, barricades and decoys use
// the same one later. A plain class that owns one MeshInstance3D (nothing to register): one quad, one shared
// shader, the fill, the trailing "just lost" chunk, the hit flash and the fade all drawn from per-instance
// shader parameters, so any number of bars share a single material.
//
//   Ref<ShaderMaterial> mat = HealthBar::make_material();      // once, kept by the owner of the bars
//   HealthBar bar;
//   bar.attach(node, mat, Vector3(0, 2.2f, 0), 1.0f, HealthBar::ALWAYS);
//   bar.set_value(hp, max_hp);  ...  bar.update(dt);             // every frame (or whenever it changes)
//   bar.detach();                                                // or let the parent free the node

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace tot {

class HealthBar {
public:
	enum Show {
		ALWAYS, // whenever it has hit points left (Big, Huge, Boss; the hall; barricades)
		WHEN_HURT, // only while hurt and still alive (Normal monsters)
	};
	// Fill colours: monsters, bosses, the hall and things the player built.
	static godot::Color monster_fill() { return godot::Color(1.0f, 0.4f, 0.3f); }
	static godot::Color boss_fill() { return godot::Color(0.86f, 0.38f, 1.0f); }
	static godot::Color hall_fill() { return godot::Color(0.45f, 1.0f, 0.7f); }
	static godot::Color friendly_fill() { return godot::Color(1.0f, 0.8f, 0.35f); }

	// The shared material (one shader for every bar). Keep the Ref for as long as bars use it.
	static godot::Ref<godot::ShaderMaterial> make_material();

	// Builds the bar under `parent`, its centre at `offset` (parent-local metres), `width` metres wide (the
	// height follows: 0.16 of the width, 0.11 to 0.26 m). Replaces any bar this object already had.
	void attach(godot::Node3D *parent, const godot::Ref<godot::Material> &material, const godot::Vector3 &offset, float width, Show show,
			const godot::Color &fill = monster_fill());
	void detach(); // frees the node (safe to call twice, or after the parent freed it)
	// The value it shows. A drop flashes the bar and leaves a pale chunk that drains after a moment.
	void set_value(float hp, float max_hp);
	// Animates the drain, the flash and the fade in and out; call every frame while attached.
	void update(float dt);
	void set_offset(const godot::Vector3 &offset);
	void set_show(Show show) { show_ = show; }
	void set_fill(const godot::Color &c);
	// Thin notches every 1 / segments of the bar (a boss's long bar reads in chunks; 0: none).
	void set_segments(int segments);
	// Hidden whatever the value (the owner died or vanished).
	void set_hidden(bool hidden) { hidden_ = hidden; }

	bool attached() const { return node_ != nullptr; }
	// Wants to be seen (by its rule): ALWAYS while hp > 0, WHEN_HURT while 0 < hp < max. The fade follows.
	bool shown() const;
	float fraction() const { return max_ > 0.0f ? hp_ / max_ : 0.0f; }
	float width() const { return width_; }
	godot::MeshInstance3D *node() const { return node_; }

private:
	void push();
	godot::MeshInstance3D *node_ = nullptr;
	uint64_t node_id_ = 0; // (to tell whether the parent already freed it)
	Show show_ = ALWAYS;
	float hp_ = 1.0f, max_ = 1.0f, shown_fill_ = 1.0f, trail_ = 1.0f, trail_hold_ = 0.0f, flash_ = 0.0f, alpha_ = 0.0f;
	float width_ = 1.0f, height_ = 0.2f;
	bool hidden_ = false, dirty_ = true;
};

} // namespace tot
