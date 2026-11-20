# Procedural SFX techniques from the Defend Town Hall set

These notes are for the orchestrator to port to `S:\Repos\art-pipeline`, which has no procedural
audio notes yet. The code is in `art/tools/make_sfx.py`, in the Defend Town Hall section, and in
`fm_synth.write_wav(loop=True)`.

1. **Make a ringing loop by folding its tail.** Render the pattern longer than the loop, with every
   strike's full ring-out, then add everything past the loop length back onto the start
   (`fold_loop`). Each pass's tail carries on under the next pass's strikes, as a real bell would.
   The seam is continuous by construction, so no crossfade or tail trimming is needed.
   `hall_alarm` is built this way.
2. **Make a sustained loop periodic by construction.** For a loop of length T, choose every
   partial, tremolo and slow modulation with f·T a whole number. With T = 2 s, any multiple of
   0.5 Hz works, and a pair at 880 Hz and 881 Hz beats exactly twice per loop. For noise, shape
   white noise in the frequency domain (rfft, a log-Gaussian band mask, irfft). The result is
   periodic over its own length, so it loops without a seam (`loop_noise`). `moonbeam_hum` is built
   this way.
3. **Wrap the smoothing filter round a loop's ends as well.** Any FIR filter applied with
   `mode="same"` zero-pads the ends and puts a tiny click at the seam. `write_wav(..., loop=True)`
   pads circularly instead. To check a seam, look at the few samples on either side of the wrap.
   They should continue the local slope. A raw |x[0] − x[-1]| looks large wherever the signal is
   steep, and that is not a seam fault.
4. **A minimum gap per name, not just a voice cap, for repeating sounds.** A cap of N copies that
   restarts the oldest copy still retriggers at the full event rate. Ten turrets give a buzz. A
   minimum gap per name, across every source, turns that into a patter at a fixed rate. Put the gap
   in a defaults table with the volume and the pitch jitter, so gameplay code can fire sounds
   blindly (`audio.gd` `SFX_DEFAULTS`, `play_sfx`).
5. **Give sub-heavy thuds a 300 to 400 Hz body.** An FM thump gliding down to 20 to 60 Hz puts more
   than 95% of its energy below 120 Hz, and it vanishes on laptop and phone speakers. A short
   band-passed noise burst at about 300 Hz, plus a faint chopped high-frequency debris rattle,
   keeps "very deep" footfalls audible without changing their character. Measure the share of
   energy below 120 Hz to catch it.
Items 1 to 5 were checked numerically. Items 6 to 8 are recipes that were checked only with
spectrograms and RMS, and nobody has listened to them yet. Audition them before porting them as
established technique.

6. **Build a cartoon voice from a few formants.** A band-limited buzz (additive harmonics below
   6 kHz) runs through 3 or 4 state-variable band-passes at vowel formants (/u/ about 330, 800 and
   2300 Hz; /i/ for a child about 400, 2700 and 3400 Hz). A plosive "B" comes from starting F1 and
   F2 low and opening them over about 50 ms after a tiny low noise pop. A copy detuned by 1.2% and
   delayed by 12 ms makes it goofy and full. This gives `boo_shout` and `helper_yelp` with no
   samples.
7. **Model a wood creak as stick-slip.** An impulse train whose rate wanders (a smooth random curve
   times a slow sweep) is convolved with a kernel of 2 or 3 damped sines at wood resonances (about
   400, 900 and 1900 Hz, with a 6 ms decay). Two such creaks offset in time and pitch make a double
   door (`hall_door`).
8. **Match levels by short-term RMS, not by peak.** `write_wav` normalises the peak, so sustained
   sounds such as horns, hums and whistles come out much louder than clicks. Compare the loudest
   100 ms window RMS against similar existing sounds, then set the per-sound peak gain or the
   play-time volume. Ear sensitivity matters too: a pure 1 to 2 kHz whistle needs about 3 dB less
   than its RMS suggests.
