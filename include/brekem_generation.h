// Brekem Generation: a frame limiter that understands frame generation.
//
// Frame generation (FSR 3, XeFG, DLSS-G, Lossless Scaling...) makes extra frames between the real ones. Most frame
// limiters only cap the real frames, so "60 fps limit + frame generation" ends up as 60 real + 60 generated = 120,
// which fights V-Sync and stutters. Brekem Generation caps the REAL frames at (output target / multiplier), so a 60 fps
// limit with 2x frame generation gives 30 real + 30 generated, evenly paced. Generated frames are never allowed to be
// more than half of what's on screen (multipliers above 2x are treated as 2x).
//
// Single header, C++17, no dependencies. In ONE .cpp file:
//     #define BREKEM_GENERATION_IMPLEMENTATION
//     #include "brekem_generation.h"
//
// Use:
//     bkgen::Pacer pacer;
//     pacer.Configure({ /*target_fps*/ 60, /*multiplier*/ 2, /*vsync*/ true, /*refresh_hz*/ 60 });
//     while (running) {
//         pacer.Wait();          // at the start of every REAL frame, before reading input
//         UpdateAndRender();     // the frame generator adds its frames on present
//     }
//     bkgen::Stats s = pacer.GetStats();   // s.real_fps, s.generated_fps, s.one_percent_low_fps, s.jitter_ms...
//
// Or, if your engine already has a good limiter, skip Wait() and feed it bkgen::RealFrameTarget(config).
//
// MIT License. Copyright (c) 2026 Brekem.

#ifndef BREKEM_GENERATION_H
#define BREKEM_GENERATION_H

#include <cstdint>

namespace bkgen
{
    struct Config
    {
        /** Frames per second you want on screen (the game's frame limit). 0 = no limit (only V-Sync, if on). */
        double target_fps = 60.0;
        /**
         * Frames shown per real frame: 1 = frame generation off, 2 = one generated per real. Anything above 2 is treated
         * as 2: Brekem Generation never lets generated frames be more than half of what's on screen.
         */
        int multiplier = 2;
        /** Whether V-Sync is on. With V-Sync the screen output is capped to the refresh rate. */
        bool vsync = false;
        /** Monitor refresh rate in Hz. Only used when vsync is true; 0 = unknown. */
        double refresh_hz = 0.0;
    };

    struct Stats
    {
        /** Real (rendered) frames per second over the recent window (last 240 real frames). */
        double real_fps = 0.0;
        /** Generated frames per second (real_fps * (multiplier - 1)). */
        double generated_fps = 0.0;
        /** real_fps + generated_fps: what reaches the screen. */
        double output_fps = 0.0;
        /** Average real-frame interval in milliseconds. */
        double frame_ms = 0.0;
        /** 1% low of the real frame rate (fps of the slowest 1% of intervals) in the recent window. */
        double one_percent_low_fps = 0.0;
        /** Standard deviation of the real-frame interval in milliseconds. Lower = smoother. */
        double jitter_ms = 0.0;
        /** Real frames per second the pacer is aiming for. 0 = uncapped. */
        double real_target_fps = 0.0;
        /** False when the game's own work is too slow to reach real_target_fps. */
        bool holding_target = true;
        /** When holding_target is false: a lower screen target that this machine can hold evenly. 0 = none. */
        double suggested_target_fps = 0.0;
        /**
         * True when the frame generator reported (ReportGenerated) more generated than real frames, i.e. over 50% of
         * the screen is generated. Turn its multi-frame mode down to 2x.
         */
        bool over_half_generated = false;
    };

    /** Most frames shown per real frame: 2 = at most half of the screen is generated. */
    constexpr int kMaxMultiplier = 2;

    /** The multiplier actually used: config.multiplier clamped to 1..kMaxMultiplier. */
    int EffectiveMultiplier(const Config& config);

    /** The screen target after V-Sync is applied. 0 = uncapped. */
    double OutputTarget(const Config& config);

    /** Real frames per second to cap at: OutputTarget / multiplier. 0 = uncapped. */
    double RealFrameTarget(const Config& config);

    /**
     * The highest screen target this machine can hold evenly, given the fps the game reaches on its own.
     * With V-Sync it is an even divisor of the refresh rate (60 Hz, 2x: 60 -> 30 -> 20...), so every real frame stays
     * on screen for the same number of refreshes.
     */
    double SuggestTarget(const Config& config, double achievable_real_fps);

    class Pacer
    {
    public:
        Pacer();
        ~Pacer();
        Pacer(const Pacer&) = delete;
        Pacer& operator=(const Pacer&) = delete;

        /** Sets the targets. Safe to call any time (for example when the player changes options). */
        void Configure(const Config& config);
        const Config& GetConfig() const { return config_; }

        /**
         * Call once at the start of every real frame. Blocks until the next frame is due, then records timing.
         * Never "catches up" with a burst of fast frames after a hitch: it re-anchors instead.
         */
        void Wait();

        /**
         * Optional: if the frame generator tells you how many frames it actually generated, report them here and
         * generated_fps uses this count instead of assuming (multiplier - 1) per real frame.
         */
        void ReportGenerated(int count);

        Stats GetStats() const;

    private:
        static constexpr int kWindow = 240;

        void SleepUntil(int64_t deadline_ticks);
        void Record(int64_t now_ticks);

        Config config_;
        int64_t period_ticks_ = 0;     // 0 = uncapped
        int64_t next_deadline_ = 0;
        int64_t last_wait_end_ = 0;
        int64_t intervals_[kWindow] = {};
        int64_t work_[kWindow] = {};
        int count_ = 0;
        int head_ = 0;
        int64_t reported_generated_ = 0;
        int64_t reported_since_ = 0;
        bool use_reported_ = false;
        void* timer_ = nullptr;        // Windows high-resolution waitable timer
    };
}

#endif // BREKEM_GENERATION_H

// ---------------------------------------------------------------------------------------------------------------------
#ifdef BREKEM_GENERATION_IMPLEMENTATION
#ifndef BREKEM_GENERATION_IMPLEMENTED
#define BREKEM_GENERATION_IMPLEMENTED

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
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace bkgen
{
    namespace detail
    {
        using Clock = std::chrono::steady_clock;

        inline int64_t Now() { return Clock::now().time_since_epoch().count(); }

        inline double TicksPerSecond()
        {
            return static_cast<double>(Clock::period::den) / static_cast<double>(Clock::period::num);
        }

        // Time before the deadline that is spent spinning instead of sleeping: OS sleeps overshoot by up to ~1-2 ms.
        inline int64_t SpinTicks() { return static_cast<int64_t>(TicksPerSecond() * 0.0015); }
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

    int EffectiveMultiplier(const Config& c)
    {
        return std::min(std::max(1, c.multiplier), kMaxMultiplier);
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

    Pacer::Pacer()
    {
#if defined(_WIN32)
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!timer_)
        {
            timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);   // older Windows
        }
#endif
        Configure(config_);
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
        config_ = config;
        config_.multiplier = EffectiveMultiplier(config_);
        const double real = RealFrameTarget(config_);
        period_ticks_ = real > 0.0 ? static_cast<int64_t>(detail::TicksPerSecond() / real) : 0;
        next_deadline_ = 0;   // re-anchor on the next Wait()
        count_ = 0;
        head_ = 0;
        use_reported_ = false;
        reported_generated_ = 0;
        reported_since_ = 0;
    }

    void Pacer::SleepUntil(int64_t deadline)
    {
        const int64_t spin = detail::SpinTicks();
        int64_t now = detail::Now();
        if (deadline - now > spin)
        {
            const int64_t sleep_ticks = deadline - now - spin;
#if defined(_WIN32)
            if (timer_)
            {
                // Relative due time in 100 ns units (negative = relative).
                LARGE_INTEGER due;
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
        while (detail::Now() < deadline)
        {
            std::this_thread::yield();
        }
    }

    void Pacer::Wait()
    {
        const int64_t work_start = detail::Now();
        const int64_t work = last_wait_end_ ? work_start - last_wait_end_ : 0;

        if (period_ticks_ > 0)
        {
            if (next_deadline_ == 0 || work_start - next_deadline_ > period_ticks_)
            {
                // First frame, or we fell more than a frame behind (hitch, loading): re-anchor, no burst.
                next_deadline_ = work_start + period_ticks_;
            }
            else
            {
                SleepUntil(next_deadline_);
                next_deadline_ += period_ticks_;
            }
        }

        const int64_t now = detail::Now();
        if (last_wait_end_)
        {
            intervals_[head_] = now - last_wait_end_;
            work_[head_] = work;
            head_ = (head_ + 1) % kWindow;
            count_ = std::min(count_ + 1, kWindow);
        }
        last_wait_end_ = now;
    }

    void Pacer::ReportGenerated(int count)
    {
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
        Stats s;
        s.real_target_fps = RealFrameTarget(config_);
        if (count_ == 0)
        {
            return s;
        }
        const double tps = detail::TicksPerSecond();

        // Everything is computed over the last kWindow real frames (about 4-8 seconds at typical rates).
        double sum = 0.0, sum_sq = 0.0, work_sum = 0.0;
        double sorted[kWindow];
        for (int i = 0; i < count_; ++i)
        {
            const double ms = static_cast<double>(intervals_[i]) * 1000.0 / tps;
            sorted[i] = ms;
            sum += ms;
            sum_sq += ms * ms;
            work_sum += static_cast<double>(work_[i]) * 1000.0 / tps;
        }
        const double mean = sum / count_;
        s.frame_ms = mean;
        s.real_fps = mean > 0.0 ? 1000.0 / mean : 0.0;
        s.jitter_ms = std::sqrt(std::max(0.0, sum_sq / count_ - mean * mean));

        std::sort(sorted, sorted + count_);
        const int slow = std::max(1, count_ / 100);
        double slow_sum = 0.0;
        for (int i = count_ - slow; i < count_; ++i)
        {
            slow_sum += sorted[i];
        }
        s.one_percent_low_fps = slow_sum > 0.0 ? 1000.0 * slow / slow_sum : 0.0;

        if (use_reported_)
        {
            const double secs = static_cast<double>(detail::Now() - reported_since_) / tps;
            s.generated_fps = secs > 0.0 ? static_cast<double>(reported_generated_) / secs : 0.0;
            s.over_half_generated = s.generated_fps > s.real_fps * 1.05;
        }
        else
        {
            s.generated_fps = s.real_fps * (config_.multiplier - 1);
        }
        s.output_fps = s.real_fps + s.generated_fps;

        // Can the game's own work keep up? Compare its average work time to the frame period (5% margin).
        const double work_ms = work_sum / count_;
        if (s.real_target_fps > 0.0 && work_ms > 0.0)
        {
            const double achievable = 1000.0 / work_ms;
            if (achievable < s.real_target_fps * 0.95)
            {
                s.holding_target = false;
                s.suggested_target_fps = SuggestTarget(config_, achievable);
            }
        }
        return s;
    }
}

#endif // BREKEM_GENERATION_IMPLEMENTED
#endif // BREKEM_GENERATION_IMPLEMENTATION
