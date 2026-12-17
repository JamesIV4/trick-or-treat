"""Builds the material texture arrays from art/materials/materials.json.

For each layer it takes art/materials/source/<name>.png (a painted source; a tileable noise
placeholder is used until one exists), then:
  * makes it tileable if its edges don't already wrap (at 1024 px, then halved to 512): wrapped by its
    own best-matching shift, with the seam that leaves inside patched over along least-error cuts
    (make_tileable; the user, 2026-12-17: roofs and siding showed a seam at every tile edge),
  * neutralises it: each channel is normalised to a 0.5 mean and the contrast is levelled, so the
    painted detail modulates the palette tint instead of fighting it,
  * derives a tangent-space normal map (OpenGL / Y+) from its luminance.

Outputs:
  game/assets/materials/albedo_array.png   512 x 512*N vertical strip (Texture2DArray)
  game/assets/materials/normal_array.png   same layout
  game/assets/materials/materials.json     names, scales, strengths (for tools)
  game/materials/toon.tres                 shared material with per-layer scale/strength/normal
  native/src/mesh/materials.gen.h          tot::mat constants for the C++ mesh builder
  art/materials/preview.png                contact sheet of every layer, tinted
Run: python art/tools/make_materials.py
"""
import json
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SPEC = json.loads((ROOT / "art" / "materials" / "materials.json").read_text())
SOURCE = ROOT / "art" / "materials" / "source"
OUT = ROOT / "game" / "assets" / "materials"
SIZE = 512
TARGET_STD = 0.13


def tileable_noise(size, seed, octaves=5):
    rng = np.random.default_rng(seed)
    out = np.zeros((size, size), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        cells = 4 * 2 ** o
        grid = rng.random((cells, cells)).astype(np.float32)
        coords = np.arange(size) * cells / size
        i0 = np.floor(coords).astype(int) % cells
        i1 = (i0 + 1) % cells
        f = coords - np.floor(coords)
        f = f * f * (3 - 2 * f)
        rows = grid[i0][:, i0] * (1 - f)[None, :] + grid[i0][:, i1] * f[None, :]
        rows2 = grid[i1][:, i0] * (1 - f)[None, :] + grid[i1][:, i1] * f[None, :]
        layer = rows * (1 - f)[:, None] + rows2 * f[:, None]
        out += layer * amp
        total += amp
        amp *= 0.5
    return out / total


def seam_ratio(img):
    lum = img.mean(axis=2)
    edge = (np.abs(lum[0] - lum[-1]).mean() + np.abs(lum[:, 0] - lum[:, -1]).mean()) * 0.5
    inner = (np.abs(np.diff(lum, axis=0)).mean() + np.abs(np.diff(lum, axis=1)).mean()) * 0.5
    return edge / max(inner, 1e-6)


def candidate_shifts(img, axis, lo=0.25, hi=0.75, count=6):
    """Shifts along `axis`, between lo and hi of the size, at which the image best matches itself
    (the autocorrelation's highest peaks there): for boards, shingles and scallops whole numbers of
    rows or columns, so a copy shifted by one lines up with the original."""
    lum = img.mean(axis=2)
    lum = lum - lum.mean()
    n = lum.shape[axis]
    f = np.fft.rfft(lum, axis=axis)
    ac = np.fft.irfft(f * np.conj(f), n=n, axis=axis).mean(axis=1 - axis)
    a, b = int(n * lo), int(n * hi)
    peaks = [i for i in range(a, b) if ac[i] >= ac[i - 1] and ac[i] >= ac[i + 1]]
    peaks.sort(key=lambda i: -ac[i])
    return peaks[:count] or [n // 2]


def min_cut(err):
    """The top-to-bottom path through `err` (rows x columns) with the least total error, moving at
    most one column per row (Efros & Freeman's image quilting). Returns its column in each row."""
    h, w = err.shape
    cost = err.copy()
    back = np.zeros((h, w), np.int8)
    for y in range(1, h):
        prev = cost[y - 1]
        left = np.concatenate(([np.inf], prev[:-1]))
        right = np.concatenate((prev[1:], [np.inf]))
        stack = np.stack([left, prev, right])
        k = np.argmin(stack, axis=0)
        back[y] = k - 1
        cost[y] += stack[k, np.arange(w)]
    path = np.zeros(h, int)
    path[-1] = int(np.argmin(cost[-1]))
    for y in range(h - 1, 0, -1):
        path[y - 1] = path[y] + back[y, path[y]]
    return path


def tile_axis(img, bands=(0.14, 0.2, 0.26), feather=3):
    """Make the left and right edges of `img` meet, keeping its pattern whole. The image is wrapped
    by its best self-matching shift: its edges are then neighbouring interior pixels, and the old edge
    lands inside as one seam, at the shift. A strip of the original, which is clean there and lines up
    with the shifted copy, is laid over that seam between two least-error cuts (image quilting), so
    the join follows a shingle's edge or a board's gap instead of crossing them. No crossfade of two
    misaligned copies (the old way blurred shingles and broke boards along every tile edge)."""
    h, w, _ = img.shape
    best = None
    # Of the best-matching shifts and a few strip widths, the pair whose cuts' worst stretches (their
    # 95th percentile of mismatch) are smallest: a notch or a doubled edge where a cut crosses
    # mismatched copies is what shows.
    for s in candidate_shifts(img, 1):
        rolled = np.roll(img, s, axis=1)  # rolled[:, x] = img[:, x - s]: its old edge is now at column s
        err = np.square(rolled - img).sum(axis=2)
        for band in bands:
            b = min(int(w * band), s - feather - 2, w - s - 2)
            # The cuts keep clear of the seam (columns s - 1 and s) by more than the soft edge.
            e_left, e_right = err[:, s - b:s - feather - 1], err[:, s + feather + 1:s + 1 + b]
            left, right = min_cut(e_left), min_cut(e_right)
            cost = np.percentile(np.concatenate((e_left[np.arange(h), left], e_right[np.arange(h), right])), 95)
            if best is None or cost < best[0]:
                best = (cost, s, rolled, left + (s - b), right + (s + feather + 1))
    _, s, rolled, left, right = best  # between left and right (inclusive): the original
    cols = np.arange(w)[None, :]
    # A soft edge a few pixels wide along each cut.
    t_left = np.clip((cols - left[:, None] + feather) / (2.0 * feather), 0, 1)
    t_right = np.clip((right[:, None] + feather - cols) / (2.0 * feather), 0, 1)
    mask = np.minimum(t_left, t_right)[..., None]
    return rolled * (1 - mask) + img * mask


def make_tileable(img):
    """Both axes, at the working size; the result wraps without a seam."""
    img = tile_axis(img)
    return np.transpose(tile_axis(np.transpose(img, (1, 0, 2))), (1, 0, 2))


def box_blur_wrap(a, r=1):
    out = a.copy()
    for axis in (0, 1):
        acc = np.zeros_like(out)
        for d in range(-r, r + 1):
            acc += np.roll(out, d, axis=axis)
        out = acc / (2 * r + 1)
    return out


def process(layer, index):
    name = layer["name"]
    if name == "flat":
        albedo = np.full((SIZE, SIZE, 3), 0.5, np.float32)
        normal = np.zeros((SIZE, SIZE, 3), np.float32)
        normal[..., 2] = 1.0
        return albedo, normal, "flat"
    src = SOURCE / f"{name}.png"
    if src.exists():
        # Made tileable at twice the size, then halved by 2x2 averages (which keep the wrap exact).
        img = np.asarray(Image.open(src).convert("RGB").resize((SIZE * 2, SIZE * 2), Image.LANCZOS), np.float32) / 255.0
        if seam_ratio(img) > 1.15:
            img = make_tileable(img)
        img = img.reshape(SIZE, 2, SIZE, 2, 3).mean(axis=(1, 3))
        origin = "painted"
    else:
        n = tileable_noise(SIZE, 1000 + index)
        img = np.repeat(n[..., None], 3, axis=2) * 0.5 + 0.35
        origin = "placeholder"
    # Neutralise: per-channel mean 0.5, level the luminance contrast.
    img = img / np.maximum(img.reshape(-1, 3).mean(axis=0), 1e-4) * 0.5
    lum = img.mean(axis=2)
    std = float(lum.std())
    k = min(TARGET_STD / max(std, 1e-4), 2.5)  # don't blow faint paintings up into streaks
    albedo = np.clip(0.5 + (img - 0.5) * k, 0.0, 1.0)
    # Normal map from luminance.
    hgt = box_blur_wrap(albedo.mean(axis=2), 1)
    strength = 7.0 * layer["normal"]
    dx = (np.roll(hgt, -1, axis=1) - np.roll(hgt, 1, axis=1)) * strength
    dy = (np.roll(hgt, -1, axis=0) - np.roll(hgt, 1, axis=0)) * strength
    nrm = np.stack([-dx, dy, np.ones_like(dx)], axis=2)
    nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
    return albedo, nrm, origin


def to_u8(a):
    return (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)


def write_import(path, normal):
    path.with_suffix(path.suffix + ".import").write_text(
        "[remap]\n\nimporter=\"2d_array_texture\"\ntype=\"CompressedTexture2DArray\"\n\n[params]\n\n"
        f"compress/mode={0 if normal else 2}\ncompress/channel_pack=0\nmipmaps/generate=true\nmipmaps/limit=-1\n"
        f"slices/horizontal=1\nslices/vertical={len(SPEC['layers'])}\n")


def main():
    layers = SPEC["layers"]
    OUT.mkdir(parents=True, exist_ok=True)
    albedos, normals, origins = [], [], []
    for i, layer in enumerate(layers):
        a, n, origin = process(layer, i)
        albedos.append(to_u8(a))
        normals.append(to_u8(n * 0.5 + 0.5))
        origins.append(origin)
    Image.fromarray(np.concatenate(albedos, axis=0)).save(OUT / "albedo_array.png")
    Image.fromarray(np.concatenate(normals, axis=0)).save(OUT / "normal_array.png")
    write_import(OUT / "albedo_array.png", False)
    write_import(OUT / "normal_array.png", True)
    (OUT / "materials.json").write_text(json.dumps(
        [{"index": i, "name": l["name"], "scale": l["scale"], "strength": l["strength"], "normal": l["normal"], "origin": origins[i]}
         for i, l in enumerate(layers)], indent=1))

    def arr(key):
        # The shader declares 32-entry arrays; pad so the uniform always matches.
        vals = [f"{l[key]:g}" for l in layers] + ["1" if key == "scale" else "0"] * (32 - len(layers))
        return ", ".join(vals)

    (ROOT / "game" / "materials" / "toon.tres").write_text(
        '[gd_resource type="ShaderMaterial" load_steps=6 format=3]\n\n'
        '[ext_resource type="Shader" path="res://shaders/toon.gdshader" id="1_shader"]\n'
        '[ext_resource type="Texture2D" path="res://assets/palette/palette.png" id="2_pal"]\n'
        '[ext_resource type="Texture2D" path="res://assets/palette/palette_emit.png" id="3_emit"]\n'
        '[ext_resource type="Texture2DArray" path="res://assets/materials/albedo_array.png" id="4_alb"]\n'
        '[ext_resource type="Texture2DArray" path="res://assets/materials/normal_array.png" id="5_nrm"]\n\n'
        '[resource]\nrender_priority = 0\nshader = ExtResource("1_shader")\n'
        'shader_parameter/palette = ExtResource("2_pal")\nshader_parameter/palette_emit = ExtResource("3_emit")\n'
        'shader_parameter/albedo_array = ExtResource("4_alb")\nshader_parameter/normal_array = ExtResource("5_nrm")\n'
        f'shader_parameter/layer_scale = PackedFloat32Array({arr("scale")})\n'
        f'shader_parameter/layer_strength = PackedFloat32Array({arr("strength")})\n'
        f'shader_parameter/layer_normal = PackedFloat32Array({arr("normal")})\n')

    lines = ["// Generated by art/tools/make_materials.py. Do not edit.", "#pragma once", "", "namespace tot::mat {",
             f"constexpr int COUNT = {len(layers)};"]
    for i, l in enumerate(layers):
        lines.append(f"constexpr int {l['name'].upper()} = {i};")
    lines.append(f"constexpr float SCALE[COUNT] = {{ {', '.join(f'{float(l['scale']):.3f}f' for l in layers)} }};")
    lines += ["", "} // namespace tot::mat", ""]
    (ROOT / "native" / "src" / "mesh" / "materials.gen.h").write_text("\n".join(lines))

    # Contact sheet: each layer tinted with a sample colour, 7 columns.
    tints = [(0.95, 0.85, 0.7), (0.55, 0.75, 0.7), (0.75, 0.45, 0.4), (0.65, 0.55, 0.85)]
    cols = 7
    rows = (len(layers) + cols - 1) // cols
    tile = 160
    sheet = Image.new("RGB", (cols * tile, rows * tile), (20, 22, 40))
    for i, a in enumerate(albedos):
        t = np.array(tints[i % 4])
        img = np.clip(a.astype(np.float32) / 255.0 * 2.0 * t, 0, 1)
        im = Image.fromarray(to_u8(img)).resize((tile - 8, tile - 8))
        sheet.paste(im, ((i % cols) * tile + 4, (i // cols) * tile + 4))
    sheet.save(ROOT / "art" / "materials" / "preview.png")
    painted = sum(1 for o in origins if o == "painted")
    print(f"{len(layers)} layers ({painted} painted, {origins.count('placeholder')} placeholder) -> {OUT}")


if __name__ == "__main__":
    main()
