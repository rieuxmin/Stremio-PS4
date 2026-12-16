#!/usr/bin/env python3
"""Time offscreen desktop startup; see docs/STARTUP_PERFORMANCE.md."""

import argparse
import os
from pathlib import Path
import selectors
import statistics
import subprocess
import time


def run(executable, data, demo, timeout):
    env = os.environ.copy()
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "STREMIO_PS4_DEMO", "STREMIO_PS4_DEMO_ADDONS"):
        env.pop(key, None)
    env.update(
        SDL_VIDEODRIVER="offscreen",
        LIBGL_ALWAYS_SOFTWARE="1",
        MESA_SHADER_CACHE_DISABLE="true",
        STREMIO_PS4_DATA=str(data),
        STREMIO_PS4_WINDOW="1280x720",
        STREMIO_PS4_SCRIPT="wait 900; quit",
    )
    if demo:
        env["STREMIO_PS4_DEMO"] = "1"
    started = time.monotonic()
    process = subprocess.Popen([str(executable)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    first_frame = catalog = None
    graphics_error = None
    pending = b""
    selector = selectors.DefaultSelector()
    try:
        selector.register(process.stderr, selectors.EVENT_READ)
        while time.monotonic() - started < timeout:
            events = selector.select(max(0, timeout - (time.monotonic() - started)))
            if not events:
                break
            chunk = os.read(process.stderr.fileno(), 65536)
            if not chunk:
                break
            pending += chunk
            while b"\n" in pending:
                line, pending = pending.split(b"\n", 1)
                elapsed = (time.monotonic() - started) * 1000
                if any(marker in line for marker in (b"SDL_Init failed:", b"SDL_CreateWindow failed:",
                                                     b"SDL_GL_CreateContext failed:")):
                    graphics_error = line.decode(errors="replace")
                if b"startup: first frame " in line:
                    first_frame = elapsed
                if b"startup sync: first catalog with items " in line:
                    catalog = elapsed
            if first_frame is not None and (not demo or catalog is not None):
                break
    finally:
        selector.close()
        if process.poll() is None:
            process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        process.stderr.close()
    if first_frame is None or (demo and catalog is None):
        raise RuntimeError(graphics_error or "startup event missing; process exited or timed out")
    return first_frame, catalog


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=lambda p: Path(p).resolve())
    parser.add_argument("data_root", type=lambda p: Path(p).resolve(), help="new directory for isolated run data")
    parser.add_argument("--demo", action="store_true", help="measure first nonempty network catalog in demo mode")
    parser.add_argument("--runs", type=int, default=11)
    parser.add_argument("--timeout", type=float, default=30)
    args = parser.parse_args()
    if args.runs < 1 or args.timeout <= 0:
        parser.error("--runs and --timeout must be positive")
    args.data_root.mkdir(mode=0o700)  # Refuse to reuse or overwrite existing data.
    frames, catalogs = [], []
    for i in range(args.runs):
        data = args.data_root / str(i + 1)
        data.mkdir(mode=0o700)
        frame, catalog = run(args.executable, data, args.demo, args.timeout)
        frames.append(frame)
        line = f"{i + 1}: launch to first-frame log {frame:.1f} ms"
        if catalog is not None:
            catalogs.append(catalog)
            line += f"; launch to first nonempty catalog log {catalog:.1f} ms"
        print(line, flush=True)
    for label, values in (("first frame", frames), ("first nonempty catalog", catalogs)):
        if values:
            print(f"{label}: median {statistics.median(values):.1f} ms; range {min(values):.1f}–{max(values):.1f} ms")


if __name__ == "__main__":
    main()
