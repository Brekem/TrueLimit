// Brekem Generation test: checks the math and runs a fake game loop with frame generation.
// Build (Windows, MSVC):  cl /std:c++17 /O2 /EHsc /I include tests\simulate.cpp
// Build (gcc/clang):      c++ -std=c++17 -O2 -Iinclude tests/simulate.cpp -o simulate
#define BREKEM_GENERATION_IMPLEMENTATION
#include "brekem_generation.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

namespace
{
    int failures = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok)
        {
            ++failures;
        }
    }

    bool Near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

    // Busy work of an exact length (a sleep would be too imprecise for the test).
    void Work(double ms)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(ms);
        while (std::chrono::steady_clock::now() < end)
        {
        }
    }

    bkgen::Stats Run(bkgen::Pacer& pacer, double seconds, double work_min_ms, double work_max_ms, double hitch_ms = 0.0,
        double* min_interval_after_hitch = nullptr)
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> dist(work_min_ms, work_max_ms);
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        bool hitched = false;
        int after_hitch = 0;
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds)
        {
            pacer.Wait();
            const auto now = std::chrono::steady_clock::now();
            const double interval = std::chrono::duration<double, std::milli>(now - last).count();
            last = now;
            if (hitched && after_hitch > 0 && after_hitch <= 10 && min_interval_after_hitch)
            {
                *min_interval_after_hitch = std::fmin(*min_interval_after_hitch, interval);
            }
            if (hitched)
            {
                ++after_hitch;
            }
            const bool hitch_now = hitch_ms > 0.0 && !hitched &&
                std::chrono::duration<double>(now - start).count() > seconds / 2;
            if (hitch_now)
            {
                hitched = true;
                Work(hitch_ms);
            }
            else
            {
                Work(dist(rng));
            }
        }
        return pacer.GetStats();
    }

    void Print(const char* name, const bkgen::Stats& s)
    {
        std::printf("      %s: %.1f fps on screen (%.1f real + %.1f generated), 1%% low %.1f, jitter %.2f ms, target %.1f real%s",
            name, s.output_fps, s.real_fps, s.generated_fps, s.one_percent_low_fps, s.jitter_ms, s.real_target_fps,
            s.holding_target ? "\n" : "");
        if (!s.holding_target)
        {
            std::printf(", NOT holding; suggested screen target %.1f\n", s.suggested_target_fps);
        }
    }
}

int main()
{
    using bkgen::Config;

    std::printf("Math\n");
    Check(bkgen::RealFrameTarget(Config{ 60, 2, false, 0 }) == 30, "limit 60, 2x -> 30 real");
    Check(bkgen::RealFrameTarget(Config{ 120, 3, false, 0 }) == 60, "limit 120, 3x asked -> capped to 2x -> 60 real");
    Check(bkgen::RealFrameTarget(Config{ 60, 4, true, 60 }) == 30, "4x asked is also capped: never over 50% generated");
    Check(bkgen::EffectiveMultiplier(Config{ 60, 3, false, 0 }) == 2, "effective multiplier of 3x is 2");
    Check(bkgen::RealFrameTarget(Config{ 0, 2, true, 60 }) == 30, "no limit, V-Sync 60 Hz, 2x -> 30 real");
    Check(bkgen::RealFrameTarget(Config{ 144, 2, true, 60 }) == 30, "limit 144 but V-Sync 60 Hz, 2x -> 30 real");
    Check(bkgen::RealFrameTarget(Config{ 60, 1, false, 0 }) == 60, "generation off -> 60 real");
    Check(bkgen::RealFrameTarget(Config{ 0, 2, false, 0 }) == 0, "no limit, no V-Sync -> uncapped");
    Check(bkgen::RealFrameTarget(Config{ 60, 0, false, 0 }) == 60, "multiplier 0 is treated as 1");
    Check(bkgen::SuggestTarget(Config{ 60, 2, true, 60 }, 22) == 30, "V-Sync 60 Hz, 2x, machine does 22 -> 30 on screen");
    Check(bkgen::SuggestTarget(Config{ 120, 2, true, 120 }, 45) == 60, "V-Sync 120 Hz, 2x, machine does 45 -> 60 on screen");
    Check(bkgen::SuggestTarget(Config{ 60, 2, false, 0 }, 22.7) == 44, "no V-Sync, 2x, machine does 22.7 -> 44 on screen");

    std::printf("\nPacing (fake game, a few seconds each)\n");
    {
        bkgen::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        const bkgen::Stats s = Run(pacer, 3.0, 10.0, 20.0);
        Print("limit 60 + V-Sync, 2x, work 10-20 ms", s);
        Check(Near(s.real_fps, 30.0, 0.6), "30 real fps");
        Check(Near(s.output_fps, 60.0, 1.2), "60 on screen");
        Check(s.jitter_ms < 1.5, "even pacing (jitter under 1.5 ms)");
        Check(s.holding_target, "holding the target");
    }
    {
        bkgen::Pacer pacer;
        pacer.Configure(Config{ 120, 3, false, 0 });
        const bkgen::Stats s = Run(pacer, 3.0, 6.0, 14.0);
        Print("limit 120, 3x asked (capped to 2x), work 6-14 ms", s);
        Check(Near(s.real_fps, 60.0, 1.2), "60 real fps");
        Check(s.generated_fps <= s.real_fps, "generated is at most half of the screen");
    }
    {
        bkgen::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        for (int i = 0; i < 30; ++i)
        {
            pacer.Wait();
            pacer.ReportGenerated(2);   // a generator stuck in 3x mode
            Work(10.0);
        }
        const bkgen::Stats s = pacer.GetStats();
        Print("generator reports 2 generated per real frame", s);
        Check(s.over_half_generated, "flags more than 50% generated");
    }
    {
        bkgen::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        const bkgen::Stats s = Run(pacer, 2.0, 44.0, 46.0);
        Print("limit 60 + V-Sync, 2x, slow machine (45 ms)", s);
        Check(!s.holding_target, "reports it can't hold 30 real");
        Check(s.suggested_target_fps == 30, "suggests 30 on screen (15 real + 15 generated)");
    }
    {
        bkgen::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        double min_after = 1e9;
        Run(pacer, 3.0, 10.0, 12.0, 200.0, &min_after);
        std::printf("      after a 200 ms hitch, shortest of the next 10 frames: %.1f ms\n", min_after);
        Check(min_after > 30.0, "no burst of fast frames after a hitch");
    }

    std::printf("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "SOME FAILED", failures);
    return failures == 0 ? 0 : 1;
}
