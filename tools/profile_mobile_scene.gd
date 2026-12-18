extends SceneTree
## What the phone build draws, and where. Run windowed in the Compatibility renderer with the phone
## profile (Save the Town, like every scripted run):
##   --rendering-method gl_compatibility --resolution 1600x738 --script ../tools/profile_mobile_scene.gd
##   -- --seed=101 --mobile-profile [--scan-step=12] [--no-scan] [--spots-only]
## (through tools\godot_bg.ps1, so the window stays off-screen).
## Prints PROF lines:
##   SCAN   draw calls and triangles over a grid of the neighbourhood (camera only, 8 headings a point)
##   SPOT   the same at named spots (spawn, each cul-de-sac), with the player there
##   LAYER  one layer hidden at a time at the heaviest heading of a spot: what each layer costs
##   TS     a visit to the gate's cul-de-sac and back: does the load return when the player leaves?
## Counts carry over to a phone; milliseconds are this machine's (CPU-bound on a desktop card), and
## unlike the web build the desktop Compatibility renderer logs an error for every instance shader
## parameter (WebGL's limit: tools\build_web.ps1 strips them), which slows any frame that makes nodes.
## For what a frame costs in the real web build see builds\web\tools (probe_check, gl_cost, play_web).
const CAM_BACK := 8.2 # the play camera's usual place behind and above the kid
const CAM_UP := 5.6
const YAWS := 8

var scene: Node
var player: Node3D
var cam: Camera3D
var lots: Array[Node3D] = []


func _initialize() -> void:
	run.call_deferred()


func frames(n: int) -> void:
	for i in n:
		await process_frame


func look(p: Vector3, yaw: float) -> void:
	var dir := Vector3(sin(yaw), 0, cos(yaw))
	cam.global_position = p - dir * CAM_BACK + Vector3(0, CAM_UP, 0)
	cam.look_at(p + Vector3(0, 1.0, 0))


func sample(n: int) -> Dictionary:
	var s := {"calls": 0.0, "prims": 0.0, "objs": 0.0, "proc": 0.0, "phys": 0.0}
	var t0 := Time.get_ticks_usec()
	for i in n:
		await process_frame
		s.calls += Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME)
		s.prims += Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME)
		s.objs += Performance.get_monitor(Performance.RENDER_TOTAL_OBJECTS_IN_FRAME)
		s.proc += Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0
		s.phys += Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0
	for k in s:
		s[k] /= n
	s["ms"] = (Time.get_ticks_usec() - t0) / 1000.0 / n
	return s


## Eight headings round a point: the mean, and the heaviest heading.
func ring(p: Vector3, settle: int, n: int) -> Dictionary:
	var out := {"calls": 0.0, "prims": 0.0, "max_calls": 0.0, "max_prims": 0.0, "max_yaw": 0.0, "ms": 0.0}
	for i in YAWS:
		var yaw := TAU * i / YAWS
		look(p, yaw)
		await frames(settle)
		var s: Dictionary = await sample(n)
		out.calls += s.calls / YAWS
		out.prims += s.prims / YAWS
		out.ms += s.ms / YAWS
		if s.calls > out.max_calls:
			out.max_calls = s.calls
			out.max_yaw = yaw
		out.max_prims = maxf(out.max_prims, s.prims)
	return out


func level(x: float, z: float) -> float:
	var best := 1e18
	var y := 0.0
	for l in lots:
		var d := Vector2(l.global_position.x - x, l.global_position.z - z).length_squared()
		if d < best:
			best = d
			y = l.global_position.y
	return y


## Lots within `r` whose front faces the point: two on a straight street, a ring of them in a cul-de-sac.
func facing(p: Vector3, r: float) -> int:
	var n := 0
	for l in lots:
		var to := Vector3(p.x - l.global_position.x, 0, p.z - l.global_position.z)
		if to.length() < r and to.length() > 6.0 and l.global_transform.basis.z.normalized().dot(to.normalized()) > 0.85:
			n += 1
	return n


func near(p: Vector3, r: float) -> int:
	var n := 0
	for l in lots:
		if Vector2(l.global_position.x - p.x, l.global_position.z - p.z).length() < r:
			n += 1
	return n


func lights(p: Vector3) -> String:
	var a := 0
	var b := 0
	for o: OmniLight3D in scene.find_children("*", "OmniLight3D", true, false):
		if o.is_visible_in_tree():
			var d := o.global_position.distance_to(p)
			a += int(d < 32.0)
			b += int(d < 82.0)
	return "%d/%d" % [a, b]


func monsters() -> String:
	var total := 0
	var awake := 0
	var animated := 0
	for m in get_nodes_in_group("mobile_monsters"):
		total += 1
		awake += int(m.is_physics_processing())
		animated += int(m.is_processing())
	return "%d/%d/%d" % [awake, animated, total]


func stem(n: Node) -> String:
	var s := str(n.name).lstrip("@")
	var cut := s.length()
	for i in s.length():
		if s[i] in "0123456789@":
			cut = i
			break
	return s.substr(0, cut)


func build_layers() -> Dictionary:
	var L := {}
	var add := func(key: String, n: Node) -> void:
		if not L.has(key):
			L[key] = []
		L[key].append(n)
	var kinds := {}
	for hood in scene.find_children("*", "NeighborhoodGenerator", true, false):
		var w := hood.get_node_or_null("World")
		if w == null:
			continue
		for c in w.get_children():
			var key := "props (one node each)"
			var nm := str(c.name)
			if c is OmniLight3D or c is StaticBody3D or not (c is Node3D):
				continue
			if c.get_class() == "CandyField":
				key = "candy (pieces, outlines, beams)"
			elif c is MeshInstance3D and (nm.begins_with("Lot") or nm.begins_with("Awning")):
				key = "houses (lot meshes)"
			elif c is MeshInstance3D and (nm == "Street" or nm == "Boundary" or nm == "Ground"):
				key = "street and boundary"
			elif c is MultiMeshInstance3D:
				key = "strings, scatter, grass (multimesh)"
			elif c is Label3D:
				key = "shop signs (Label3D)"
			elif c.find_children("*", "OmniLight3D", true, false).size() > 0 and c.find_children("*", "MeshInstance3D", true, false).is_empty():
				continue # the lights' own root
			kinds[key + " < " + c.get_class() + ":" + stem(c)] = kinds.get(key + " < " + c.get_class() + ":" + stem(c), 0) + 1
			add.call(key, c)
	var names := kinds.keys()
	names.sort()
	for k in names:
		print("PROF KIND ", k, " x", kinds[k])
	for n in scene.find_children("Beams", "MultiMeshInstance3D", true, false):
		add.call("candy beams only", n)
	for n in scene.find_children("*", "OmniLight3D", true, false):
		add.call("omni lights (all)", n)
	for n in scene.find_children("* Infestation", "Node3D", true, false):
		add.call("infestation (nests, vines, gate, monsters)", n)
	for n in get_nodes_in_group("mobile_monsters"):
		add.call("monsters only", n)
	for n in scene.find_children("Chunk_*", "Node3D", true, false):
		add.call("open-world chunks (terrain, forest)", n)
	for n in scene.find_children("*", "CPUParticles3D", true, false) + scene.find_children("*", "GPUParticles3D", true, false):
		add.call("particles", n)
	add.call("sky (clouds, bats)", scene.get_node("StormSky"))
	add.call("player", player)
	for n in scene.get_node("PostFX").find_children("*", "CanvasLayer", true, false):
		add.call("post fx (tone, vignette)", n)
	add.call("HUD", scene.get_node("HUD"))
	return L


func hide_layer(nodes: Array) -> Array:
	var was := []
	for n in nodes:
		was.append(n.visible)
		n.visible = false
	return was


func show_layer(nodes: Array, was: Array) -> void:
	for i in nodes.size():
		nodes[i].visible = was[i]


func breakdown(label: String, p: Vector3, yaw: float, L: Dictionary) -> void:
	look(p, yaw)
	await frames(20)
	var base: Dictionary = await sample(120)
	print("PROF LAYER %s | baseline | calls %.0f | tris %.0f | objects %.0f | frame %.2f ms" % [label, base.calls, base.prims, base.objs, base.ms])
	var keys := L.keys()
	keys.sort()
	for key in keys:
		var was := hide_layer(L[key])
		await frames(8)
		var s: Dictionary = await sample(90)
		show_layer(L[key], was)
		print("PROF LAYER %s | %s (%d nodes) | calls -%.0f | tris -%.0f | frame -%.2f ms" % [label, key, L[key].size(), base.calls - s.calls, base.prims - s.prims, base.ms - s.ms])
	# The candy's outline is a second pass of the same material, not a node.
	var mats := {}
	for f in scene.find_children("*", "CandyField", true, false):
		for c in f.get_children():
			if c is MultiMeshInstance3D and c.material_override and c.material_override.next_pass:
				mats[c.material_override] = c.material_override.next_pass
	for m in mats:
		m.next_pass = null
	await frames(8)
	var o: Dictionary = await sample(90)
	for m in mats:
		m.next_pass = mats[m]
	print("PROF LAYER %s | candy outline pass only | calls -%.0f | tris -%.0f | frame -%.2f ms" % [label, base.calls - o.calls, base.prims - o.prims, base.ms - o.ms])
	await frames(8)
	var again: Dictionary = await sample(120)
	print("PROF LAYER %s | baseline again | calls %.0f | tris %.0f | frame %.2f ms" % [label, again.calls, again.prims, again.ms])


func put_player(p: Vector3) -> void:
	player.global_position = p + Vector3(0, 0.6, 0)
	if "velocity" in player:
		player.velocity = Vector3.ZERO


func run() -> void:
	var args := OS.get_cmdline_user_args()
	var step := 12.0
	for a in args:
		if a.begins_with("--scan-step="):
			step = float(a.trim_prefix("--scan-step="))
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	scene = current_scene
	var settings = root.get_node("Settings")
	assert(settings._mobile_display)
	# Scripted runs skip saved preferences; apply the phone defaults the way a phone boot does (but
	# not _apply_display: it would centre this off-screen window on the desktop).
	settings._apply_resolution_scale()
	settings._apply_scene()
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = 0
	await frames(700)
	player = scene.get_node("Player")
	var game_cam := root.get_camera_3d()
	cam = Camera3D.new()
	cam.fov = game_cam.fov
	cam.near = game_cam.near
	cam.far = game_cam.far
	cam.keep_aspect = game_cam.keep_aspect
	scene.add_child(cam)
	cam.make_current()
	print("PROF INFO renderer=", RenderingServer.get_current_rendering_method(), " adapter=", RenderingServer.get_video_adapter_name(),
		" window=", root.size, " scale=", root.scaling_3d_scale, " msaa=", root.msaa_3d, " far=", cam.far, " fov=", cam.fov,
		" physics_tps=", Engine.physics_ticks_per_second)
	for n in scene.find_children("Lot*", "MeshInstance3D", true, false):
		lots.append(n)
	var spawn: Vector3 = player.global_position
	spawn.y = level(spawn.x, spawn.z)
	# The travel gate is the infestation's first mesh; in a neighbourhood it stands on a cul-de-sac's island.
	var gate := spawn
	for n in scene.find_children("* Infestation", "Node3D", true, false):
		for c in n.get_children():
			if c is MeshInstance3D:
				gate = c.global_position
				break
	var L := build_layers()

	# ---- the cul-de-sacs: grid points most lots face
	var lo := Vector3(1e9, 0, 1e9)
	var hi := Vector3(-1e9, 0, -1e9)
	for l in lots:
		lo = Vector3(minf(lo.x, l.global_position.x), 0, minf(lo.z, l.global_position.z))
		hi = Vector3(maxf(hi.x, l.global_position.x), 0, maxf(hi.z, l.global_position.z))
	var bulbs: Array[Vector3] = []
	var cands := []
	var x := lo.x
	while x <= hi.x:
		var z := lo.z
		while z <= hi.z:
			var p := Vector3(x, level(x, z), z)
			cands.append([facing(p, 34.0), p])
			z += 4.0
		x += 4.0
	cands.sort_custom(func(a, b): return a[0] > b[0])
	for c in cands:
		if c[0] < 5:
			break
		var far_enough := true
		for b in bulbs:
			far_enough = far_enough and b.distance_to(c[1]) > 45.0
		if far_enough:
			bulbs.append(c[1])
	print("PROF INFO lots=", lots.size(), " spawn=", spawn.snapped(Vector3.ONE * 0.1), " gate=", gate.snapped(Vector3.ONE * 0.1),
		" (lots facing it ", facing(gate, 34.0), ") cul-de-sac candidates=", bulbs.size())

	# ---- SCAN: the whole neighbourhood from the play camera's height, the player left at the spawn
	var rows := []
	if not args.has("--no-scan"):
		x = lo.x - 12.0
		while x <= hi.x + 12.0:
			var z := lo.z - 12.0
			while z <= hi.z + 12.0:
				var p := Vector3(x, level(x, z), z)
				if near(p, 45.0) > 0:
					var r: Dictionary = await ring(p, 2, 1)
					rows.append([r.max_calls, r.calls, r.max_prims, r.prims, p, facing(p, 34.0), near(p, 40.0)])
				z += step
			x += step
		rows.sort_custom(func(a, b): return a[0] > b[0])
		var mean_calls := 0.0
		var mean_prims := 0.0
		for r in rows:
			mean_calls += r[1] / rows.size()
			mean_prims += r[3] / rows.size()
		print("PROF SCAN points=%d | mean calls %.0f | mean tris %.0f | median heaviest-heading calls %.0f | p90 %.0f | worst %.0f" % [
			rows.size(), mean_calls, mean_prims, rows[rows.size() / 2][0], rows[rows.size() / 10][0], rows[0][0]])
		for i in mini(12, rows.size()):
			var r = rows[i]
			print("PROF SCAN top%d at %s | heaviest heading calls %.0f tris %.0f | all-heading mean calls %.0f tris %.0f | lots facing %d | lots within 40 m %d" % [
				i + 1, str(r[4].snapped(Vector3.ONE * 0.1)), r[0], r[2], r[1], r[3], r[5], r[6]])
		# Does the load follow the ring of houses?
		for band in [[0, 2], [3, 4], [5, 99]]:
			var n := 0
			var c := 0.0
			var t := 0.0
			for r in rows:
				if r[5] >= band[0] and r[5] <= band[1]:
					n += 1
					c += r[0]
					t += r[2]
			if n > 0:
				print("PROF SCAN lots facing %d-%d | points %d | mean heaviest-heading calls %.0f tris %.0f" % [band[0], band[1], n, c / n, t / n])

	# ---- SPOT: the player at each place
	var spots := {"spawn": spawn, "gate cul-de-sac": gate}
	for i in bulbs.size():
		# (not the next neighbourhood's: going there loads it, which is another measurement)
		if bulbs[i].distance_to(gate) > 30.0 and bulbs[i].distance_to(spawn) < 260.0:
			spots["cul-de-sac %d" % (i + 1)] = bulbs[i]
	if not rows.is_empty():
		spots["scan's worst point"] = rows[0][4]
	var heaviest := {}
	for name in spots:
		var p: Vector3 = spots[name]
		put_player(p)
		look(p, 0.0)
		await frames(240) # monsters wake, candy and ranges settle
		var r: Dictionary = await ring(p, 6, 30)
		heaviest[name] = r.max_yaw
		print("PROF SPOT %s at %s | mean calls %.0f tris %.0f frame %.2f ms | heaviest heading calls %.0f tris %.0f | lots facing %d, within 40 m %d | lights within 32/82 m %s | monsters awake/animated/all %s" % [
			name, str(p.snapped(Vector3.ONE * 0.1)), r.calls, r.prims, r.ms, r.max_calls, r.max_prims, facing(p, 34.0), near(p, 40.0), lights(p), monsters()])

	if args.has("--spots-only"):
		print("PROF done")
		quit()
		return

	# ---- LAYER: what each layer costs at the spawn and at the gate's cul-de-sac
	var heavy := "gate cul-de-sac"
	for name in ["spawn", heavy]:
		put_player(spots[name])
		look(spots[name], heaviest[name])
		await frames(240)
		await breakdown(name, spots[name], heaviest[name], L)

	# ---- TS: spawn, the gate's cul-de-sac for 25 s, the spawn again for 40 s
	put_player(spawn)
	look(spawn, heaviest["spawn"])
	await frames(300)
	var t0 := Time.get_ticks_msec()
	var phase := 0
	var where := "spawn (before)"
	while true:
		var t := (Time.get_ticks_msec() - t0) / 1000.0
		if phase == 0 and t > 6.0:
			phase = 1
			where = "gate cul-de-sac"
			put_player(gate)
		elif phase == 1 and t > 31.0:
			phase = 2
			where = "spawn (after)"
			put_player(spawn)
		elif phase == 2 and t > 71.0:
			break
		look(player.global_position, heaviest["spawn"] if phase != 1 else heaviest[heavy])
		var s: Dictionary = await sample(60)
		print("PROF TS %5.1f s | %s | calls %.0f | tris %.0f | frame %.2f ms | process %.2f ms | physics %.2f ms | monsters awake/animated/all %s | nodes %d | objects %d" % [
			t, where, s.calls, s.prims, s.ms, s.proc, s.phys, monsters(), Performance.get_monitor(Performance.OBJECT_NODE_COUNT),
			Performance.get_monitor(Performance.OBJECT_COUNT)])
		await create_timer(1.6).timeout
	print("PROF done")
	quit()
