// TrueLimit test: checks the math and runs a fake game loop with frame generation.
// Build (Windows, MSVC):  cl /std:c++17 /O2 /EHsc /I include tests\simulate.cpp   (or run build_test.bat)
// Build (gcc/clang):      c++ -std=c++17 -O2 -pthread -Iinclude tests/simulate.cpp -o simulate
#define TRUELIMIT_IMPLEMENTATION
#include "truelimit.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <thread>
#include <vector>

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

    struct RunOptions
    {
        double seconds = 3.0;
        double work_min_ms = 10.0;
        double work_max_ms = 20.0;
        int slow_every = 0;          // every Nth frame takes slow_ms instead
        double slow_ms = 0.0;
        double hitch_ms = 0.0;       // one long frame halfway through
        double* min_interval_after_hitch = nullptr;
        bool mark_present = false;       // call BeforePresent() after the work
        double present_block_ms = 0.0;   // simulated time blocked in Present (V-Sync)
        const tl::Config* configure_each_frame = nullptr;
        std::vector<double>* intervals = nullptr;   // filled with every frame interval in ms
    };

    // Share of frames whose interval is within tolerance_ms of target_ms. Robust to a rare OS hiccup, unlike stddev.
    double ShareOnTime(const std::vector<double>& intervals, double target_ms, double tolerance_ms)
    {
        if (intervals.size() < 2)
        {
            return 0.0;
        }
        size_t on_time = 0;
        for (size_t i = 1; i < intervals.size(); ++i)   // the first interval includes setup
        {
            on_time += std::fabs(intervals[i] - target_ms) <= tolerance_ms ? 1 : 0;
        }
        return static_cast<double>(on_time) / static_cast<double>(intervals.size() - 1);
    }

    tl::Stats Run(tl::Pacer& pacer, const RunOptions& o)
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> dist(o.work_min_ms, o.work_max_ms);
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        bool hitched = false;
        int after_hitch = 0;
        for (int frame = 1; std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < o.seconds; ++frame)
        {
            if (o.configure_each_frame)
            {
                pacer.Configure(*o.configure_each_frame);
            }
            pacer.Wait();
            const auto now = std::chrono::steady_clock::now();
            const double interval = std::chrono::duration<double, std::milli>(now - last).count();
            last = now;
            if (o.intervals)
            {
                o.intervals->push_back(interval);
            }
            if (hitched && ++after_hitch >= 2 && after_hitch <= 11 && o.min_interval_after_hitch)
            {
                *o.min_interval_after_hitch = std::fmin(*o.min_interval_after_hitch, interval);
            }
            if (o.hitch_ms > 0.0 && !hitched && std::chrono::duration<double>(now - start).count() > o.seconds / 2)
            {
                hitched = true;
                Work(o.hitch_ms);
            }
            else if (o.slow_every > 0 && frame % o.slow_every == 0)
            {
                Work(o.slow_ms);
            }
            else
            {
                Work(dist(rng));
            }
            if (o.mark_present)
            {
                pacer.BeforePresent();
            }
            Work(o.present_block_ms);
        }
        return pacer.GetStats();
    }

    void Print(const char* name, const tl::Stats& s)
    {
        std::printf("      %s: %.1f on screen (%.1f real + %.1f generated), 1%% low %.1f, jitter %.2f ms, target %.2f real",
            name, s.output_fps, s.real_fps, s.generated_fps, s.one_percent_low_fps, s.jitter_ms, s.real_target_fps);
        if (!s.holding_target)
        {
            std::printf(", NOT holding (suggests %.1f on screen)", s.suggested_target_fps);
        }
        std::printf("\n");
    }
}

int main(int argc, char** argv)
{
    // --math-only: skip the timing runs (for shared CI machines, where scheduling noise makes timing checks unreliable).
    const bool math_only = argc > 1 && std::string(argv[1]) == "--math-only";
    using tl::Config;

    std::printf("Math\n");
    Check(tl::RealFrameTarget(Config{ 60, 2, false, 0 }) == 30, "limit 60, 2x -> 30 real");
    Check(tl::RealFrameTarget(Config{ 120, 3, false, 0 }) == 60, "limit 120, 3x asked -> capped to 2x -> 60 real");
    Check(tl::RealFrameTarget(Config{ 60, 4, true, 60 }) == 30, "4x asked is also capped: never plans over 50% generated");
    Check(tl::EffectiveMultiplier(Config{ 60, 3, false, 0 }) == 2, "effective multiplier of 3x is 2");
    Check(tl::RealFrameTarget(Config{ 0, 2, true, 60 }) == 30, "no limit, V-Sync 60 Hz, 2x -> 30 real");
    Check(tl::RealFrameTarget(Config{ 144, 2, true, 60 }) == 30, "limit 144 but V-Sync 60 Hz, 2x -> 30 real");
    Check(Near(tl::RealFrameTarget(Config{ 0, 2, true, 59.94 }), 29.97, 1e-9), "V-Sync 59.94 Hz, 2x -> 29.97 real (not 30)");
    Check(tl::RealFrameTarget(Config{ 60, 1, false, 0 }) == 60, "generation off -> 60 real");
    Check(tl::RealFrameTarget(Config{ 0, 2, false, 0 }) == 0, "no limit, no V-Sync -> uncapped");
    Check(tl::RealFrameTarget(Config{ 60, 0, false, 0 }) == 60, "multiplier 0 is treated as 1");
    Check(tl::SuggestTarget(Config{ 60, 2, true, 60 }, 22) == 30, "V-Sync 60 Hz, 2x, machine does 22 -> 30 on screen");
    Check(tl::SuggestTarget(Config{ 120, 2, true, 120 }, 45) == 60, "V-Sync 120 Hz, 2x, machine does 45 -> 60 on screen");
    Check(tl::SuggestTarget(Config{ 60, 2, false, 0 }, 22.7) == 44, "no V-Sync, 2x, machine does 22.7 -> 44 on screen");
    {
        Config vrr{ 0, 2, false, 144 };
        vrr.vrr = true;
        Check(Near(tl::VrrCap(60), 59.0, 1e-9) && Near(tl::VrrCap(120), 116.0, 1e-9), "VRR cap: 60 Hz -> 59, 120 Hz -> 116");
        Check(Near(tl::RealFrameTarget(vrr), 138.24 / 2, 1e-9), "VRR 144 Hz, no limit, 2x -> 69.12 real (screen 138.24)");
        vrr.target_fps = 100;
        Check(tl::RealFrameTarget(vrr) == 50, "VRR 144 Hz, limit 100, 2x -> 50 real");
        vrr.vsync = true;
        Check(tl::SuggestTarget(vrr, 41.5) == 82, "VRR ignores the even-divisor rule: machine does 41.5 -> 82 on screen");
    }
    Check(std::string(TRUELIMIT_VERSION) == "0.2.0", "version macro");
    const double hz = tl::DetectRefreshHz();
    std::printf("      this PC's display: %.3f Hz\n", hz);
#if defined(_WIN32)
    Check(hz > 20.0 && hz < 1000.0, "detects the refresh rate");
#else
    Check(hz == 0.0, "reports 0 (unknown) outside Windows: the game passes its own rate");
#endif

    if (math_only)
    {
        std::printf("\n%s (%d failed, timing runs skipped)\n", failures == 0 ? "ALL PASSED" : "SOME FAILED", failures);
        return failures == 0 ? 0 : 1;
    }

    {
        // How good is this machine's clock? (Shared CI machines can be much worse than a real PC.)
        double sleep_over = 0.0, work_over = 0.0, worst_sleep = 0.0;
        const int n = 50;
        for (int i = 0; i < n; ++i)
        {
            auto t0 = std::chrono::steady_clock::now();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            const double slept = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            sleep_over += slept - 5.0;
            worst_sleep = std::fmax(worst_sleep, slept - 5.0);
            t0 = std::chrono::steady_clock::now();
            Work(10.0);
            work_over += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() - 10.0;
        }
        std::printf("\nThis machine: a 5 ms sleep overshoots by %.2f ms on average (worst %.2f ms); 10 ms of busy work overshoots by %.2f ms\n",
            sleep_over / n, worst_sleep, work_over / n);
    }

    std::printf("\nPacing (fake game, a few seconds each)\n");
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        RunOptions o;
        std::vector<double> intervals;
        o.intervals = &intervals;
        const tl::Stats s = Run(pacer, o);
        Print("limit 60 + V-Sync, 2x, work 10-20 ms", s);
        const double on_time = ShareOnTime(intervals, 1000.0 / 30.0, 0.5);
        std::printf("      %.1f%% of frames within 0.5 ms of 33.33 ms\n", on_time * 100.0);
        Check(Near(s.real_fps, 30.0, 0.6), "30 real fps");
        Check(Near(s.output_fps, 60.0, 1.2), "60 on screen");
        Check(on_time >= 0.95, "even pacing (95% of frames within 0.5 ms)");
        Check(s.holding_target, "holding the target");
    }
    {
        tl::Pacer pacer;
        Config c{ 60, 2, true, 60 };
        c.spin_ms = 0.0;
        pacer.Configure(c);
        RunOptions o;
        std::vector<double> intervals;
        o.intervals = &intervals;
        const tl::Stats s = Run(pacer, o);
        Print("same, low-power mode (no busy wait)", s);
        const double on_time = ShareOnTime(intervals, 1000.0 / 30.0, 2.0);
        std::printf("      %.1f%% of frames within 2 ms of 33.33 ms\n", on_time * 100.0);
        Check(Near(s.real_fps, 30.0, 1.0), "about 30 real fps without busy waiting");
        Check(on_time >= 0.90, "still even (90% of frames within 2 ms)");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 120, 3, false, 0 });
        RunOptions o;
        o.work_min_ms = 6.0;
        o.work_max_ms = 14.0;
        const tl::Stats s = Run(pacer, o);
        Print("limit 120, 3x asked (capped to 2x), work 6-14 ms", s);
        Check(Near(s.real_fps, 60.0, 1.2), "60 real fps");
        Check(s.generated_fps <= s.real_fps, "generated is at most half of the screen");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        for (int i = 0; i < 30; ++i)
        {
            pacer.Wait();
            pacer.ReportGenerated(2);   // a generator left in 3x mode
            Work(10.0);
        }
        const tl::Stats s = pacer.GetStats();
        Print("generator reports 2 generated per real frame", s);
        Check(s.over_half_generated, "flags more than 50% generated");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        RunOptions o;
        o.seconds = 2.0;
        o.work_min_ms = 44.0;
        o.work_max_ms = 46.0;
        o.mark_present = true;
        const tl::Stats s = Run(pacer, o);
        Print("slow machine (45 ms every frame)", s);
        Check(!s.holding_target, "reports it can't hold 30 real");
        Check(s.suggested_target_fps == 30, "suggests 30 on screen (15 real + 15 generated)");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        RunOptions o;
        o.work_min_ms = 9.0;
        o.work_max_ms = 11.0;
        o.slow_every = 10;
        o.slow_ms = 45.0;
        o.mark_present = true;
        const tl::Stats s = Run(pacer, o);
        Print("fine on average, but every 10th frame takes 45 ms", s);
        Check(!s.holding_target, "reports the hitches (judged by slow frames, not the average)");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        double min_after = 1e9;
        RunOptions o;
        o.work_min_ms = 10.0;
        o.work_max_ms = 12.0;
        o.hitch_ms = 200.0;
        o.min_interval_after_hitch = &min_after;
        Run(pacer, o);
        std::printf("      after a 200 ms hitch, shortest of the next 10 frames: %.1f ms\n", min_after);
        Check(min_after > 30.0, "no burst of fast frames after a hitch");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        std::atomic<bool> done{ false };
        std::atomic<int> reads{ 0 };
        std::thread reader([&] {
            while (!done)
            {
                const tl::Stats s = pacer.GetStats();
                if (s.samples >= 0)
                {
                    ++reads;
                }
                pacer.ReportGenerated(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));   // ~1000 reads/s: far more than a HUD
            }
        });
        RunOptions o;
        o.seconds = 2.0;
        const tl::Stats s = Run(pacer, o);
        done = true;
        reader.join();
        std::printf("      %d stats reads from another thread during the run, %.1f real fps\n", reads.load(), s.real_fps);
        Check(reads > 50 && Near(s.real_fps, 30.0, 0.6), "stats from another thread while pacing (no crash, pacing intact)");
    }

    std::printf("\nFixes from the second review\n");
    {
        tl::Pacer pacer;
        const Config c{ 60, 2, true, 60 };
        RunOptions o;
        o.seconds = 2.0;
        o.configure_each_frame = &c;
        const tl::Stats s = Run(pacer, o);
        Print("Configure() called every frame with the same values", s);
        Check(Near(s.real_fps, 30.0, 0.6) && s.samples > 50, "still limits to 30 and keeps its stats");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, true, 60 });
        RunOptions o;
        o.seconds = 2.0;
        o.work_min_ms = 9.0;
        o.work_max_ms = 11.0;
        o.present_block_ms = 20.0;   // blocked on V-Sync, not real work
        const tl::Stats unmarked = Run(pacer, o);
        Print("V-Sync, 10 ms work + 20 ms blocked in Present, no BeforePresent", unmarked);
        Check(!unmarked.work_measured && unmarked.holding_target, "no false 'can't hold' without marks");

        tl::Pacer marked_pacer;
        marked_pacer.Configure(Config{ 60, 2, true, 60 });
        o.mark_present = true;
        const tl::Stats marked = Run(marked_pacer, o);
        Print("same with BeforePresent", marked);
        Check(marked.work_measured && marked.holding_target, "measures only the real work (10 ms): holding");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 60, 2, false, 0 });
        for (int i = 0; i < 90; ++i)   // 3 s at 2x
        {
            pacer.Wait();
            pacer.ReportGenerated(1);
            Work(10.0);
        }
        const bool before = pacer.GetStats().over_half_generated;
        for (int i = 0; i < 35; ++i)   // then about 1 s at 3x
        {
            pacer.Wait();
            pacer.ReportGenerated(2);
            Work(10.0);
        }
        const tl::Stats s = pacer.GetStats();
        Print("3 s at 2x, then 1 s at 3x", s);
        Check(!before && s.over_half_generated, "the 50% flag reacts within about a second");
        Check(!s.generated_is_estimate, "counted generated frames are not marked as an estimate");
        tl::Pacer plain;
        plain.Configure(Config{ 60, 2, false, 0 });
        RunOptions o;
        o.seconds = 0.5;
        Check(Run(plain, o).generated_is_estimate, "without reports, generated frames are marked as an estimate");
    }
    {
        tl::Pacer pacer;
        pacer.Configure(Config{ 120, 2, false, 0 });   // 60 real: 16.7 ms per frame
        RunOptions slow;
        slow.seconds = 1.5;
        slow.work_min_ms = 24.0;
        slow.work_max_ms = 26.0;
        Run(pacer, slow);
        RunOptions fast;
        fast.seconds = 2.5;
        fast.work_min_ms = 4.0;
        fast.work_max_ms = 6.0;
        const tl::Stats s = Run(pacer, fast);
        Print("1.5 s of a heavy scene, then 2.5 s of a light one", s);
        Check(s.holding_target && Near(s.real_fps, 60.0, 1.2), "warning clears once the heavy scene is over");
    }

    std::printf("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "SOME FAILED", failures);
    return failures == 0 ? 0 : 1;
}
