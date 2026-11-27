# TrueLimit

**A frame limiter that understands frame generation.** By Brekem.

Turn on frame generation (FSR 3, XeFG, DLSS-G...) with a 60 fps limit in most games and you get 60 real + 60
generated = 120, which fights V-Sync and stutters. With TrueLimit, a 60 fps limit and 2x frame generation give
**30 real + 30 generated = 60**, evenly paced.

- Single C++17 header (`include/truelimit.h`), no dependencies, MIT.
- Caps real frames at `screen target / multiplier`, with V-Sync and the **exact** refresh rate (59.94 Hz is not 60;
  `tl::DetectRefreshHz()` reads it on Windows).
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

## Quick start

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

## Test

```
build_test.bat                                                        (Windows, MSVC)
c++ -std=c++17 -O2 -pthread -Iinclude tests/simulate.cpp -o simulate  (Linux/macOS)
```

The test checks the math and runs a fake game loop. Sample run on Windows (MSVC 2022, 60 Hz display), all checks passed:

```
limit 60 + V-Sync, 2x, work 10-20 ms: 60.0 on screen (30.0 real + 30.0 generated), jitter 0.01 ms
same, low-power mode (no busy wait):  60.0 on screen (30.0 real + 30.0 generated), jitter 0.26 ms
limit 120, 3x asked (capped to 2x):   120.0 on screen (60.0 real + 60.0 generated)
fine on average, every 10th frame 45 ms: NOT holding (reported by the slow frames)
after a 200 ms hitch, shortest of the next 10 frames: 33.3 ms
```

## Honest limits
- It decides **when real frames start**; it doesn't generate frames or change how a generator works.
- The tests use fake CPU work and the same clock the pacer uses: the tiny jitter numbers show the waiting is precise,
  not that frames reach the screen evenly. That has to be measured in a real game, especially when the GPU is the
  bottleneck.
- In Unreal (and most engines with a built-in limiter) the practical part is the math: set the engine's limit to
  `RealFrameTarget()`. The precise `Wait()` pacing matters most for custom engines and loops.
- `DetectRefreshHz()` reads the primary display only; on variable-refresh (G-Sync/FreeSync) monitors it returns the
  maximum rate. Pass the right rate yourself in those cases.
- On Windows before 10 (1803) there is no high-resolution timer: TrueLimit falls back to a 1 ms system timer and a
  longer busy wait, so pacing is less exact there.
- If your frame generator already paces itself with V-Sync (some FSR 3 setups halve the game's rate on their own),
  measure before stacking both: two limiters can add a little input latency.
- 30 real + 30 generated looks like 60 but responds like 30. Frame generation feels best from ~60 real fps.
- Not tested inside a shipped game yet; reports welcome.

## License
MIT © 2026 Brekem. Español: [README.es.md](README.es.md).
