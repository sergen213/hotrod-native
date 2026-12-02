#!/usr/bin/env python3
"""Deterministic Quick Race driver for the original HotRod.exe under Wine (reference harness).

Starts from the main menu, clicks Quick Race, records the game window at 30 fps (video + per-frame log),
holds Accelerate (W) in neutral during the countdown, shifts into 1st (E) as soon as the YOUR CAR timer starts
(= green; the HUD timer counts from green), then upshifts whenever the tach needle reaches --shift-rpm (x100).
After the finish it skips the replay (F3) and screenshots the stats screen.

Usage: drive.py <run-dir> [--shift-rpm 60] [--max-gear 4] [--click 'x y']
Needs: tools/wine-reference/kwin.sh start; run.sh (game at main menu). Window is 1024x768, 3D in the top-left 800x600.
"""
import argparse, json, math, os, subprocess, sys, time
import numpy as np

H = os.path.dirname(os.path.abspath(__file__))
W, Hh = 1024, 768
TIMER = (662, 40, 765, 72)        # YOUR CAR timer digits (x0,y0,x1,y1) in window pixels
TACH_C = (714, 514)                # tach centre
GEAR = (752, 395, 785, 440)        # gear digit box


def env():
    out = subprocess.run(['bash', '-c', f'. {H}/env.sh; env -0'], capture_output=True).stdout.split(b'\0')
    return dict(l.decode().split('=', 1) for l in out if b'=' in l)


def tach_rpm(f):
    """Needle angle -> rpm/100. The red needle passes through the hub with a short tail (r < ~25 px);
    a static red/yellow redline arc sits at r > 27 px between about -40 and +25 deg."""
    cx, cy = TACH_C
    sub = f[cy - 46:cy + 47, cx - 46:cx + 47].astype(int)
    r, g, b = sub[..., 0], sub[..., 1], sub[..., 2]
    ys, xs = np.nonzero((r > 140) & (g < 80) & (b < 80))
    dx, dy = xs - 46.0, 46.0 - ys          # y up
    rad = np.hypot(dx, dy)
    ang = np.degrees(np.arctan2(dy, dx))
    core = (rad > 6) & (rad < 26)
    if core.sum() < 6:
        return None
    # axis through the hub (mod 180) from the second moments of the core pixels
    cxx, cyy, cxy = (dx[core] ** 2).mean(), (dy[core] ** 2).mean(), (dx[core] * dy[core]).mean()
    phi = 0.5 * math.degrees(math.atan2(2 * cxy, cxx - cyy))
    arc = lambda a: -42 <= ((a + 180) % 360) - 180 <= 27
    outer = (rad > 29) & (rad < 45) & ~np.array([arc(x) for x in ang], bool)
    best = None
    for th in (phi, phi + 180):
        d = np.abs(((ang[outer] - th) + 180) % 360 - 180)
        cnt = int((d < 12).sum())
        if best is None or cnt > best[1]:
            best = (th, cnt)
    th = best[0] if best[1] > 0 else (phi if arc(phi) else phi + 180)
    th = ((th + 180) % 360) - 180
    if th < -90:
        th += 360
    # dial: 0 at 215 deg, 70 at -37.5 deg (measured on the 1024x768 HUD), linear
    return (215.0 - th) / (252.5 / 70.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--shift-rpm', type=float, default=60.0)
    ap.add_argument('--max-gear', type=int, default=4)
    ap.add_argument('--click', default='200 290', help='virtual x y to click first (main menu Quick Race; stats Race Again = 281 469; "" = none)')
    ap.add_argument('--timeout', type=float, default=90)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    e = env()
    wid = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^HotRod$'], env=e,
                         capture_output=True, text=True).stdout.split()[-1]
    srv = subprocess.Popen(['wine', f"{e['HR_REF']}/bin/wkey.exe", 'serve'], env=e, stdin=subprocess.PIPE,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, bufsize=1)

    def cmd(c):
        srv.stdin.write(c + '\n'); srv.stdin.flush(); srv.stdout.readline()

    ff = subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'x11grab', '-framerate', '30',
                           '-window_id', wid, '-i', e['DISPLAY'],
                           '-map', '0', '-c:v', 'libx264', '-crf', '18', '-preset', 'ultrafast', f'{a.out}/run.mkv',
                           '-map', '0', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'],
                          env=e, stdout=subprocess.PIPE)
    if a.click:
        cmd('vclick ' + a.click)
    log, events = [], []
    t0 = time.monotonic()
    ref_timer = None; hud_since = None; green = None; gear = -1; last_shift = 0; last_change = None
    last_w = 0; prev_timer = None; finished = None; moved = 0; armed = False
    n = 0
    while True:
        buf = ff.stdout.read(W * Hh * 3)
        if len(buf) < W * Hh * 3:
            break
        f = np.frombuffer(buf, np.uint8).reshape(Hh, W, 3)
        t = time.monotonic() - t0
        n += 1
        x0, y0, x1, y1 = TIMER
        tim = f[y0:y1, x0:x1].astype(np.int16)
        rpm = tach_rpm(f)
        # HUD present: tach found and timer box mostly dark (black LCD with red digits)
        hud_now = rpm is not None and tim[..., 2].mean() < 60
        if hud_now and hud_since is None:
            hud_since = t; events.append(['hud', t])
        if hud_since is not None and ref_timer is None and t - hud_since > 1.5:
            ref_timer = tim.copy()     # "0.00" after the loading cross-fade has finished
        if ref_timer is not None and green is None:
            if t - last_w > 1.0:
                cmd('down 57'); last_w = t
            moved = moved + 1 if np.abs(tim - ref_timer).mean() > 3.0 else 0
            if moved >= 2:             # two consecutive frames: the YOUR CAR timer is running = green
                green = t; events.append(['green_seen', t])
                cmd('key 45 40'); gear = 0; last_shift = t; events.append(['shift', t, gear])
        elif green is not None and finished is None:
            # upshift on an upward crossing of shift_rpm only (the needle stays high for a while after a
            # shift, and right after the launch from the neutral rev limiter)
            if rpm is not None and rpm < a.shift_rpm - 8:
                armed = True
            if armed and rpm is not None and rpm >= a.shift_rpm and gear < a.max_gear - 1 and t - last_shift > 0.3:
                cmd('key 45 40'); gear += 1; last_shift = t; armed = False; events.append(['shift', t, gear, rpm])
            if prev_timer is not None and np.abs(tim - prev_timer).mean() > 1.0:
                last_change = t
            if last_change is not None and t - last_change > 1.5 and t - green > 3:
                finished = t; events.append(['finish_seen', t]); cmd('up 57')
        prev_timer = tim
        log.append([round(t, 4), None if rpm is None else round(rpm, 2), gear])
        if n % 30 == 0:
            print(f'{t:6.2f} rpm={rpm} gear={gear} hud={hud_now} timerB={tim[..., 2].mean():.0f} ev={events[-1:]}', file=sys.stderr, flush=True)
        if finished is not None and t - finished > 1.0:
            break
        if t > a.timeout:
            events.append(['timeout', t]); break
    json.dump({'args': vars(a), 'events': events, 'frames': log}, open(f'{a.out}/drive.json', 'w'))
    print('loop done', file=sys.stderr, flush=True)
    # SIGINT + keep draining the raw pipe so ffmpeg can finalize the .mkv (SIGTERM left it truncated)
    import signal, threading
    threading.Thread(target=lambda: [None for _ in iter(lambda: ff.stdout.read(1 << 20), b'')], daemon=True).start()
    ff.send_signal(signal.SIGINT)
    try:
        ff.wait(timeout=10)
    except subprocess.TimeoutExpired:
        ff.kill()
    cmd('up 57')
    time.sleep(1.0); cmd('key 72 150')   # F3 skip replay -> stats
    time.sleep(3.0)
    subprocess.run([f'{H}/cap.sh', f'{a.out}/stats.png'])
    srv.stdin.close()
    try:
        srv.wait(timeout=5)
    except subprocess.TimeoutExpired:
        srv.kill()
    print(json.dumps(events))


if __name__ == '__main__':
    main()
