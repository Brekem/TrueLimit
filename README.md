# Brekem Generation

**A frame limiter that understands frame generation.**

Turn on frame generation (FSR 3, XeFG, DLSS-G...) with a 60 fps limit in most games and you get 60 real + 60
generated = 120, which fights V-Sync and stutters. With Brekem Generation, a 60 fps limit and 2x frame generation give
**30 real + 30 generated = 60**, evenly paced.

- Single C++17 header, no dependencies, MIT.
- Caps real frames at `screen target / multiplier`, with V-Sync taken into account.
- **Never more than 50% generated:** multipliers above 2x are treated as 2x, and it flags a generator that reports more.
- Precise pacing: a high-resolution timer plus a short spin, re-anchoring after hitches (no burst of fast frames).
- Stats: real, generated and on-screen fps, 1% low, jitter.
- Tells you when the machine can't hold the target and suggests one it can hold evenly (60 Hz: 60 → 30 → 20).

## Quick start

```cpp
#define BREKEM_GENERATION_IMPLEMENTATION   // in one .cpp
#include "brekem_generation.h"

bkgen::Pacer pacer;
pacer.Configure({ 60.0 /*fps limit*/, 2 /*frame gen 2x*/, true /*V-Sync*/, 60.0 /*Hz*/ });

while (running) {
    pacer.Wait();   // start of every real frame
    UpdateAndRender();
}
```

If your engine already has a good limiter, just set it to `bkgen::RealFrameTarget(config)`.
See [examples/engines.md](examples/engines.md) for your own loop, Unreal, Godot and Unity.

## Test

```
cl /std:c++17 /O2 /EHsc /I include tests\simulate.cpp      (Windows, or run build_test.bat)
c++ -std=c++17 -O2 -Iinclude tests/simulate.cpp -o simulate (Linux/macOS)
```

The test checks the math and runs a fake game loop. Sample run on Windows (RTX 3050 PC, MSVC 2022):

```
limit 60 + V-Sync, 2x, work 10-20 ms: 60.0 fps on screen (30.0 real + 30.0 generated), jitter under 0.5 ms
limit 120, 3x asked (capped to 2x): 119.2 fps on screen (59.6 real + 59.6 generated)
slow machine (45 ms): NOT holding; suggested screen target 30.0
after a 200 ms hitch, shortest of the next 10 frames: 33.2 ms
```

## Honest limits
- It decides **when real frames start**; it doesn't generate frames or change how a generator works.
- 30 real + 30 generated looks like 60 but responds like 30. Frame generation feels best from ~60 real fps.
- Not tested yet inside a shipped game; reports welcome.

## License
MIT © 2026 Brekem. Spanish: [README.es.md](README.es.md).
