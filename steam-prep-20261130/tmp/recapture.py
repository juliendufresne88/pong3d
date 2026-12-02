#!/usr/bin/env python3
import json, os, signal, subprocess, sys, time
from pathlib import Path

PREP = Path.home() / "Pong3D/steam-prep-20261130"
BIN = PREP / "demo/Pong 3D Démo.app/Contents/MacOS/Pong-3D"
TMP = PREP / "tmp"
RAW = TMP / "raw-captures"
RAW.mkdir(parents=True, exist_ok=True)
CMD = TMP / "debug-cmd.txt"
MOV = TMP / "session-raw.mkv"

def run(args, **kw):
    return subprocess.run(args, **kw)

def osa(script: str) -> str:
    r = run(["osascript", "-e", script], capture_output=True, text=True)
    return (r.stdout or "").strip()

def write_cmd(text: str):
    CMD.write_text(text.strip() + "\n", encoding="utf-8")

def find_window(pid: int):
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
    out = osa(script)
    if not out or out == "NONE":
        return None
    parts = out.split(",", 4)
    return {"x": int(float(parts[0])), "y": int(float(parts[1])),
            "w": int(float(parts[2])), "h": int(float(parts[3])),
            "name": parts[4] if len(parts) > 4 else ""}

def raise_and_place(pid: int, x=80, y=50):
    osa(f'''
        tell application "System Events"
            set p to first process whose unix id is {pid}
            set frontmost of p to true
            if (count of windows of p) is 0 then return
            set position of window 1 of p to {{{x}, {y}}}
        end tell
    ''')

def screenshot(path: Path, bounds):
    rect = f"{bounds['x']},{bounds['y']},{bounds['w']},{bounds['h']}"
    run(["screencapture", "-x", "-o", "-R", rect, str(path)], capture_output=True, text=True)
    return path.exists() and path.stat().st_size > 1000

def shot(pid, name, bounds):
    raise_and_place(pid)
    time.sleep(0.35)
    b = find_window(pid) or bounds
    dest = RAW / f"{name}.png"
    ok = screenshot(dest, b)
    print(f"shot {name} ok={ok} size={dest.stat().st_size if dest.exists() else 0} bounds={b}", flush=True)
    return b

def main():
    env = os.environ.copy()
    env["PONG3D_DEMO_UNLOCK"] = "1"
    proc = subprocess.Popen([str(BIN)], env=env, stdout=open(TMP/"demo-stdout.log","w"),
                            stderr=open(TMP/"demo-stderr.log","w"), start_new_session=True)
    print("launched", proc.pid, flush=True)
    bounds = None
    for _ in range(40):
        time.sleep(0.5)
        if proc.poll() is not None:
            print("exited early", (TMP/"demo-stderr.log").read_text()[-2000:])
            return 2
        bounds = find_window(proc.pid)
        if bounds and bounds["w"] >= 800:
            break
    if not bounds:
        print("no window"); return 3
    raise_and_place(proc.pid)
    time.sleep(3.0)
    bounds = find_window(proc.pid) or bounds
    print("window", bounds, flush=True)

    # Start screen recording (video only — no mic, no audio device change)
    # Device 4 = Capture screen 0
    rec_log = open(TMP/"ffmpeg-rec.log", "w")
    rec = subprocess.Popen(
        ["ffmpeg", "-y", "-f", "avfoundation", "-framerate", "30", "-capture_cursor", "0",
         "-i", "4:none", "-an", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "18",
         "-pix_fmt", "yuv420p", str(MOV)],
        stdout=rec_log, stderr=subprocess.STDOUT, start_new_session=True,
    )
    time.sleep(1.2)
    rec_ok = rec.poll() is None
    print("recording started" if rec_ok else f"recording failed, see ffmpeg-rec.log", flush=True)
    t0 = time.time()

    def at():
        return f"+{time.time()-t0:.1f}s"

    # --- Choreography ---
    bounds = shot(proc.pid, "r01-menu", bounds)
    write_cmd("arenasel 19\nphase 2")
    print(at(), "quebec play", flush=True)
    time.sleep(4.0)
    bounds = shot(proc.pid, "r02-quebec-play", bounds)

    write_cmd("arenasel 9\nphase 2")
    print(at(), "yucatan", flush=True)
    time.sleep(3.5)
    bounds = shot(proc.pid, "r03-yucatan", bounds)

    write_cmd("arenasel 24\nphase 2")
    print(at(), "novascotia", flush=True)
    time.sleep(3.5)
    bounds = shot(proc.pid, "r04-novascotia", bounds)

    write_cmd("toplanet")
    print(at(), "toplanet", flush=True)
    time.sleep(5.5)
    bounds = shot(proc.pid, "r05-planete", bounds)

    write_cmd("travel 19")
    print(at(), "travel quebec", flush=True)
    time.sleep(7.0)
    bounds = shot(proc.pid, "r06-voyage", bounds)

    write_cmd("planetstop\nphase 0")
    print(at(), "back to title", flush=True)
    time.sleep(2.0)
    write_cmd("tour")
    time.sleep(2.0)
    bounds = shot(proc.pid, "r07-tournoi", bounds)

    write_cmd("tourcup\nfw 1")
    print(at(), "cup fireworks", flush=True)
    time.sleep(4.5)
    bounds = shot(proc.pid, "r08-coupe-feux", bounds)

    write_cmd("tourclose\nphase 2")
    time.sleep(2.0)
    write_cmd("over")
    print(at(), "over wishlist", flush=True)
    time.sleep(2.5)
    bounds = shot(proc.pid, "r09-fin-wishlist", bounds)

    # Let recording reach ~70s if needed
    elapsed = time.time() - t0
    if elapsed < 70 and rec.poll() is None:
        time.sleep(70 - elapsed)
    print(at(), "stopping recorder", flush=True)
    if rec.poll() is None:
        rec.send_signal(signal.SIGINT)
        try:
            rec.wait(timeout=15)
        except subprocess.TimeoutExpired:
            rec.terminate()
            rec.wait(timeout=5)
    print("ffmpeg rec exit", rec.returncode, "mov exists", MOV.exists(), "size", MOV.stat().st_size if MOV.exists() else 0, flush=True)

    run(["osascript", "-e", 'tell application id "com.crackheads.pong3d.demo" to quit'], capture_output=True)
    for _ in range(20):
        if proc.poll() is not None: break
        time.sleep(0.3)
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill()
    print("done", flush=True)
    return 0

if __name__ == "__main__":
    sys.exit(main())
