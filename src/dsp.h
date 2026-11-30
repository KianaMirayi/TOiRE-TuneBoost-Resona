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

    // Discrete control states
    uint32_t mode;       // 0 = TUNER, 1 = BOOST
    uint32_t tune_out;   // 0 = THRU, 1 = MUTE
    uint32_t bypass;     // 0 = ACTIVE, 1 = BYPASS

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

// Read-only lock-free telemetry snapshot for ui_draw().
static inline UiTelemetry dsp_read_telemetry(const Dsp &d)
{
    const uint32_t idx = __atomic_load_n(&d.display_active, __ATOMIC_ACQUIRE) & 1u;
    return d.display_slot[idx];
}

#endif
