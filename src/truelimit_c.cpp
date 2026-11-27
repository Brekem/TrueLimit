// TrueLimit C API implementation. MIT License. Copyright (c) 2026 Brekem.
#define TRUELIMIT_IMPLEMENTATION
#include "truelimit.h"
#include "truelimit_c.h"

#include <new>

struct tl_pacer
{
    tl::Pacer pacer;
};

namespace
{
    tl::Config ToCpp(const tl_config* c)
    {
        tl::Config out;
        if (c)
        {
            out.target_fps = c->target_fps;
            out.multiplier = c->multiplier;
            out.vsync = c->vsync != 0;
            out.refresh_hz = c->refresh_hz;
            out.spin_ms = c->spin_ms;
            out.vrr = c->vrr != 0;
        }
        return out;
    }
}

extern "C"
{
    const char* tl_version(void) { return TRUELIMIT_VERSION; }

    void tl_config_default(tl_config* config)
    {
        if (!config)
        {
            return;
        }
        const tl::Config d;
        config->target_fps = d.target_fps;
        config->multiplier = d.multiplier;
        config->vsync = d.vsync ? 1 : 0;
        config->refresh_hz = d.refresh_hz;
        config->spin_ms = d.spin_ms;
        config->vrr = d.vrr ? 1 : 0;
    }

    double tl_real_frame_target(const tl_config* config) { return tl::RealFrameTarget(ToCpp(config)); }
    double tl_output_target(const tl_config* config) { return tl::OutputTarget(ToCpp(config)); }
    double tl_suggest_target(const tl_config* config, double achievable_real_fps)
    {
        return tl::SuggestTarget(ToCpp(config), achievable_real_fps);
    }
    double tl_vrr_cap(double refresh_hz) { return tl::VrrCap(refresh_hz); }
    double tl_detect_refresh_hz(void) { return tl::DetectRefreshHz(); }

    tl_pacer* tl_pacer_create(void) { return new (std::nothrow) tl_pacer(); }
    void tl_pacer_destroy(tl_pacer* pacer) { delete pacer; }

    void tl_pacer_configure(tl_pacer* pacer, const tl_config* config)
    {
        if (pacer)
        {
            pacer->pacer.Configure(ToCpp(config));
        }
    }

    void tl_pacer_wait(tl_pacer* pacer)
    {
        if (pacer)
        {
            pacer->pacer.Wait();
        }
    }

    void tl_pacer_before_present(tl_pacer* pacer)
    {
        if (pacer)
        {
            pacer->pacer.BeforePresent();
        }
    }

    void tl_pacer_report_generated(tl_pacer* pacer, int count)
    {
        if (pacer)
        {
            pacer->pacer.ReportGenerated(count);
        }
    }

    void tl_pacer_get_stats(const tl_pacer* pacer, tl_stats* out)
    {
        if (!pacer || !out)
        {
            return;
        }
        const tl::Stats s = pacer->pacer.GetStats();
        out->real_fps = s.real_fps;
        out->generated_fps = s.generated_fps;
        out->generated_is_estimate = s.generated_is_estimate ? 1 : 0;
        out->output_fps = s.output_fps;
        out->frame_ms = s.frame_ms;
        out->real_target_fps = s.real_target_fps;
        out->holding_target = s.holding_target ? 1 : 0;
        out->work_measured = s.work_measured ? 1 : 0;
        out->suggested_target_fps = s.suggested_target_fps;
        out->over_half_generated = s.over_half_generated ? 1 : 0;
        out->one_percent_low_fps = s.one_percent_low_fps;
        out->jitter_ms = s.jitter_ms;
        out->samples = s.samples;
    }
}
