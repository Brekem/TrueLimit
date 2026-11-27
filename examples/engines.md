# Hooking TrueLimit into an engine

Two ways, pick one:

- **A. Use the math only.** Your engine already has a frame limiter: set it to `tl::RealFrameTarget(config)` every
  time the player changes the frame limit, V-Sync, or frame generation. Easiest, works almost everywhere.
- **B. Use the pacer.** Call `pacer.Wait()` at the start of every real frame and let TrueLimit do the waiting.
  Use it when your engine's limiter is imprecise or you write your own loop. Turn the engine's limiter off.

In both cases, update the config whenever an option changes.

## Your own loop (C++)

```cpp
#define TRUELIMIT_IMPLEMENTATION   // in one .cpp only
#include "truelimit.h"

tl::Pacer pacer;

void OnOptionsChanged(double fpsLimit, bool frameGenOn, bool vsync, double refreshHz)
{
    pacer.Configure({ fpsLimit, frameGenOn ? 2 : 1, vsync, refreshHz });   // refreshHz: tl::DetectRefreshHz()
}

void GameLoop()
{
    while (running)
    {
        pacer.Wait();        // before input, so input is as fresh as possible
        PollInput();
        Update();
        Render();
        pacer.BeforePresent();   // optional: keeps V-Sync blocking out of the "can't hold" check
        Present();           // the frame generator adds its frame on present
    }
}
```

## Unreal Engine (C++)

Option A with the engine limiter:

```cpp
#include "truelimit.h"   // TRUELIMIT_IMPLEMENTATION in one .cpp of your module

void ApplyFrameLimit(float FpsLimit, bool bFrameGen, bool bVSync)
{
    tl::Config C;
    C.target_fps = FpsLimit;              // UGameUserSettings::GetFrameRateLimit(); 0 = unlimited
    C.multiplier = bFrameGen ? 2 : 1;     // e.g. r.FidelityFX.FI.Enabled / r.XeFG.Enabled / r.Streamline.DLSSG.Enable
    C.vsync = bVSync;
    C.refresh_hz = tl::DetectRefreshHz();  // exact rate (59.94 is not 60)
    const double Real = tl::RealFrameTarget(C);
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
- TrueLimit doesn't change how frames are generated; it only decides when each real frame starts.

## C API (C#, Godot GDExtension, Rust, ...)

Build `src/truelimit_c.cpp` as a shared library (see the top of `include/truelimit_c.h`) and bind the functions.
Untested sketch for Unity (C#):

```csharp
using System.Runtime.InteropServices;

[StructLayout(LayoutKind.Sequential)]
struct TlConfig { public double target_fps; public int multiplier; public int vsync; public double refresh_hz; public double spin_ms; public int vrr; }

static class TrueLimit
{
    [DllImport("truelimit")] public static extern void tl_config_default(ref TlConfig c);
    [DllImport("truelimit")] public static extern double tl_real_frame_target(ref TlConfig c);
    [DllImport("truelimit")] public static extern double tl_detect_refresh_hz();
}

// var c = new TlConfig(); TrueLimit.tl_config_default(ref c);
// c.multiplier = frameGen ? 2 : 1; c.vsync = 0; c.refresh_hz = TrueLimit.tl_detect_refresh_hz();
// Application.targetFrameRate = (int)System.Math.Round(TrueLimit.tl_real_frame_target(ref c));
```

## Unreal plugin

Instead of the snippet above, you can copy `unreal/TrueLimit` into your project's `Plugins` folder: it does the same
automatically every frame. If you change `include/truelimit.h`, copy it to
`unreal/TrueLimit/Source/TrueLimit/ThirdParty/` too.
