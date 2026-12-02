#!/usr/bin/env python3
import os, subprocess, sys, time
from pathlib import Path

PREP = Path.home() / "Pong3D/steam-prep-20261130"
BIN = PREP / "demo/Pong 3D Démo.app/Contents/MacOS/Pong-3D"
TMP = PREP / "tmp"
RAW = TMP / "raw-captures"
CMD = TMP / "debug-cmd.txt"

def osa(script):
    r = subprocess.run(["osascript", "-e", script], capture_output=True, text=True)
    return (r.stdout or "").strip()

def write_cmd(text):
    CMD.write_text(text.strip()+"\n", encoding="utf-8")
    print("CMD:", text.replace("\n"," | "), flush=True)

def find_window(pid):
    out = osa(f'''
        tell application "System Events"
            set p to first process whose unix id is {pid}
            if (count of windows of p) is 0 then return "NONE"
            tell window 1 of p
                set pos to position
                set sz to size
                return ((item 1 of pos) as text) & "," & ((item 2 of pos) as text) & "," & ((item 1 of sz) as text) & "," & ((item 2 of sz) as text)
            end tell
        end tell
    ''')
    if not out or out=="NONE": return None
    x,y,w,h = [int(float(v)) for v in out.split(",")]
    return {"x":x,"y":y,"w":w,"h":h}

def raise_place(pid, x=80, y=50):
    osa(f'''
        tell application "System Events"
            set p to first process whose unix id is {pid}
            set frontmost of p to true
            if (count of windows of p) is 0 then return
            set position of window 1 of p to {{{x}, {y}}}
        end tell
    ''')

def screenshot(pid, name, bounds):
    raise_place(pid)
    time.sleep(0.3)
    b = find_window(pid) or bounds
    # If the window went fullscreen (very large), crop a 16:9 game area later
    path = RAW / f"{name}.png"
    rect = f"{b['x']},{b['y']},{b['w']},{b['h']}"
    subprocess.run(["screencapture","-x","-o","-R",rect,str(path)], capture_output=True)
    print(f"  SHOT {name} size={path.stat().st_size if path.exists() else 0} bounds={b}", flush=True)
    return b

def main():
    env = os.environ.copy(); env["PONG3D_DEMO_UNLOCK"]="1"
    proc = subprocess.Popen([str(BIN)], env=env, stdout=open(TMP/"demo-stdout.log","w"),
                            stderr=open(TMP/"demo-stderr.log","w"), start_new_session=True)
    print("pid", proc.pid, flush=True)
    bounds=None
    for _ in range(40):
        time.sleep(0.5)
        if proc.poll() is not None:
            print("died", Path(TMP/"demo-stderr.log").read_text()[-1500:]); return 2
        bounds=find_window(proc.pid)
        if bounds and bounds["w"]>=800: break
    if not bounds:
        print("no window"); return 3
    raise_place(proc.pid)
    time.sleep(3.5)
    bounds = find_window(proc.pid) or bounds

    # 1) Enter a real match via play (not phase)
    write_cmd("arenasel 19\nplay")
    time.sleep(4.0)
    bounds = screenshot(proc.pid, "f01-quebec-play", bounds)

    # 2) Planet: up 3.6s then hold — burst
    write_cmd("toplanet")
    time.sleep(2.0)
    bounds = screenshot(proc.pid, "f02-planete-up", bounds)
    time.sleep(2.2)
    bounds = screenshot(proc.pid, "f03-planete-globe", bounds)
    time.sleep(1.5)
    bounds = screenshot(proc.pid, "f04-planete-hold", bounds)

    # 3) Travel to Nova Scotia (arc + down ~6s)
    write_cmd("travel 24")
    time.sleep(3.5)
    bounds = screenshot(proc.pid, "f05-voyage-arc", bounds)
    time.sleep(4.0)
    bounds = screenshot(proc.pid, "f06-voyage-down", bounds)

    write_cmd("planetstop")
    time.sleep(1.0)

    # 4) Tournament from title
    write_cmd("phase 0")
    time.sleep(1.2)
    write_cmd("tour")
    time.sleep(1.8)
    bounds = screenshot(proc.pid, "f07-tournoi-setup", bounds)
    write_cmd("tourstart")
    time.sleep(1.8)
    bounds = screenshot(proc.pid, "f08-tournoi-tableau", bounds)

    # 5) Cup + fireworks (keep fw even if tourcup closes the screen)
    write_cmd("tourcup\nfw 1")
    time.sleep(1.2)
    bounds = screenshot(proc.pid, "f09-coupe-a", bounds)
    time.sleep(1.8)
    bounds = screenshot(proc.pid, "f10-coupe-b", bounds)

    # 6) Wishlist end (from a match)
    write_cmd("play")
    time.sleep(2.5)
    write_cmd("over")
    time.sleep(2.0)
    bounds = screenshot(proc.pid, "f11-wishlist", bounds)

    subprocess.run(["osascript","-e",'tell application id "com.crackheads.pong3d.demo" to quit'], capture_output=True)
    for _ in range(20):
        if proc.poll() is not None: break
        time.sleep(0.3)
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill()
    print("done", flush=True)
    return 0

if __name__=="__main__":
    sys.exit(main())
