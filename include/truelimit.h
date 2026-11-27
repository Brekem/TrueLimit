// TrueLimit: a frame limiter that understands frame generation.
//
// Frame generation (FSR 3, XeFG, DLSS-G, Lossless Scaling...) adds frames between the real ones. Most frame limiters
// only cap the real frames, so "60 fps limit + frame generation" ends up as 60 real + 60 generated = 120, which fights
// V-Sync and stutters. TrueLimit caps the REAL frames at (screen target / multiplier), so a 60 fps limit with 2x frame
// generation gives 30 real + 30 generated, evenly paced.
//
// The 50% rule: TrueLimit never plans for more than one generated frame per real frame (multipliers above 2x are
// treated as 2x). It can't stop a frame generator that is set to 3x or 4x on its own; if you report generated frames
// (ReportGenerated), it flags that case so the game can turn the generator down.
//
// Single header, C++17, no dependencies. In ONE .cpp file:
//     #define TRUELIMIT_IMPLEMENTATION
//     #include "truelimit.h"
//
// Use:
//     tl::Pacer pacer;
//     tl::Config c;
//     c.target_fps = 60; c.multiplier = 2; c.vsync = true;
//     c.refresh_hz = tl::DetectRefreshHz();   // exact rate, e.g. 59.94; pass your own on non-Windows platforms
//     pacer.Configure(c);
//     while (running) {
//         pacer.Wait();          // at the start of every REAL frame, before reading input
//         UpdateAndRender();     // the frame generator adds its frame on present
//     }
//     tl::Stats s = pacer.GetStats();   // safe to call from another thread
//
// Or, if your engine already has a good limiter, skip Wait() and feed it tl::RealFrameTarget(config).
//
// MIT License. Copyright (c) 2026 Brekem.

#ifndef TRUELIMIT_H
#define TRUELIMIT_H

#include <cstdint>
#include <mutex>
#include <vector>

namespace tl
{
    struct Config
    {
        /** Frames per second you want on screen (the game's frame limit). 0 = no limit (only V-Sync, if on). */
        double target_fps = 60.0;
        /** Frames shown per real frame: 1 = frame generation off, 2 = one generated per real. Above 2 counts as 2. */
        int multiplier = 2;
        /** Whether V-Sync is on. With V-Sync the screen output is capped to the refresh rate. */
        bool vsync = false;
        /**
         * Exact monitor refresh rate in Hz (59.94 is not 60: rounding it causes a periodic stutter with V-Sync).
         * Only used when vsync is true; 0 = unknown. See DetectRefreshHz().
         */
        double refresh_hz = 0.0;
        /**
         * Milliseconds before each deadline spent busy-waiting for precision (OS sleeps overshoot by ~1 ms).
         * 0 = sleep only: saves CPU and battery, pacing is slightly less exact.
         */
        double spin_ms = 1.0;
    };

    struct Stats
    {
        /** Real (rendered) frames per second over the recent window. */
        double real_fps = 0.0;
        /** Generated frames per second: reported ones if you call ReportGenerated, else real_fps * (multiplier - 1). */
        double generated_fps = 0.0;
        /** real_fps + generated_fps: what reaches the screen. */
        double output_fps = 0.0;
        /** Average real-frame interval in milliseconds. */
        double frame_ms = 0.0;
        /** 1% low of the real frame rate (average fps of the slowest 1% of intervals). */
        double one_percent_low_fps = 0.0;
        /** Standard deviation of the real-frame interval in milliseconds. Lower = smoother. */
        double jitter_ms = 0.0;
        /** Real frames per second the pacer is aiming for. 0 = uncapped. */
        double real_target_fps = 0.0;
        /** False when the slow frames (95th percentile of the game's own work) don't fit in the real frame period. */
        bool holding_target = true;
        /** When holding_target is false: a lower screen target this machine can hold evenly. 0 = none. */
        double suggested_target_fps = 0.0;
        /** True when reported generated frames outnumber real ones: over 50% of the screen is generated. */
        bool over_half_generated = false;
        /** Real frames in the window the stats come from (up to 1000). */
        int samples = 0;
    };

    /** Most frames shown per real frame: 2 = at most half of the screen is generated. */
    constexpr int kMaxMultiplier = 2;

    /** config.multiplier clamped to 1..kMaxMultiplier. */
    int EffectiveMultiplier(const Config& config);

    /** The screen target after V-Sync is applied. 0 = uncapped. */
    double OutputTarget(const Config& config);

    /** Real frames per second to cap at: OutputTarget / EffectiveMultiplier. 0 = uncapped. */
    double RealFrameTarget(const Config& config);

    /**
     * The highest screen target this machine can hold evenly, given the real fps it reaches on its own.
     * With V-Sync it is an even divisor of the refresh rate (60 Hz, 2x: 60 -> 30 -> 20...), so every real frame stays
     * on screen for the same number of refreshes.
     */
    double SuggestTarget(const Config& config, double achievable_real_fps);

    /** Exact refresh rate of the primary display (Windows, from the compositor; e.g. 59.94). 0 if unknown. */
    double DetectRefreshHz();

    class Pacer
    {
    public:
        Pacer();
        ~Pacer();
        Pacer(const Pacer&) = delete;
        Pacer& operator=(const Pacer&) = delete;

        /** Sets the targets. Safe to call any time and from any thread. */
        void Configure(const Config& config);
        Config GetConfig() const;

        /**
         * Call once at the start of every real frame, always from the same thread. Blocks until the next frame is due.
         * After a hitch it re-anchors instead of catching up with a burst of fast frames.
         */
        void Wait();

        /** Optional: frames the generator actually generated since the last call. Any thread. */
        void ReportGenerated(int count);

        /** Any thread. */
        Stats GetStats() const;

    private:
        static constexpr int kWindow = 1000;

        void SleepUntil(int64_t deadline_ticks, int64_t spin_ticks);

        mutable std::mutex mutex_;     // guards everything below except timer_
        Config config_;
        int64_t period_ticks_ = 0;     // 0 = uncapped
        int64_t spin_ticks_ = 0;
        int64_t next_deadline_ = 0;
        int64_t last_wait_end_ = 0;
        std::vector<int64_t> intervals_;
        std::vector<int64_t> work_;
        int count_ = 0;
        int head_ = 0;
        int64_t reported_generated_ = 0;
        int64_t reported_since_ = 0;
        bool use_reported_ = false;

        void* timer_ = nullptr;        // Windows high-resolution waitable timer (used only by the Wait() thread)
    };
}

#endif // TRUELIMIT_H

// ---------------------------------------------------------------------------------------------------------------------
#ifdef TRUELIMIT_IMPLEMENTATION
#ifndef TRUELIMIT_IMPLEMENTED
#define TRUELIMIT_IMPLEMENTED

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>   // only for the DWM_TIMING_INFO type; the function is loaded at runtime (no link needed)
#if defined(_MSC_VER)
#pragma comment(lib, "user32.lib")   // EnumDisplaySettingsW (already linked by almost every game)
#endif
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace tl
{
    namespace detail
    {
        using Clock = std::chrono::steady_clock;

        inline int64_t Now() { return Clock::now().time_since_epoch().count(); }

        inline double TicksPerSecond()
        {
            return static_cast<double>(Clock::period::den) / static_cast<double>(Clock::period::num);
        }

        inline int64_t MsToTicks(double ms) { return static_cast<int64_t>(TicksPerSecond() * ms / 1000.0); }

        inline double TicksToMs(int64_t ticks) { return static_cast<double>(ticks) * 1000.0 / TicksPerSecond(); }
    }

    int EffectiveMultiplier(const Config& c)
    {
        return std::min(std::max(1, c.multiplier), kMaxMultiplier);
    }

    double OutputTarget(const Config& c)
    {
        const double limit = c.target_fps > 0.0 ? c.target_fps : 0.0;
        if (c.vsync && c.refresh_hz > 0.0)
        {
            return limit > 0.0 ? std::min(limit, c.refresh_hz) : c.refresh_hz;
        }
        return limit;
    }

    double RealFrameTarget(const Config& c)
    {
        const double out = OutputTarget(c);
        return out > 0.0 ? out / static_cast<double>(EffectiveMultiplier(c)) : 0.0;
    }

    double SuggestTarget(const Config& c, double achievable_real_fps)
    {
        const int m = EffectiveMultiplier(c);
        if (achievable_real_fps <= 0.0)
        {
            return 0.0;
        }
        if (c.vsync && c.refresh_hz > 0.0)
        {
            // Screen target = refresh / j; real = refresh / (j * m). Smallest j the machine can hold.
            for (int j = 1; j <= 16; ++j)
            {
                if (c.refresh_hz / (j * m) <= achievable_real_fps)
                {
                    return c.refresh_hz / j;
                }
            }
            return 0.0;
        }
        return std::floor(achievable_real_fps) * m;
    }

    double DetectRefreshHz()
    {
#if defined(_WIN32)
        using Fn = HRESULT(WINAPI*)(HWND, DWM_TIMING_INFO*);
        double hz = 0.0;
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
        {
            if (auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmGetCompositionTimingInfo"))))
            {
                DWM_TIMING_INFO info = {};
                info.cbSize = sizeof(info);
                if (SUCCEEDED(fn(nullptr, &info)) && info.rateRefresh.uiDenominator != 0)
                {
                    hz = static_cast<double>(info.rateRefresh.uiNumerator) / info.rateRefresh.uiDenominator;
                }
            }
            FreeLibrary(dwm);
        }
        if (hz > 0.0)
        {
            return hz;
        }
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
        {
            return static_cast<double>(mode.dmDisplayFrequency);   // whole number only (59.94 shows as 59)
        }
#endif
        return 0.0;
    }

    Pacer::Pacer() : intervals_(kWindow), work_(kWindow)
    {
#if defined(_WIN32)
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!timer_)
        {
            timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);   // older Windows
        }
#endif
        Configure(Config{});
    }

    Pacer::~Pacer()
    {
#if defined(_WIN32)
        if (timer_)
        {
            CloseHandle(static_cast<HANDLE>(timer_));
        }
#endif
    }

    void Pacer::Configure(const Config& config)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        config_ = config;
        config_.multiplier = EffectiveMultiplier(config_);
        config_.spin_ms = std::max(0.0, config_.spin_ms);
        const double real = RealFrameTarget(config_);
        period_ticks_ = real > 0.0 ? static_cast<int64_t>(detail::TicksPerSecond() / real) : 0;
        spin_ticks_ = detail::MsToTicks(config_.spin_ms);
        next_deadline_ = 0;   // re-anchor on the next Wait()
        count_ = 0;
        head_ = 0;
        use_reported_ = false;
        reported_generated_ = 0;
        reported_since_ = 0;
    }

    Config Pacer::GetConfig() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return config_;
    }

    void Pacer::SleepUntil(int64_t deadline, int64_t spin)
    {
        const int64_t now = detail::Now();
        if (deadline - now > spin)
        {
            const int64_t sleep_ticks = deadline - now - spin;
#if defined(_WIN32)
            if (timer_)
            {
                LARGE_INTEGER due;   // relative, in 100 ns units
                due.QuadPart = -static_cast<LONGLONG>(static_cast<double>(sleep_ticks) * 1e7 / detail::TicksPerSecond());
                if (SetWaitableTimer(static_cast<HANDLE>(timer_), &due, 0, nullptr, nullptr, FALSE))
                {
                    WaitForSingleObject(static_cast<HANDLE>(timer_), INFINITE);
                }
            }
            else
#endif
            {
                std::this_thread::sleep_for(detail::Clock::duration(sleep_ticks));
            }
        }
        while (spin > 0 && detail::Now() < deadline)
        {
            std::this_thread::yield();
        }
    }

    void Pacer::Wait()
    {
        const int64_t work_start = detail::Now();
        int64_t deadline = 0, spin = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (period_ticks_ > 0)
            {
                if (next_deadline_ == 0 || work_start - next_deadline_ > period_ticks_)
                {
                    next_deadline_ = work_start + period_ticks_;   // first frame or a hitch: re-anchor, no burst
                }
                else
                {
                    deadline = next_deadline_;
                    next_deadline_ += period_ticks_;
                }
            }
            spin = spin_ticks_;
        }

        if (deadline)
        {
            SleepUntil(deadline, spin);   // without the lock, so GetStats() never waits on a sleeping frame
        }

        const int64_t now = detail::Now();
        std::lock_guard<std::mutex> lock(mutex_);
        if (last_wait_end_)
        {
            intervals_[head_] = now - last_wait_end_;
            work_[head_] = work_start - last_wait_end_;
            head_ = (head_ + 1) % kWindow;
            count_ = std::min(count_ + 1, kWindow);
        }
        last_wait_end_ = now;
    }

    void Pacer::ReportGenerated(int count)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!use_reported_)
        {
            use_reported_ = true;
            reported_since_ = detail::Now();
            reported_generated_ = 0;
        }
        reported_generated_ += std::max(0, count);
    }

    Stats Pacer::GetStats() const
    {
        // Copy under the lock, compute outside it.
        Config config;
        std::vector<double> ms, work_ms;
        bool use_reported = false;
        int64_t reported = 0, reported_since = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            config = config_;
            ms.reserve(count_);
            work_ms.reserve(count_);
            for (int i = 0; i < count_; ++i)
            {
                ms.push_back(detail::TicksToMs(intervals_[i]));
                work_ms.push_back(detail::TicksToMs(work_[i]));
            }
            use_reported = use_reported_;
            reported = reported_generated_;
            reported_since = reported_since_;
        }

        Stats s;
        s.real_target_fps = RealFrameTarget(config);
        s.samples = static_cast<int>(ms.size());
        if (ms.empty())
        {
            return s;
        }

        double sum = 0.0, sum_sq = 0.0;
        for (double v : ms)
        {
            sum += v;
            sum_sq += v * v;
        }
        const double n = static_cast<double>(ms.size());
        const double mean = sum / n;
        s.frame_ms = mean;
        s.real_fps = mean > 0.0 ? 1000.0 / mean : 0.0;
        s.jitter_ms = std::sqrt(std::max(0.0, sum_sq / n - mean * mean));

        std::sort(ms.begin(), ms.end());
        const size_t slow = std::max<size_t>(1, ms.size() / 100);
        double slow_sum = 0.0;
        for (size_t i = ms.size() - slow; i < ms.size(); ++i)
        {
            slow_sum += ms[i];
        }
        s.one_percent_low_fps = slow_sum > 0.0 ? 1000.0 * static_cast<double>(slow) / slow_sum : 0.0;

        if (use_reported)
        {
            const double secs = static_cast<double>(detail::Now() - reported_since) / detail::TicksPerSecond();
            s.generated_fps = secs > 0.0 ? static_cast<double>(reported) / secs : 0.0;
            s.over_half_generated = s.generated_fps > s.real_fps * 1.05;
        }
        else
        {
            s.generated_fps = s.real_fps * (config.multiplier - 1);
        }
        s.output_fps = s.real_fps + s.generated_fps;

        // Can the game keep up? Judge by its slow frames (95th percentile of work), not the average, so a game that
        // is fine on average but hitches every few frames is reported too.
        if (s.real_target_fps > 0.0)
        {
            std::sort(work_ms.begin(), work_ms.end());
            const double p95 = work_ms[std::min(work_ms.size() - 1, static_cast<size_t>(static_cast<double>(work_ms.size()) * 0.95))];
            const double period_ms = 1000.0 / s.real_target_fps;
            if (p95 > period_ms * 1.02)
            {
                s.holding_target = false;
                s.suggested_target_fps = SuggestTarget(config, 1000.0 / p95);
            }
        }
        return s;
    }
}

#endif // TRUELIMIT_IMPLEMENTED
#endif // TRUELIMIT_IMPLEMENTATION
