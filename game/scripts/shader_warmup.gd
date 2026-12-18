extends CanvasLayer
## Compile the first-use material variants in the actual gameplay viewport.
## Resource loading alone doesn't make WebGL draw (or compile) a shader.
const MONSTER := preload("res://shaders/mobile_monster.gdshader")
const TOON := preload("res://materials/toon.tres")
const TRAIL := preload("res://materials/magic_trail.tres")
const CANDY := preload("res://materials/candy.tres")
const BEAM := preload("res://shaders/candy_beam.gdshader")
var _caption: Label
var _samples: Node3D


func _ready() -> void:
	layer = 110
	process_mode = Node.PROCESS_MODE_ALWAYS
	var cover := ColorRect.new()
	cover.color = Color("#060813")
	cover.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(cover)
	var logo := TextureRect.new()
	logo.texture = preload("res://assets/ui/logo.png")
	logo.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	logo.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	cover.add_child(logo)
	logo.anchor_left = 0.1
	logo.anchor_right = 0.9
	logo.anchor_top = 0.26
	logo.anchor_bottom = 0.62
	_caption = get_parent()._display_label(32, Color("#ffbd65"))
	_caption.text = "Preparing the night..."
	_caption.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	cover.add_child(_caption)
	_caption.anchor_right = 1.0
	_caption.anchor_top = 0.68


func _input(_event: InputEvent) -> void:
	get_viewport().set_input_as_handled()


func _sample(mesh: Mesh, material: Material = null, particles := false) -> void:
	var node: GeometryInstance3D
	if particles:
		var puff := CPUParticles3D.new()
		puff.amount = 2
		puff.mesh = mesh
		puff.local_coords = true
		puff.gravity = Vector3.ZERO
		puff.initial_velocity_max = 0.0
		puff.preprocess = 0.1
		puff.process_mode = Node.PROCESS_MODE_ALWAYS
		node = puff
	else:
		var item := MeshInstance3D.new()
		item.mesh = mesh
		node = item
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	node.material_override = material
	var i := _samples.get_child_count()
	node.position = Vector3((i % 8 - 3.5) * 0.09, (floori(i / 8.0) - 1) * 0.09, -1.5)
	node.scale = Vector3.ONE * 0.06
	_samples.add_child(node)


func prepare() -> void:
	var tree := get_tree()
	var camera := get_viewport().get_camera_3d()
	if not camera or DisplayServer.get_name() == "headless":
		return
	var was_paused := tree.paused
	tree.paused = true
	_samples = Node3D.new()
	camera.add_child(_samples)
	var quad := QuadMesh.new()
	var enemy := ShaderMaterial.new()
	enemy.shader = MONSTER
	enemy.set_shader_parameter("palette", TOON.get_shader_parameter("palette"))
	enemy.set_shader_parameter("palette_emit", TOON.get_shader_parameter("palette_emit"))
	var rows := PackedVector4Array()
	for i in 32:
		rows.append_array(PackedVector4Array([Vector4(1,0,0,0), Vector4(0,1,0,0), Vector4(0,0,1,0)]))
	enemy.set_shader_parameter("pose_rows", rows)
	_sample(quad, enemy)
	_sample(quad, TRAIL)
	_sample(quad, CANDY)
	var beam := ShaderMaterial.new()
	beam.shader = BEAM
	_sample(quad, beam)
	# Use the same material and particle paths as the real fireballs, rings,
	# projectile glows, smoke and pickup effects. Leave the gameplay pools alone.
	var seen := {}
	for pool in ["Combat", "Vfx", "LooseCandy"]:
		var parent := tree.current_scene.get_node_or_null(pool)
		if not parent:
			continue
		for node in parent.get_children():
			if not (node is MeshInstance3D or node is CPUParticles3D):
				continue
			var mesh: Mesh = node.mesh
			if not mesh:
				continue
			var material: Material = node.material_override
			if not material and mesh.get_surface_count() > 0:
				material = mesh.surface_get_material(0)
			if not material or seen.has(material):
				continue
			seen[material] = true
			_sample(mesh if mesh.get_surface_count() else quad, material, node is CPUParticles3D)
	_caption.text = "Warming up the magic..."
	await RenderingServer.frame_post_draw
	# Also exercise the lighting variant used when a spell is cast.
	var lamp := OmniLight3D.new()
	lamp.position = Vector3(0, 0, -1)
	lamp.omni_range = 2.0
	_samples.add_child(lamp)
	await RenderingServer.frame_post_draw
	_samples.free()
	await RenderingServer.frame_post_draw
	tree.paused = was_paused
