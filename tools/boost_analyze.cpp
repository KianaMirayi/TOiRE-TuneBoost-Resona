// boost_analyze.cpp: offline analysis of src/boost.h (M2).
//
// Not part of the pack. Measures the tilt curve, the voice harmonic signature, aliasing,
// the limiter knee, bit-exact transparency, switching clicks and the always-warm cost.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

#include "boost.h"

namespace {

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double f, double amp, double seconds)
{
    const size_t n = (size_t)(seconds * kRate);
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i) {
        out[i] = (float)(amp * std::sin(2.0 * kPi * f * (double)i / kRate));
    }
    return out;
}

std::vector<float> run_signal(const std::vector<float> &in, toire::BoostEngine &e)
{
    std::vector<float> out(in.size());
    for (size_t i = 0; i < in.size(); ++i) { out[i] = e.process_sample(in[i]); }
    return out;
}

double amplitude_at(const std::vector<float> &x, size_t start, size_t len, double f)
{
    double wsum = 0.0, s1 = 0.0, s2 = 0.0;
    const double w0 = 2.0 * kPi * f / kRate;
    const double c = 2.0 * std::cos(w0);
    for (size_t i = 0; i < len; ++i) {
        const double wnd = 0.5 - 0.5 * std::cos(2.0 * kPi * (double)i / (double)(len - 1));
        const double s0 = wnd * x[start + i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
        wsum += wnd;
    }
    const double re = s1 - s2 * std::cos(w0);
    const double im = s2 * std::sin(w0);
    return 2.0 * std::sqrt(re * re + im * im) / wsum;
}

double rms(const std::vector<float> &x, size_t start, size_t len)
{
    double s = 0.0;
    for (size_t i = 0; i < len; ++i) { s += (double)x[start + i] * (double)x[start + i]; }
    return std::sqrt(s / (double)len);
}

double db(double v) { return 20.0 * std::log10(v > 1e-12 ? v : 1e-12); }

toire::BoostEngine make(float boost_db, float tone, toire::BoostVoice v)
{
    toire::BoostEngine e;
    e.init(48000.0f);
    e.set_voice((uint32_t)v);
    e.reset();
    e.set_boost_db(boost_db);
    e.set_tone(tone);
    e.reset();
    return e;
}

}  // namespace

int main()
{
    std::printf("== boost_analyze: TOiRE-TuneBoost boost stage ==\n");

    std::printf("\n-- 1. TONE tilt (CLEAN, BOOST 0, sine at -30 dBFS) --\n");
    std::printf("%8s", "freq");
    const double tones[] = {-100.0, -50.0, 0.0, 50.0, 100.0};
    for (double t : tones) { std::printf("%10.1f", t); }
    std::printf("\n");
    for (double f : {60.0, 120.0, 240.0, 480.0, 800.0, 1600.0, 3200.0, 6400.0}) {
        std::printf("%8.0f", f);
        for (double t : tones) {
            toire::BoostEngine e = make(0.0f, (float)t, toire::VOICE_CLEAN);
            const std::vector<float> in = sine(f, 0.0316, 0.5);
            const std::vector<float> out = run_signal(in, e);
            const double g = db(rms(out, 12000, 12000) / rms(in, 12000, 12000));
            std::printf("%10.2f", g);
        }
        std::printf("  dB\n");
    }

    std::printf("\n-- 2. VOICE harmonics, 1 kHz, TONE 0, BOOST 0 --\n");
    std::printf("%8s %8s %8s %8s %8s %8s %8s\n", "input", "voice", "H2 dB", "H3 dB", "H4 dB", "H5 dB", "THD dB");
    for (double in_db : {-30.0, -20.0, -10.0, 0.0}) {
        for (int v = 0; v < 3; ++v) {
            toire::BoostEngine e = make(0.0f, 0.0f, (toire::BoostVoice)v);
            const std::vector<float> in = sine(1000.0, std::pow(10.0, in_db / 20.0), 0.5);
            const std::vector<float> out = run_signal(in, e);
            const size_t st = 12000, len = 12000;
            const double h1 = amplitude_at(out, st, len, 1000.0);
            const double h2 = amplitude_at(out, st, len, 2000.0);
            const double h3 = amplitude_at(out, st, len, 3000.0);
            const double h4 = amplitude_at(out, st, len, 4000.0);
            const double h5 = amplitude_at(out, st, len, 5000.0);
            const double thd = std::sqrt(h2 * h2 + h3 * h3 + h4 * h4 + h5 * h5) / (h1 > 1e-9 ? h1 : 1e-9);
            std::printf("%8.1f %8d %8.1f %8.1f %8.1f %8.1f %8.1f\n", in_db, v,
                        db(h2 / (h1 > 1e-9 ? h1 : 1e-9)), db(h3 / (h1 > 1e-9 ? h1 : 1e-9)),
                        db(h4 / (h1 > 1e-9 ? h1 : 1e-9)), db(h5 / (h1 > 1e-9 ? h1 : 1e-9)), db(thd));
        }
    }

    std::printf("\n-- 3. aliasing: 5 kHz at -6 dBFS, BOOST +12 (worst alias vs fundamental) --\n");
    for (int v = 0; v < 3; ++v) {
        toire::BoostEngine e = make(12.0f, 0.0f, (toire::BoostVoice)v);
        const std::vector<float> in = sine(5000.0, 0.5, 0.5);
        const std::vector<float> out = run_signal(in, e);
        const size_t st = 12000, len = 12000;
        const double h1 = amplitude_at(out, st, len, 5000.0);
        std::printf("voice %d: fundamental %.1f dB |", v, db(h1));
        for (double af : {3000.0, 8000.0, 13000.0, 18000.0, 23000.0}) {
            std::printf("  %.1f dB @%.0f", db(amplitude_at(out, st, len, af)) - db(h1), af);
        }
        std::printf("\n");
    }

    std::printf("\n-- 4. bit-exact transparency (BOOST 0, TONE 0, CLEAN, -6 dBFS sine) --\n");
    {
        toire::BoostEngine e = make(0.0f, 0.0f, toire::VOICE_CLEAN);
        const std::vector<float> in = sine(440.0, 0.5, 0.5);
        unsigned diff = 0;
        for (size_t i = 0; i < in.size(); ++i) { if (e.process_sample(in[i]) != in[i]) { ++diff; } }
        std::printf("samples differing from input: %u of %zu\n", diff, in.size());
    }

    std::printf("\n-- 5. limiter curve (WARM, TONE 0, BOOST +24) --\n");
    std::printf("%10s %10s\n", "in dBFS", "out peak");
    for (double in_db : {-24.0, -12.0, -6.0, 0.0, 6.0, 12.0, 24.0}) {
        toire::BoostEngine e = make(24.0f, 0.0f, toire::VOICE_CLEAN);
        const double a = std::pow(10.0, in_db / 20.0);
        const std::vector<float> in = sine(220.0, a, 0.3);
        const std::vector<float> out = run_signal(in, e);
        double peak = 0.0;
        for (size_t i = 2400; i < out.size(); ++i) { peak = std::max(peak, (double)std::fabs(out[i])); }
        std::printf("%10.1f %10.4f\n", in_db, peak);
    }

    std::printf("\n-- 6. switching clicks (220 Hz at -20 dBFS; reference = each state's own slope) --\n");
    {
        const std::vector<float> in = sine(220.0, 0.1, 0.6);
        auto steady_slope = [&](toire::BoostVoice v, float boost) {
            toire::BoostEngine e = make(boost, 0.0f, v);
            double w = 0.0;
            float prev = e.process_sample(in[0]);
            for (size_t i = 1; i < in.size(); ++i) {
                const float y = e.process_sample(in[i]);
                if (i > 2400) { w = std::max(w, (double)std::fabs(y - prev)); }
                prev = y;
            }
            return w;
        };
        const double s_clean = steady_slope(toire::VOICE_CLEAN, 6.0f);
        const double s_warm = steady_slope(toire::VOICE_WARM, 6.0f);
        const double s_mid = steady_slope(toire::VOICE_MID, 6.0f);
        const double biggest = std::max(s_clean, std::max(s_warm, s_mid));

        toire::BoostEngine e = make(6.0f, 0.0f, toire::VOICE_CLEAN);
        double worst = 0.0;
        float prev = 0.0f;
        for (size_t i = 0; i < in.size(); ++i) {
            if (i == 4800) { e.set_voice(toire::VOICE_WARM); }
            if (i == 14400) { e.set_voice(toire::VOICE_MID); }
            if (i == 19200) { e.set_voice(toire::VOICE_CLEAN); }
            const float y = e.process_sample(in[i]);
            if (i > 0) { worst = std::max(worst, (double)std::fabs(y - prev)); }
            prev = y;
        }
        std::printf("voice switch: max step %.5f vs steady max %.5f (ratio %.3f)\n",
                    worst, biggest, worst / biggest);

        const double s_hi = steady_slope(toire::VOICE_CLEAN, 18.0f);
        const double s_lo = steady_slope(toire::VOICE_CLEAN, -12.0f);
        toire::BoostEngine g = make(0.0f, 0.0f, toire::VOICE_CLEAN);
        worst = 0.0;
        prev = 0.0f;
        for (size_t i = 0; i < in.size(); ++i) {
            if (i == 9600) { g.set_boost_db(18.0f); }
            if (i == 19200) { g.set_boost_db(-12.0f); }
            const float y = g.process_sample(in[i]);
            if (i > 0) { worst = std::max(worst, (double)std::fabs(y - prev)); }
            prev = y;
        }
        std::printf("boost jump:  max step %.5f vs steady max %.5f (ratio %.3f)\n",
                    worst, std::max(s_hi, s_lo), worst / std::max(s_hi, s_lo));
    }

    std::printf("\n-- 7. always-warm cost (10 s of noise, desktop timing only) --\n");
    {
        toire::BoostEngine e = make(6.0f, 30.0f, toire::VOICE_WARM);
        std::vector<float> x((size_t)(10.0 * kRate));
        unsigned s = 7u;
        for (auto &v : x) { s = s * 1664525u + 1013904223u; v = (float)((double)(s >> 8) / 8388608.0 - 1.0) * 0.1f; }
        const clock_t t0 = clock();
        float acc = 0.0f;
        for (float v : x) { acc += e.process_sample(v); }
        const clock_t t1 = clock();
        const double us = (double)(t1 - t0) / (double)CLOCKS_PER_SEC * 1e6;
        std::printf("%.1f us per second of audio (%.4f%% of real time), sink %.3f\n", us, us / 1e6 * 100.0, acc);
    }

    std::printf("\n-- 8. adversarial input: +-Inf / NaN storm, then recovery --\n");
    {
        toire::BoostEngine e = make(6.0f, 0.0f, toire::VOICE_WARM);
        unsigned bad = 0u;
        for (int i = 0; i < 48000; ++i) {
            const float x = (i % 3 == 0) ? std::numeric_limits<float>::infinity()
                            : (i % 3 == 1) ? std::numeric_limits<float>::quiet_NaN()
                                          : 0.1f;
            const float y = e.process_sample(x);
            if (!std::isfinite(y)) { ++bad; }
        }
        e.set_boost_db(0.0f);
        e.set_tone(0.0f);
        e.set_voice(toire::VOICE_CLEAN);
        for (int i = 0; i < 4000; ++i) { (void)e.process_sample(0.0f); }
        int same = 0;
        for (int i = 0; i < 1000; ++i) {
            const float x = (float)(0.3 * std::sin(i * 0.05));
            if (e.process_sample(x) == x) { ++same; }
        }
        std::printf("non-finite outputs during the storm: %u   transparent after recovery: %d/1000\n",
                    bad, same);
    }

    return 0;
}
