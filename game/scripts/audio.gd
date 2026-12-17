extends Node
## Plays the FM-rendered sound effects (art/tools/make_sfx.py) and the night's music (MUSIC_TRACKS,
## brought in by art/tools/import_music.py). Any sound effect can be replaced without touching code:
## a file named after it in res://assets/sfx_custom/ (.ogg, .wav or .mp3) wins over the generated
## one, and mix.json there holds per-sound volume trims in dB ("music" trims every track). The
## Sound Board editor panel (addons/sound_board) manages both.

const SFX := ["candy", "chocolate", "lollipop", "golden", "combo", "treats", "jump", "flap", "bounce",
	"land", "pound", "step_a", "step_b", "doorbell", "cleared", "night_bell", "thunder",
	"fire", "blast", "hit", "hit_kill", "fizzle", "hurt", "spill", "telegraph", "monster_pop",
	"nest_break", "vine_burn", "throw", "puff", "spawn", "freed", "menu", "denied", "purchase",
	"teleport", "car_summon", "car_on", "car_off", "car_bump"]
const CUSTOM_DIR := "res://assets/sfx_custom/"
# Voices: a shared pool. A new sound takes a free voice; with none free it replaces the least
# important, oldest sound still playing, and is dropped only if everything playing matters more.
# A sound that is already playing many times over reuses its own oldest copy instead of crowding
# out everything else (footsteps, hits and candy chimes in a busy moment).
const VOICES := 40
const PRIORITY := {
	"combo": 3, "freed": 3, "cleared": 3, "purchase": 3, "doorbell": 3, "treats": 3, "nest_break": 3,
	"hurt": 3, "teleport": 3, "golden": 3, "menu": 3, "denied": 3, "car_summon": 3, "night_bell": 3,
	"lollipop": 2, "chocolate": 2, "spill": 2, "blast": 2, "hit_kill": 2, "monster_pop": 2, "vine_burn": 2,
	"pound": 2, "car_on": 2, "car_off": 2,
	"step_a": 0, "step_b": 0, "telegraph": 0, "spawn": 0, "throw": 0, "fizzle": 0, "land": 0,
}
const MAX_SAME := {
	"step_a": 2, "step_b": 2, "land": 2, "jump": 2, "flap": 2, "spawn": 2, "telegraph": 3,
	"throw": 3, "puff": 3, "fizzle": 3, "bounce": 3, "thunder": 2, "combo": 3,
}
const DEFAULT_MAX_SAME := 5
const PICKUP_GAP := 0.07
# The night's music: these tracks in a shuffled order, every one played before any repeats and never
# the same one twice in a row. While a track plays, the next one is already loaded onto a second
# player, so it starts the moment the current one ends. (The old generated tune,
# assets/music/neighborhood.wav, is no longer played or exported.)
const MUSIC_TRACKS := [
	"res://assets/music/tracks/track_1.ogg", "res://assets/music/tracks/track_2.ogg",
	"res://assets/music/tracks/track_3.ogg", "res://assets/music/tracks/track_4.ogg",
	"res://assets/music/tracks/track_5.ogg", "res://assets/music/tracks/track_6.ogg",
	"res://assets/music/tracks/track_7.ogg", "res://assets/music/tracks/track_8.ogg",
]
const MUSIC_DB := -9.0

var _streams := {}
var _pool: Array[AudioStreamPlayer] = []
var _voice_sound: Array[String] = [] # what each voice last started
var _voice_prio: Array[int] = []
var _voice_t: Array[float] = [] # when it started (seconds)
var _last_pickup := -1.0
var _last_rank := 0
var _music: AudioStreamPlayer # the track playing now; ducks and fades act on this one
var _music_next: AudioStreamPlayer # holds the next track, loaded before it is needed
var _next_path := "" # the track on _music_next, or still loading for it
var _next_loading := false
var _next_t0 := 0
var _music_on := false # between start_music and stop_music, a finished track hands over to the next
var _music_fade: Tween
var _music_tail := -1.0 # tests (--music-tail=S): every track starts S seconds before its end
var _music_waiting := false # web: the night's first track waits for the frame rate to settle
var _calm_frames := 0
var _wait_frames := 0
var _logged_mixer := false
var _mix := {} # sound name -> volume trim (dB) from the Sound Board


func _ready() -> void:
	for name in SFX:
		var s := sound_stream(name)
		if s:
			_streams[name] = s
	if FileAccess.file_exists(CUSTOM_DIR + "mix.json"):
		var parsed = JSON.parse_string(FileAccess.get_file_as_string(CUSTOM_DIR + "mix.json"))
		if parsed is Dictionary:
			_mix = parsed
	for i in VOICES:
		var p := AudioStreamPlayer.new()
		p.bus = "SFX" # the Options menu's volumes (scripts/settings.gd makes the buses)
		add_child(p)
		_pool.append(p)
		_voice_sound.append("")
		_voice_prio.append(0)
		_voice_t.append(0.0)
	# A limiter on the master bus keeps busy moments (fights, candy bursts) from clipping.
	if AudioServer.get_bus_effect_count(0) == 0:
		var limiter := AudioEffectHardLimiter.new()
		limiter.ceiling_db = -0.5
		AudioServer.add_bus_effect(0, limiter)
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--music-tail="):
			_music_tail = arg.get_slice("=", 1).to_float()
	_music = _make_music_player()
	_music_next = _make_music_player()
	_warm_next_track() # the night's first track, ready by the time the world starts


## The stream a sound plays: a custom file if one has been assigned, else the generated one.
static func sound_stream(name: String) -> AudioStream:
	for ext: String in ["ogg", "wav", "mp3"]:
		var custom := CUSTOM_DIR + name + "." + ext
		if ResourceLoader.exists(custom):
			return load(custom)
	var path := "res://assets/sfx/%s.wav" % name
	return load(path) if ResourceLoader.exists(path) else null


func _exit_tree() -> void:
	# A track loaded for a night that never came goes back on top of the shuffle.
	if _next_path != "":
		var bag: Array = Engine.get_meta("music_bag", [])
		bag.push_back(_next_path)
		Engine.set_meta("music_bag", bag)
		if _next_loading:
			ResourceLoader.load_threaded_get(_next_path)
	# Let go of every playing stream before teardown (otherwise they are reported as leaked at exit).
	for p in _pool + [_music, _music_next]:
		p.stop()
		p.stream = null


func _make_music_player() -> AudioStreamPlayer:
	var p := AudioStreamPlayer.new()
	p.bus = "Music"
	p.volume_db = _music_db()
	# In the browser Godot plays sounds as Web Audio samples by default. A sample is decoded whole, in
	# one go, on the page's only thread when it first plays (measured: a 110-130 ms freeze per track),
	# and no script call releases a decoded sample (about 35 MB per track; 290 MB of JS heap after
	# seven tracks). So the music streams: Godot decodes it a little at a time in its own mixer, and the
	# next track is warmed by loading it ahead. The threaded web build (build_web.ps1 -Threads) mixes
	# on its own thread, so a long frame never reaches the music. Without threads the mixer runs on the
	# page's main thread between frames, and a bigger output buffer (audio/driver/output_latency.web
	# in project.godot) carries it over frames up to about 300 ms.
	if OS.has_feature("web"):
		if not _logged_mixer:
			_logged_mixer = true
			print("music: streamed, %s" % ("mixed on its own thread" if OS.has_feature("threads") else "mixed between frames (no threads)"))
		p.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	p.finished.connect(_on_music_finished.bind(p))
	add_child(p)
	return p


func _music_db() -> float:
	return MUSIC_DB + float(_mix.get("music", 0.0))


## The next track in the shuffled order. The order is kept on Engine, so it carries over the scene
## reload between nights.
static func _draw_track() -> String:
	var bag: Array = Engine.get_meta("music_bag", [])
	if bag.is_empty():
		bag = MUSIC_TRACKS.duplicate()
		bag.shuffle()
		if bag.size() > 1 and bag.back() == Engine.get_meta("music_last", ""):
			bag.push_front(bag.pop_back()) # never the same track twice in a row
	var path: String = bag.pop_back()
	Engine.set_meta("music_bag", bag)
	Engine.set_meta("music_last", path)
	return path


## Starts loading the next track in the background; _process hands it to the idle player.
func _warm_next_track() -> void:
	_next_path = _draw_track()
	_next_t0 = Time.get_ticks_usec()
	_next_loading = ResourceLoader.load_threaded_request(_next_path, "AudioStream") == OK
	set_process(true)


func _process(delta: float) -> void:
	if _music_waiting:
		_calm_frames = _calm_frames + 1 if delta < 0.1 else 0
		_wait_frames += 1
		if _calm_frames >= 20 or _wait_frames >= 240:
			_music_waiting = false
			_play_next_track()
	if _next_loading and ResourceLoader.load_threaded_get_status(_next_path) != ResourceLoader.THREAD_LOAD_IN_PROGRESS:
		_finish_warming()
	if not _next_loading and not _music_waiting:
		set_process(false)


## Puts the next track on the idle player.
func _finish_warming() -> void:
	var stream: AudioStream = ResourceLoader.load_threaded_get(_next_path) if _next_loading else load(_next_path)
	_next_loading = false
	_music_next.stream = stream
	print("music: next %s ready (loaded in %.0f ms)" % [_next_path.get_file(), (Time.get_ticks_usec() - _next_t0) / 1000.0])


func _on_music_finished(player: AudioStreamPlayer) -> void:
	if player == _music and _music_on:
		_play_next_track()


## Swaps to the waiting player and starts its track, then starts readying the one after.
func _play_next_track() -> void:
	if _next_loading:
		_finish_warming() # the track ended before the next had finished loading: wait for it here
	print("music: playing %s" % _next_path.get_file())
	var p := _music_next
	_music_next = _music
	_music = p
	_music.volume_db = _music_db()
	var from := 0.0
	if _music_tail > 0.0 and _music.stream:
		from = maxf(0.0, _music.stream.get_length() - _music_tail)
	_music.play(from)
	_next_path = ""
	_warm_next_track.call_deferred()


func _play(name: String, pitch := 1.0, volume_db := 0.0) -> void:
	if not _streams.has(name):
		return
	var p := _voice_for(name)
	if p == null:
		return # every voice is busy with something more important
	p.stream = _streams[name]
	p.pitch_scale = pitch
	p.volume_db = volume_db + float(_mix.get(name, 0.0))
	p.play()


## Picks the voice for a new sound (see the notes at VOICES).
func _voice_for(name: String) -> AudioStreamPlayer:
	var now := Time.get_ticks_msec() / 1000.0
	var prio: int = PRIORITY.get(name, 1)
	var cap: int = MAX_SAME.get(name, DEFAULT_MAX_SAME)
	var same := 0
	var oldest_same := -1
	var free := -1
	var victim := -1
	for i in VOICES:
		if not _pool[i].playing:
			if free < 0:
				free = i
			continue
		if _voice_sound[i] == name:
			same += 1
			if oldest_same < 0 or _voice_t[i] < _voice_t[oldest_same]:
				oldest_same = i
		if victim < 0 or _voice_prio[i] < _voice_prio[victim] or (_voice_prio[i] == _voice_prio[victim] and _voice_t[i] < _voice_t[victim]):
			victim = i
	var pick := -1
	if same >= cap:
		pick = oldest_same
	elif free >= 0:
		pick = free
	elif victim >= 0 and _voice_prio[victim] <= prio:
		pick = victim
	if pick < 0:
		return null
	_voice_sound[pick] = name
	_voice_prio[pick] = prio
	_voice_t[pick] = now
	return _pool[pick]

func start_music() -> void:
	# Trailer clips recorded one shot at a time get one continuous music bed laid under them later.
	if OS.get_cmdline_user_args().has("--cine-no-music"):
		return
	_music_on = true
	if _music_fade:
		_music_fade.kill() # a fade-out still running: the music carries on instead
		_music_fade = null
	if _music.playing or _music_waiting:
		_music.volume_db = _music_db()
	elif OS.has_feature("web") and not OS.has_feature("threads"):
		# The page's frames come in 200-500 ms lumps for a moment after a world is built, and without
		# threads the web mixer runs between frames: a track begun then stutters. It waits for 20 steady
		# frames. (The threaded build mixes on its own thread and starts at once.)
		_music_waiting = true
		_calm_frames = 0
		_wait_frames = 0
		set_process(true)
	else:
		_play_next_track()
	# Tests (--music-restart=S): S seconds in, end the night's music and reload the scene once, the way
	# a new night does, to check the fade-out and the hand-over to the next night's first track.
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--music-stall="): # tests: hold the main thread 1.5 s, S seconds in
			await get_tree().create_timer(arg.get_slice("=", 1).to_float()).timeout
			print("music: test: stalling the main thread for 1500 ms")
			OS.delay_msec(1500)
		if arg.begins_with("--music-restart=") and not Engine.has_meta("music_restart_done"):
			Engine.set_meta("music_restart_done", true)
			await get_tree().create_timer(arg.get_slice("=", 1).to_float()).timeout
			print("music: test: stopping for a new night")
			stop_music()
			await get_tree().create_timer(2.0).timeout
			get_tree().reload_current_scene()


func stop_music() -> void:
	_music_on = false # the track fading out hands over to nothing
	_music_waiting = false
	if _music_fade:
		_music_fade.kill()
	_music_fade = create_tween()
	_music_fade.tween_property(_music, "volume_db", -40.0, 1.5)
	_music_fade.tween_callback(_stop_music_now)


func _stop_music_now() -> void:
	_music.stop()


## Pickups play on their own two voices, at most one every PICKUP_GAP seconds (a bigger treat
## still gets through), so a handful of candy arriving together reads as a quick run of chimes
## instead of a pile-up.
func play_pickup(tier: int) -> void:
	var now := Time.get_ticks_msec() / 1000.0
	var rank := clampi(tier, 0, 3) # 0 everyday, 1 chocolate, 2 lollipop, 3 golden
	if now - _last_pickup < PICKUP_GAP and rank <= _last_rank:
		return
	_last_pickup = now
	_last_rank = rank
	var name: String = ["candy", "chocolate", "lollipop", "golden"][rank]
	_play(name, 1.0, [-11.0, -8.0, -7.0, -5.0][rank])


## A whole candy run collected cleanly.
func play_combo(_size: int) -> void:
	_play("combo", 1.0, -7.0)


func play_treats() -> void:
	_play("treats")


func play_step(parity: int) -> void:
	_play("step_a" if parity == 0 else "step_b", randf_range(0.97, 1.03), -4.0)


func play_doorbell() -> void:
	_play("doorbell", 1.0, -1.0)


func play_cleared() -> void:
	_music.volume_db = _music_db() - 7.0
	create_tween().tween_property(_music, "volume_db", _music_db(), 2.0).set_delay(1.0)
	_play("cleared")


func play_bell() -> void:
	stop_music()
	_play("night_bell")


func play_jump() -> void:
	_play("jump", randf_range(0.97, 1.04), -4.0)


func play_flap() -> void:
	_play("flap", randf_range(0.98, 1.03), -4.0)


func play_bounce() -> void:
	_play("bounce", randf_range(0.95, 1.05), -1.0)


func play_pound() -> void:
	_play("pound")


func play_land(_impact: float) -> void:
	_play("land", randf_range(0.95, 1.05), -6.0)


func play_thunder(_strength: float) -> void:
	_play("thunder", randf_range(0.85, 1.1), -6.0)


func play_fire() -> void:
	_play("fire", randf_range(0.95, 1.06), -3.0)


func play_blast() -> void:
	_play("blast", 1.0, 0.0)


func play_hit(destroyed: int) -> void:
	if destroyed:
		_play("hit_kill", randf_range(0.97, 1.03), -1.0)
	else:
		_play("hit", randf_range(0.92, 1.08), -3.0)


func play_fizzle() -> void:
	_play("fizzle", randf_range(0.9, 1.1), -10.0)


func play_hurt() -> void:
	_play("hurt", 1.0, 0.0)


func play_spill() -> void:
	_play("spill", 1.0, -2.0)


func play_telegraph() -> void:
	_play("telegraph", randf_range(0.97, 1.03), -9.0)


func play_monster_pop() -> void:
	_play("monster_pop", randf_range(0.95, 1.05), -2.0)


func play_nest_break() -> void:
	_play("nest_break", 1.0, 0.0)


func play_vine_burn() -> void:
	_play("vine_burn", 1.0, -1.0)


func play_throw() -> void:
	_play("throw", randf_range(0.9, 1.1), -8.0)


func play_puff() -> void:
	_play("puff", 1.0, -5.0)


func play_spawn() -> void:
	_play("spawn", randf_range(0.9, 1.1), -11.0)


func play_freed() -> void:
	_music.volume_db = _music_db() - 9.0
	create_tween().tween_property(_music, "volume_db", _music_db(), 2.5).set_delay(1.2)
	_play("freed", 1.0, 0.0)


func play_menu() -> void:
	_play("menu", 1.0, -4.0)


func play_denied() -> void:
	_play("denied", 1.0, -4.0)


func play_purchase() -> void:
	_play("purchase", 1.0, -1.0)


func play_teleport() -> void:
	_play("teleport", 1.0, -1.0)


func play_car_summon() -> void:
	_play("car_summon", 1.0, -2.0)


func play_car_on() -> void:
	_play("car_on", 1.0, -4.0)


func play_car_off() -> void:
	_play("car_off", 1.0, -5.0)


func play_car_bump() -> void:
	_play("car_bump", randf_range(0.95, 1.05), -3.0)