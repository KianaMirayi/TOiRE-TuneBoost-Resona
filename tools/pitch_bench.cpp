// pitch_bench.cpp: offline acceptance bench for src/pitch.h (M1).
//
// Not part of the pack. Generates synthetic corpora, runs the real detector through them
// at several block sizes, and reports accuracy, octave errors, latency, worst-case work
// per block and block-size invariance.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "pitch.h"

namespace {

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

struct Case {
    double f0;
    double detune;
    int harmonics;
    double decay_s;
    bool pure;
    const char *name;
};

std::vector<float> render(const Case &c, double seconds)
{
    const size_t n = (size_t)(seconds * kRate);
    std::vector<float> out(n, 0.0f);
    const double f = c.f0 * std::pow(2.0, c.detune / 1200.0);
    const int top = c.pure ? 1 : c.harmonics;
    for (int h = 1; h <= top; ++h) {
        const double fh = f * h;
        if (fh > 2200.0) { break; }
        const double amp = c.pure ? 0.25 : 0.25 / std::pow((double)h, 1.2);
        for (size_t i = 0; i < n; ++i) {
            const double t = (double)i / kRate;
            const double env = c.pure ? 1.0 : std::exp(-t / c.decay_s);
            out[i] += (float)(amp * env * std::sin(2.0 * kPi * fh * t + 0.7 * h));
        }
    }
    return out;
}

struct Result {
    double f_mean;
    double err_cents;
    double err_max;
    double first_valid_ms;
    double first_lock_ms;
    unsigned max_work;
    unsigned mean_work;
    unsigned dropped;
    unsigned stale;
    unsigned boundary;
    unsigned analyses;
    bool finite;
    float last_level;
    float last_clarity;
    unsigned last_valid;
};

Result run(const std::vector<float> &sig, unsigned block, bool measure_latency)
{
    toire::PitchDetector p;
    p.init(48000.0f);
    Result r{};
    r.finite = true;

    double sum = 0.0;
    unsigned used = 0;
    unsigned work_total = 0;
    unsigned blocks = 0;
    const size_t n = sig.size();
    size_t i = 0;
    bool got_valid = false;
    bool got_lock = false;
    while (i < n) {
        const unsigned take = (unsigned)std::min<size_t>(block, n - i);
        p.push(&sig[i], take);
        i += take;
        ++blocks;
        work_total += p.last_work;
        if (p.last_work > r.max_work) { r.max_work = p.last_work; }
        toire::PitchReading rd;
        p.take(rd);
        if (!(rd.freq_hz == rd.freq_hz) || !(rd.cents == rd.cents) || !(rd.level_db == rd.level_db)) {
            r.finite = false;
        }
        if (measure_latency && rd.valid != 0 && !got_valid) { got_valid = true; r.first_valid_ms = (double)i * 1000.0 / kRate; }
        if (measure_latency && rd.in_tune != 0 && !got_lock) { got_lock = true; r.first_lock_ms = (double)i * 1000.0 / kRate; }
        const bool steady = (double)i > 0.9 * (double)n;
        if (steady && rd.valid != 0 && rd.freq_hz > 1.0f) { sum += rd.freq_hz; ++used; }
        r.last_level = rd.level_db;
        r.last_clarity = rd.clarity;
        r.last_valid = rd.valid;
    }
    r.f_mean = used ? sum / used : 0.0;
    r.mean_work = blocks ? work_total / blocks : 0;
    r.dropped = p.dropped_analyses;
    r.stale = p.stale_aborts;
    r.boundary = p.fine_boundary_fallbacks;
    r.analyses = p.analyses;
    return r;
}

std::vector<toire::PitchReading> collect(const std::vector<float> &sig, unsigned block)
{
    toire::PitchDetector p;
    p.init(48000.0f);
    std::vector<toire::PitchReading> out;
    unsigned last = 0;
    size_t i = 0;
    while (i < sig.size()) {
        const unsigned take = (unsigned)std::min<size_t>(block, sig.size() - i);
        p.push(&sig[i], take);
        i += take;
        toire::PitchReading rd;
        p.take(rd);
        if (p.analyses != last) { last = p.analyses; out.push_back(rd); }
    }
    return out;
}

double cents_between(double a, double b) { return 1200.0 * std::log(a / b) / std::log(2.0); }
}  // namespace

int main() {
    std::printf("== pitch_bench: TOiRE-TuneBoost detector ==\n");

    struct Note { double f; const char *name; };
    const Note notes[] = {
        {24.50, "B0-4"}, {30.87, "B0"},   {41.20, "E1"},   {55.00, "A1"},
        {73.42, "D2"},  {82.41, "E2"},   {98.00, "G2"},   {110.0, "A2"},
        {146.83, "D3"}, {196.0, "G3"},   {246.94, "B3"},  {329.63, "E4"},
        {392.0, "G4"},  {440.0, "A4"},   {587.33, "D5"},  {659.26, "E5"},
        {880.0, "A5"},  {1174.7, "D6"},  {1318.5, "E6"},  {1500.0, "top"},
    };
    const double detunes[] = {-50.0, -25.0, 0.0, 25.0, 50.0};

    for (int pure = 1; pure >= 0; --pure) {
        std::printf("\n-- corpus: %s --\n", pure ? "pure tone (1 harmonic)" : "plucked (harmonics 1/n^1.2, decay)");
        std::printf("%-8s %8s %8s %8s %8s\n", "note", "mean|e|", "max|e|", "oct", "cases");
        double sum_abs = 0.0, max_abs = 0.0, all_sq = 0.0;
        unsigned count = 0, octaves = 0, worst = 0;
        for (const Note &nt : notes) {
            double note_sum = 0.0;
            double note_max = 0.0;
            unsigned note_n = 0;
            unsigned note_oct = 0;
            for (double d : detunes) {
                Case c{nt.f, d, 40, 0.6, pure != 0, nt.name};
                const std::vector<float> sig = render(c, 1.4);
                const Result r = run(sig, 64, false);
                if (r.f_mean < 1.0) { ++octaves; ++note_oct; ++count; continue; }
                const double target = nt.f * std::pow(2.0, d / 1200.0);
                const double e = cents_between(r.f_mean, target);
                const double ae = std::fabs(e);
                if (ae > 600.0) { ++octaves; ++note_oct; }
                note_sum += ae;
                if (ae > note_max) { note_max = ae; }
                ++note_n;
                sum_abs += ae;
                all_sq += e * e;
                if (ae > max_abs) { max_abs = ae; }
                ++count;
                if (r.max_work > worst) { worst = r.max_work; }
            }
            std::printf("%-8s %8.2f %8.2f %8u %8u\n", nt.name,
                        note_n ? note_sum / note_n : 0.0, note_max, note_oct, note_n);
        }
        const double rms = count ? std::sqrt(all_sq / count) : 0.0;
        std::printf("summary: cases %u  mean|e| %.3f  rms %.3f  max|e| %.2f  octave_errors %u  worst_work %u\n",
                    count, count ? sum_abs / count : 0.0, rms, max_abs, octaves, worst);
    }

    std::printf("\n-- latency (silence 0.25 s, then A2 / E2 / A4, block 64) --\n");
    for (double f : {82.41, 110.0, 440.0}) {
        Case c{f, 0.0, 40, 1.0, false, "x"};
        std::vector<float> sig((size_t)(0.25 * kRate), 0.0f);
        const std::vector<float> tone = render(c, 1.2);
        sig.insert(sig.end(), tone.begin(), tone.end());
        const Result r = run(sig, 64, true);
        std::printf("f0 %7.2f  first_valid %6.1f ms (%6.1f ms after onset)  first_lock %6.1f ms (%6.1f ms)\n",
                    f, r.first_valid_ms, r.first_valid_ms - 250.0, r.first_lock_ms, r.first_lock_ms - 250.0);
    }

    std::printf("\n-- block-size invariance (E2 pluck, 1.2 s) --\n");
    {
        Case c{82.41, 0.0, 40, 0.6, false, "x"};
        const std::vector<float> sig = render(c, 1.2);
        const unsigned blocks[] = {64, 128, 256, 1};
        std::vector<std::vector<toire::PitchReading>> refs;
        for (unsigned b : blocks) { refs.push_back(collect(sig, b)); }
        for (size_t k = 1; k < refs.size(); ++k) {
            bool same = refs[k].size() == refs[0].size();
            if (same) {
                for (size_t j = 0; j < refs[0].size(); ++j) {
                    if (refs[k][j].midi != refs[0][j].midi) { same = false; break; }
                    if (refs[k][j].cents != refs[0][j].cents) { same = false; break; }
                    if (refs[k][j].freq_hz != refs[0][j].freq_hz) { same = false; break; }
                    if (refs[k][j].valid != refs[0][j].valid) { same = false; break; }
                }
            }
            std::printf("block %3u vs 64: %s  (%zu vs %zu readings)\n", blocks[k],
                        same ? "IDENTICAL" : "DIFFERENT", refs[k].size(), refs[0].size());
        }
    }

    std::printf("\n-- work budget (frames*100 = 6400 per 64-frame block; hop copy adds <= 900) --\n");
    {
        Case c{110.0, 0.0, 40, 0.6, false, "x"};
        const std::vector<float> sig = render(c, 3.0);
        const Result r = run(sig, 64, false);
        std::printf("max_work %u  mean_work %u  analyses %u  dropped %u  stale %u  boundary %u\n",
                    r.max_work, r.mean_work, r.analyses, r.dropped, r.stale, r.boundary);
    }

    std::printf("\n-- gate: level sweep at 110 Hz --\n");
    for (double db : {-30.0, -40.0, -50.0, -55.0, -60.0, -70.0}) {
        Case c{110.0, 0.0, 10, 1.0, false, "x"};
        std::vector<float> sig = render(c, 1.0);
        const double g = std::pow(10.0, db / 20.0);
        for (auto &v : sig) { v = (float)(v * g); }
        const Result r = run(sig, 64, false);
        std::printf("%6.1f dBFS in: valid %s  last level %7.1f dB  clarity %.2f  f %8.2f\n", db,
                    r.f_mean > 1.0 ? "yes" : "no ", r.last_level, r.last_clarity, r.f_mean);
    }

    std::printf("\n-- noise rejection (white noise, 1 s) --\n");
    {
        unsigned seed = 12345u;
        for (double db : {-40.0, -50.0, -60.0, -70.0}) {
            const size_t n = (size_t)(1.0 * kRate);
            std::vector<float> sig(n, 0.0f);
            const double g = std::pow(10.0, db / 20.0);
            for (size_t i = 0; i < n; ++i) {
                seed = seed * 1664525u + 1013904223u;
                const double u = ((double)(seed >> 8) / 16777216.0) * 2.0 - 1.0;
                sig[i] = (float)(u * g);
            }
            const Result r = run(sig, 64, false);
            std::printf("%6.1f dBFS noise: valid %s  level %7.1f dB  clarity %.2f  f %8.2f\n", db,
                        r.f_mean > 1.0 ? "yes" : "no ", r.last_level, r.last_clarity, r.f_mean);
        }
    }

    std::printf("\n-- adversarial input: +-Inf / NaN injected every 997 samples --\n");
    {
        Case c{110.0, 0.0, 20, 1.0, false, "x"};
        std::vector<float> sig = render(c, 1.5);
        for (size_t i = 0; i < sig.size(); i += 997) {
            sig[i] = (i % 2) ? std::numeric_limits<float>::infinity()
                            : std::numeric_limits<float>::quiet_NaN();
        }
        const Result r = run(sig, 64, false);
        std::printf("readings finite %s   still tracked %s   f %8.2f\n",
                    r.finite ? "yes" : "NO", r.f_mean > 1.0 ? "yes" : "no ", r.f_mean);
    }

    std::printf("\n-- A4 calibration and DROP offset --\n");
    {
        toire::PitchDetector p;
        p.init(48000.0f);
        p.set_a4(442.0f);
        Case c{442.0, 0.0, 20, 1.0, false, "x"};
        const std::vector<float> sig = render(c, 1.0);
        size_t i = 0;
        while (i < sig.size()) { const unsigned t = (unsigned)std::min<size_t>(64, sig.size() - i); p.push(&sig[i], t); i += t; }
        toire::PitchReading rd; p.take(rd);
        std::printf("A4=442, input 442: midi %d cents %.2f (expect 69 / 0.0)\n", rd.midi, rd.cents);

        toire::PitchDetector q;
        q.init(48000.0f);
        q.set_drop(-2);
        Case c2{73.42, 0.0, 20, 1.0, false, "x"};
        const std::vector<float> sig2 = render(c2, 1.0);
        i = 0;
        while (i < sig2.size()) { const unsigned t = (unsigned)std::min<size_t>(64, sig2.size() - i); q.push(&sig2[i], t); i += t; }
        q.take(rd);
        std::printf("DROP -2, input D2 73.42: midi %d cents %.2f (expect 40 = E2 / 0.0)\n", rd.midi, rd.cents);
    }

    std::printf("\n-- octave stress: 2nd harmonic 0 dB louder than fundamental --\n");
    {
        for (double f : {55.0, 82.41, 110.0, 220.0}) {
            const size_t n = (size_t)(1.4 * kRate);
            std::vector<float> sig(n, 0.0f);
            for (size_t i = 0; i < n; ++i) {
                const double t = (double)i / kRate;
                sig[i] = (float)(0.12 * std::sin(2.0 * kPi * f * t) + 0.12 * std::sin(2.0 * kPi * 2.0 * f * t + 1.1));
            }
            const Result r = run(sig, 64, false);
            std::printf("%7.2f Hz: measured %8.2f  err %7.2f cents\n", f, r.f_mean,
                        r.f_mean > 1.0 ? cents_between(r.f_mean, f) : 0.0);
        }
    }

    std::printf("\n-- 50 Hz / 100 Hz mains hum rejection & G1(49Hz)/G2(98Hz) preservation --\n");
    {
        for (double db : {-20.0, -30.0, -40.0, -50.0}) {
            const size_t n = (size_t)(1.4 * kRate);
            std::vector<float> sig(n, 0.0f);
            const double g = std::pow(10.0, db / 20.0);
            for (size_t i = 0; i < n; ++i) {
                const double t = (double)i / kRate;
                sig[i] = (float)(g * (std::sin(2.0 * kPi * 50.0 * t)
                                      + 0.4 * std::sin(2.0 * kPi * 100.0 * t + 0.3)));
            }
            const Result r = run(sig, 64, false);
            std::printf("%6.1f dBFS 50+100Hz hum: valid %s  level %7.1f dB  f %8.2f\n",
                        db, r.f_mean > 1.0 ? "yes" : "no ", r.last_level, r.f_mean);
        }
        for (double f : {49.00, 98.00}) {
            Case c{f, 0.0, 12, 1.0, true, "G"};
            const std::vector<float> sig = render(c, 1.4);
            const Result r = run(sig, 64, false);
            std::printf("Plucked %5.2f Hz (near hum): valid %s  measured %7.2f  err %6.2f c\n",
                        f, r.f_mean > 1.0 ? "yes" : "no ", r.f_mean,
                        r.f_mean > 1.0 ? cents_between(r.f_mean, f) : 0.0);
        }
    }

    return 0;
}
