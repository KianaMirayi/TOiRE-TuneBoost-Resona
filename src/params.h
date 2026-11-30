// params.h: parameters and metadata for TOiRE-TuneBoost.
#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>

#include <resona/module.h>

// Parameter indices in kParams / kParamExt order. Keep P_COUNT last.
enum Param : uint32_t {
    P_MODE = 0u,      // Global page/mode: 0=TUNER (default), 1=BOOST
    P_TUNE_OUT,       // Page 1 (TUNER): 0=THRU (default), 1=MUTE
    P_A4,             // Page 1 (TUNER): 430..450 Hz (default 440)
    P_DROP,           // Page 1 (TUNER): -4..0 semitones (default 0)
    P_BOOST,          // Page 2 (BOOST): -12..+24 dB (default +6.0)
    P_TONE,           // Page 2 (BOOST): -100..+100 % (default 0)
    P_VOICE,          // Page 2 (BOOST): 0=CLEAN, 1=WARM, 2=MID (default 0)
    P_BYPASS,         // Page 2 (BOOST): 0=ACTIVE, 1=BYPASS (default 0)
    P_COUNT,
};

static const char *const kModeChoices[2] = {
    "TUNER",
    "BOOST",
};

static const char *const kTuneOutChoices[2] = {
    "THRU",
    "MUTE",
};

static const char *const kDropChoices[5] = {
    "-4",
    "-3",
    "-2",
    "-1",
    "0",
};

static const char *const kVoiceChoices[3] = {
    "CLEAN",
    "WARM",
    "MID",
};

// name (<=12 chars), min, max, default, unit
const resona_param kParams[P_COUNT] = {
    {"MODE",     0.0f,    1.0f,   0.0f, ""},
    {"TUNE OUT", 0.0f,    1.0f,   0.0f, ""},
    {"A4",       430.0f,  450.0f, 440.0f, "Hz"},
    {"DROP",     -4.0f,   0.0f,   0.0f, "st"},
    {"BOOST",    -12.0f,  24.0f,  6.0f, "dB"},
    {"TONE",     -100.0f, 100.0f, 0.0f, "%"},
    {"VOICE",    0.0f,    2.0f,   0.0f, ""},
    {"BYPASS",   0.0f,    1.0f,   0.0f, ""},
};

const resona_param_ext kParamExt[P_COUNT] = {
    {RESONA_PARAM_CHOICE,  1.0f, 2u, kModeChoices},
    {RESONA_PARAM_CHOICE,  1.0f, 2u, kTuneOutChoices},
    {RESONA_PARAM_STEPPED, 1.0f, 0u, nullptr},
    {RESONA_PARAM_CHOICE,  1.0f, 5u, kDropChoices},
    {RESONA_PARAM_STEPPED, 0.5f, 0u, nullptr},
    {0u,                   0.0f, 0u, nullptr},
    {RESONA_PARAM_CHOICE,  1.0f, 3u, kVoiceChoices},
    {RESONA_PARAM_TOGGLE,  1.0f, 0u, nullptr},
};

#endif
