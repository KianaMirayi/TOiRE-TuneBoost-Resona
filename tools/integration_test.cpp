// integration_test.cpp: M3/M4 end-to-end verification + live audio-driven UI capture.
//
// Verifies on the real Dsp + Screen implementation:
//   1. BOOST page zero pitch work (pitch.push_calls == 0, valid == 0)
//   2. Bit-identical dry passthrough in THRU, BYPASS, and CLEAN/0dB/0% TONE (memcmp == 0)
//   3. Click-free switching (1 kHz sine x 20 page switches + 20 bypass toggles + 20 mute toggles)
//   4. Block-size invariance across frames = 1 / 64 / 128 / 256 (memcmp == 0)
//   5. In-place buffer aliasing safety (in == out in TUNER+MUTE still detects E2 accurately)
//   6. Extreme +Inf / -Inf / NaN / 1e20f recovery (zero NaN/Inf latch)
//   7. 5-second TUNER auto-focus-return on screen_tick (block-size independent)
//   8. Live audio-driven UI rasterization of active TUNER & BOOST states + draw-call count audit
//
// Build (from project root):
//   clang++ -std=c++17 -O2 -I src -I ../resona-sdk/include -I ../resona-sdk/font \
//     -o build/integration_test.exe tools/integration_test.cpp src/dsp.cpp src/ui.cpp

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "dsp.h"
#include "ui.h"

namespace {

constexpr float kSr = 48000.0f;
constexpr float kTwoPi = 6.283185307179586f;

static int g_fails = 0;

void check(bool cond, const char *label)
{
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", label);
    if (!cond) ++g_fails;
}

std::vector<float> make_sine(float freq, float amp, uint32_t n)
{
    std::vector<float> v(n);
    for (uint32_t i = 0; i < n; ++i) {
        v[i] = amp * std::sin(kTwoPi * freq * (float)i / kSr);
    }
    return v;
}

std::vector<float> make_plucked(float freq, float amp, uint32_t n)
{
    std::vector<float> v(n);
    for (uint32_t i = 0; i < n; ++i) {
        const float t = (float)i / kSr;
        const float env = std::exp(-1.4f * t);
        float s = 0.0f;
        for (int h = 1; h <= 6; ++h) {
            if (freq * h < 18000.0f) {
                s += (1.0f / std::pow((float)h, 1.2f)) * std::sin(kTwoPi * freq * (float)h * t);
            }
        }
        v[i] = amp * env * s * 0.55f;
    }
    return v;
}

// ---- Minimal Resona UI v1 host rasterizer for live frame verification ----

struct Canvas {
    int w = 320;
    int h = 172;
    std::vector<unsigned char> px;
    uint32_t calls = 0;
    uint32_t text_bytes = 0;
};

Canvas g_cv;

void unpack565(uint16_t c, unsigned char &r, unsigned char &g, unsigned char &b)
{
    r = (unsigned char)((((c >> 11) & 0x1Fu) * 255u) / 31u);
    g = (unsigned char)((((c >> 5) & 0x3Fu) * 255u) / 63u);
    b = (unsigned char)(((c & 0x1Fu) * 255u) / 31u);
}

void put_px(int32_t x, int32_t y, uint16_t c)
{
    if (x < 0 || y < 0 || x >= g_cv.w || y >= g_cv.h) return;
    unsigned char r, g, b;
    unpack565(c, r, g, b);
    const size_t i = ((size_t)y * (size_t)g_cv.w + (size_t)x) * 3u;
    g_cv.px[i] = r;
    g_cv.px[i + 1] = g;
    g_cv.px[i + 2] = b;
}

struct Glyph {
    char cp;
    unsigned char rows[7];
};

const Glyph kFont[] = {
#include "font5x7.inc"
};

const Glyph *glyph_for(char c)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (const auto &g : kFont) {
        if (g.cp == c) return &g;
    }
    for (const auto &g : kFont) {
        if (g.cp == '?') return &g;
    }
    return nullptr;
}

void ui_clear(void *, uint16_t c)
{
    ++g_cv.calls;
    for (int y = 0; y < g_cv.h; ++y)
        for (int x = 0; x < g_cv.w; ++x)
            put_px(x, y, c);
}

void ui_rect(void *, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    ++g_cv.calls;
    for (int32_t yy = y; yy < y + h; ++yy)
        for (int32_t xx = x; xx < x + w; ++xx)
            put_px(xx, yy, c);
}

void ui_text(void *, int32_t x, int32_t y, uint32_t scale, uint16_t c, const char *s)
{
    ++g_cv.calls;
    if (!s) return;
    const int32_t sc = (int32_t)(scale < 1u ? 1u : (scale > 8u ? 8u : scale));
    g_cv.text_bytes += (uint32_t)std::strlen(s) + 1u;
    int32_t cx = x;
    for (const char *p = s; *p; ++p) {
        const Glyph *g = glyph_for(*p);
        if (g) {
            for (int r = 0; r < 7; ++r) {
                for (int col = 0; col < 5; ++col) {
                    if (g->rows[r] & (1u << (4 - col))) {
                        for (int sy = 0; sy < sc; ++sy)
                            for (int sx = 0; sx < sc; ++sx)
                                put_px(cx + col * sc + sx, y + r * sc + sy, c);
                    }
                }
            }
        }
        cx += 6 * sc;
    }
}

void ui_line(void *, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    ++g_cv.calls;
    int32_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int32_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        put_px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void ui_dotline(void *, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t step, uint16_t c)
{
    ++g_cv.calls;
    if (step == 0u) step = 1u;
    int32_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int32_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    uint32_t k = 0;
    for (;;) {
        if ((k % step) == 0u) put_px(x0, y0, c);
        ++k;
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

bool write_bmp_3x(const char *path)
{
    const int sw = g_cv.w * 3;
    const int sh = g_cv.h * 3;
    const uint32_t row_bytes = (uint32_t)(sw * 3);
    const uint32_t img_bytes = row_bytes * (uint32_t)sh;
    const uint32_t file_size = 54u + img_bytes;

    FILE *f = std::fopen(path, "wb");
    if (!f) return false;
    unsigned char hdr[54] = {};
    hdr[0] = 'B'; hdr[1] = 'M';
    std::memcpy(hdr + 2, &file_size, 4);
    uint32_t off = 54u; std::memcpy(hdr + 10, &off, 4);
    uint32_t dib = 40u; std::memcpy(hdr + 14, &dib, 4);
    int32_t wi = sw, hi = sh;
    std::memcpy(hdr + 18, &wi, 4);
    std::memcpy(hdr + 22, &hi, 4);
    uint16_t planes = 1, bpp = 24;
    std::memcpy(hdr + 26, &planes, 2);
    std::memcpy(hdr + 28, &bpp, 2);
    std::memcpy(hdr + 34, &img_bytes, 4);
    std::fwrite(hdr, 1, 54, f);

    std::vector<unsigned char> row(row_bytes);
    for (int y = sh - 1; y >= 0; --y) {
        const int sy = y / 3;
        for (int x = 0; x < sw; ++x) {
            const int sx = x / 3;
            const size_t si = ((size_t)sy * (size_t)g_cv.w + (size_t)sx) * 3u;
            row[(size_t)x * 3u + 0] = g_cv.px[si + 2];
            row[(size_t)x * 3u + 1] = g_cv.px[si + 1];
            row[(size_t)x * 3u + 2] = g_cv.px[si + 0];
        }
        std::fwrite(row.data(), 1, row_bytes, f);
    }
    std::fclose(f);
    return true;
}

void capture_screen(const Screen &s, const Dsp &d, const char *path, const char *tag)
{
    g_cv.px.assign((size_t)(g_cv.w * g_cv.h * 3), 0);
    g_cv.calls = 0;
    g_cv.text_bytes = 0;
    resona_ui ui = {};
    ui.width = 320;
    ui.height = 172;
    ui.clear = ui_clear;
    ui.rect = ui_rect;
    ui.text = ui_text;
    ui.ext = RESONA_UI_EXT_MAGIC;
    ui.line = ui_line;
    ui.dotline = ui_dotline;
    screen_draw(s, d, &ui);
    const bool ok = write_bmp_3x(path);
    printf("  [UI] %-20s -> %s (%u calls, %u text bytes)\n",
           tag, ok ? path : "WRITE_ERR", g_cv.calls, g_cv.text_bytes);
    check(ok && g_cv.calls <= 128u && g_cv.text_bytes <= 512u, tag);
}

void init_defaults(Dsp &d, Screen &s)
{
    dsp_init(d, kSr);
    screen_init(s, kSr);
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        dsp_param(d, i, kParams[i].def);
        screen_set(s, i, kParams[i].def);
    }
    dsp_reset(d);
    screen_reset(s);
}

}  // namespace

int main()
{
    printf("=== TOiRE-TuneBoost M3/M4 Integration Suite ===\n");

    // 1. BOOST page zero pitch work
    {
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        dsp_param(d, P_MODE, 1.0f);
        dsp_reset(d);
        auto in = make_plucked(82.4069f, 0.5f, 48000 * 5);
        std::vector<float> out(in.size());
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
        }
        const UiTelemetry t = dsp_read_telemetry(d);
        printf("  [INFO] BOOST page pitch.push_calls=%llu, valid=%u\n",
               (unsigned long long)d.pitch.push_calls, (unsigned)t.valid);
        check(d.pitch.push_calls == 0u && t.valid == 0u,
              "1. BOOST page completely bypasses pitch detector (0 calls)");
    }

    // 2. Bit-identical dry passthrough in THRU, BYPASS, and CLEAN/0dB/0%
    {
        auto in = make_sine(440.0f, 0.5f, 48000);
        std::vector<float> out(in.size());

        // 2a. TUNER + THRU (default)
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
        }
        check(std::memcmp(in.data(), out.data(), in.size() * sizeof(float)) == 0,
              "2a. TUNER + THRU is bit-identical dry passthrough");

        // 2b. BOOST + BYPASS
        dsp_param(d, P_MODE, 1.0f);
        dsp_param(d, P_BYPASS, 1.0f);
        dsp_reset(d);
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
        }
        check(std::memcmp(in.data(), out.data(), in.size() * sizeof(float)) == 0,
              "2b. BOOST + BYPASS is bit-identical dry passthrough");

        // 2c. BOOST ACTIVE + CLEAN + 0 dB + 0% TONE
        dsp_param(d, P_BYPASS, 0.0f);
        dsp_param(d, P_BOOST, 0.0f);
        dsp_param(d, P_TONE, 0.0f);
        dsp_param(d, P_VOICE, 0.0f);
        dsp_reset(d);
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
        }
        check(std::memcmp(in.data(), out.data(), in.size() * sizeof(float)) == 0,
              "2c. BOOST ACTIVE CLEAN 0dB/0% is bit-identical to input");
    }

    // 3. Click-free switching (1 kHz sine x 20 page switches + 20 bypass + 20 mute)
    {
        auto in = make_sine(1000.0f, 0.5f, 48000 * 4);
        float dry_max_step = 0.0f;
        for (size_t i = 1; i < in.size(); ++i) {
            dry_max_step = std::fmax(dry_max_step, std::fabs(in[i] - in[i - 1]));
        }

        // Measure steady boosted max slope (+6 dB WARM — apples-to-apples with toggle test)
        Dsp d_ref = {}; Screen s_ref = {};
        init_defaults(d_ref, s_ref);
        dsp_param(d_ref, P_MODE, 1.0f);
        dsp_param(d_ref, P_BOOST, 6.0f);
        dsp_param(d_ref, P_VOICE, 1.0f);
        dsp_reset(d_ref);
        std::vector<float> ref_out(48000);
        for (uint32_t pos = 0; pos < 48000; pos += 64) {
            dsp_process(d_ref, in.data() + pos, ref_out.data() + pos, 64);
        }
        float boost_max_step = 0.0f;
        for (size_t i = 1000; i < ref_out.size(); ++i) {
            boost_max_step = std::fmax(boost_max_step, std::fabs(ref_out[i] - ref_out[i - 1]));
        }

        // Now toggle 20x MODE, 20x BYPASS, 20x MUTE (spaced 2400 samples = 50 ms apart)
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        dsp_param(d, P_BOOST, 6.0f);
        dsp_param(d, P_VOICE, 1.0f);  // WARM for realistic worst case
        dsp_reset(d);
        std::vector<float> out(in.size());
        uint32_t toggle_idx = 0;
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            if (pos > 0 && (pos % 2400u) < 64u) {
                ++toggle_idx;
                if (toggle_idx <= 20) {
                    dsp_param(d, P_MODE, (toggle_idx & 1u) ? 1.0f : 0.0f);
                } else if (toggle_idx <= 40) {
                    dsp_param(d, P_MODE, 1.0f);
                    dsp_param(d, P_BYPASS, (toggle_idx & 1u) ? 1.0f : 0.0f);
                } else if (toggle_idx <= 60) {
                    dsp_param(d, P_MODE, 0.0f);
                    dsp_param(d, P_TUNE_OUT, (toggle_idx & 1u) ? 1.0f : 0.0f);
                }
            }
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
        }
        float max_step = 0.0f;
        for (size_t i = 1; i < out.size(); ++i) {
            max_step = std::fmax(max_step, std::fabs(out[i] - out[i - 1]));
        }
        // Check pure dry/mute transition separately vs dry_max_step (0.06526)
        Dsp dm = {}; Screen sm = {};
        init_defaults(dm, sm);
        std::vector<float> out_m(48000 * 2);
        for (uint32_t pos = 0; pos < out_m.size(); pos += 64) {
            if (pos > 0 && (pos % 2400u) < 64u) {
                dsp_param(dm, P_TUNE_OUT, ((pos / 2400u) & 1u) ? 1.0f : 0.0f);
            }
            dsp_process(dm, in.data() + pos, out_m.data() + pos, 64);
        }
        float mute_max_step = 0.0f;
        for (size_t i = 1; i < out_m.size(); ++i) {
            mute_max_step = std::fmax(mute_max_step, std::fabs(out_m[i] - out_m[i - 1]));
        }
        printf("  [INFO] dry_slope=%.5f mute_toggle=%.5f boost_steady=%.5f all_60_toggles=%.5f\n",
               dry_max_step, mute_max_step, boost_max_step, max_step);
        check(mute_max_step <= dry_max_step * 1.02f && max_step <= boost_max_step * 1.02f,
              "3. Click-free 20x MODE + 20x BYPASS + 20x MUTE switching");
    }

    // 4. Block-size invariance across frames = 1 / 64 / 128 / 256
    {
        auto in = make_plucked(110.0f, 0.5f, 48000);
        const uint32_t sizes[4] = {1u, 64u, 128u, 256u};
        std::vector<float> ref;
        UiTelemetry ref_t = {};
        bool all_match = true;
        for (int si = 0; si < 4; ++si) {
            Dsp d = {}; Screen s = {};
            init_defaults(d, s);
            std::vector<float> out(in.size());
            const uint32_t bs = sizes[si];
            for (uint32_t pos = 0; pos < in.size(); pos += bs) {
                if (pos == 24576u) {
                    dsp_param(d, P_MODE, 1.0f);
                    dsp_param(d, P_VOICE, 1.0f);
                }
                if (pos == 36864u) {
                    dsp_param(d, P_MODE, 0.0f);
                }
                const uint32_t n = (pos + bs <= in.size()) ? bs : (uint32_t)(in.size() - pos);
                dsp_process(d, in.data() + pos, out.data() + pos, n);
            }
            const UiTelemetry t = dsp_read_telemetry(d);
            if (si == 0) {
                ref = out;
                ref_t = t;
            } else {
                const bool audio_eq = (std::memcmp(ref.data(), out.data(), ref.size() * sizeof(float)) == 0);
                const bool tel_eq = (std::memcmp(&ref_t, &t, sizeof(UiTelemetry)) == 0);
                printf("  [INFO] block=%3u vs block=1: audio=%s telemetry=%s\n",
                       bs, audio_eq ? "EXACT" : "DIFF", tel_eq ? "EXACT" : "DIFF");
                if (!audio_eq || !tel_eq) all_match = false;
            }
        }
        check(all_match, "4. Bit-identical audio & telemetry across frames = 1 / 64 / 128 / 256");
    }

    // 5. In-place buffer aliasing safety (in == out in TUNER+MUTE)
    {
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        dsp_param(d, P_TUNE_OUT, 1.0f);  // MUTE!
        dsp_reset(d);
        auto buf = make_plucked(82.4069f, 0.5f, 48000);
        float max_out = 0.0f;
        for (uint32_t pos = 0; pos < buf.size(); pos += 64) {
            dsp_process(d, buf.data() + pos, buf.data() + pos, 64);
            for (uint32_t k = 0; k < 64; ++k) max_out = std::fmax(max_out, std::fabs(buf[pos + k]));
        }
        const UiTelemetry t = dsp_read_telemetry(d);
        printf("  [INFO] In-place TUNER+MUTE: max_out=%.6f valid=%u midi=%d cents=%.2f\n",
               max_out, (unsigned)t.valid, t.midi, t.cents);
        check(max_out == 0.0f && t.valid == 1u && t.midi == 40 && std::fabs(t.cents) < 1.0f,
              "5. In-place (in==out) TUNER+MUTE mutes output yet detects E2 accurately");
    }

    // 6. Extreme +Inf / -Inf / NaN / 1e20f recovery
    {
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        dsp_param(d, P_MODE, 1.0f);
        dsp_param(d, P_VOICE, 1.0f);  // WARM
        dsp_param(d, P_BOOST, 24.0f);
        dsp_reset(d);
        std::vector<float> in = make_sine(440.0f, 0.25f, 48000);
        in[100] = std::numeric_limits<float>::infinity();
        in[101] = -std::numeric_limits<float>::infinity();
        in[102] = std::numeric_limits<float>::quiet_NaN();
        in[103] = 1.0e20f;
        in[104] = -1.0e20f;
        std::vector<float> out(in.size());
        bool all_finite = true;
        for (uint32_t pos = 0; pos < in.size(); pos += 64) {
            dsp_process(d, in.data() + pos, out.data() + pos, 64);
            for (uint32_t k = 0; k < 64; ++k) {
                if (!std::isfinite(out[pos + k])) all_finite = false;
            }
        }
        // Check signal recovered cleanly in the last 0.2s (RMS > 0.1)
        double ss = 0.0;
        for (size_t i = in.size() - 9600; i < in.size(); ++i) ss += (double)out[i] * (double)out[i];
        const double rms = std::sqrt(ss / 9600.0);
        printf("  [INFO] Inf/NaN/1e20f stress: all_finite=%d tail_rms=%.4f\n", (int)all_finite, rms);
        check(all_finite && rms > 0.1, "6. Recovers cleanly from +Inf/-Inf/NaN/1e20f without IIR latch");
    }

    // 7. 5-second TUNER auto-focus-return
    {
        Screen s = {};
        screen_init(s, kSr);
        resona_event ev = {RESONA_EVENT_TURN, RESONA_INPUT_SELECTOR, 1};
        screen_event(s, ev);
        bool moved = (__atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) == 1u);
        for (uint32_t n = 0; n < 240000u - 64u; n += 64u) screen_tick(s, 64u);
        bool still_1 = (__atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) == 1u);
        screen_tick(s, 64u);
        bool returned_0 = (__atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) == 0u);
        check(moved && still_1 && returned_0, "7. TUNER 5s auto-focus-return snaps back to TUNE OUT");
    }

    // 8. Live audio-driven UI renders for visual inspection
    {
        // 8a. Live E2 IN TUNE (green)
        Dsp d = {}; Screen s = {};
        init_defaults(d, s);
        auto e2 = make_plucked(82.4069f, 0.5f, 48000);
        std::vector<float> out(e2.size());
        for (uint32_t pos = 0; pos < e2.size(); pos += 64) {
            dsp_process(d, e2.data() + pos, out.data() + pos, 64);
        }
        capture_screen(s, d, "build/live_tuner_intune.bmp", "TUNER E2 IN TUNE");

        // 8b. Live G3 slightly flat (-6.5c amber)
        init_defaults(d, s);
        auto g3_flat = make_plucked(195.9977f * std::pow(2.0f, -6.5f / 1200.0f), 0.5f, 48000);
        for (uint32_t pos = 0; pos < g3_flat.size(); pos += 64) {
            dsp_process(d, g3_flat.data() + pos, out.data() + pos, 64);
        }
        capture_screen(s, d, "build/live_tuner_flat.bmp", "TUNER G3 -6.5c");

        // 8c. Live A#3 sharp (+18c coral) + MUTED
        init_defaults(d, s);
        dsp_param(d, P_TUNE_OUT, 1.0f); screen_set(s, P_TUNE_OUT, 1.0f);
        dsp_reset(d);
        auto asharp = make_plucked(233.0819f * std::pow(2.0f, 18.0f / 1200.0f), 0.5f, 48000);
        for (uint32_t pos = 0; pos < asharp.size(); pos += 64) {
            dsp_process(d, asharp.data() + pos, out.data() + pos, 64);
        }
        capture_screen(s, d, "build/live_tuner_sharp.bmp", "TUNER A#3 +18c MUTED");

        // 8d. Live BOOST WARM +12.5 dB with live IN/OUT meters + SOFT LIMIT
        init_defaults(d, s);
        dsp_param(d, P_MODE, 1.0f);  screen_set(s, P_MODE, 1.0f);
        dsp_param(d, P_BOOST, 12.5f); screen_set(s, P_BOOST, 12.5f);
        dsp_param(d, P_TONE, 25.0f); screen_set(s, P_TONE, 25.0f);
        dsp_param(d, P_VOICE, 1.0f); screen_set(s, P_VOICE, 1.0f);
        dsp_reset(d);
        auto hot = make_sine(220.0f, 0.35f, 24000);
        std::vector<float> hot_out(hot.size());
        for (uint32_t pos = 0; pos < hot.size(); pos += 64) {
            dsp_process(d, hot.data() + pos, hot_out.data() + pos, 64);
        }
        capture_screen(s, d, "build/live_boost_active.bmp", "BOOST WARM LIVE");
    }

    printf("\n=== SUMMARY: %d failure(s) ===\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
