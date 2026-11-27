# Changelog

## 0.2.0 (2026-11-27)
- Renamed to TrueLimit (`include/truelimit.h`, namespace `tl`).
- The 50% rule: multipliers above 2x are treated as 2x; `over_half_generated` flags a generator that reports more.
- Stats are thread-safe; recent numbers use the last second, 1% low and jitter the last 1000 frames.
- `generated_is_estimate` says when generated fps is assumed rather than counted.
- `BeforePresent()` keeps time blocked on V-Sync out of the "can't hold" check; with V-Sync and no marks, no verdict.
- "Can't hold" is judged by the 95th percentile of work, not the average.
- `Configure()` can be called every frame (it only resets when values change).
- Exact refresh rate (`DetectRefreshHz()`, e.g. 59.94) and variable refresh support (`vrr`, `VrrCap()`).
- Low-power mode (`spin_ms = 0`) and a timer fallback for Windows before 10 (1803).
- C API (`include/truelimit_c.h`) for C, C#, Godot, Rust and other languages; can be built as a DLL.
- Version macros (`TRUELIMIT_VERSION`).

## 0.1.0 (2026-11-27)
- First version (as Brekem Generation): real-frame cap = screen target / multiplier, precise pacing, stats.
