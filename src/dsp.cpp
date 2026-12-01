// dsp.cpp: TOiRE-TuneBoost audio integration.
//
// Signal flow:
//   - All 5 host parameters (MUTE, A4, BOOST, VOICE, BYPASS) take immediate effect
//     whether operated from the Factory Preset Screen or the custom dual-page UI.
//   - Page 1 (page == 0, TUNER): pitch detector runs on untouched dry input (pre-Boost,
//     pre-Mute). Default BOOST = 0.0 dB / VOICE = 1 (CLEAN) / TONE = 0% is bit-identical
//     dry passthrough out of the box.
//   - Page 2 (page == 1, BOOST): pitch detector is completely gated off (0% tuner CPU);
//     returning BOOST -> TUNER performs O(1) pitch invalidation.
//   - Unified 2-DOF output mixer (480-sample / 10 ms linear ramp with endpoint snap):
//       target_mix  = (bypass == 0) ? 1.0 : 0.0
//       target_gate = (mute == 1)   ? 0.0 : 1.0
//       out[i]      = gate * (dry + mix * (proc - dry))
#include "dsp.h"

#include <resona/math.h>

namespace {

static inline bool is_finite_f(float x)
{
    union {
        float f;
        uint32_t u;
    } v;
    v.f = x;
    return (v.u & 0x7F800000u) != 0x7F800000u;
}

static inline float sanitize_audio(float x)
{
    if (!is_finite_f(x)) {
        return 0.0f;
    }
    if (x > -1.0e-20f && x < 1.0e-20f) {
        return 0.0f;
    }
    return x;
}

static inline float step_linear_snap(float cur, float target, float step)
{
    if (cur < target) {
        cur += step;
        return cur >= target ? target : cur;
    }
    if (cur > target) {
        cur -= step;
        return cur <= target ? target : cur;
    }
    return target;
}

static inline void update_output_targets(Dsp &d)
{
    d.target_mix = (d.bypass == 0u) ? 1.0f : 0.0f;
    d.target_gate = (d.mute == 1u) ? 0.0f : 1.0f;
}

static inline void clear_telemetry_slots(Dsp &d)
{
    const UiTelemetry zero = {};
    d.display_slot[0] = zero;
    d.display_slot[1] = zero;
    __atomic_store_n(&d.display_active, 0u, __ATOMIC_RELEASE);
}

static inline void clear_tuner_display_only(Dsp &d)
{
    const uint32_t cur = __atomic_load_n(&d.display_active, __ATOMIC_ACQUIRE) & 1u;
    const uint32_t next = cur ^ 1u;
    UiTelemetry t = d.display_slot[cur];
    t.valid = 0u;
    t.in_tune = 0u;
    t.holding = 0u;
    t.midi = 0;
    t.freq_hz = 0.0f;
    t.cents = 0.0f;
    t.cents_smooth = 0.0f;
    t.clarity = 0.0f;
    t.tuner_level_db = -120.0f;
    d.display_slot[next] = t;
    __atomic_store_n(&d.display_active, next, __ATOMIC_RELEASE);
}

static inline void apply_ui_requests(Dsp &d)
{
    const uint32_t req_page = __atomic_load_n(&d.page_req, __ATOMIC_ACQUIRE) ? 1u : 0u;
    if (req_page != d.page) {
        d.page = req_page;
        if (d.page == 0u) {
            d.pitch.invalidate();
            clear_tuner_display_only(d);
        }
    }

    const int32_t req_drop = __atomic_load_n(&d.drop_req, __ATOMIC_ACQUIRE);
    if (req_drop != d.drop_cur) {
        d.drop_cur = req_drop;
        d.pitch.set_drop(d.drop_cur);
    }

    const int32_t req_tone = __atomic_load_n(&d.tone_req, __ATOMIC_ACQUIRE);
    if (req_tone != d.tone_cur) {
        d.tone_cur = req_tone;
        d.boost.set_tone((float)d.tone_cur);
    }
}

static inline void publish_telemetry(Dsp &d)
{
    const uint32_t cur = __atomic_load_n(&d.display_active, __ATOMIC_RELAXED) & 1u;
    const uint32_t next = cur ^ 1u;

    UiTelemetry t = {};
    if (d.page == 0u) {
        toire::PitchReading r = {};
        d.pitch.take(r);
        t.valid = r.valid;
        t.in_tune = r.in_tune;
        t.holding = r.holding;
        t.midi = r.midi;
        t.freq_hz = is_finite_f(r.freq_hz) ? r.freq_hz : 0.0f;
        t.cents = is_finite_f(r.cents) ? r.cents : 0.0f;
        t.cents_smooth = is_finite_f(r.cents_smooth) ? r.cents_smooth : 0.0f;
        t.clarity = is_finite_f(r.clarity) ? r.clarity : 0.0f;
        t.tuner_level_db = is_finite_f(r.level_db) ? r.level_db : -120.0f;
    }

    t.limiting = d.limit_hold_samples > 0u ? 1u : 0u;
    t.in_env = d.in_env;
    t.out_env = d.out_env;

    d.display_slot[next] = t;
    __atomic_store_n(&d.display_active, next, __ATOMIC_RELEASE);
}

}  // namespace

void dsp_init(Dsp &d, float sample_rate)
{
    d.sample_rate = (sample_rate > 1000.0f) ? sample_rate : 48000.0f;

    d.pitch.init(d.sample_rate);
    d.boost.init(d.sample_rate);

    d.mute = 0u;
    d.bypass = 0u;

    d.page = 0u;
    __atomic_store_n(&d.page_req, 0u, __ATOMIC_RELEASE);
    d.drop_cur = 0;
    __atomic_store_n(&d.drop_req, 0, __ATOMIC_RELEASE);
    d.tone_cur = 0;
    __atomic_store_n(&d.tone_req, 0, __ATOMIC_RELEASE);

    // 10 ms linear ramp (480 samples at 48 kHz)
    const float ramp_samples = d.sample_rate * 0.010f;
    d.ramp_step = ramp_samples > 1.0f ? (1.0f / ramp_samples) : 1.0f;

    // Per-sample meter ballistics: 10 ms attack, 160 ms release
    d.env_atk_coeff = 1.0f - resona_expf(-1.0f / (d.sample_rate * 0.010f));
    d.env_rel_coeff = 1.0f - resona_expf(-1.0f / (d.sample_rate * 0.160f));
    d.limit_hold_max = (uint32_t)(d.sample_rate * 0.180f);

    update_output_targets(d);
    d.mix = d.target_mix;
    d.gate = d.target_gate;
    d.in_env = 0.0f;
    d.out_env = 0.0f;
    d.limit_hold_samples = 0u;
    clear_telemetry_slots(d);
}

void dsp_reset(Dsp &d)
{
    apply_ui_requests(d);
    d.pitch.reset();
    d.boost.reset();

    // Snap mix/gate to current parameter targets so reset() is strictly deterministic.
    update_output_targets(d);
    d.mix = d.target_mix;
    d.gate = d.target_gate;

    d.in_env = 0.0f;
    d.out_env = 0.0f;
    d.limit_hold_samples = 0u;
    clear_telemetry_slots(d);
}

void dsp_param(Dsp &d, uint32_t index, float value)
{
    switch (index) {
    case P_MUTE:
        d.mute = (value >= 0.5f) ? 1u : 0u;
        update_output_targets(d);
        break;
    case P_A4:
        d.pitch.set_a4(value);
        break;
    case P_BOOST:
        d.boost.set_boost_db(value);
        break;
    case P_VOICE: {
        uint32_t v = toire::VOICE_CLEAN;
        if (value >= 2.5f) {
            v = toire::VOICE_MID;
        } else if (value >= 1.5f) {
            v = toire::VOICE_WARM;
        } else {
            v = toire::VOICE_CLEAN;
        }
        d.boost.set_voice(v);
        break;
    }
    case P_BYPASS:
        d.bypass = (value >= 0.5f) ? 1u : 0u;
        update_output_targets(d);
        break;
    default:
        break;
    }
}

void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames)
{
    apply_ui_requests(d);

    // CRITICAL: Run pitch detector BEFORE writing `out` (host may pass `in == out`).
    // On BOOST page (page == 1), pitch detector is completely gated off (0% tuner CPU).
    if (d.page == 0u && frames > 0u) {
        d.pitch.push(in, frames);
    }

    float mix = d.mix;
    float gate = d.gate;
    const float t_mix = d.target_mix;
    const float t_gate = d.target_gate;
    const float step = d.ramp_step;

    float in_env = d.in_env;
    float out_env = d.out_env;
    const float atk = d.env_atk_coeff;
    const float rel = d.env_rel_coeff;
    uint32_t lim_hold = d.limit_hold_samples;
    const uint32_t lim_hold_max = d.limit_hold_max;

    for (uint32_t i = 0u; i < frames; ++i) {
        const float dry = in[i];

        mix = step_linear_snap(mix, t_mix, step);
        gate = step_linear_snap(gate, t_gate, step);

        // Always-hot Boost engine for zero filter transients on bypass/voice changes.
        const float proc = sanitize_audio(d.boost.process_sample(dry));

        // Exact bit-identical passthrough at ramp endpoints.
        float mixed;
        if (mix == 0.0f) {
            mixed = dry;
        } else if (mix == 1.0f) {
            mixed = proc;
        } else {
            mixed = dry + mix * (proc - dry);
        }

        float y;
        if (gate == 1.0f) {
            y = mixed;
        } else if (gate == 0.0f) {
            y = 0.0f;
        } else {
            y = gate * mixed;
        }
        // Final finite-only guard: never emit NaN/Inf while keeping finite dry bit-exact.
        if (!is_finite_f(y)) {
            y = 0.0f;
        }
        out[i] = y;

        // Per-sample meter ballistics (block-size independent)
        const float abs_in = resona_fabsf(dry);
        const float abs_out = resona_fabsf(y);
        in_env += (abs_in > in_env ? atk : rel) * (abs_in - in_env);
        out_env += (abs_out > out_env ? atk : rel) * (abs_out - out_env);

        if (d.bypass == 0u && d.mute == 0u && d.boost.last_limiting()) {
            lim_hold = lim_hold_max;
        } else if (lim_hold > 0u) {
            --lim_hold;
        }
    }

    if (in_env < 1.0e-12f) in_env = 0.0f;
    if (out_env < 1.0e-12f) out_env = 0.0f;

    d.mix = mix;
    d.gate = gate;
    d.in_env = in_env;
    d.out_env = out_env;
    d.limit_hold_samples = lim_hold;

    publish_telemetry(d);
}
