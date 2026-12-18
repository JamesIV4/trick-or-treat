"""Brings recorded sound effects into the game in place of generated ones (game/assets/sfx_custom/).

Run: py -3.13 art/tools/import_sfx.py "C:/path/to/folder"

A file in game/assets/sfx_custom/ named after a sound wins over the generated game/assets/sfx/<name>.wav
(scripts/audio.gd). SOURCES maps each source file (by the start of its name) to the sound it replaces and
how it is cut. On the way through, every sound is:
- cut to its first transient (a few ms of lead-in kept) and to its end, with a short fade at each end;
- cleaned where its recording has a noise floor (afftdn), and high-passed below the rumble;
- levelled so its loudest 400 ms (EBU momentary maximum) matches the generated sound it replaces, so the
  mix the player hears (and the Options volumes) stays where it was; a limiter keeps true peaks under
  -1 dBTP (a sound with a sharp click, like the door latch, comes out a little under its target);
- written as 16-bit 44.1 kHz WAV (Godot imports it with QOA), then measured again.

Needs ffmpeg on PATH.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "game" / "assets" / "sfx_custom"
GENERATED = ROOT / "game" / "assets" / "sfx"
CEILING = 0.8  # limiter ceiling, linear (-1.9 dBFS: a sharp click still overshoots it by ~0.8 dB between samples)

# source name prefix -> sound it replaces, start s, end s (None: to the end), fade-out s, extra filters.
# Sources (Pixabay, Pixabay Content License: free to use in a game, no attribution required):
#   door-bell - Sound Effect by u_rbsjsi42wd; door-opening - Sound Effect by freesound_community;
#   house-cleared - Sound Effect by Universfield.
SOURCES = [
    # Ding at 0.06 s, dong at 0.62 s, ringing out to the end.
    ("door-bell", "doorbell", 0.05, None, 0.6, []),
    # Room tone until the latch at 0.45 s; the swing and a second knock to about 1.1 s. Plays with the
    # doorbell as the door opens (the old generated "treats" jingle).
    ("door-opening", "treats", 0.43, 1.55, 0.35, ["afftdn=nr=18:nf=-42"]),
    # A chime and shimmer from 0.17 s, ringing out by about 2.8 s.
    ("house-cleared", "cleared", 0.155, 2.82, 0.45, []),
]


def run(args: list[str]) -> str:
    r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        raise SystemExit(f"{args[0]} failed:\n{r.stderr[-2000:]}")
    return r.stderr


def measure(path: Path) -> tuple[float, float]:
    """Momentary maximum (LUFS, 400 ms window) and true peak (dBTP)."""
    out = run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(path), "-af", "ebur128=peak=true", "-f", "null", "-"])
    moments = [float(m) for m in re.findall(r"\bM:\s*(-?[\d.]+)", out)]
    peak = float(re.search(r"True peak:\s+Peak:\s+(-?[\d.]+) dBFS", out, re.S).group(1))
    return max(moments), peak


def length(path: Path) -> float:
    out = run(["ffmpeg", "-hide_banner", "-i", str(path), "-f", "null", "-"])
    t = re.findall(r"time=(\d+):(\d+):([\d.]+)", out)[-1]
    return int(t[0]) * 3600 + int(t[1]) * 60 + float(t[2])


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    src_dir = Path(sys.argv[1])
    OUT.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.gettempdir()) / "tot_import_sfx.wav"
    for prefix, name, start, end, fade, extra in SOURCES:
        found = sorted(p for p in src_dir.iterdir() if p.name.lower().startswith(prefix))
        if not found:
            print(f"{name}: no file starting '{prefix}' in {src_dir}, skipped")
            continue
        src = found[0]
        trim = f"atrim=start={start}" + (f":end={end}" if end else "")
        span = (end or length(src)) - start
        shape = [trim, "asetpts=PTS-STARTPTS", "highpass=f=45", *extra,
                 "afade=t=in:d=0.008", f"afade=t=out:st={max(span - fade, 0):.3f}:d={fade}",
                 "aresample=44100"]
        run(["ffmpeg", "-hide_banner", "-y", "-i", str(src), "-af", ",".join(shape), "-c:a", "pcm_s16le", str(tmp)])
        target, _ = measure(GENERATED / f"{name}.wav")
        got, _ = measure(tmp)
        gain = target - got
        out = OUT / f"{name}.wav"
        level = [f"volume={gain:.2f}dB", f"alimiter=limit={CEILING}:attack=1:release=60:level=disabled"]
        run(["ffmpeg", "-hide_banner", "-y", "-i", str(tmp), "-af", ",".join(level), "-c:a", "pcm_s16le",
             "-map_metadata", "-1", str(out)])
        m, tp = measure(out)
        print(f"{name}.wav <- {src.name}: {span:.2f} s, gain {gain:+.1f} dB, momentary max {m:.1f} "
              f"(generated {target:.1f}), true peak {tp:.1f} dBTP")
    tmp.unlink(missing_ok=True)


if __name__ == "__main__":
    main()
