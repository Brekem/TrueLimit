# TrueLimit

**A frame limiter that understands frame generation.** By Brekem. Version 0.2.0 ([changelog](CHANGELOG.md)).

Turn on frame generation (FSR 3, XeFG, DLSS-G...) with a 60 fps limit in most games and you get 60 real + 60
generated = 120, which fights V-Sync and stutters. With TrueLimit, a 60 fps limit and 2x frame generation give
**30 real + 30 generated = 60**, evenly paced.

| Typical limiter (simulated 2x frame generation) | TrueLimit |
|---|---|
| ![typical](docs/img/demo_typical.png) | ![TrueLimit](docs/img/demo_truelimit.png) |

*From the included demo (`demo/demo_win32.cpp`), a fake game with 5-20 ms of work per frame. Bars are real-frame
intervals; green = within 1 ms of the target.*

## What's in it
- **`include/truelimit.h`**: single C++17 header, no dependencies, MIT.
- **`include/truelimit_c.h` + `src/truelimit_c.cpp`**: C API (and DLL / shared library) for C, C#, Godot, Rust...
- **`unreal/TrueLimit`**: drop-in Unreal Engine plugin. Enable it and it works on its own (see below).
- **`demo/`**: the Windows demo above (SPACE switches mode).
- **`tools/measure.ps1`**: summarizes PresentMon captures of a real game (what actually reaches the screen).
- **`docs/reporting-generated.md`**: how to feed the generator's real count (FSR, XeFG, DLSS-G).

## Features
- Caps real frames at `screen target / multiplier`, with V-Sync and the **exact** refresh rate (59.94 Hz is not 60;
  `tl::DetectRefreshHz()` reads it on Windows), or under the variable-refresh range with `vrr` (G-Sync/FreeSync).
- **The 50% rule:** it never plans for more than one generated frame per real frame (3x or 4x is treated as 2x). It
  can't stop a generator that is set to 3x on its own, but if you report generated frames it flags that case
  (`over_half_generated`) so the game can turn it down.
- Precise pacing: high-resolution timer plus a short busy wait (`spin_ms`, set 0 for a low-power mode), re-anchoring
  after hitches (no burst of fast frames).
- Stats safe to read from another thread: real, generated and on-screen fps over the last second (reacts to scene
  changes), 1% low and jitter over the last 1000 frames. Generated fps is marked as an estimate unless you report the
  real count.
- Warns when the machine can't hold the target, judged by its slow frames (95th percentile), not the average, and
  suggests a target it can hold evenly (60 Hz: 60 → 30 → 20). Call `BeforePresent()` so time blocked on V-Sync isn't
  counted as work; without it, and with V-Sync on, it gives no verdict instead of a wrong one.
- `Configure()` can be called every frame; it only resets when the values change.

## Quick start (C++)

```cpp
#define TRUELIMIT_IMPLEMENTATION   // in one .cpp
#include "truelimit.h"

tl::Pacer pacer;
tl::Config c;
c.target_fps = 60;                     // the game's frame limit
c.multiplier = 2;                      // frame generation on (1 = off)
c.vsync = true;
c.refresh_hz = tl::DetectRefreshHz();
pacer.Configure(c);

while (running) {
    pacer.Wait();            // start of every real frame
    UpdateAndRender();
    pacer.BeforePresent();   // optional, right before Present
    Present();
}
```

If your engine already has a good limiter, just set it to `tl::RealFrameTarget(config)`.
See [examples/engines.md](examples/engines.md) for your own loop, Unreal, Godot and Unity.

## Unreal Engine plugin
Copy `unreal/TrueLimit` into your project's `Plugins` folder and enable it. Every frame it reads the frame limit and
V-Sync from `UGameUserSettings`, checks whether AMD FSR, Intel XeFG or NVIDIA DLSS frame generation is on, and sets
`t.MaxFPS` to the real-frame target (re-applying it after `ApplySettings`). Console variables: `tl.Enable`,
`tl.Multiplier`, `tl.RefreshHz`. Blueprint: `TrueLimit Subsystem > Get Real Frame Target / Is Frame Generation On`.
Written for Unreal Engine 5; see the status note below for what has been checked.

## Measure a real game
```
powershell -ExecutionPolicy Bypass -File tools\measure.ps1 -PresentMon C:\Tools\PresentMon.exe -Process MyGame.exe -Seconds 30 -Out with.csv
powershell -ExecutionPolicy Bypass -File tools\measure.ps1 -Csv without.csv,with.csv
```
PresentMon (Intel, MIT) isn't included; get it from github.com/GameTechDev/PresentMon/releases.

## Test
```
build_test.bat                                                        (Windows: MSVC, C API DLL, clang)
c++ -std=c++17 -O2 -pthread -Iinclude tests/simulate.cpp -o simulate  (Linux/macOS)
```
GitHub Actions builds on Windows, Linux (gcc, clang) and macOS (`.github/workflows/ci.yml`).
On shared CI machines only the math checks are required; the timing runs are informative.

## Honest limits
- It decides **when real frames start**; it doesn't generate frames or change how a generator works.
- The tests and the demo use fake CPU work and the same clock the pacer uses: they show the waiting is precise, not
  that frames reach the screen evenly. Measure a real game (`tools/measure.ps1`), especially when the GPU is the
  bottleneck.
- In Unreal (and most engines with a built-in limiter) the practical part is the math: the engine's limit set to
  `RealFrameTarget()`. The precise `Wait()` pacing matters most for custom engines and loops.
- `DetectRefreshHz()` reads the primary display only; on variable-refresh monitors it returns the maximum rate. Pass
  the right rate yourself in those cases.
- On Windows before 10 (1803) there is no high-resolution timer: TrueLimit falls back to a 1 ms system timer and a
  longer busy wait, so pacing is less exact there.
- **macOS is not verified on real hardware.** It builds and passes the math checks in CI, but GitHub's macOS virtual
  machines oversleep badly (a 5 ms sleep took ~14 ms on average, up to 28 ms), so the timing runs there can't judge
  TrueLimit. Linux and Windows CI machines pace correctly (30.0 real + 30.0 generated). Reports from real Macs welcome.
- If your frame generator already paces itself with V-Sync (some FSR 3 setups halve the game's rate on their own),
  measure before stacking both: two limiters can add a little input latency.
- 30 real + 30 generated looks like 60 but responds like 30. Frame generation feels best from ~60 real fps.
- Not tested inside a shipped game yet; reports welcome.

## License
MIT © 2026 Brekem. Español: [README.es.md](README.es.md).
