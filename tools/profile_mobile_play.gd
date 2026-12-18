extends SceneTree
## What a phone-sized frame costs while the game is actually played: the review bot walks Save the
## Town on the phone profile, fighting, ringing doorbells and picking up candy, and every second of
## game time is logged. Run windowed, off-screen (tools\godot_bg.ps1):
##   --fixed-fps 46 --rendering-method gl_compatibility --resolution 1600x738
##   --script ../tools/profile_mobile_play.gd -- --seed=101 --mobile-profile --autopilot=400
## --fixed-fps gives every frame 1/46 s of game time (a phone's frame: about 1.3 physics steps) and,
## with vsync off, frames run back to back, so a frame's wall time is the work it took.
## Prints PLAY lines (one a game second), a PLAY HITCH line for every frame over 20 ms saying which
## nodes that frame made, and a PLAY SUMMARY. Counts carry over to a phone;
## milliseconds are this machine's, to be read against each other. The steady frame is sound; the
## stalls are overstated: the desktop Compatibility renderer logs an error for every instance shader
## parameter (the web build has none), so a frame that makes props, monsters or a closing porch's glow
## also writes pages of log. builds\web\tools\play_web.cjs times the same bot in the real web build.
const FPS := 46
const HITCH_MS := 20.0


func stem(n: Node) -> String:
	var s := str(n.name).lstrip("@")
	for i in s.length():
		if s[i] in "0123456789@":
			return s.substr(0, i)
	return s


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var seconds := 60.0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--autopilot="):
			seconds = float(a.trim_prefix("--autopilot="))
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	var scene := current_scene
	var settings = root.get_node("Settings")
	assert(settings._mobile_display)
	settings._apply_resolution_scale()
	settings._apply_scene()
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = 0
	var player: Node3D = scene.get_node("Player")
	var field: Node = null
	var rows := [] # [mean ms, worst ms, calls, tris, awake, near, nodes, t, position]
	var spans := PackedFloat32Array()
	var frame := 0
	var last := Time.get_ticks_usec()
	var stats0 := Vector2i.ZERO
	var skip := false
	var known := {}
	var nodes_before := 0.0
	var causes := {} # what a hitch frame made -> [frames, ms]
	var hitch_seconds := {}
	while frame < int((seconds - 2.0) * FPS):
		await process_frame
		Engine.time_scale = 1.0 # the bot plays at double speed; a phone does not
		var now := Time.get_ticks_usec()
		var span := (now - last) / 1000.0
		var nodes_now := Performance.get_monitor(Performance.OBJECT_NODE_COUNT)
		if not skip:
			spans.append(span)
			if frame == FPS * 12:
				for n in scene.find_children("*", "", true, false):
					known[n.get_instance_id()] = true
				skip = true
			elif frame > FPS * 12 and span > HITCH_MS:
				# What did this frame make? (the scan is slow: the next frame is not timed)
				var fresh := {}
				for n in scene.find_children("*", "", true, false):
					if not known.has(n.get_instance_id()):
						known[n.get_instance_id()] = true
						var k := n.get_class() + " in " + stem(n.get_parent())
						fresh[k] = fresh.get(k, 0) + 1
				var top := "nothing new"
				var most := 0
				for k in fresh:
					if fresh[k] > most:
						most = fresh[k]
						top = k
				if not causes.has(top):
					causes[top] = [0, 0.0]
				causes[top][0] += 1
				causes[top][1] += span
				hitch_seconds[frame / FPS] = true
				if causes[top][0] <= 6:
					print("PLAY HITCH t=%d s | %.0f ms | nodes %+d | made: %s" % [frame / FPS, span, nodes_now - nodes_before, str(fresh).left(260)])
				skip = true
		else:
			skip = false
		nodes_before = nodes_now
		last = Time.get_ticks_usec()
		frame += 1
		if frame % FPS != 0 or frame < FPS * 12: # the first seconds build the world
			if frame < FPS * 12:
				spans.clear()
			continue
		var awake := 0
		var near := 0
		var total := 0
		for m in get_nodes_in_group("mobile_monsters"):
			total += 1
			if m.is_physics_processing():
				awake += 1
				near += int(m.global_position.distance_to(player.global_position) < 14.0)
		var mean := 0.0
		var worst := 0.0
		for s in spans:
			mean += s / spans.size()
			worst = maxf(worst, s)
		rows.append([mean, worst, Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),
			Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME), awake, near,
			Performance.get_monitor(Performance.OBJECT_NODE_COUNT), frame / FPS, player.global_position])
		if field == null:
			var fields := scene.find_children("*", "CandyField", true, false)
			if not fields.is_empty():
				field = fields[0]
				stats0 = field.draw_list_stats()
		print("PLAY t=%3d s | frame %.2f ms, slowest %.1f | calls %d | tris %dk | monsters awake %d (within 14 m %d) of %d | nodes %d | at %s" % [
			frame / FPS, mean, worst, rows[-1][2], roundi(rows[-1][3] / 1000.0), awake, near, total, rows[-1][6], str(player.global_position.snapped(Vector3.ONE))])
		spans.clear()
		skip = true # this frame carried the logging
		last = Time.get_ticks_usec()
	# ---- summary
	var means := []
	for r in rows:
		means.append(r[0])
	means.sort()
	print("PLAY SUMMARY seconds=%d | frame median %.2f ms, p90 %.2f, p99 %.2f, worst second %.2f | slowest single frame %.1f ms" % [
		rows.size(), means[means.size() / 2], means[means.size() * 9 / 10], means[mini(means.size() * 99 / 100, means.size() - 1)], means[-1],
		rows.map(func(r): return r[1]).max()])
	for band in [[0, 0], [1, 2], [3, 5], [6, 99]]:
		var n := 0
		var ms := 0.0
		var calls := 0.0
		var tris := 0.0
		for r in rows:
			if r[5] >= band[0] and r[5] <= band[1]:
				n += 1
				ms += r[0]
				calls += r[2]
				tris += r[3]
		if n > 0:
			print("PLAY SUMMARY awake monsters within 14 m %d-%d | seconds %d | frame %.2f ms | calls %.0f | tris %.0fk" % [band[0], band[1], n, ms / n, calls / n, tris / n / 1000.0])
	var by_cost := rows.duplicate()
	by_cost.sort_custom(func(a, b): return a[0] > b[0])
	for i in mini(8, by_cost.size()):
		var r = by_cost[i]
		print("PLAY SUMMARY heavy second t=%d | frame %.2f ms, slowest %.1f | calls %d | tris %dk | awake %d (near %d) | nodes %d | at %s" % [
			r[7], r[0], r[1], r[2], roundi(r[3] / 1000.0), r[4], r[5], r[6], str(r[8].snapped(Vector3.ONE))])
	var keys := causes.keys()
	keys.sort_custom(func(a, b): return causes[a][1] > causes[b][1])
	var all_ms := 0.0
	var all_n := 0
	for k in keys:
		all_ms += causes[k][1]
		all_n += causes[k][0]
	var played_ms := 0.0
	for r in rows:
		played_ms += r[0] * FPS
	print("PLAY SUMMARY frames over %d ms: %d in %d s (in %d of the seconds), %.0f ms in all, %.0f%% of the wall time" % [
		HITCH_MS, all_n, rows.size(), hitch_seconds.size(), all_ms, 100.0 * all_ms / maxf(played_ms, 1.0)])
	for i in mini(14, keys.size()):
		print("PLAY SUMMARY hitch frames that made mostly [%s]: %d frames, %.0f ms each, %.0f ms in all" % [keys[i], causes[keys[i]][0], causes[keys[i]][1] / causes[keys[i]][0], causes[keys[i]][1]])
	if field and is_instance_valid(field):
		var st: Vector2i = field.draw_list_stats() - stats0
		print("PLAY SUMMARY candy draw lists remade %d times in %d s (%.1f a second), %.0f microseconds each, %.3f ms a frame" % [
			st.x, rows.size(), float(st.x) / rows.size(), float(st.y) / maxf(st.x, 1), st.y / 1000.0 / (rows.size() * FPS)])
	print("PLAY done")
	quit()
