extends SceneTree
## How loud the mix gets while the game is played, and whether anything turns it down as it goes.
## The review bot plays for --autopilot seconds in real time (no --fixed-fps: the mixer runs on the
## wall clock). Reads the buses' peak meters every frame and prints:
##   - how often and how far the Music and SFX buses together pass 0 dBFS (where the output clips);
##   - whether the music player's own volume ever moves (a duck);
##   - the effects on the Master bus.
##   --script ../tools/test_audio_levels.gd -- --seed=101 --autopilot=150
func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var seconds := 60.0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--autopilot="):
			seconds = float(a.trim_prefix("--autopilot="))
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	Engine.max_fps = 60
	var audio := current_scene.get_node("Audio")
	var master := 0
	var music := AudioServer.get_bus_index("Music")
	var sfx := AudioServer.get_bus_index("SFX")
	var effects := PackedStringArray()
	for i in AudioServer.get_bus_effect_count(master):
		effects.append(AudioServer.get_bus_effect(master, i).get_class() + ("" if AudioServer.is_bus_effect_enabled(master, i) else " (off)"))
	print("AUDIO master bus effects: ", "none" if effects.is_empty() else ", ".join(effects),
		" | bus volumes: Music %.1f dB, SFX %.1f dB" % [AudioServer.get_bus_volume_db(music), AudioServer.get_bus_volume_db(sfx)])
	var t0 := Time.get_ticks_msec()
	var frames := 0
	var over := 0
	var over_sfx_alone := 0
	var worst := -100.0
	var music_peak := -100.0
	var sfx_peak := -100.0
	var master_peak := -100.0
	var music_db_seen := {}
	var with_music := 0
	while Time.get_ticks_msec() - t0 < (seconds - 3.0) * 1000.0:
		await process_frame
		Engine.time_scale = 1.0
		if Time.get_ticks_msec() - t0 < 14000:
			continue
		frames += 1
		var m := maxf(AudioServer.get_bus_peak_volume_left_db(music, 0), AudioServer.get_bus_peak_volume_right_db(music, 0))
		var s := maxf(AudioServer.get_bus_peak_volume_left_db(sfx, 0), AudioServer.get_bus_peak_volume_right_db(sfx, 0))
		var out := maxf(AudioServer.get_bus_peak_volume_left_db(master, 0), AudioServer.get_bus_peak_volume_right_db(master, 0))
		var sum := linear_to_db(db_to_linear(m) + db_to_linear(s)) # the two at their peaks together: the most the sum can be
		music_peak = maxf(music_peak, m)
		sfx_peak = maxf(sfx_peak, s)
		master_peak = maxf(master_peak, out)
		worst = maxf(worst, sum)
		over += int(sum > 0.0)
		over_sfx_alone += int(s > 0.0)
		with_music += int(m > -60.0)
		if audio._music and audio._music.playing:
			music_db_seen[snappedf(audio._music.volume_db, 0.5)] = music_db_seen.get(snappedf(audio._music.volume_db, 0.5), 0) + 1
	print("AUDIO frames %d (music sounding in %d) | peaks: Music %.1f dB, SFX %.1f dB, Master out %.1f dB" % [frames, with_music, music_peak, sfx_peak, master_peak])
	print("AUDIO Music + SFX past 0 dBFS in %d frames (%.1f%%), the SFX bus alone in %d; the most: %+.1f dB" % [over, 100.0 * over / maxf(frames, 1), over_sfx_alone, worst])
	print("AUDIO the music player's volume while playing (dB: frames): ", music_db_seen)
	quit()
