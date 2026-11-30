// boost.h: the TOiRE-TuneBoost boost stage (header-only, freestanding).
//
// Signal order is the musical decision: VOICE colour at a fixed operating point, then
// BOOST, then TONE, then the safety limiter. Colour before gain is what makes +18 dB
// read as "louder warm" instead of "fuzz": the saturation never sees the boosted level.
//
// Only <stdint.h> and <resona/math.h>. No libm in the sample loop; the one division is
// the limiter's, and it is skipped entirely below the knee.
#ifndef TOIRE_BOOST_H
#define TOIRE_BOOST_H

#include <stdint.h>

#include <resona/math.h>

namespace toire {

enum BoostVoice : uint32_t { VOICE_CLEAN = 0u, VOICE_WARM = 1u, VOICE_MID = 2u };

namespace bdet {

inline float flush(float x) { return resona_fabsf(x) < 1.0e-20f ? 0.0f : x; }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
// Bit-level: x == x is true for +-Inf, which would poison a filter on the first Inf-Inf.
inline float finite(float x)
{
    union { float f; uint32_t u; } v;
    v.f = x;
    return ((v.u & 0x7F800000u) != 0x7F800000u) ? x : 0.0f;
}

struct OnePole {
    float a, b, x1, y1;
    uint32_t hp;

    void set(float fc, float fs, uint32_t high)
    {
        const float w = RESONA_PI * fc / fs;
        const float g = resona_sinf(w) / resona_cosf(w);
        a = (1.0f - g) / (1.0f + g);
        b = high ? 1.0f / (1.0f + g) : g / (1.0f + g);
        hp = high;
    }

    void clear() { x1 = 0.0f; y1 = 0.0f; }

    float run(float x)
    {
        const float y = b * (hp ? x - x1 : x + x1) + a * y1;
        x1 = x;
        y1 = flush(y);
        return y;
    }
};

struct Biquad {
    float b0, b1, b2, a1, a2, z1, z2;

    void set_peak(float fc, float fs, float q, float db)
    {
        const float w0 = 2.0f * RESONA_PI * fc / fs;
        const float cw = resona_cosf(w0);
        const float sw = resona_sinf(w0);
        const float amp = resona_exp2f(db * 0.083048202f);
        const float alpha = sw / (2.0f * q);
        const float inv = 1.0f / (1.0f + alpha / amp);
        b0 = (1.0f + alpha * amp) * inv;
        b1 = -2.0f * cw * inv;
        b2 = (1.0f - alpha * amp) * inv;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha / amp) * inv;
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

constexpr float kKnee     = 0.85f;
constexpr float kSpan     = 0.15f;
constexpr float kEven     = 0.8f;   // ~3.5% 2nd harmonic at -20 dBFS, less when softer
constexpr float kOdd      = 2.5f;
constexpr float kFadeSec  = 0.010f;
constexpr float kGainSec  = 0.005f;

}  // namespace bdet

struct BoostEngine {
    void init(float sample_rate);
    void reset();
    void set_boost_db(float db);
    void set_tone(float pct);
    void set_voice(uint32_t voice);
    float process_sample(float x);
    bool last_limiting() const { return limiting_ != 0u; }

    float debug_gain() const { return gain_; }
    float debug_w1() const { return w1_; }
    float debug_w2() const { return w2_; }

    float fs_;
    bdet::OnePole hpf_warm, hpf_mid, dc_warm, dc_mid, tone_lp;
    bdet::Biquad peak_mid;
    float gain_, gain_t_, gain_coef_;
    float w1_, w2_, tw1_, tw2_, wstep_;
    float tone_cl_, tone_ch_;
    uint32_t limiting_;
    uint32_t voice_;
};

inline void BoostEngine::init(float sample_rate)
{
    fs_ = sample_rate > 1000.0f ? sample_rate : 48000.0f;

    hpf_warm.set(40.0f, fs_, 1u);
    hpf_mid.set(110.0f, fs_, 1u);
    dc_warm.set(8.0f, fs_, 1u);
    dc_mid.set(8.0f, fs_, 1u);
    tone_lp.set(800.0f, fs_, 0u);
    peak_mid.set_peak(700.0f, fs_, 1.2f, 2.5f);

    gain_coef_ = 1.0f - resona_expf(-1.0f / (bdet::kGainSec * fs_));
    if (!(gain_coef_ > 0.0f)) { gain_coef_ = 0.01f; }
    if (gain_coef_ > 1.0f) { gain_coef_ = 1.0f; }

    wstep_ = 1.0f / (bdet::kFadeSec * fs_);
    if (!(wstep_ > 0.0f)) { wstep_ = 0.001f; }

    gain_ = 1.0f;
    gain_t_ = 1.0f;
    tone_cl_ = 0.0f;
    tone_ch_ = 0.0f;
    w1_ = 0.0f;
    w2_ = 0.0f;
    tw1_ = 0.0f;
    tw2_ = 0.0f;
    limiting_ = 0u;
    voice_ = VOICE_CLEAN;

    reset();
}

inline void BoostEngine::reset()
{
    hpf_warm.clear();
    hpf_mid.clear();
    dc_warm.clear();
    dc_mid.clear();
    tone_lp.clear();
    peak_mid.clear();
    gain_ = gain_t_;
    w1_ = tw1_;
    w2_ = tw2_;
    limiting_ = 0u;
}

inline void BoostEngine::set_boost_db(float db)
{
    gain_t_ = resona_db_to_lin(bdet::clampf(db, -12.0f, 24.0f));
}

inline void BoostEngine::set_tone(float pct)
{
    // Clockwise is brighter: low shelf down, high shelf up, +/-8 dB at the ends.
    const float tilt = -bdet::clampf(pct, -100.0f, 100.0f) * 0.01f * 8.0f;
    const float gl = resona_db_to_lin(tilt);
    const float gh = resona_db_to_lin(-tilt);
    tone_cl_ = gl - 1.0f;
    tone_ch_ = gh - 1.0f;
}

inline void BoostEngine::set_voice(uint32_t voice)
{
    voice_ = voice > 2u ? 2u : voice;
    tw1_ = voice_ == VOICE_WARM ? 1.0f : 0.0f;
    tw2_ = voice_ == VOICE_MID ? 1.0f : 0.0f;
}

inline float BoostEngine::process_sample(float x)
{
    x = bdet::finite(x);

    // The three voice paths stay warm, so a voice change never wakes a cold filter.
    // Only the harmonic term is clamped: it is a polynomial in the sample, and an
    // absurd input would make h^3 overflow to Inf before the limiter ever saw it.
    // +-2 is far above anything the HPF produces from a [-1, 1] input, so the measured
    // harmonic table is unchanged.
    const float h1 = hpf_warm.run(x);
    const float q1 = bdet::clampf(h1, -2.0f, 2.0f);
    float s1 = h1 + bdet::kEven * q1 * q1;
    s1 = dc_warm.run(s1);

    const float h2 = hpf_mid.run(x);
    const float q2 = bdet::clampf(h2, -2.0f, 2.0f);
    float s2 = h2 + bdet::kOdd * q2 * q2 * q2;
    s2 = peak_mid.run(s2);
    s2 = dc_mid.run(s2);

    if (w1_ < tw1_) { w1_ += wstep_; if (w1_ > tw1_) { w1_ = tw1_; } }
    else if (w1_ > tw1_) { w1_ -= wstep_; if (w1_ < tw1_) { w1_ = tw1_; } }
    if (w2_ < tw2_) { w2_ += wstep_; if (w2_ > tw2_) { w2_ = tw2_; } }
    else if (w2_ > tw2_) { w2_ -= wstep_; if (w2_ < tw2_) { w2_ = tw2_; } }

    float y = (1.0f - w1_ - w2_) * x;
    if (w1_ > 0.0f) { y += w1_ * s1; }
    if (w2_ > 0.0f) { y += w2_ * s2; }

    gain_ += (gain_t_ - gain_) * gain_coef_;
    // The ramp stalls at ~1e-5 above unity: the per-sample step becomes smaller than the
    // float ULP at 1.0, so an absolute 1e-6 threshold is never reached and the boost is
    // never bit-exact again after any level change (measured: 1.0000143 after 4000
    // samples). Snap a little wider than the stall, still ~-74 dB.
    const float snap = 1.0e-4f + 1.0e-4f * gain_t_;
    if (resona_fabsf(gain_t_ - gain_) < snap) { gain_ = gain_t_; }
    y *= gain_;

    const float low = tone_lp.run(y);
    const float high = y - low;
    y = y + tone_cl_ * low + tone_ch_ * high;

    const float a = resona_fabsf(y);
    if (a > bdet::kKnee) {
        limiting_ = 1u;
        const float t = (a - bdet::kKnee) * (1.0f / bdet::kSpan);
        const float m = bdet::kKnee + bdet::kSpan * (t / (1.0f + t));
        y = y < 0.0f ? -m : m;
    } else {
        limiting_ = 0u;
    }

    return bdet::finite(y);
}

}  // namespace toire

#endif /* TOIRE_BOOST_H */
