# Hooking Brekem Generation into an engine

Two ways, pick one:

- **A. Use the math only.** Your engine already has a frame limiter: set it to `bkgen::RealFrameTarget(config)` every
  time the player changes the frame limit, V-Sync, or frame generation. Easiest, works almost everywhere.
- **B. Use the pacer.** Call `pacer.Wait()` at the start of every real frame and let Brekem Generation do the waiting.
  Use it when your engine's limiter is imprecise or you write your own loop. Turn the engine's limiter off.

In both cases, update the config whenever an option changes.

## Your own loop (C++)

```cpp
#define BREKEM_GENERATION_IMPLEMENTATION   // in one .cpp only
#include "brekem_generation.h"

bkgen::Pacer pacer;

void OnOptionsChanged(double fpsLimit, bool frameGenOn, bool vsync, double refreshHz)
{
    pacer.Configure({ fpsLimit, frameGenOn ? 2 : 1, vsync, refreshHz });
}

void GameLoop()
{
    while (running)
    {
        pacer.Wait();        // before input, so input is as fresh as possible
        PollInput();
        Update();
        Render();            // the frame generator adds its frame(s) on present
    }
}
```

## Unreal Engine (C++)

Option A with the engine limiter:

```cpp
#include "brekem_generation.h"   // BREKEM_GENERATION_IMPLEMENTATION in one .cpp of your module

void ApplyFrameLimit(float FpsLimit, bool bFrameGen, bool bVSync)
{
    bkgen::Config C;
    C.target_fps = FpsLimit;              // UGameUserSettings::GetFrameRateLimit(); 0 = unlimited
    C.multiplier = bFrameGen ? 2 : 1;     // e.g. r.FidelityFX.FI.Enabled / r.XeFG.Enabled / r.Streamline.DLSSG.Enable
    C.vsync = bVSync;
    C.refresh_hz = 60.0;                  // read the monitor's real rate on your platform
    const double Real = bkgen::RealFrameTarget(C);
    GEngine->SetMaxFPS(static_cast<float>(Real));   // same as t.MaxFPS; 0 = unlimited
}
```

Call it after `UGameUserSettings::ApplySettings`, because ApplySettings writes its own frame limit back.

## Godot 4 (GDScript)

The math is tiny, so you can port it instead of binding the header:

```gdscript
func real_frame_target(target_fps: float, multiplier: int, vsync: bool, refresh_hz: float) -> float:
    var out := target_fps
    if vsync and refresh_hz > 0.0:
        out = refresh_hz if target_fps <= 0.0 else min(target_fps, refresh_hz)
    return out / max(1, multiplier) if out > 0.0 else 0.0

func apply(target_fps: float, frame_gen: bool) -> void:
    var vsync := DisplayServer.window_get_vsync_mode() != DisplayServer.VSYNC_DISABLED
    var hz := DisplayServer.screen_get_refresh_rate()
    Engine.max_fps = int(round(real_frame_target(target_fps, 2 if frame_gen else 1, vsync, hz)))
```

## Unity (C#)

```csharp
static double RealFrameTarget(double targetFps, int multiplier, bool vsync, double refreshHz)
{
    double output = targetFps;
    if (vsync && refreshHz > 0) output = targetFps <= 0 ? refreshHz : System.Math.Min(targetFps, refreshHz);
    return output > 0 ? output / System.Math.Max(1, multiplier) : 0;
}

void Apply(double targetFps, bool frameGen)
{
    double hz = Screen.currentResolution.refreshRateRatio.value;
    double real = RealFrameTarget(targetFps, frameGen ? 2 : 1, QualitySettings.vSyncCount > 0, hz);
    QualitySettings.vSyncCount = 0;   // let the frame generator present at the refresh rate
    Application.targetFrameRate = real > 0 ? (int)System.Math.Round(real) : -1;
}
```

## Notes

- With V-Sync and frame generation, use an even divisor of the refresh rate on screen (60 Hz: 60, 30, 20). That's
  what `SuggestTarget` returns when the machine can't hold the current target.
- Frame generation feels best with at least ~60 real fps. 30 + 30 looks like 60 but still responds like 30; say so in
  your options menu.
- Brekem Generation doesn't change how frames are generated; it only decides when each real frame starts.
