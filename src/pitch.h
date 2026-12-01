// pitch.h: monophonic pitch detection for TOiRE-TuneBoost (header-only, freestanding).
//
// Only <stdint.h> and <resona/math.h>: no libm, no heap, no exceptions, every loop bounded.
// Work is amortised by the SAMPLE clock (frames * kWorkPerSample MAC per block), so the
// same audio produces the same readings at any block size from 1 to 256 frames.
//
// Chain: 48 kHz -> 4th-order LP 2.2 kHz -> /4 -> 4th-order LP 1.4 kHz -> /2 -> 6 kHz.
// On the 6 kHz stream: YIN (CMNDF) over 512 samples, lags 4..260 (1500 .. 23 Hz).
// The winning lag is refined on the 48 kHz stream over a Hann-windowed window of about
// three periods (512 .. 3072 samples), which is what keeps a pure sine honest at the bottom
// of the range: a short window lets the window's own 2f leakage term pull the correlation
// peak off the true period (measured: 2 cents at 55..330 Hz with a 512 sample window).
#ifndef TOIRE_PITCH_H
#define TOIRE_PITCH_H

#include <stdint.h>

#include <resona/math.h>

namespace toire {

struct PitchReading {
    uint8_t valid;         // 0 = no signal / invalid, 1 = valid (including hold)
    uint8_t in_tune;       // 1 = |cents| <= 2.5 for >= 3 consecutive analyses
    uint8_t holding;       // 1 = showing the last good reading during a hold
    uint8_t _pad;
    int32_t midi;          // nearest MIDI note after A4 / DROP, C4 = 60
    float freq_hz;         // measured frequency
    float cents;           // 100 * (midi_float - midi), in [-50, +50]
    float cents_smooth;    // eased per sample (block-size independent)
    float clarity;         // 0..1, 1 - CMNDF at the chosen lag
    float level_db;        // RMS of the filtered analysis signal, dBFS
};

namespace pdet {

constexpr uint32_t kRing48    = 8192u;   // 48 kHz history (32 KB, power of two: mask walks)
constexpr uint32_t kMask48    = kRing48 - 1u;
constexpr uint32_t kRing6     = 1024u;   // 6 kHz history
constexpr uint32_t kWin       = 512u;    // analysis window at 6 kHz (85 ms)
constexpr uint32_t kMinLag    = 4u;      // 1500 Hz
constexpr uint32_t kMaxLag    = 260u;    // 23.1 Hz (a drop-tuned 5-string low B is 24.5)
constexpr uint32_t kSnap      = kWin + kMaxLag;
constexpr uint32_t kHop       = 256u;    // 6 kHz samples between analyses (42.7 ms)
constexpr uint32_t kWorkPerSample = 100u; // MAC budget per input sample
constexpr uint32_t kMaxAge    = 2048u;   // give up an analysis older than one hop
constexpr uint32_t kFineHalf  = 4u;      // +-4 samples at 48 kHz around the coarse lag
constexpr uint32_t kFineCount = 2u * kFineHalf + 1u;
constexpr uint32_t kFineMin   = 512u;
constexpr uint32_t kFineMax   = 3072u;
constexpr uint32_t kHann      = 512u;    // window table, resampled by a 16.16 step
constexpr float    kThresh       = 0.20f;
constexpr float    kGateOpenDb   = -52.0f;  // wake-up RMS threshold (dBFS) from idle/hold
constexpr float    kGateHoldDb   = -62.0f;  // sustain RMS threshold (dBFS) while tracking
constexpr float    kWakeClarity  = 0.65f;   // stricter clarity to wake from idle
constexpr float    kMinClarity   = 0.45f;   // clarity floor while actively tracking
constexpr float    kHoldSec      = 0.5f;
constexpr float    kEaseSec      = 0.07f;
constexpr float    kLockCents    = 2.5f;

enum : uint32_t { PH_IDLE = 0u, PH_LAG = 1u, PH_GUARD = 2u, PH_FCORR = 3u, PH_ROUND = 4u };

inline float flush(float x) { return resona_fabsf(x) < 1.0e-20f ? 0.0f : x; }

struct Biquad {
    float b0, b1, b2, a1, a2, z1, z2;

    void set_lowpass(float fc, float fs, float q)
    {
        const float w0 = 2.0f * RESONA_PI * fc / fs;
        const float cw = resona_cosf(w0);
        const float sw = resona_sinf(w0);
        const float alpha = sw / (2.0f * q);
        const float inv = 1.0f / (1.0f + alpha);
        b0 = (1.0f - cw) * 0.5f * inv;
        b1 = (1.0f - cw) * inv;
        b2 = b0;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha) * inv;
    }

    void set_highpass(float fc, float fs, float q)
    {
        const float w0 = 2.0f * RESONA_PI * fc / fs;
        const float cw = resona_cosf(w0);
        const float sw = resona_sinf(w0);
        const float alpha = sw / (2.0f * q);
        const float inv = 1.0f / (1.0f + alpha);
        b0 = (1.0f + cw) * 0.5f * inv;
        b1 = -(1.0f + cw) * inv;
        b2 = b0;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha) * inv;
    }

    void set_notch(float fc, float fs, float q)
    {
        const float w0 = 2.0f * RESONA_PI * fc / fs;
        const float cw = resona_cosf(w0);
        const float sw = resona_sinf(w0);
        const float alpha = sw / (2.0f * q);
        const float inv = 1.0f / (1.0f + alpha);
        b0 = inv;
        b1 = -2.0f * cw * inv;
        b2 = inv;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha) * inv;
    }

    void clear() { z1 = 0.0f; z2 = 0.0f; }

    float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = flush(b1 * x - a1 * y + z2);
        z2 = flush(b2 * x - a2 * y);
        return y;
    }
};

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
// Bit-level test: x == x is true for +-Inf, which would reach a filter and turn into
// NaN on the first Inf - Inf, locking the state until reset.
inline float finite(float x)
{
    union { float f; uint32_t u; } v;
    v.f = x;
    return ((v.u & 0x7F800000u) != 0x7F800000u) ? x : 0.0f;
}

}  // namespace pdet

struct PitchDetector {
    // ---- diagnostics (read-only for the host; used by the offline bench) ----
    uint32_t last_work;
    uint32_t dropped_analyses;
    uint32_t fine_boundary_fallbacks;
    uint32_t stale_aborts;
    uint64_t push_calls;
    uint32_t analyses;

    void init(float sample_rate);
    void reset();
    void invalidate() { reset(); }
    void set_a4(float a4_hz) { a4_ = pdet::clampf(a4_hz, 400.0f, 480.0f); }
    void set_drop(int32_t drop_semi) { drop_ = pdet::clampf((float)drop_semi, -4.0f, 0.0f); }
    void push(const float *in, uint32_t frames);
    void take(PitchReading &out) const { out = reading_; }

    // ---- internals ----
    void hop();
    void advance(uint32_t budget);
    void pick();
    void setup_fine();
    void finish();
    void publish(float freq, float clarity, float level_db);
    void bad_frame();

    float fs_, fs_quarter_;
    pdet::Biquad bq_a1, bq_a2, bq_b1, bq_b2;
    // 6 kHz sidechain conditioning: 20 Hz DC/rumble HPF + narrow 50 Hz / 100 Hz mains-hum notches
    pdet::Biquad bq_hp6, bq_n50, bq_n100;
    uint32_t div4_, div2_, hop_count_, dec_valid_;

    float ring48[pdet::kRing48];
    uint32_t ring48_pos_;
    float ring6[pdet::kRing6];
    uint32_t ring6_pos_;

    float snap[pdet::kSnap];
    float snap_e0_;
    uint32_t snap_pos_;
    uint32_t snap_age_;

    uint32_t phase_, lag_, j_;
    float r_, e_shift_, cm_sum_;
    uint32_t cm_n_;
    float cmndf[pdet::kMaxLag + 2u];

    uint32_t g_base_, g_cand_, g_k_, g_j_, g_done_;
    float g_d_, g_e_;
    float hann[pdet::kHann];
    float facc[pdet::kFineCount];
    uint32_t fw_j_, fw_w_, fw_step_, fw_base_;
    uint32_t base48_;
    float tau6_;

    float a4_, drop_;
    uint32_t lock_n_;
    uint32_t hold_n_;
    float ease_;
    float cents_target_;
    float hist[3];
    uint32_t hist_n_;

    PitchReading reading_;
};

inline void PitchDetector::init(float sample_rate)
{
    fs_ = sample_rate > 1000.0f ? sample_rate : 48000.0f;
    fs_quarter_ = fs_ * 0.25f;

    const float q_lo = 0.54119610f;
    const float q_hi = 1.30656296f;
    bq_a1.set_lowpass(2200.0f, fs_, q_lo);
    bq_a2.set_lowpass(2200.0f, fs_, q_hi);
    bq_b1.set_lowpass(1400.0f, fs_quarter_, q_lo);
    bq_b2.set_lowpass(1400.0f, fs_quarter_, q_hi);

    // 6 kHz sidechain conditioning: 64x better float32 precision than 48 kHz and 1/8 CPU
    const float fs_sixth = fs_ * 0.125f;
    bq_hp6.set_highpass(20.0f, fs_sixth, 0.70710678f);
    bq_n50.set_notch(50.0f, fs_sixth, 20.0f);
    bq_n100.set_notch(100.0f, fs_sixth, 25.0f);

    for (uint32_t j = 0u; j < (uint32_t)pdet::kHann; ++j) {
        hann[j] = 0.5f * (1.0f - resona_cosf(2.0f * RESONA_PI * (float)j / (float)(pdet::kHann - 1u)));
    }

    a4_ = 440.0f;
    drop_ = 0.0f;
    ease_ = 1.0f - resona_expf(-1.0f / (pdet::kEaseSec * fs_));
    if (!(ease_ > 0.0f)) { ease_ = 0.01f; }
    if (ease_ > 1.0f) { ease_ = 1.0f; }

    last_work = 0u;
    dropped_analyses = 0u;
    fine_boundary_fallbacks = 0u;
    stale_aborts = 0u;
    push_calls = 0u;
    analyses = 0u;
    reset();
}

inline void PitchDetector::reset()
{
    div4_ = 0u; div2_ = 0u; hop_count_ = 0u; dec_valid_ = 0u;
    ring48_pos_ = 0u; ring6_pos_ = 0u;
    bq_a1.clear(); bq_a2.clear(); bq_b1.clear(); bq_b2.clear();
    bq_hp6.clear(); bq_n50.clear(); bq_n100.clear();
    snap_e0_ = 0.0f; snap_pos_ = 0u; snap_age_ = 0u;
    phase_ = pdet::PH_IDLE; lag_ = 0u; j_ = 0u; r_ = 0.0f;
    e_shift_ = 0.0f; cm_sum_ = 0.0f; cm_n_ = 0u;
    for (uint32_t i = 0u; i < (uint32_t)(pdet::kMaxLag + 2u); ++i) { cmndf[i] = 1.0f; }
    fw_j_ = 0u; fw_w_ = 0u; fw_step_ = 0u; fw_base_ = 0u;
    g_base_ = 0u; g_cand_ = 0u; g_k_ = 0u; g_j_ = 0u; g_done_ = 1u; g_d_ = 0.0f; g_e_ = 0.0f;
    for (uint32_t i = 0u; i < (uint32_t)pdet::kFineCount; ++i) { facc[i] = 0.0f; }
    base48_ = 0u; tau6_ = 0.0f;
    lock_n_ = 0u; hold_n_ = 0u; cents_target_ = 0.0f;
    hist[0] = hist[1] = hist[2] = 0.0f; hist_n_ = 0u;
    reading_.valid = 0u; reading_.in_tune = 0u; reading_.holding = 0u; reading_._pad = 0u;
    reading_.midi = 0; reading_.freq_hz = 0.0f; reading_.cents = 0.0f;
    reading_.cents_smooth = 0.0f; reading_.clarity = 0.0f; reading_.level_db = -120.0f;
}

inline void PitchDetector::hop()
{
    if (dec_valid_ < (uint32_t)pdet::kSnap) { return; }
    if (phase_ != pdet::PH_IDLE) { ++dropped_analyses; return; }

    uint32_t p = ring6_pos_;
    for (uint32_t k = 0u; k < (uint32_t)pdet::kSnap; ++k) {
        if (p == 0u) { p = (uint32_t)pdet::kRing6; }
        --p;
        snap[k] = ring6[p];
    }
    float e0 = 0.0f;
    for (uint32_t k = 0u; k < (uint32_t)pdet::kWin; ++k) { e0 += snap[k] * snap[k]; }
    snap_e0_ = e0;
    snap_pos_ = (ring48_pos_ - 1u) & (uint32_t)pdet::kMask48;
    snap_age_ = 0u;

    const float ms = e0 / (float)pdet::kWin;
    const float db = ms > 1.0e-12f ? 3.01029996f * resona_log2f(ms) : -120.0f;
    reading_.level_db = db;
    // Schmitt-trigger hysteresis gate: higher bar to wake from idle/hold, lower bar while tracking
    const bool tracking = (reading_.valid != 0u) && (reading_.holding == 0u);
    const float gate_db = tracking ? pdet::kGateHoldDb : pdet::kGateOpenDb;
    if (!(db > gate_db)) {
        bad_frame();
        return;
    }

    phase_ = pdet::PH_LAG;
    lag_ = pdet::kMinLag;
    j_ = 0u;
    r_ = 0.0f;
    cm_sum_ = 0.0f;
    cm_n_ = 0u;

    e_shift_ = e0;
    for (uint32_t k = 0u; k < (uint32_t)pdet::kMinLag; ++k) {
        e_shift_ -= snap[k] * snap[k];
        e_shift_ += snap[k + (uint32_t)pdet::kWin] * snap[k + (uint32_t)pdet::kWin];
    }
    if (e_shift_ < 0.0f) { e_shift_ = 0.0f; }
}

inline void PitchDetector::pick()
{
    uint32_t best = 0u;
    float bestv = 2.0f;

    for (uint32_t t = (uint32_t)pdet::kMinLag; t <= (uint32_t)pdet::kMaxLag; ++t) {
        if (cmndf[t] < pdet::kThresh) {
            uint32_t u = t;
            while (u + 1u <= (uint32_t)pdet::kMaxLag && cmndf[u + 1u] < cmndf[u]) { ++u; }
            best = u;
            bestv = cmndf[u];
            break;
        }
    }
    if (best == 0u) {
        for (uint32_t t = (uint32_t)pdet::kMinLag; t <= (uint32_t)pdet::kMaxLag; ++t) {
            if (cmndf[t] < bestv) { bestv = cmndf[t]; best = t; }
        }
    }
    if (best < (uint32_t)pdet::kMinLag) { best = (uint32_t)pdet::kMinLag; }
    if (best > (uint32_t)pdet::kMaxLag) { best = (uint32_t)pdet::kMaxLag; }

    const float a = cmndf[best - 1u];
    const float b = cmndf[best];
    const float c = cmndf[best + 1u];
    const float den = a - 2.0f * b + c;
    float dl = den > 1.0e-12f ? 0.5f * (a - c) / den : 0.0f;
    dl = pdet::clampf(dl, -0.5f, 0.5f);

    reading_.clarity = pdet::clampf(1.0f - bestv, 0.0f, 1.0f);
    const bool tracking = (reading_.valid != 0u) && (reading_.holding == 0u);
    const float min_cl = tracking ? pdet::kMinClarity : pdet::kWakeClarity;
    if (reading_.clarity < min_cl) {
        bad_frame();
        phase_ = pdet::PH_IDLE;
        return;
    }

    tau6_ = (float)best + dl;
    float b48 = tau6_ * 8.0f + 0.5f;
    if (b48 < 8.0f) { b48 = 8.0f; }
    if (b48 > 2600.0f) { b48 = 2600.0f; }
    base48_ = (uint32_t)b48;

    // Octave guard: the 6 kHz grid cannot resolve a period shorter than about five
    // samples, so at the top of the range the coarse pass can lock onto 2x or 3x the true
    // lag (measured: 1300..1500 Hz read an octave low). Test the sub-multiples on the
    // 48 kHz stream, where the grid is eight times finer, and take the shortest that is
    // still periodic. A true fundamental never passes this test for k > 1.
    // A window of at least one period: with a shorter one, two slowly varying segments
    // differ only by their DC offset and the test passes by accident (measured: 24.5 Hz
    // read an octave high). Above 512 samples of lag the 6 kHz grid is already fine.
    // It runs as its own phase (PH_GUARD) so those samples are charged to the block
    // budget like everything else; a plain loop here would spend up to 1536 MACs
    // unaccounted, which is fifteen blocks' worth at frames = 1.
    g_base_ = base48_;
    g_k_ = 2u;
    g_cand_ = base48_ <= 512u ? (base48_ / 2u) : 0u;
    g_j_ = 0u;
    g_d_ = 0.0f;
    g_e_ = 0.0f;
    g_done_ = (g_cand_ >= 16u) ? 0u : 1u;

    if (g_done_ == 0u) {
        phase_ = pdet::PH_GUARD;
        return;
    }
    setup_fine();
}

inline void PitchDetector::setup_fine()
{
    fw_base_ = base48_;

    float w = 3.0f * (float)base48_;
    if (w < (float)pdet::kFineMin) { w = (float)pdet::kFineMin; }
    if (w > (float)pdet::kFineMax) { w = (float)pdet::kFineMax; }
    fw_w_ = (uint32_t)w;
    fw_step_ = ((uint32_t)pdet::kHann << 16) / fw_w_;
    for (uint32_t i = 0u; i < (uint32_t)pdet::kFineCount; ++i) { facc[i] = 0.0f; }
    fw_j_ = 0u;
    phase_ = pdet::PH_FCORR;
}

inline void PitchDetector::advance(uint32_t budget)
{
    uint32_t work = 0u;
    for (;;) {
        if (phase_ == pdet::PH_IDLE) { break; }
        // Stop BEFORE doing more work: a lag finalisation costs 4 on top of the MACs, so
        // `work` can sit exactly at `budget` with a lag finished. Without this guard the
        // next `budget - work` underflows to 0xFFFFFFxx and the rest of the analysis runs
        // in one block (measured: 122912 MACs against a budget of 100 at frames = 1).
        if (work >= budget) { break; }
        const uint32_t left = budget - work;

        if (phase_ == pdet::PH_LAG) {
            if (j_ < (uint32_t)pdet::kWin) {
                if (left == 0u) { break; }
                uint32_t chunk = (uint32_t)pdet::kWin - j_;
                if (chunk > left) { chunk = left; }
                float r = r_;
                const uint32_t j0 = j_;
                const uint32_t lg = lag_;
                for (uint32_t t = 0u; t < chunk; ++t) { r += snap[j0 + t] * snap[lg + j0 + t]; }
                r_ = r; j_ = j0 + chunk; work += chunk;
                continue;
            }
            const float d = snap_e0_ + e_shift_ - 2.0f * r_;
            const float dp = d > 0.0f ? d : 0.0f;
            cm_sum_ += dp;
            ++cm_n_;
            const float cm = cm_sum_ / (float)cm_n_;
            float v = cm > 1.0e-12f ? dp / cm : 1.0f;
            if (!(v == v)) { v = 1.0f; }
            cmndf[lag_] = pdet::clampf(v, 0.0f, 1.0f);
            const uint32_t iv = lag_ + (uint32_t)pdet::kWin;
            if (iv < (uint32_t)pdet::kSnap) {
                const float ov = snap[lag_];
                const float nv = snap[iv];
                e_shift_ += nv * nv - ov * ov;
                if (e_shift_ < 0.0f) { e_shift_ = 0.0f; }
            }
            work += 4u;
            j_ = 0u; r_ = 0.0f;
            ++lag_;
            if (lag_ > (uint32_t)pdet::kMaxLag) { pick(); work += 300u; }
            continue;
        }

        if (phase_ == pdet::PH_GUARD) {
            while (g_done_ == 0u && work < budget) {
                if (g_j_ < 512u) {
                    const uint32_t jj = g_j_;
                    const float av = ring48[(snap_pos_ - jj) & (uint32_t)pdet::kMask48];
                    const float bv = ring48[(snap_pos_ - jj - g_cand_) & (uint32_t)pdet::kMask48];
                    const float dif = av - bv;
                    g_d_ += dif * dif;
                    g_e_ += av * av;
                    ++g_j_;
                    ++work;
                    continue;
                }
                if (g_d_ < 0.4f * g_e_) {
                    base48_ = g_cand_;
                    g_done_ = 1u;
                    break;
                }
                ++g_k_;
                g_j_ = 0u;
                g_d_ = 0.0f;
                g_e_ = 0.0f;
                g_cand_ = (g_k_ <= 4u) ? (g_base_ / g_k_) : 0u;
                if (g_cand_ < 16u) { g_done_ = 1u; break; }
            }
            if (g_done_ == 0u) { break; }
            setup_fine();
            continue;
        }

        if (phase_ == pdet::PH_FCORR) {
            while (fw_j_ < fw_w_) {
                if (work + 12u > budget) { break; }
                const uint32_t jj = fw_j_;
                const float ref = ring48[(snap_pos_ - jj) & (uint32_t)pdet::kMask48]
                                  * hann[(jj * fw_step_) >> 16];
                uint32_t idx = (snap_pos_ - jj - (fw_base_ - (uint32_t)pdet::kFineHalf))
                               & (uint32_t)pdet::kMask48;
                for (uint32_t t = 0u; t < (uint32_t)pdet::kFineCount; ++t) {
                    facc[t] += ref * ring48[idx];
                    idx = (idx - 1u) & (uint32_t)pdet::kMask48;
                }
                ++fw_j_;
                work += 12u;
            }
            if (fw_j_ < fw_w_) { break; }
            phase_ = pdet::PH_ROUND;
            continue;
        }

        if (phase_ == pdet::PH_ROUND) { finish(); work += 32u; continue; }
    }
    last_work = work;
}

inline void PitchDetector::finish()
{
    uint32_t best = 0u;
    float bestv = -1.0e30f;
    for (uint32_t k = 0u; k < (uint32_t)pdet::kFineCount; ++k) {
        if (facc[k] > bestv) { bestv = facc[k]; best = k; }
    }

    float e_off = (float)best;
    const bool boundary = (best == 0u) || (best + 1u >= (uint32_t)pdet::kFineCount);
    if (!boundary) {
        const float a = facc[best - 1u];
        const float b = facc[best];
        const float c = facc[best + 1u];
        const float den = a - 2.0f * b + c;
        if (den < -1.0e-12f) {
            e_off = (float)best + pdet::clampf(0.5f * (a - c) / den, -0.5f, 0.5f);
        }
    }

    float tau48;
    if (boundary) {
        ++fine_boundary_fallbacks;
        tau48 = (float)base48_;
    } else {
        tau48 = (float)base48_ + (e_off - (float)pdet::kFineHalf);
    }

    const float tau6 = tau48 * 0.125f;
    float freq = tau6 > 0.5f ? (fs_ * 0.125f) / tau6 : 0.0f;
    if (!(freq == freq) || freq < 20.0f || freq > 2000.0f) {
        bad_frame();
        phase_ = pdet::PH_IDLE;
        return;
    }
    if (freq > 1600.0f) { freq = 1600.0f; }

    ++analyses;
    publish(freq, reading_.clarity, reading_.level_db);
    phase_ = pdet::PH_IDLE;
}

inline void PitchDetector::publish(float freq, float clarity, float level_db)
{
    const float m = 69.0f + 12.0f * resona_log2f(freq / a4_) - drop_;

    if (hist_n_ < 3u) { hist[hist_n_] = m; ++hist_n_; }
    else { hist[0] = hist[1]; hist[1] = hist[2]; hist[2] = m; }

    float mv = m;
    if (hist_n_ == 2u) { mv = 0.5f * (hist[0] + hist[1]); }
    else if (hist_n_ >= 3u) {
        const float a = hist[0], b = hist[1], c = hist[2];
        mv = a > b ? (b > c ? b : (a > c ? c : a)) : (a > c ? a : (b > c ? c : b));
    }

    const float r = mv >= 0.0f ? mv + 0.5f : mv - 0.5f;
    const int32_t ni = (int32_t)r;
    float cents = 100.0f * (mv - (float)ni);
    cents = pdet::clampf(cents, -50.0f, 50.0f);

    if (reading_.valid == 0u || ni != reading_.midi) { reading_.cents_smooth = cents; }
    cents_target_ = cents;

    reading_.midi = ni;
    reading_.freq_hz = freq;
    reading_.cents = cents;
    reading_.clarity = clarity;
    reading_.level_db = level_db;
    reading_.valid = 1u;
    reading_.holding = 0u;

    if (resona_fabsf(cents) <= pdet::kLockCents) { ++lock_n_; } else { lock_n_ = 0u; }
    reading_.in_tune = lock_n_ >= 3u ? 1u : 0u;
    hold_n_ = (uint32_t)(pdet::kHoldSec * fs_);
}

inline void PitchDetector::bad_frame()
{
    hist_n_ = 0u;
    lock_n_ = 0u;
    reading_.in_tune = 0u;
    if (hold_n_ > 0u) { reading_.holding = 1u; }
    else { reading_.valid = 0u; reading_.holding = 0u; }
}

inline void PitchDetector::push(const float *in, uint32_t frames)
{
    ++push_calls;

    if (phase_ != pdet::PH_IDLE && snap_age_ > (uint32_t)pdet::kMaxAge) {
        ++stale_aborts;
        bad_frame();
        phase_ = pdet::PH_IDLE;
    }

    for (uint32_t i = 0u; i < frames; ++i) {
        const float x = pdet::finite(in[i]);

        const float ya = bq_a1.run(bq_a2.run(x));
        ring48[ring48_pos_] = ya;
        ring48_pos_ = (ring48_pos_ + 1u) & (uint32_t)pdet::kMask48;

        if (++div4_ >= 4u) {
            div4_ = 0u;
            const float yb = bq_b1.run(bq_b2.run(ya));
            if (++div2_ >= 2u) {
                div2_ = 0u;
                const float yc = bq_n100.run(bq_n50.run(bq_hp6.run(yb)));
                ring6[ring6_pos_] = yc;
                ++ring6_pos_;
                if (ring6_pos_ >= (uint32_t)pdet::kRing6) { ring6_pos_ = 0u; }
                if (dec_valid_ < (uint32_t)pdet::kSnap) { ++dec_valid_; }
                if (++hop_count_ >= (uint32_t)pdet::kHop) { hop_count_ = 0u; hop(); }
            }
        }

        if (snap_age_ < 0x7FFFFFFFu) { ++snap_age_; }

        if (hold_n_ > 0u) { --hold_n_; }
        else if (reading_.valid != 0u) { reading_.valid = 0u; reading_.holding = 0u; }

        if (reading_.valid != 0u) {
            reading_.cents_smooth += (cents_target_ - reading_.cents_smooth) * ease_;
            reading_.cents_smooth = pdet::flush(reading_.cents_smooth);
            reading_.cents_smooth = pdet::clampf(reading_.cents_smooth, -50.0f, 50.0f);
        }
    }

    advance(frames * (uint32_t)pdet::kWorkPerSample);
}

}  // namespace toire

#endif /* TOIRE_PITCH_H */
