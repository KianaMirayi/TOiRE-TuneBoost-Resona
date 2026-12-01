// ui.h: TOiRE-TuneBoost dual-page 320x172 RGB565 screen and encoder controller.
#ifndef UI_H
#define UI_H

#include <stdint.h>

#include <resona/module.h>
#include <resona/ui.h>
#include <resona/widgets.h>

#include "dsp.h"
#include "params.h"

struct Screen {
    float values[P_COUNT];

    // Local UI-only states (not exposed on the Factory Preset Screen)
    uint32_t page;          // 0 = TUNER (default), 1 = BOOST
    uint32_t page_atomic;   // atomic mirror for audio-thread screen_tick()
    int32_t drop_semi;      // -4..0 semitones (default 0)
    int32_t tone_pct;       // -100..+100 % in 5% steps (default 0)

    // Per-page focused slot index:
    //   Page 0 (TUNER): 0=MUTE, 1=A4, 2=DROP
    //   Page 1 (BOOST): 0=BOOST, 1=TONE, 2=VOICE, 3=BYPASS
    uint32_t tuner_sel;
    uint32_t boost_sel;

    // 5-second auto-focus-return on TUNER page (sample-clock accurate)
    uint32_t tuner_idle_samples;
    uint32_t tuner_idle_limit;
};

void screen_init(Screen &s, float sample_rate);
void screen_reset(Screen &s);
void screen_set(Screen &s, uint32_t index, float value);
void screen_tick(Screen &s, uint32_t frames);
void screen_draw(const Screen &s, const Dsp &dsp, const resona_ui *ui);
int screen_event(Screen &s, Dsp &dsp, const resona_event &e);
float screen_value(const Screen &s, uint32_t index);

#endif
