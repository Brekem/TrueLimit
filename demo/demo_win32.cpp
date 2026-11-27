// TrueLimit demo (Windows): a fake game with simulated 2x frame generation, comparing a typical limiter with TrueLimit.
//
// Build: cl /std:c++17 /O2 /EHsc /I include demo\demo_win32.cpp user32.lib gdi32.lib /Fe:truelimit_demo.exe
// Keys:  SPACE switches mode, ESC quits. --seconds N quits after N seconds (for screenshots and tests).
//
// Each "real" frame does 5-20 ms of fake work. Simulated frame generation shows one generated frame (drawn halfway
// between the previous and current positions) and then the real one.
//   Typical limiter: Sleep() until 1/60 s has passed since the frame started. With frame generation that's 60 real +
//                    60 generated = 120 on screen, and Sleep's overshoot makes it uneven.
//   TrueLimit:       limit 60 + 2x -> 30 real + 30 generated = 60 on screen, evenly paced.
// The graph shows the last 120 real-frame intervals (green = within 1 ms of the target, red = off).
#define TRUELIMIT_IMPLEMENTATION
#include "truelimit.h"

#include <windows.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <string>

namespace
{
    using Clock = std::chrono::steady_clock;

    bool g_truelimit = true;
    bool g_running = true;
    const int kWidth = 900, kHeight = 420;

    double Ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

    void Work(double ms)
    {
        const auto end = Clock::now() + std::chrono::duration<double, std::milli>(ms);
        while (Clock::now() < end)
        {
        }
    }

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_KEYDOWN:
            if (wp == VK_SPACE)
            {
                g_truelimit = !g_truelimit;
            }
            else if (wp == VK_ESCAPE)
            {
                g_running = false;
            }
            return 0;
        case WM_DESTROY:
            g_running = false;
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    void Text(HDC dc, int x, int y, const std::string& s, COLORREF color)
    {
        SetTextColor(dc, color);
        TextOutA(dc, x, y, s.c_str(), static_cast<int>(s.size()));
    }

    void Draw(HWND hwnd, double ball_x, bool generated, const std::deque<double>& intervals, double target_ms,
              const tl::Stats& s, double screen_fps)
    {
        HDC win = GetDC(hwnd);
        HDC dc = CreateCompatibleDC(win);
        HBITMAP bmp = CreateCompatibleBitmap(win, kWidth, kHeight);
        HGDIOBJ old = SelectObject(dc, bmp);

        RECT all = { 0, 0, kWidth, kHeight };
        HBRUSH bg = CreateSolidBrush(RGB(18, 20, 24));
        FillRect(dc, &all, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);

        // Moving ball lane.
        RECT lane = { 20, 90, kWidth - 20, 150 };
        HBRUSH lane_brush = CreateSolidBrush(RGB(32, 36, 44));
        FillRect(dc, &lane, lane_brush);
        DeleteObject(lane_brush);
        HBRUSH ball = CreateSolidBrush(generated ? RGB(120, 170, 255) : RGB(240, 240, 240));
        const int bx = 20 + static_cast<int>(ball_x * (kWidth - 80));
        RECT ball_rect = { bx, 100, bx + 40, 140 };
        FillRect(dc, &ball_rect, ball);
        DeleteObject(ball);

        char line[256];
        Text(dc, 20, 14, g_truelimit ? "MODE: TrueLimit (limit 60, frame generation 2x)" : "MODE: typical limiter (limit 60, frame generation 2x)",
             g_truelimit ? RGB(120, 220, 140) : RGB(240, 150, 110));
        std::snprintf(line, sizeof(line), "On screen: %.0f fps  =  %.0f real + %.0f generated     real-frame target: %.1f ms",
                      screen_fps, screen_fps / 2.0, screen_fps / 2.0, target_ms);
        Text(dc, 20, 38, line, RGB(220, 220, 220));
        Text(dc, 20, 60, "SPACE: switch mode    ESC: quit    (blue ball = generated frame)", RGB(140, 140, 150));

        // Interval graph.
        const int gx = 20, gy = 180, gw = kWidth - 40, gh = 200;
        RECT graph = { gx, gy, gx + gw, gy + gh };
        HBRUSH graph_bg = CreateSolidBrush(RGB(26, 28, 34));
        FillRect(dc, &graph, graph_bg);
        DeleteObject(graph_bg);
        const double max_ms = 50.0;
        HPEN target_pen = CreatePen(PS_DOT, 1, RGB(200, 200, 90));
        HGDIOBJ old_pen = SelectObject(dc, target_pen);
        const int ty = gy + gh - static_cast<int>(target_ms / max_ms * gh);
        MoveToEx(dc, gx, ty, nullptr);
        LineTo(dc, gx + gw, ty);
        SelectObject(dc, old_pen);
        DeleteObject(target_pen);
        const int bar_w = gw / 120;
        int i = 0;
        int on_time = 0;
        for (double v : intervals)
        {
            const bool ok = std::fabs(v - target_ms) <= 1.0;
            on_time += ok ? 1 : 0;
            HBRUSH b = CreateSolidBrush(ok ? RGB(90, 200, 120) : RGB(230, 90, 80));
            const int h = static_cast<int>(std::min(v, max_ms) / max_ms * gh);
            RECT r = { gx + i * bar_w, gy + gh - h, gx + i * bar_w + bar_w - 1, gy + gh };
            FillRect(dc, &r, b);
            DeleteObject(b);
            ++i;
        }
        // Measured from the graph itself, so both modes are judged the same way.
        double sum = 0.0, sum_sq = 0.0, worst = 0.0;
        for (double v : intervals)
        {
            sum += v;
            sum_sq += v * v;
            worst = std::max(worst, v);
        }
        const double n = intervals.empty() ? 1.0 : static_cast<double>(intervals.size());
        const double mean = sum / n;
        const double jitter = std::sqrt(std::max(0.0, sum_sq / n - mean * mean));
        (void)s;
        std::snprintf(line, sizeof(line), "Last %d real frames: %d%% within 1 ms of target    jitter %.2f ms    worst %.1f ms",
                      static_cast<int>(intervals.size()), intervals.empty() ? 0 : on_time * 100 / static_cast<int>(intervals.size()),
                      jitter, worst);
        Text(dc, 20, gy + gh + 10, line, RGB(200, 200, 200));

        BitBlt(win, 0, 0, kWidth, kHeight, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(hwnd, win);
    }
}

namespace
{
    void SaveWindowBmp(HWND hwnd, const std::string& path)
    {
        HDC win = GetDC(hwnd);
        HDC dc = CreateCompatibleDC(win);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = kWidth;
        bi.bmiHeader.biHeight = kHeight;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 24;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(win, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(dc, bmp);
        BitBlt(dc, 0, 0, kWidth, kHeight, win, 0, 0, SRCCOPY);
        const DWORD row = ((kWidth * 3 + 3) / 4) * 4;
        BITMAPFILEHEADER fh = {};
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof(fh) + sizeof(bi.bmiHeader);
        fh.bfSize = fh.bfOffBits + row * kHeight;
        if (FILE* f = std::fopen(path.c_str(), "wb"))
        {
            std::fwrite(&fh, sizeof(fh), 1, f);
            std::fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f);
            std::fwrite(bits, row * kHeight, 1, f);
            std::fclose(f);
        }
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(hwnd, win);
    }
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR cmd, int)
{
    double quit_after = 0.0;
    if (const char* p = std::strstr(cmd, "--seconds"))
    {
        quit_after = std::atof(p + 9);
    }
    if (std::strstr(cmd, "--typical"))
    {
        g_truelimit = false;   // start in the typical-limiter mode
    }
    std::string shot;
    if (const char* p = std::strstr(cmd, "--shot "))
    {
        shot = p + 7;   // save a BMP of the window when quitting
        shot = shot.substr(0, shot.find(' '));
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"TrueLimitDemo";
    RegisterClassW(&wc);
    RECT r = { 0, 0, kWidth, kHeight };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"TrueLimit demo", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                              CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);

    tl::Pacer pacer;
    tl::Config c;
    c.target_fps = 60;
    c.multiplier = 2;
    pacer.Configure(c);

    std::mt19937 rng(1);
    std::uniform_real_distribution<double> work(5.0, 20.0);
    std::deque<double> intervals;
    const auto start = Clock::now();
    auto last_frame = start;
    auto fps_window = start;
    int shown_in_window = 0;
    double screen_fps = 0.0;
    double pos = 0.0, prev_pos = 0.0;
    bool last_mode = g_truelimit;

    while (g_running)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit_after > 0.0 && Ms(Clock::now() - start) > quit_after * 1000.0)
        {
            break;
        }
        if (last_mode != g_truelimit)
        {
            intervals.clear();
            last_mode = g_truelimit;
        }

        const auto frame_start = Clock::now();
        if (g_truelimit)
        {
            pacer.Wait();
        }
        const auto now = Clock::now();
        const double interval = Ms(now - last_frame);
        last_frame = now;
        intervals.push_back(interval);
        if (intervals.size() > 120)
        {
            intervals.pop_front();
        }

        // Move at a constant speed in real time (one sweep every 2 s).
        prev_pos = pos;
        pos = std::fmod(Ms(now - start) / 2000.0, 1.0);
        const double target_ms = g_truelimit ? 1000.0 / tl::RealFrameTarget(c) : 1000.0 / 60.0;
        Work(work(rng));

        // Simulated frame generation: a generated frame halfway, then the real frame.
        double mid = (prev_pos + pos) / 2.0;
        if (pos < prev_pos)
        {
            mid = pos;   // wrapped around
        }
        const tl::Stats s = pacer.GetStats();
        Draw(hwnd, mid, true, intervals, target_ms, s, screen_fps);
        Work(1.0);
        Draw(hwnd, pos, false, intervals, target_ms, s, screen_fps);
        shown_in_window += 2;

        if (Ms(Clock::now() - fps_window) >= 500.0)
        {
            screen_fps = shown_in_window * 1000.0 / Ms(Clock::now() - fps_window);
            shown_in_window = 0;
            fps_window = Clock::now();
        }

        if (!g_truelimit)
        {
            // A typical limiter: sleep the rest of 1/60 s, counting only real frames.
            const double spent = Ms(Clock::now() - frame_start);
            if (spent < 1000.0 / 60.0)
            {
                Sleep(static_cast<DWORD>(1000.0 / 60.0 - spent));
            }
        }
    }

    if (!shot.empty())
    {
        SaveWindowBmp(hwnd, shot);
    }
    return 0;
}
