/* TrueLimit C API: the same limiter for C, C# (P/Invoke), Godot (GDExtension), Rust, Zig and others.
 *
 * Build src/truelimit_c.cpp into your project, or as a shared library:
 *   Windows: cl /LD /std:c++17 /O2 /EHsc /DTRUELIMIT_BUILD_DLL /I include src\truelimit_c.cpp /Fe:truelimit.dll
 *   Linux:   c++ -shared -fPIC -std=c++17 -O2 -pthread -Iinclude src/truelimit_c.cpp -o libtruelimit.so
 * When using the DLL from C/C++, define TRUELIMIT_DLL before including this header.
 *
 * Booleans are int (0/1) so every language can bind them. MIT License. Copyright (c) 2026 Brekem.
 */
#ifndef TRUELIMIT_C_H
#define TRUELIMIT_C_H

#if defined(_WIN32) && defined(TRUELIMIT_BUILD_DLL)
#define TL_API __declspec(dllexport)
#elif defined(_WIN32) && defined(TRUELIMIT_DLL)
#define TL_API __declspec(dllimport)
#elif defined(TRUELIMIT_BUILD_DLL)
#define TL_API __attribute__((visibility("default")))
#else
#define TL_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tl_pacer tl_pacer;

/* Same meaning as tl::Config in truelimit.h. Fill it with tl_config_default() first. */
typedef struct tl_config
{
    double target_fps;
    int multiplier;
    int vsync;
    double refresh_hz;
    double spin_ms;
    int vrr;
} tl_config;

/* Same meaning as tl::Stats in truelimit.h. */
typedef struct tl_stats
{
    double real_fps;
    double generated_fps;
    int generated_is_estimate;
    double output_fps;
    double frame_ms;
    double real_target_fps;
    int holding_target;
    int work_measured;
    double suggested_target_fps;
    int over_half_generated;
    double one_percent_low_fps;
    double jitter_ms;
    int samples;
} tl_stats;

TL_API const char* tl_version(void);
TL_API void tl_config_default(tl_config* config);

TL_API double tl_real_frame_target(const tl_config* config);
TL_API double tl_output_target(const tl_config* config);
TL_API double tl_suggest_target(const tl_config* config, double achievable_real_fps);
TL_API double tl_vrr_cap(double refresh_hz);
TL_API double tl_detect_refresh_hz(void);

TL_API tl_pacer* tl_pacer_create(void);
TL_API void tl_pacer_destroy(tl_pacer* pacer);
TL_API void tl_pacer_configure(tl_pacer* pacer, const tl_config* config);
TL_API void tl_pacer_wait(tl_pacer* pacer);
TL_API void tl_pacer_before_present(tl_pacer* pacer);
TL_API void tl_pacer_report_generated(tl_pacer* pacer, int count);
TL_API void tl_pacer_get_stats(const tl_pacer* pacer, tl_stats* out);

#ifdef __cplusplus
}
#endif

#endif /* TRUELIMIT_C_H */
