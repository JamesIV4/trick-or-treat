"""Imports the night's music tracks into game/assets/music/tracks/ as Ogg Vorbis.

Run: py -3.13 art/tools/import_music.py "C:/path/to/folder"   (every .m4a/.mp3/.wav/.ogg/.flac in it)

Each "Track N.<ext>" becomes track_N.ogg. On the way through, every track is:
- levelled with one fixed gain to TARGET_LUFS, the level the old generated tune (make_music.py) was
  measured at, so the game's -9 dB music volume and the mix stay where they were;
- trimmed of the near-silent tail some of them end on (below -60 dBFS);
- faded out over FADE_S if it stops at full level, so the next track never follows a cut-off;
- encoded as Ogg Vorbis (Godot streams it; it cannot import .m4a, whether the audio inside is AAC or
  Opus), then decoded and measured.

scripts/audio.gd lists the tracks (MUSIC_TRACKS) and plays them in a shuffled order.
Needs ffmpeg and ffprobe on PATH.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "game" / "assets" / "music" / "tracks"
TARGET_LUFS = -18.6  # integrated loudness of assets/music/neighborhood.wav, measured with ebur128
QUALITY = 4          # libvorbis -q:a (about 128 kbps stereo)
TAIL_DB = -60.0      # trailing audio quieter than this is cut
LOUD_END_DB = -30.0  # a last half second louder than this counts as a cut-off ending
FADE_S = 1.0
EXTS = {".m4a", ".mp3", ".wav", ".ogg", ".flac", ".opus", ".aac"}


def run(args: list[str]) -> str:
    r = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        raise SystemExit(f"{args[0]} failed:\n{r.stderr[-2000:]}")
    return r.stderr + r.stdout


def loudness(path: Path, extra: str = "") -> tuple[float, float]:
    """Integrated loudness (LUFS) and true peak (dBTP) of a file, after an optional filter chain."""
    chain = (extra + "," if extra else "") + "ebur128=peak=true:framelog=quiet"
    out = run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(path), "-af", chain, "-f", "null", "-"])
    summary = out[out.rindex("Summary:"):]
    i = float(re.search(r"I:\s+(-?[\d.]+) LUFS", summary).group(1))
    tp = float(re.search(r"Peak:\s+(-?[\d.]+) dBFS", summary).group(1))
    return i, tp


def duration(path: Path) -> float:
    out = run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "json", str(path)])
    return float(json.loads(out[out.index("{"):])["format"]["duration"])


def sample_rate(path: Path) -> int:
    out = run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=sample_rate",
               "-of", "json", str(path)])
    return int(json.loads(out[out.index("{"):])["streams"][0]["sample_rate"])


def trimmed_duration(path: Path, trim: str) -> float:
    """Length in seconds once the silent tail is trimmed (from ffmpeg's final progress line)."""
    out = run(["ffmpeg", "-hide_banner", "-i", str(path), "-af", trim, "-f", "null", "-"])
    h, m, s = re.findall(r"time=(\d+):(\d+):([\d.]+)", out)[-1]
    return int(h) * 3600 + int(m) * 60 + float(s)


def end_level(path: Path, trim: str) -> float:
    """Mean level (dBFS) of the last half second once the silent tail is trimmed."""
    out = run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(path), "-af",
               f"{trim},areverse,atrim=duration=0.5,volumedetect", "-f", "null", "-"])
    return float(re.search(r"mean_volume: (-?[\d.]+)", out).group(1))


def main() -> None:
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if src is None or not src.is_dir():
        raise SystemExit(__doc__)
    files = sorted((p for p in src.iterdir() if p.suffix.lower() in EXTS),
                   key=lambda p: [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", p.stem.lower())])
    OUT.mkdir(parents=True, exist_ok=True)
    trim = f"areverse,silenceremove=start_periods=1:start_threshold={TAIL_DB}dB:start_silence=0.05,areverse"
    for f in files:
        name = re.sub(r"[^a-z0-9]+", "_", f.stem.lower()).strip("_") + ".ogg"
        lufs, peak = loudness(f)
        gain = TARGET_LUFS - lufs
        trimmed_len = trimmed_duration(f, trim)
        loud_end = end_level(f, trim)
        chain = [trim, f"volume={gain:.2f}dB"]
        if loud_end > LOUD_END_DB:
            chain.append(f"afade=t=out:st={trimmed_len - FADE_S:.3f}:d={FADE_S}")
        out = OUT / name
        run(["ffmpeg", "-hide_banner", "-y", "-i", str(f), "-af", ",".join(chain), "-map_metadata", "-1",
             "-c:a", "libvorbis", "-q:a", str(QUALITY), "-ar", str(sample_rate(f)), str(out)])
        got_lufs, got_peak = loudness(out)
        print(f"{f.name} -> {name}: {lufs:.1f} LUFS {peak:+.1f} dBTP, gain {gain:+.1f} dB, "
              f"{duration(f):.1f}s -> {duration(out):.1f}s, end {loud_end:.0f} dB"
              f"{' (faded)' if loud_end > LOUD_END_DB else ''}; ogg {got_lufs:.1f} LUFS {got_peak:+.1f} dBTP "
              f"{out.stat().st_size / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
