extends Node
## Plays the FM-rendered sound effects (art/tools/make_sfx.py) and the looping neighborhood music
## (art/tools/make_music.py). Any sound can be replaced without touching code: a file named after it
## in res://assets/sfx_custom/ (.ogg, .wav or .mp3; the music is music_neighborhood) wins over the
## generated one, and mix.json there holds per-sound volume trims in dB. The Sound Board editor
## panel (addons/sound_board) manages both.

const SFX := ["candy", "chocolate", "lollipop", "golden", "combo", "treats", "jump", "flap", "bounce",
	"land", "pound", "step_a", "step_b", "doorbell", "cleared", "night_bell", "thunder",
	"fire", "blast", "hit", "hit_kill", "fizzle", "hurt", "spill", "telegraph", "monster_pop",
	"nest_break", "vine_burn", "throw", "puff", "spawn", "freed", "menu", "denied", "purchase",
	"teleport", "car_summon", "car_on", "car_off", "car_bump",
	# Defend Town Hall (docs/design/defend-sfx.md says where each one fires).
	"def_place", "def_upgrade", "def_sell", "def_invalid", "blaster_shot", "trap_click", "trap_slam",
	"trap_reset", "goop_lob", "goop_splat", "spark_zap", "mortar_thump", "mortar_burst", "moonbeam_hum",
	"taffy_squelch", "boing", "mine_boom", "boo_shout", "lantern_aura", "barricade_chew",
	"barricade_break", "turret_jam", "turret_unjam", "hall_hit", "hall_alarm", "hall_bell", "hall_door",
	"wave_start", "wave_clear", "night_won", "night_lost", "boss_arrive", "flag_start", "helper_hire",
	"helper_yelp", "whistle", "helper_bank", "stomp_big", "stomp_huge", "boss_step"]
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
	# Defend Town Hall: the night's big moments matter most; the many-turret repeaters least.
	"wave_start": 3, "wave_clear": 3, "night_won": 3, "night_lost": 3, "boss_arrive": 3,
	"hall_bell": 3, "hall_alarm": 3, "helper_hire": 3, "def_upgrade": 3, "def_place": 3, "def_sell": 3,
	"def_invalid": 3,
	"trap_slam": 2, "mine_boom": 2, "mortar_burst": 2, "barricade_break": 2, "boo_shout": 2,
	"hall_hit": 2, "hall_door": 2, "flag_start": 2, "whistle": 2, "boss_step": 2, "turret_jam": 2,
	"helper_bank": 2,
	"blaster_shot": 0, "spark_zap": 0, "barricade_chew": 0, "stomp_big": 0, "goop_lob": 0,
	"lantern_aura": 0, "trap_click": 0, "taffy_squelch": 0,
}
const MAX_SAME := {
	"step_a": 2, "step_b": 2, "land": 2, "jump": 2, "flap": 2, "spawn": 2, "telegraph": 3,
	"throw": 3, "puff": 3, "fizzle": 3, "bounce": 3, "thunder": 2, "combo": 3,
	"blaster_shot": 3, "spark_zap": 2, "boss_step": 2, "stomp_big": 3, "stomp_huge": 2,
	"hall_hit": 1, "hall_bell": 1, "trap_slam": 3, "goop_lob": 3, "goop_splat": 3, "mortar_thump": 3,
	"mortar_burst": 3, "taffy_squelch": 2, "lantern_aura": 2, "barricade_chew": 2, "helper_yelp": 3,
	"helper_bank": 2, "boo_shout": 2, "def_invalid": 1, "wave_start": 1, "wave_clear": 1,
	"night_won": 1, "night_lost": 1, "boss_arrive": 1,
}
const DEFAULT_MAX_SAME := 5
const PICKUP_GAP := 0.07
# Per-sound defaults for play_sfx(): [volume dB, pitch jitter (+/- fraction), minimum gap (s)]. The
# gap is per sound name across every source, so ten turrets firing together still read as a quick
# patter rather than a wall of noise (MAX_SAME alone would only restart the oldest copy).
const SFX_DEFAULTS := {
	"def_place": [-3.0, 0.04, 0.05], "def_upgrade": [-3.0, 0.0, 0.1], "def_sell": [0.0, 0.0, 0.1],
	"def_invalid": [-8.0, 0.0, 0.25],
	"blaster_shot": [-11.0, 0.07, 0.07], "trap_click": [0.0, 0.05, 0.05], "trap_slam": [-1.0, 0.05, 0.05],
	"trap_reset": [-2.0, 0.04, 0.1], "goop_lob": [-7.0, 0.06, 0.1], "goop_splat": [-4.0, 0.08, 0.1],
	"spark_zap": [-5.0, 0.08, 0.12], "mortar_thump": [-4.0, 0.05, 0.1], "mortar_burst": [-2.0, 0.05, 0.1],
	"moonbeam_hum": [-14.0, 0.0, 0.0], "taffy_squelch": [-7.0, 0.1, 0.25], "boing": [-3.0, 0.05, 0.1],
	"mine_boom": [0.0, 0.04, 0.05], "boo_shout": [-1.0, 0.06, 0.5], "lantern_aura": [-10.0, 0.03, 0.3],
	"barricade_chew": [-3.0, 0.1, 0.3], "barricade_break": [0.0, 0.05, 0.1],
	"turret_jam": [-4.0, 0.04, 0.2], "turret_unjam": [-4.0, 0.0, 0.1],
	"hall_hit": [-3.0, 0.06, 1.0], "hall_alarm": [-10.0, 0.0, 1.0], "hall_bell": [0.0, 0.0, 1.0],
	"hall_door": [-2.0, 0.03, 0.5],
	"wave_start": [-2.0, 0.0, 1.0], "wave_clear": [-1.0, 0.0, 1.0], "night_won": [0.0, 0.0, 2.0],
	"night_lost": [0.0, 0.0, 2.0], "boss_arrive": [0.0, 0.0, 2.0], "flag_start": [0.0, 0.0, 0.3],
	"helper_hire": [-2.0, 0.0, 0.2], "helper_yelp": [-5.0, 0.18, 0.12], "whistle": [-3.0, 0.0, 0.3],
	"helper_bank": [-3.0, 0.04, 0.3],
	"stomp_big": [-6.0, 0.08, 0.08], "stomp_huge": [-4.0, 0.06, 0.12], "boss_step": [-1.0, 0.04, 0.25],
}
# Sounds that dip the music while they play (seconds before it comes back).
const DUCK := {"wave_clear": 2.0, "night_won": 4.0, "night_lost": 3.5, "boss_arrive": 2.5}
const LOOP_FADE := 0.4

var _streams := {}
var _pool: Array[AudioStreamPlayer] = []
var _voice_sound: Array[String] = [] # what each voice last started
var _voice_prio: Array[int] = []
var _voice_t: Array[float] = [] # when it started (seconds)
var _last_pickup := -1.0
var _last_rank := 0
var _music: AudioStreamPlayer
var _mix := {} # sound name -> volume trim (dB) from the Sound Board
var _last_played := {} # sound name -> when play_limited() last let it through (seconds)
var _loops := {} # sound name -> its own looping AudioStreamPlayer (set_loop)
var _loop_fades := {} # sound name -> the Tween fading that loop out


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
	_music = AudioStreamPlayer.new()
	_music.bus = "Music"
	_music.volume_db = -9.0
	add_child(_music)
	var m := sound_stream("music_neighborhood")
	if m is AudioStreamWAV:
		m.loop_mode = AudioStreamWAV.LOOP_FORWARD
		m.loop_begin = 0
		m.loop_end = int(m.get_length() * m.mix_rate)
	elif m is AudioStreamOggVorbis or m is AudioStreamMP3:
		m.loop = true
	_music.stream = m
	_music.volume_db = -9.0 + float(_mix.get("music_neighborhood", 0.0))


## The stream a sound plays: a custom file if one has been assigned, else the generated one.
static func sound_stream(name: String) -> AudioStream:
	for ext: String in ["ogg", "wav", "mp3"]:
		var custom := CUSTOM_DIR + name + "." + ext
		if ResourceLoader.exists(custom):
			return load(custom)
	var path := "res://assets/music/neighborhood.wav" if name == "music_neighborhood" else "res://assets/sfx/%s.wav" % name
	if ResourceLoader.exists(path):
		return load(path)
	# A freshly generated sound the editor has not imported yet (no .import file) still plays: read
	# the raw wav. The editor imports it the next time the project is opened, and the line above wins.
	if FileAccess.file_exists(path):
		return AudioStreamWAV.load_from_file(path)
	return null


func _exit_tree() -> void:
	# Let go of every playing stream before teardown (otherwise they are reported as leaked at exit).
	for p in _pool + [_music] + _loops.values():
		p.stop()
		p.stream = null


## Plays a sound by name with its SFX_DEFAULTS volume, pitch jitter and minimum gap, so native code
## can fire it blindly: call_audio("play_sfx", ["blaster_shot"]). pitch and volume_db scale and
## offset the defaults (a bigger monster's stomp can pass a lower pitch).
func play_sfx(name: String, pitch := 1.0, volume_db := 0.0) -> void:
	var d: Array = SFX_DEFAULTS.get(name, [0.0, 0.0, 0.0])
	play_limited(name, d[2], pitch, volume_db)


## play_sfx() with an explicit minimum gap: the sound is skipped if it last played less than
## min_gap seconds ago (from any source).
func play_limited(name: String, min_gap: float, pitch := 1.0, volume_db := 0.0) -> void:
	if not _streams.has(name):
		return
	var now := Time.get_ticks_msec() / 1000.0
	if min_gap > 0.0 and now - float(_last_played.get(name, -1000.0)) < min_gap:
		return
	_last_played[name] = now
	var d: Array = SFX_DEFAULTS.get(name, [0.0, 0.0, 0.0])
	var jitter: float = d[1]
	_play(name, pitch * randf_range(1.0 - jitter, 1.0 + jitter), d[0] + volume_db)
	if DUCK.has(name):
		_duck(DUCK[name])


## Starts or stops a looping sound (moonbeam_hum while any beam is on, hall_alarm below 25% HP).
## Safe to call every frame with the current state: it only acts when that changes. One player per
## name however many sources want it, outside the voice pool so it is never stolen; it fades out.
func set_loop(name: String, on: bool, volume_db := 0.0) -> void:
	var p: AudioStreamPlayer = _loops.get(name)
	var target: float = float(SFX_DEFAULTS.get(name, [0.0])[0]) + volume_db + float(_mix.get(name, 0.0))
	if not on:
		if p and p.playing and not _loop_fades.has(name):
			var tw := create_tween()
			tw.tween_property(p, "volume_db", target - 40.0, LOOP_FADE)
			tw.tween_callback(p.stop)
			tw.tween_callback(func() -> void: _loop_fades.erase(name))
			_loop_fades[name] = tw
		return
	if p == null:
		if not _streams.has(name):
			return
		var s: AudioStream = _streams[name].duplicate()
		if s is AudioStreamWAV:
			s.loop_mode = AudioStreamWAV.LOOP_FORWARD
			s.loop_begin = 0
			s.loop_end = int(round(s.get_length() * s.mix_rate))
		elif s is AudioStreamOggVorbis or s is AudioStreamMP3:
			s.loop = true
		p = AudioStreamPlayer.new()
		p.bus = "SFX"
		p.stream = s
		add_child(p)
		_loops[name] = p
	if _loop_fades.has(name):
		_loop_fades[name].kill()
		_loop_fades.erase(name)
	p.volume_db = target
	if not p.playing:
		p.play()


## Fades out every loop (night over, leaving the mode).
func stop_loops() -> void:
	for name: String in _loops:
		set_loop(name, false)


## Dips the music under a fanfare, then brings it back.
func _duck(seconds: float) -> void:
	if not _music.playing:
		return
	var level := -9.0 + float(_mix.get("music_neighborhood", 0.0))
	_music.volume_db = level - 8.0
	create_tween().tween_property(_music, "volume_db", level, 1.5).set_delay(seconds)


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
	if _music.stream and not _music.playing:
		_music.volume_db = -9.0 + float(_mix.get("music_neighborhood", 0.0))
		_music.play()


func stop_music() -> void:
	var tw := create_tween()
	tw.tween_property(_music, "volume_db", -40.0, 1.5)
	tw.tween_callback(_music.stop)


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
	_music.volume_db = -16.0
	create_tween().tween_property(_music, "volume_db", -9.0, 2.0).set_delay(1.0)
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
	_music.volume_db = -18.0
	create_tween().tween_property(_music, "volume_db", -9.0, 2.5).set_delay(1.2)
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