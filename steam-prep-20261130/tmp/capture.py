#!/usr/bin/env python3
"""Captures Steam stills and footage from the demo app only. Does not touch the WIP app."""
import json, os, subprocess, sys, time
from pathlib import Path

PREP = Path.home() / "Pong3D/steam-prep-20261130"
APP = PREP / "demo/Pong 3D Démo.app"
BIN = APP / "Contents/MacOS/Pong-3D"
TMP = PREP / "tmp"
RAW = TMP / "raw-captures"
RAW.mkdir(parents=True, exist_ok=True)
CMD = TMP / "debug-cmd.txt"
PIDFILE = TMP / "demo.pid"

def run(args, **kw):
    return subprocess.run(args, **kw)

def write_cmd(text: str):
    CMD.write_text(text.strip() + "\n", encoding="utf-8")

def osascript(script: str) -> str:
    r = run(["osascript", "-e", script], capture_output=True, text=True)
    return (r.stdout or "").strip()

def find_window(pid: int):
    # position and size in points (top-left, width, height)
    script = f'''
        tell application "System Events"
            set p to first process whose unix id is {pid}
            if (count of windows of p) is 0 then return "NONE"
            tell window 1 of p
                set pos to position
                set sz to size
                set nm to name
                return ((item 1 of pos) as text) & "," & ((item 2 of pos) as text) & "," & ((item 1 of sz) as text) & "," & ((item 2 of sz) as text) & "," & nm
            end tell
        end tell
    '''
    out = osascript(script)
    if not out or out == "NONE":
        return None
    parts = out.split(",", 4)
    return {
        "x": int(float(parts[0])),
        "y": int(float(parts[1])),
        "w": int(float(parts[2])),
        "h": int(float(parts[3])),
        "name": parts[4] if len(parts) > 4 else "",
    }

def move_window(pid: int, x=40, y=50):
    osascript(f'''
        tell application "System Events"
            set p to first process whose unix id is {pid}
            if (count of windows of p) is 0 then return
            set position of window 1 of p to {{{x}, {y}}}
        end tell
    ''')

def screenshot(path: Path, bounds):
    rect = f"{bounds['x']},{bounds['y']},{bounds['w']},{bounds['h']}"
    # -x no sound, -o no window shadow
    r = run(["screencapture", "-x", "-o", "-R", rect, str(path)], capture_output=True, text=True)
    if r.returncode != 0:
        print("screencapture failed", r.stderr, file=sys.stderr)
    return path.exists() and path.stat().st_size > 1000

def main():
    # Do not launch if our demo is already running
    env = os.environ.copy()
    env["PONG3D_DEMO_UNLOCK"] = "1"
    # Isolated prefs already use a different key
    proc = subprocess.Popen(
        [str(BIN)],
        env=env,
        stdout=open(TMP / "demo-stdout.log", "w"),
        stderr=open(TMP / "demo-stderr.log", "w"),
        start_new_session=True,
    )
    PIDFILE.write_text(str(proc.pid))
    print("launched pid", proc.pid, flush=True)
    bounds = None
    for i in range(40):
        time.sleep(0.5)
        if proc.poll() is not None:
            print("demo exited early", proc.returncode, (TMP/"demo-stderr.log").read_text()[-2000:])
            return 2
        bounds = find_window(proc.pid)
        if bounds and bounds["w"] >= 800:
            break
    if not bounds:
        print("window not found", flush=True)
        return 3
    print("window", bounds, flush=True)
    move_window(proc.pid, 40, 50)
    time.sleep(0.6)
    bounds = find_window(proc.pid) or bounds
    print("moved", bounds, flush=True)
    # Let textures settle
    time.sleep(3.0)
    bounds = find_window(proc.pid) or bounds

    shots = [
        ("01-menu", None, 2.0, "Menu titre"),
        ("02-quebec", "arenasel 19\nplay", 3.5, "Arène Québec, match"),
        ("03-quebec-point", "point", 2.0, "Québec, échange / point"),
        ("04-yucatan", "arenasel 9\nplay", 3.5, "Arène Yucatán"),
        ("05-novascotia", "arenasel 24\nplay", 3.5, "Arène Nouvelle-Écosse (phare)"),
        ("06-planete", "toplanet", 5.0, "Transition vers la planète"),
        ("07-voyage", "travel 19", 7.0, "Voyage planète vers Québec"),
        ("08-tournoi", "planetstop\ntour", 2.5, "Tournoi des nations"),
        ("09-coupe-feux", "tourclose\ntourcup\nfw 1", 5.0, "Coupe et feux d'artifice"),
        ("10-fin-wishlist", "tourclose\nover", 2.5, "Fin de démo, liste de souhaits"),
    ]
    manifest = []
    for name, cmd, wait, caption in shots:
        if cmd:
            write_cmd(cmd)
        time.sleep(wait)
        bounds = find_window(proc.pid) or bounds
        dest = RAW / f"{name}.png"
        ok = screenshot(dest, bounds)
        print(f"shot {name} ok={ok} size={dest.stat().st_size if dest.exists() else 0}", flush=True)
        manifest.append({"file": str(dest), "name": name, "caption": caption, "ok": ok})
    (TMP / "shots.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")

    # Quit by bundle id only (our demo), never the WIP
    q = run(["osascript", "-e", 'tell application id "com.crackheads.pong3d.demo" to quit'], capture_output=True, text=True)
    print("quit via bundle", q.returncode, q.stderr, flush=True)
    for _ in range(20):
        if proc.poll() is not None:
            break
        time.sleep(0.3)
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
        print("terminated leftover demo pid", flush=True)
    print("done captures", flush=True)
    return 0

if __name__ == "__main__":
    sys.exit(main())
