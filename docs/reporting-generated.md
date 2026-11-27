# Reporting real generated-frame counts

Without reports, TrueLimit assumes `real_fps * (multiplier - 1)` generated frames and sets `generated_is_estimate`.
That number is a guess: if the generator is off, failing, or running in 3x, the guess is wrong. Reporting the real
count fixes the stats and turns on the 50% check (`over_half_generated`).

## The pattern

Most generators expose (or can be patched to expose) a **running total** of generated frames. Report the difference
once per real frame:

```cpp
static int64_t last_total = 0;
const int64_t total = GetGeneratedFrameTotal();   // from your frame generator
pacer.ReportGenerated(static_cast<int>(total - last_total));
last_total = total;
```

`ReportGenerated` can be called from any thread (for example from the generator's presenter thread, once per frame
it presents). Counts are attributed to the next `Wait()`, and the 50% check looks at the last second.

## AMD FSR 3 / 4 frame generation (FidelityFX SDK)

The interpolation swap chain decides, per present, whether to show a generated frame. Count where it does so. In the
FidelityFX SDK's frame interpolation swap chain (DX12) that's the present path that dispatches the interpolated frame;
in AMD's Unreal plugin (`FFXFrameInterpolation` module) it's the spot where the interpolated frame is allowed for the
current present. Add a counter there and export it, for example:

```cpp
// in the plugin, where an interpolated frame is presented
static std::atomic<int32_t> GGeneratedFrames{0};
GGeneratedFrames += bInterpolatedFrameAllowed ? 1 : 0;

extern "C" __declspec(dllexport) int32_t TrueLimitGeneratedFrames() { return GGeneratedFrames; }
```

Then, from the game, look the function up in the plugin's module (`GetModuleHandle` + `GetProcAddress`, or link it
directly) and report the difference each frame as above. Keep the patch small and re-apply it when you update the
plugin; the plugin is MIT-licensed.

## Intel XeFG, NVIDIA DLSS-G (Streamline)

These SDKs report frame-generation state through their own APIs (for Streamline, the DLSS-G state/feedback
structures include how many frames were presented). Use whatever count they expose with the same pattern. Check the
SDK version you ship: field names change between versions.

## Tools outside the game (Lossless Scaling, driver-level AFMF)

They don't report into the game. Leave `ReportGenerated` unused; the stats will say they're estimates.
