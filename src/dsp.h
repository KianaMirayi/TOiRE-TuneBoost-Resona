// dsp.h: TOiRE-TuneBoost DSP state, atomic UI telemetry snapshot, and entry points.
#ifndef DSP_H
#define DSP_H

#include <stdint.h>

#include "params.h"
#include "pitch.h"
#include "boost.h"

struct UiTelemetry {
    uint8_t valid;
    uint8_t in_tune;
    uint8_t holding;
    uint8_t limiting;
    int32_t midi;
    float freq_hz;
    float cents;
    float cents_smooth;
    float clarity;
    float tuner_level_db;
    float in_env;
    float out_env;
};

struct Dsp {
    toire::PitchDetector pitch;
    toire::BoostEngine boost;

    float sample_rate;

    // Host parameter states
    uint32_t mute;       // 0 = OFF, 1 = ON (global 10 ms mute)
    uint32_t bypass;     // 0 = OFF (Boost active), 1 = ON (dry passthrough)

    // Local UI-only states synced atomically from screen thread -> audio thread
    uint32_t page;             // 0 = TUNER (pitch active), 1 = BOOST (pitch bypassed)
    uint32_t page_req;         // atomic request from UI
    int32_t drop_cur;          // -4..0 semitones
    int32_t drop_req;          // atomic request from UI
    int32_t tone_cur;          // -100..+100 % (integer stepped by 5)
    int32_t tone_req;          // atomic request from UI

    // Unified 2-DOF output state machine (480-sample / 10ms linear ramp)
    float mix;
    float target_mix;
    float gate;
    float target_gate;
    float ramp_step;

    // Per-sample Boost meter ballistics (block-size independent)
    float in_env;
    float out_env;
    float env_atk_coeff;
    float env_rel_coeff;
    uint32_t limit_hold_samples;
    uint32_t limit_hold_max;

    // Lock-free Ping-Pong telemetry snapshot for ui_draw()
    UiTelemetry display_slot[2];
    uint32_t display_active;
};

void dsp_init(Dsp &d, float sample_rate);
void dsp_reset(Dsp &d);
void dsp_param(Dsp &d, uint32_t index, float value);
void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames);

// Thread-safe atomic setters for UI-only controls (called from on_event).
static inline void dsp_post_page(Dsp &d, uint32_t page)
{
    __atomic_store_n(&d.page_req, page ? 1u : 0u, __ATOMIC_RELEASE);
}

static inline void dsp_post_drop(Dsp &d, int32_t drop_semi)
{
    if (drop_semi < -4) drop_semi = -4;
    if (drop_semi > 0) drop_semi = 0;
    __atomic_store_n(&d.drop_req, drop_semi, __ATOMIC_RELEASE);
}

static inline void dsp_post_tone(Dsp &d, int32_t tone_pct)
{
    if (tone_pct < -100) tone_pct = -100;
    if (tone_pct > 100) tone_pct = 100;
    __atomic_store_n(&d.tone_req, tone_pct, __ATOMIC_RELEASE);
}

// Read-only lock-free telemetry snapshot for ui_draw().
static inline UiTelemetry dsp_read_telemetry(const Dsp &d)
{
    const uint32_t idx = __atomic_load_n(&d.display_active, __ATOMIC_ACQUIRE) & 1u;
    return d.display_slot[idx];
}

#endif
