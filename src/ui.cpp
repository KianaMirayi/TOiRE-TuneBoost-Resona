// ui.cpp: TOiRE-TuneBoost dual-page 320x172 custom UI.
//
// Page 1 (TUNER, default):
//   - Top bar (y=0..16):   TOIRE TUNE | 1/2 | SEL:BOOST | THRU/MUTED pill
//   - Hero    (y=19..114): Large scale-8 note + sharp/octave + pure CENT readout
//                          + scale-2 status badge + 3-zone cent bar + dotline ticks
//   - Bottom  (y=120..168): 3 spacious 102px cells: MUTE | A4 HZ | DROP ST
//                           (5s idle auto-focus-return to MUTE)
//
// Page 2 (BOOST):
//   - Top bar (y=0..16):   TOIRE BOOST | 2/2 | SEL:TUNE | ACTIVE/BYP/MUTED pill
//   - Hero    (y=20..111): Large Boost dB readout + Voice badge + 800 Hz Tilt EQ
//                          spirit-level + live IN/OUT level meters + soft limiter
//   - Bottom  (y=116..168): 4 cells (76px each): BOOST | TONE (+H/L dB) | VOICE 1-3 | BYPASS
//
// Gestures:
//   SELECTOR  turn : move focus across current page cells
//   SELECTOR  click: switch page (TUNER <-> BOOST; BOOST page bypasses pitch detector)
//   CUSTOMIZE turn : edit selected control
//   CUSTOMIZE click: toggle/cycle discrete controls (MUTE, DROP, VOICE, BYPASS) only
//   CUSTOMIZE long : reset selected control to default
#include "ui.h"

#include <resona/math.h>

namespace {

// Palette (RGB565)
constexpr uint16_t kColBg       = RESONA_RGB(8, 10, 14);
constexpr uint16_t kColCard     = RESONA_RGB(16, 20, 26);
constexpr uint16_t kColCardSel  = RESONA_RGB(14, 30, 38);
constexpr uint16_t kColTrack    = RESONA_RGB(34, 38, 46);
constexpr uint16_t kColGrid     = RESONA_RGB(62, 66, 74);
constexpr uint16_t kColInk      = RESONA_RGB(236, 232, 220);
constexpr uint16_t kColMuted    = RESONA_RGB(122, 126, 134);
constexpr uint16_t kColDim      = RESONA_RGB(68, 72, 80);

constexpr uint16_t kColCyan     = RESONA_RGB(39, 206, 212);
constexpr uint16_t kColCyanBg   = RESONA_RGB(14, 48, 54);
constexpr uint16_t kColGreen    = RESONA_RGB(56, 216, 124);
constexpr uint16_t kColGreenBg  = RESONA_RGB(14, 54, 32);
constexpr uint16_t kColAmber    = RESONA_RGB(240, 186, 52);
constexpr uint16_t kColAmberBg  = RESONA_RGB(58, 44, 12);
constexpr uint16_t kColCoral    = RESONA_RGB(232, 68, 76);
constexpr uint16_t kColCoralBg  = RESONA_RGB(78, 20, 26);

static const char *const kNoteLetters[12] = {
    "C", "C", "D", "D", "E", "F", "F", "G", "G", "A", "A", "B"
};
static const uint8_t kNoteSharps[12] = {
    0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0
};

static inline float clampf_ui(float x, float lo, float hi)
{
    if (!(x == x)) return lo;
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline int32_t round_i32(float x)
{
    return (int32_t)(x >= 0.0f ? (x + 0.5f) : (x - 0.5f));
}

static inline uint32_t voice_index(float v)
{
    if (v >= 2.5f) return 2u;
    if (v >= 1.5f) return 1u;
    return 0u;
}

static inline uint16_t voice_color(uint32_t v)
{
    if (v == 1u) return kColAmber;
    if (v == 2u) return kColCoral;
    return kColCyan;
}

static inline uint16_t voice_bg(uint32_t v)
{
    if (v == 1u) return kColAmberBg;
    if (v == 2u) return kColCoralBg;
    return kColCyanBg;
}

static inline void fmt_signed(char *buf, int32_t cap, float v, int32_t decimals)
{
    if (cap < 3) return;
    int32_t pos = 0;
    if (v > 0.049f || (decimals == 0 && v >= 0.5f)) {
        buf[pos++] = '+';
    }
    resona_fmt_value(buf + pos, cap - pos, v, decimals);
}

static inline float env_to_meter_frac(float env)
{
    const float db = resona_lin_to_db(env);
    return clampf_ui((db + 48.0f) / 48.0f, 0.0f, 1.0f);
}

// Draw a bottom card with outward 1px selection frame when selected.
static void draw_card_box(const resona_ui *ui, int32_t x, int32_t y, int32_t w, int32_t h,
                          bool selected, const char *label, const char *val_str,
                          uint16_t val_col, float bar_frac, bool center_bar, uint16_t bar_col)
{
    using namespace resona::ui;

    ui->rect(ui->ctx, x, y, w, h, selected ? kColCardSel : kColCard);
    if (selected) {
        resona_ui_frame(ui, x - 1, y - 1, w + 2, h + 2, 1, kColCyan);
    }

    ui->text(ui->ctx, x + 5, y + 5, 1, selected ? kColCyan : kColMuted, label);
    detail::text_r(ui, x + w - 5, y + 17, 2, val_col, val_str);

    const int32_t bx = x + 5;
    const int32_t by = y + h - 9;
    const int32_t bw = w - 10;
    const int32_t bh = 4;
    ui->rect(ui->ctx, bx, by, bw, bh, kColTrack);

    if (center_bar) {
        const int32_t mid = bx + bw / 2;
        const float f = clampf_ui(bar_frac, -1.0f, 1.0f);
        const int32_t span = round_i32(f * (float)(bw / 2));
        if (span > 0) {
            ui->rect(ui->ctx, mid, by, span, bh, bar_col);
        } else if (span < 0) {
            ui->rect(ui->ctx, mid + span, by, -span, bh, bar_col);
        } else {
            ui->rect(ui->ctx, mid - 1, by, 2, bh, bar_col);
        }
    } else {
        const int32_t fill = round_i32(clampf_ui(bar_frac, 0.0f, 1.0f) * (float)bw);
        if (fill > 0) {
            ui->rect(ui->ctx, bx, by, fill, bh, bar_col);
        }
    }
}

static void draw_tuner_page(const Screen &s, const UiTelemetry &t, const resona_ui *ui)
{
    using namespace resona::ui;

    const bool muted = s.values[P_MUTE] >= 0.5f;
    const bool valid = t.valid != 0u;
    const bool in_tune = valid && (t.in_tune != 0u);
    const float cents_disp = clampf_ui(t.cents_smooth, -50.0f, 50.0f);
    const float abs_c = resona_fabsf(cents_disp);

    uint16_t tune_col = kColDim;
    if (valid) {
        if (in_tune || abs_c <= 2.5f) {
            tune_col = kColGreen;
        } else if (abs_c <= 10.0f) {
            tune_col = kColAmber;
        } else {
            tune_col = kColCoral;
        }
    }

    // 1. Top accent bar & header
    const uint16_t accent = muted ? kColCoral : (in_tune ? kColGreen : kColCyan);
    ui->rect(ui->ctx, 0, 0, (int32_t)ui->width, 2, accent);
    ui->text(ui->ctx, 8, 5, 1, kColInk, "TOIRE TUNE");
    ui->text(ui->ctx, 76, 5, 1, kColMuted, "1/2");
    detail::text_r(ui, 246, 5, 1, kColMuted, "SEL:BOOST");

    ui->rect(ui->ctx, 254, 3, 58, 11, muted ? kColCoralBg : kColCyanBg);
    detail::text_c(ui, 283, 5, 1, muted ? kColCoral : kColCyan, muted ? "MUTED" : "LIVE");
    detail::dotted_rule(ui, 16, kColGrid);

    // 2. Hero note & pure CENT readout (y=19..78)
    if (valid) {
        int32_t pc = t.midi % 12;
        if (pc < 0) pc += 12;
        int32_t oct = (t.midi - pc) / 12 - 1;
        if (oct < 0) oct = 0;
        if (oct > 9) oct = 9;

        const uint16_t note_col = in_tune ? kColGreen : kColInk;
        ui->text(ui->ctx, 22, 21, 8, note_col, kNoteLetters[pc]);
        if (kNoteSharps[pc]) {
            ui->text(ui->ctx, 68, 22, 3, note_col, "#");
        }
        char oct_buf[4] = {(char)('0' + oct), 0, 0, 0};
        ui->text(ui->ctx, 68, 54, 3, kColMuted, oct_buf);

        char cent_buf[12];
        fmt_signed(cent_buf, 12, cents_disp, abs_c < 9.95f ? 1 : 0);
        detail::text_r(ui, 282, 22, 4, tune_col, cent_buf);
        detail::text_r(ui, 310, 42, 1, kColMuted, "CENT");

        if (in_tune) {
            ui->rect(ui->ctx, 212, 56, 98, 20, kColGreenBg);
            detail::text_c(ui, 261, 59, 2, kColGreen, "IN TUNE");
        } else if (cents_disp < -2.5f) {
            detail::text_r(ui, 310, 58, 2, tune_col, "< FLAT");
        } else if (cents_disp > 2.5f) {
            detail::text_r(ui, 310, 58, 2, tune_col, "SHARP >");
        } else {
            detail::text_r(ui, 310, 58, 2, kColGreen, "CENTER");
        }
    } else {
        ui->text(ui->ctx, 22, 21, 8, kColDim, "-");
        detail::text_r(ui, 282, 22, 4, kColDim, "--.-");
        detail::text_r(ui, 310, 42, 1, kColDim, "CENT");
        detail::text_r(ui, 310, 62, 1, kColMuted,
                       muted ? "MUTED - PLAY NOTE" : "PLAY NOTE TO TUNE");
    }

    // 3. Cent meter bar + phase-aligned dual-layer dotline scale (y=82..114)
    const int32_t rx = 18;
    const int32_t ry = 84;
    const int32_t rw = 284;
    const int32_t rh = 14;
    ui->rect(ui->ctx, rx, ry, rw, rh, kColTrack);
    ui->rect(ui->ctx, 159, ry - 3, 2, rh + 6, in_tune ? kColGreen : kColInk);

    if (valid) {
        const int32_t cx = 160 + round_i32(cents_disp * 2.8f);
        if (in_tune) {
            ui->rect(ui->ctx, 152, ry + 2, 16, rh - 4, kColGreen);
        } else if (cx > 160) {
            ui->rect(ui->ctx, 160, ry + 3, cx - 160, rh - 6, tune_col);
            ui->rect(ui->ctx, cx - 1, ry + 1, 3, rh - 2, kColInk);
        } else if (cx < 160) {
            ui->rect(ui->ctx, cx, ry + 3, 160 - cx, rh - 6, tune_col);
            ui->rect(ui->ctx, cx - 1, ry + 1, 3, rh - 2, kColInk);
        } else {
            ui->rect(ui->ctx, 157, ry + 2, 6, rh - 4, kColGreen);
        }
    }

    resona_ui_dotline(ui, 20, 103, 300, 103, 14u, kColGrid);
    if (valid) {
        const int32_t cx = 160 + round_i32(cents_disp * 2.8f);
        if (cx >= 160) {
            resona_ui_dotline(ui, 160, 103, cx, 103, 14u, tune_col);
        } else {
            const int32_t aligned = 20 + ((cx - 20 + 13) / 14) * 14;
            if (aligned <= 160) {
                resona_ui_dotline(ui, aligned, 103, 160, 103, 14u, tune_col);
            }
        }
    }

    ui->text(ui->ctx, 18, 108, 1, kColMuted, "-50");
    detail::text_c(ui, 160, 108, 1, in_tune ? kColGreen : kColMuted, "0");
    detail::text_r(ui, 302, 108, 1, kColMuted, "+50");

    // 4. Bottom 3 spacious cells (width 102px each, y=120..168)
    const uint32_t sel = __atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) % 3u;

    // Cell 0: MUTE (matches Factory Screen MUTE OFF/ON exactly)
    draw_card_box(ui, 4, 120, 102, 48, sel == 0u,
                  "MUTE", muted ? "ON" : "OFF",
                  muted ? kColCoral : kColCyan,
                  muted ? 1.0f : 0.0f, false,
                  muted ? kColCoral : kColCyan);

    // Cell 1: A4 (matches Factory Screen A4 430..450 Hz)
    char a4_buf[12];
    resona_fmt_value(a4_buf, 12, s.values[P_A4], 0);
    const float a4_frac = (s.values[P_A4] - 430.0f) / 20.0f;
    draw_card_box(ui, 109, 120, 102, 48, sel == 1u,
                  "A4 HZ", a4_buf, kColInk, a4_frac, false, kColCyan);

    // Cell 2: DROP (local tuner offset -4..0 semitones)
    char drop_buf[8];
    resona_fmt_value(drop_buf, 8, (float)s.drop_semi, 0);
    const float drop_frac = (float)(4 + s.drop_semi) / 4.0f;
    draw_card_box(ui, 214, 120, 102, 48, sel == 2u,
                  "DROP ST", drop_buf, s.drop_semi < 0 ? kColAmber : kColInk,
                  drop_frac, false, s.drop_semi < 0 ? kColAmber : kColCyan);
}

static void draw_boost_page(const Screen &s, const UiTelemetry &t, const resona_ui *ui)
{
    using namespace resona::ui;

    const bool muted = s.values[P_MUTE] >= 0.5f;
    const bool bypassed = s.values[P_BYPASS] >= 0.5f;
    const bool inactive = muted || bypassed;
    const uint32_t v_idx = voice_index(s.values[P_VOICE]);
    const uint16_t v_col = inactive ? kColMuted : voice_color(v_idx);
    const uint16_t v_bg  = inactive ? kColTrack : voice_bg(v_idx);

    // 1. Top accent bar & header
    const uint16_t top_accent = muted ? kColCoral : (bypassed ? kColMuted : v_col);
    ui->rect(ui->ctx, 0, 0, (int32_t)ui->width, 2, top_accent);
    ui->text(ui->ctx, 8, 5, 1, kColInk, "TOIRE BOOST");
    ui->text(ui->ctx, 82, 5, 1, kColMuted, "2/2");
    detail::text_r(ui, 246, 5, 1, kColMuted, "SEL:TUNE");

    if (muted) {
        ui->rect(ui->ctx, 254, 3, 58, 11, kColCoralBg);
        detail::text_c(ui, 283, 5, 1, kColCoral, "MUTED");
    } else {
        ui->rect(ui->ctx, 254, 3, 58, 11, v_bg);
        detail::text_c(ui, 283, 5, 1, bypassed ? kColMuted : v_col, bypassed ? "BYP" : "ACTIVE");
    }
    detail::dotted_rule(ui, 16, kColGrid);

    // 2. Hero Boost readout + 800 Hz Tilt EQ spirit-level (left) & live IN/OUT meters (right)
    char gain_buf[12];
    fmt_signed(gain_buf, 12, s.values[P_BOOST], 1);
    ui->text(ui->ctx, 12, 20, 5, inactive ? kColDim : kColInk, gain_buf);
    const int32_t db_x = 12 + detail::text_w(5, gain_buf) + 6;
    ui->text(ui->ctx, db_x, 41, 2, inactive ? kColDim : kColMuted, "DB");

    if (muted) {
        ui->rect(ui->ctx, 12, 58, 168, 13, kColCoralBg);
        detail::text_c(ui, 96, 61, 1, kColCoral, "OUTPUT MUTED");
    } else if (bypassed) {
        ui->rect(ui->ctx, 12, 58, 168, 13, kColTrack);
        detail::text_c(ui, 96, 61, 1, kColMuted, "DRY PASSTHROUGH");
    } else {
        static const char *const kVoiceDesc[3] = {
            "CLEAN LINEAR",
            "WARM JFET 40HZ",
            "MID PUSH 110HZ",
        };
        ui->rect(ui->ctx, 12, 58, 168, 13, v_bg);
        detail::text_c(ui, 96, 61, 1, v_col, kVoiceDesc[v_idx]);
    }

    // 800 Hz Hinge Tilt EQ Spirit-Level / Seesaw window (x=12..180, y=75..111)
    const uint32_t sel = s.boost_sel % 4u;
    const float tone_pct = (float)s.tone_pct;
    const bool tone_flat = (s.tone_pct == 0);
    const int32_t tx = 12;
    const int32_t ty = 75;
    const int32_t tw = 168;
    const int32_t th = 36;
    const int32_t cx = tx + tw / 2;
    const int32_t cy = ty + 22;

    ui->rect(ui->ctx, tx, ty, tw, th, kColCard);
    resona_ui_frame(ui, tx, ty, tw, th, 1, (sel == 1u) ? kColCyan : kColTrack);

    const uint16_t lo_col = inactive ? kColDim : (s.tone_pct < 0 ? v_col : kColMuted);
    const uint16_t hi_col = inactive ? kColDim : (s.tone_pct > 0 ? v_col : kColMuted);
    ui->text(ui->ctx, tx + 4, ty + 3, 1, lo_col, "LO");
    detail::text_c(ui, cx, ty + 3, 1, (tone_flat && !inactive) ? kColGreen : kColMuted, "800HZ");
    detail::text_r(ui, tx + tw - 4, ty + 3, 1, hi_col, "HI");

    resona_ui_dotline(ui, tx + 6, cy, tx + tw - 6, cy, 4u, kColGrid);

    const int32_t dy = round_i32(clampf_ui(tone_pct * 0.01f, -1.0f, 1.0f) * 9.0f);
    const int32_t x_lo = tx + 10;
    const int32_t x_hi = tx + tw - 10;
    const int32_t y_lo = cy + dy;
    const int32_t y_hi = cy - dy;
    const uint16_t beam_col = inactive ? kColDim : (tone_flat ? kColGreen : v_col);

    resona_ui_line(ui, x_lo, y_lo, x_hi, y_hi, beam_col);
    resona_ui_line(ui, x_lo, y_lo + 1, x_hi, y_hi + 1, beam_col);

    if (tone_flat) {
        ui->rect(ui->ctx, cx - 8, cy - 2, 17, 5, inactive ? kColMuted : kColGreen);
        ui->rect(ui->ctx, cx - 1, cy - 3, 3, 7, kColInk);
    } else {
        ui->rect(ui->ctx, x_lo - 1, y_lo - 1, 3, 4, beam_col);
        ui->rect(ui->ctx, x_hi - 1, y_hi - 1, 3, 4, beam_col);
        ui->rect(ui->ctx, cx - 2, cy - 2, 5, 5, kColInk);
    }

    // Live IN / OUT level meters (x=196..310)
    const float in_f = env_to_meter_frac(t.in_env);
    const float out_f = env_to_meter_frac(t.out_env);
    const uint16_t out_bar_col = inactive ? kColMuted : (out_f > 0.92f ? kColCoral : v_col);

    ui->text(ui->ctx, 196, 21, 1, kColMuted, "IN");
    resona_ui_bar(ui, 196, 31, 114, 10, in_f, kColCyan, kColTrack);

    ui->text(ui->ctx, 196, 47, 1, kColMuted, "OUT");
    resona_ui_bar(ui, 196, 57, 114, 10, out_f, out_bar_col, kColTrack);

    const bool lim = (!inactive) && (t.limiting != 0u);
    ui->rect(ui->ctx, 196, 75, 114, 16, lim ? kColCoralBg : kColCard);
    detail::text_c(ui, 253, 79, 1, lim ? kColCoral : kColDim, lim ? "SOFT LIMIT" : "HEADROOM OK");
    detail::text_c(ui, 253, 98, 1, kColDim, "TUNER BYPASSED");

    // 3. Bottom 4 cells (width 76px each, y=116..168, outward 1px selection frame)
    const float boost_frac = (s.values[P_BOOST] - (-12.0f)) / 36.0f;
    draw_card_box(ui, 3, 116, 76, 52, sel == 0u,
                  "BOOST", gain_buf, inactive ? kColMuted : kColInk,
                  boost_frac, false, v_col);

    // Cell 1: TONE (local UI control: center-zero bar + H+X.XDB / L+X.XDB shelf readout)
    char tone_buf[12];
    fmt_signed(tone_buf, 12, tone_pct, 0);
    draw_card_box(ui, 82, 116, 76, 52, sel == 1u,
                  "TONE", tone_buf, inactive ? kColMuted : kColInk,
                  tone_pct * 0.01f, true, v_col);
    {
        const float tilt_db = resona_fabsf(tone_pct) * 0.08f;
        char db_buf[14];
        int32_t pos = 0;
        uint16_t db_col = inactive ? kColDim : kColMuted;
        if (s.tone_pct > 0) {
            db_buf[pos++] = 'H';
            db_buf[pos++] = '+';
            db_col = inactive ? kColDim : v_col;
        } else if (s.tone_pct < 0) {
            db_buf[pos++] = 'L';
            db_buf[pos++] = '+';
            db_col = inactive ? kColDim : v_col;
        } else {
            db_col = inactive ? kColDim : kColGreen;
        }
        pos += resona_fmt_value(db_buf + pos, 14 - pos, tilt_db, 1);
        if (pos < 11) {
            db_buf[pos++] = 'D';
            db_buf[pos++] = 'B';
            db_buf[pos] = 0;
        }
        ui->text(ui->ctx, 87, 149, 1, db_col, db_buf);
    }

    // Cell 2: VOICE (header shows 1/2/3 matching Factory Screen VOICE 1..3)
    static const char *const kVoiceHeaders[3] = {"VOICE 1", "VOICE 2", "VOICE 3"};
    draw_card_box(ui, 161, 116, 76, 52, sel == 2u,
                  kVoiceHeaders[v_idx], kVoiceChoices[v_idx],
                  inactive ? kColMuted : voice_color(v_idx),
                  (float)(v_idx + 1u) / 3.0f, false,
                  inactive ? kColMuted : voice_color(v_idx));

    // Cell 3: BYPASS (matches Factory Screen BYPASS OFF/ON exactly)
    draw_card_box(ui, 240, 116, 76, 52, sel == 3u,
                  "BYPASS", bypassed ? "ON" : "OFF",
                  bypassed ? kColCoral : kColGreen,
                  bypassed ? 1.0f : 0.0f, false, bypassed ? kColCoral : kColGreen);
}

static float step_host_param(uint32_t p, float cur, int32_t detents)
{
    const resona_param &meta = kParams[p];
    float next = cur;

    switch (p) {
    case P_MUTE:
    case P_BYPASS:
        next = detents > 0 ? 1.0f : 0.0f;
        break;
    case P_A4:
    case P_VOICE:
        next = (float)(round_i32(cur) + detents);
        break;
    case P_BOOST:
        next = (float)round_i32(cur * 2.0f + (float)detents) * 0.5f;
        break;
    default:
        next = cur + (float)detents;
        break;
    }

    return clampf_ui(next, meta.min, meta.max);
}

}  // namespace

void screen_init(Screen &s, float sample_rate)
{
    for (uint32_t i = 0u; i < P_COUNT; ++i) {
        s.values[i] = kParams[i].def;
    }
    const float sr = (sample_rate > 1000.0f) ? sample_rate : 48000.0f;
    s.tuner_idle_limit = (uint32_t)(sr * 5.0f);
    s.page = 0u;
    __atomic_store_n(&s.page_atomic, 0u, __ATOMIC_RELEASE);
    s.drop_semi = 0;
    s.tone_pct = 0;
    __atomic_store_n(&s.tuner_sel, 0u, __ATOMIC_RELEASE);
    s.boost_sel = 0u;
    __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
}

void screen_reset(Screen &s)
{
    __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
}

void screen_set(Screen &s, uint32_t index, float value)
{
    if (index < P_COUNT) {
        s.values[index] = clampf_ui(value, kParams[index].min, kParams[index].max);
    }
}

void screen_tick(Screen &s, uint32_t frames)
{
    if (__atomic_load_n(&s.page_atomic, __ATOMIC_ACQUIRE) != 0u) {
        return;
    }
    const uint32_t sel = __atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE);
    if (sel == 0u) {
        return;
    }
    uint32_t idle = __atomic_load_n(&s.tuner_idle_samples, __ATOMIC_RELAXED);
    idle += frames;
    if (idle >= s.tuner_idle_limit) {
        __atomic_store_n(&s.tuner_sel, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
    } else {
        __atomic_store_n(&s.tuner_idle_samples, idle, __ATOMIC_RELAXED);
    }
}

void screen_draw(const Screen &s, const Dsp &dsp, const resona_ui *ui)
{
    ui->clear(ui->ctx, kColBg);
    const UiTelemetry t = dsp_read_telemetry(dsp);
    if (s.page == 0u) {
        draw_tuner_page(s, t, ui);
    } else {
        draw_boost_page(s, t, ui);
    }
}

int screen_event(Screen &s, Dsp &dsp, const resona_event &e)
{
    // SELECTOR click: toggle local UI page (Page 1 TUNER <-> Page 2 BOOST)
    if (e.input == RESONA_INPUT_SELECTOR && e.kind == RESONA_EVENT_CLICK) {
        s.page = (s.page == 0u) ? 1u : 0u;
        __atomic_store_n(&s.page_atomic, s.page, __ATOMIC_RELEASE);
        dsp_post_page(dsp, s.page);
        if (s.page == 0u) {
            __atomic_store_n(&s.tuner_sel, 0u, __ATOMIC_RELEASE);
            __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
        }
        return -1;
    }

    // SELECTOR turn: move focus on current page
    if (e.input == RESONA_INPUT_SELECTOR && e.kind == RESONA_EVENT_TURN && e.value != 0) {
        if (s.page == 0u) {
            int32_t sel = (int32_t)(__atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) % 3u);
            sel = (sel + (e.value % 3) + 3) % 3;
            __atomic_store_n(&s.tuner_sel, (uint32_t)sel, __ATOMIC_RELEASE);
            __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
        } else {
            int32_t sel = (int32_t)(s.boost_sel % 4u);
            sel = (sel + (e.value % 4) + 4) % 4;
            s.boost_sel = (uint32_t)sel;
        }
        return -1;
    }

    if (e.input != RESONA_INPUT_CUSTOMIZE) {
        return -1;
    }

    if (s.page == 0u) {
        __atomic_store_n(&s.tuner_idle_samples, 0u, __ATOMIC_RELEASE);
        const uint32_t sel = __atomic_load_n(&s.tuner_sel, __ATOMIC_ACQUIRE) % 3u;

        // Slot 2 on TUNER page is UI-only DROP (-4..0 semitones)
        if (sel == 2u) {
            int32_t next = s.drop_semi;
            if (e.kind == RESONA_EVENT_TURN && e.value != 0) {
                next += e.value;
                if (next < -4) next = -4;
                if (next > 0) next = 0;
            } else if (e.kind == RESONA_EVENT_CLICK) {
                next = s.drop_semi - 1;
                if (next < -4) next = 0;
            } else if (e.kind == RESONA_EVENT_LONG) {
                next = 0;
            }
            if (next != s.drop_semi) {
                s.drop_semi = next;
                dsp_post_drop(dsp, s.drop_semi);
            }
            return -1;
        }

        // Slot 0 = P_MUTE, Slot 1 = P_A4
        const Param p = (sel == 0u) ? P_MUTE : P_A4;
        const float prev = s.values[p];
        float next = prev;
        if (e.kind == RESONA_EVENT_TURN && e.value != 0) {
            next = step_host_param(p, prev, e.value);
        } else if (e.kind == RESONA_EVENT_CLICK && p == P_MUTE) {
            next = (prev >= 0.5f) ? 0.0f : 1.0f;
        } else if (e.kind == RESONA_EVENT_LONG) {
            next = kParams[p].def;
        }
        s.values[p] = next;
        return (next != prev) ? (int)p : -1;
    }

    // Page 2 (BOOST): 0=P_BOOST, 1=UI-only TONE, 2=P_VOICE, 3=P_BYPASS
    const uint32_t sel = s.boost_sel % 4u;
    if (sel == 1u) {
        int32_t next = s.tone_pct;
        if (e.kind == RESONA_EVENT_TURN && e.value != 0) {
            next += e.value * 5;
            if (next < -100) next = -100;
            if (next > 100) next = 100;
        } else if (e.kind == RESONA_EVENT_LONG) {
            next = 0;
        }
        if (next != s.tone_pct) {
            s.tone_pct = next;
            dsp_post_tone(dsp, s.tone_pct);
        }
        return -1;
    }

    const Param p = (sel == 0u) ? P_BOOST : ((sel == 2u) ? P_VOICE : P_BYPASS);
    const float prev = s.values[p];
    float next = prev;
    if (e.kind == RESONA_EVENT_TURN && e.value != 0) {
        next = step_host_param(p, prev, e.value);
    } else if (e.kind == RESONA_EVENT_CLICK) {
        if (p == P_BYPASS) {
            next = (prev >= 0.5f) ? 0.0f : 1.0f;
        } else if (p == P_VOICE) {
            const uint32_t v = (voice_index(prev) + 1u) % 3u;
            next = (float)(v + 1u);
        }
    } else if (e.kind == RESONA_EVENT_LONG) {
        next = kParams[p].def;
    }
    s.values[p] = next;
    return (next != prev) ? (int)p : -1;
}

float screen_value(const Screen &s, uint32_t index)
{
    return index < P_COUNT ? s.values[index] : 0.0f;
}
