// params.h: host-exposed parameters for TOiRE-TuneBoost (5 clean parameters).
//
// Ordered specifically for the Resona Box Factory Preset Screen (exact 2 full pages):
//   Page 1: [EFFECT]  |  0: BOOST (-12..+24 dB, def 0.0)  |  1: MUTE (OFF / ON)
//   Page 2: 2: VOICE (1..3)  |  3: BYPASS (OFF / ON)  |  4: A4 (430..450 Hz)
//
// UI-only controls (page view TUNER/BOOST, DROP semitone offset, TONE tilt EQ)
// live inside the custom dual-page screen so they never clutter the Factory Screen.
#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>

#include <resona/module.h>

// Parameter indices in kParams / kParamExt order. Keep P_COUNT last.
enum Param : uint32_t {
    P_BOOST = 0u,     // Boost gain: -12..+24 dB (step 0.5, default 0.0)
    P_MUTE,           // Global mute: 0=OFF, 1=ON (default 0)
    P_VOICE,          // Boost voice: 1=CLEAN, 2=WARM, 3=MID (default 1)
    P_BYPASS,         // Boost bypass: 0=OFF (active), 1=ON (dry passthrough)
    P_A4,             // Tuner A4 reference: 430..450 Hz (step 1, default 440)
    P_COUNT,
};

static const char *const kVoiceChoices[3] = {
    "CLEAN",
    "WARM",
    "MID",
};

// name (<=8 chars for Factory Screen), min, max, default, unit
const resona_param kParams[P_COUNT] = {
    {"BOOST",  -12.0f, 24.0f,  0.0f, "dB"},
    {"MUTE",   0.0f,   1.0f,   0.0f, ""},
    {"VOICE",  1.0f,   3.0f,   1.0f, ""},
    {"BYPASS", 0.0f,   1.0f,   0.0f, ""},
    {"A4",     430.0f, 450.0f, 440.0f, "Hz"},
};

const resona_param_ext kParamExt[P_COUNT] = {
    {RESONA_PARAM_STEPPED, 0.5f, 0u, nullptr},
    {RESONA_PARAM_TOGGLE,  1.0f, 0u, nullptr},
    {RESONA_PARAM_CHOICE,  1.0f, 3u, kVoiceChoices},
    {RESONA_PARAM_TOGGLE,  1.0f, 0u, nullptr},
    {RESONA_PARAM_STEPPED, 1.0f, 0u, nullptr},
};

#endif
