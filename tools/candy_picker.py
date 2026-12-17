"""Candy picker: choose which candy models are in the game, where each one spawns and what it is worth.

Run CandyPicker.bat (or: py -3.13 tools/candy_picker.py). It serves tools/candy_picker.html on
http://127.0.0.1:8770 and opens it. Saving writes game/assets/candy_config.json, which the game reads
at start (native/src/gen/candy_kinds.cpp); restart the game, or rebuild the web build, to see it.

Thumbnails come from art/candy_thumbs/ (tools/candy_thumbs.ps1 renders any that are missing).
  --write-defaults   write the config for the game's built-in candy set and exit
"""
import json
import re
import sys
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "game" / "assets" / "catalog.json"
CONFIG = ROOT / "game" / "assets" / "candy_config.json"
THUMBS = ROOT / "art" / "candy_thumbs"
FONTS = ROOT / "game" / "assets" / "fonts"
PAGE = Path(__file__).with_name("candy_picker.html")
PORT = 8770

TIER_VALUE = [1, 5, 25, 100]
# The game's built-in set when there is no config (candy_kinds.cpp): the nine classics, then ICONIC.
CLASSICS = {"candy_wrapped_pink": 0, "candy_wrapped_mint": 0, "candy_wrapped_grape": 0, "candy_wrapped_lemon": 0,
            "candy_wrapped_orange": 0, "candy_corn": 0, "candy_chocolate_bar": 1, "candy_lollipop": 2,
            "candy_golden_bar": 3}
ICONIC = ["candy_gummy_bear_red", "candy_gummy_worm", "candy_peppermint", "candy_swedish_fish", "candy_jellybean_trio",
          "candy_caramel_apple", "candy_pb_cups", "candy_cane_giant", "candy_lolly_jack", "candy_golden_twist"]


def catalog_candies() -> list[dict]:
    assets = json.loads(CATALOG.read_text(encoding="utf-8"))["assets"]
    out = []
    for a in assets:
        if not a["id"].startswith("candy_") or a.get("published", True) is False:
            continue
        tier = CLASSICS.get(a["id"], a.get("candy_tier", 0))
        out.append({"id": a["id"], "catalog_tier": max(0, min(3, int(tier))), "glow": a.get("glow", ""),
                    "classic": a["id"] in CLASSICS})
    return out


def default_entry(c: dict) -> dict:
    tier = c["catalog_tier"]
    return {"id": c["id"], "enabled": c["classic"] or c["id"] in ICONIC, "tier": tier, "value": TIER_VALUE[tier]}


def state() -> dict:
    candies = catalog_candies()
    saved = {}
    if CONFIG.exists():
        saved = {e["id"]: e for e in json.loads(CONFIG.read_text(encoding="utf-8")).get("candies", [])}
    rows = []
    for c in candies:
        e = {**default_entry(c), **({"enabled": False} if CONFIG.exists() else {}), **saved.get(c["id"], {})}
        rows.append({**c, "enabled": bool(e["enabled"]), "tier": int(e["tier"]), "value": int(e["value"]),
                     "default": default_entry(c), "thumb": (THUMBS / f"{c['id']}.png").exists()})
    return {"candies": rows, "tier_values": TIER_VALUE, "config_exists": CONFIG.exists(),
            "config_path": str(CONFIG.relative_to(ROOT)).replace("\\", "/")}


def write_config(entries: list[dict]) -> None:
    known = {c["id"] for c in catalog_candies()}
    clean = []
    for e in entries:
        if e.get("id") not in known:
            raise ValueError(f"unknown candy {e.get('id')!r}")
        tier, value = int(e["tier"]), int(e["value"])
        if not 0 <= tier <= 3 or not 1 <= value <= 100000:
            raise ValueError(f"{e['id']}: tier {tier} / value {value} out of range")
        clean.append({"id": e["id"], "enabled": bool(e["enabled"]), "tier": tier, "value": value})
    doc = {
        "_about": "Written by tools/candy_picker.py (CandyPicker.bat). Which candy models are in play, where each "
                  "spawns (tier 0 everyday runs, 1 chocolate spots, 2 lollipop spots, 3 golden summits) and what "
                  "it is worth. Read by native/src/gen/candy_kinds.cpp when the game starts.",
        "candies": clean,
    }
    text = json.dumps(doc, indent=1)
    # One candy per line keeps diffs readable.
    text = re.sub(r"\{\n\s+(\"id\"[^}]*?)\n\s*\}", lambda m: "{" + re.sub(r"\n\s*", " ", m.group(1)) + "}", text)
    CONFIG.write_text(text + "\n", encoding="utf-8", newline="\n")


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):  # quiet
        pass

    def send(self, code: int, body: bytes, kind: str) -> None:
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def send_json(self, code: int, obj) -> None:
        self.send(code, json.dumps(obj).encode(), "application/json")

    def do_GET(self):
        path = self.path.split("?")[0]
        if path in ("/", "/index.html"):
            self.send(200, PAGE.read_bytes(), "text/html; charset=utf-8")
        elif path == "/api/state":
            self.send_json(200, state())
        elif path.startswith("/thumbs/") or path.startswith("/fonts/"):
            base = THUMBS if path.startswith("/thumbs/") else FONTS
            name = path.split("/", 2)[2]
            f = (base / name).resolve()
            if f.parent != base.resolve() or not f.is_file():
                self.send(404, b"not found", "text/plain")
                return
            kind = {".png": "image/png", ".ttf": "font/ttf", ".otf": "font/otf"}.get(f.suffix.lower(), "application/octet-stream")
            self.send(200, f.read_bytes(), kind)
        else:
            self.send(404, b"not found", "text/plain")

    def do_POST(self):
        if self.path != "/api/save":
            self.send(404, b"not found", "text/plain")
            return
        try:
            body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
            write_config(body["candies"])
        except (ValueError, KeyError, TypeError) as e:
            self.send_json(400, {"ok": False, "error": str(e)})
            return
        self.send_json(200, {"ok": True, "state": state()})


def main() -> None:
    if "--write-defaults" in sys.argv:
        write_config([default_entry(c) for c in catalog_candies()])
        print(f"wrote {CONFIG}")
        return
    url = f"http://127.0.0.1:{PORT}/"
    try:
        server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    except OSError:
        print(f"The candy picker is already running: {url}")
        webbrowser.open(url)
        return
    print(f"Candy picker on {url} (Ctrl+C to stop)")
    if "--no-browser" not in sys.argv:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
