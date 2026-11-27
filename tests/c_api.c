/* TrueLimit C API test, written in plain C (C11). Links against truelimit.dll / libtruelimit.so or truelimit_c.cpp. */
#include "truelimit_c.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failures = 0;

static void check(int ok, const char* what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
    {
        ++failures;
    }
}

static double now_ms(void)   /* wall clock (C11) */
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void work(double ms)
{
    const double end = now_ms() + ms;
    while (now_ms() < end)
    {
    }
}

int main(void)
{
    tl_config c;
    tl_stats s;
    tl_pacer* pacer;
    int i;
    double start;

    printf("C API (version %s)\n", tl_version());
    check(strcmp(tl_version(), "0.2.0") == 0, "version string");

    tl_config_default(&c);
    check(c.target_fps == 60 && c.multiplier == 2 && c.vsync == 0 && c.vrr == 0, "default config");

    c.vsync = 1;
    c.refresh_hz = 60;
    check(tl_real_frame_target(&c) == 30, "limit 60 + V-Sync 60 Hz, 2x -> 30 real");
    c.multiplier = 3;
    check(tl_real_frame_target(&c) == 30, "3x is capped to 2x");
    c.multiplier = 2;
    check(fabs(tl_vrr_cap(120) - 116) < 1e-9, "VRR cap 120 Hz -> 116");

    pacer = tl_pacer_create();
    check(pacer != NULL, "create a pacer");
    tl_pacer_configure(pacer, &c);
    start = now_ms();
    for (i = 0; now_ms() - start < 2000.0; ++i)
    {
        tl_pacer_wait(pacer);
        work(10.0);
        tl_pacer_before_present(pacer);
        tl_pacer_report_generated(pacer, 1);
    }
    tl_pacer_get_stats(pacer, &s);
    printf("      %.1f on screen (%.1f real + %.1f generated), jitter %.2f ms\n", s.output_fps, s.real_fps, s.generated_fps, s.jitter_ms);
    check(fabs(s.real_fps - 30.0) < 0.8, "paces to 30 real through the C API");
    check(s.generated_is_estimate == 0 && s.work_measured == 1 && s.holding_target == 1, "reported count, measured work, holding");
    tl_pacer_destroy(pacer);

    printf("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "SOME FAILED", failures);
    return failures == 0 ? 0 : 1;
}
