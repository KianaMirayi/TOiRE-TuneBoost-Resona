# TOiRE-TuneBoost — Developer Notes & Frozen Specification

A Resona Box algorithm pack (`com.livtra.toire-tuneboost`, v1.0.0) combining a precision chromatic tuner and a musical multi-voice clean boost in a dedicated two-page workflow.

| File | Role |
| --- | --- |
| `src/params.h` | 8 parameters (`kParams` + `kParamExt`), split across Page 1 (TUNER) and Page 2 (BOOST). |
| `src/pitch.h` | Freestanding header-only 2-stage pitch detector (48 kHz -> 6 kHz YIN/MPM + 48 kHz fine stage). |
| `src/boost.h` | Freestanding header-only always-hot Boost engine (`VOICE` -> `BOOST` -> `TONE` -> soft limiter). |
| `src/dsp.h`, `src/dsp.cpp` | Integration: unified 2-DOF output state machine (`mix` + `gate`), page-gated pitch push, lock-free atomic UI snapshot. |
| `src/ui.h`, `src/ui.cpp` | Dual-page 320×172 RGB565 screen + dual push-encoder gestures (`SELECTOR` & `CUSTOMIZE`). |
| `src/main.cpp` | Resona ABI2 module glue (`resona_module_get`). |
| `tools/pitch_bench.cpp` | Offline pitch accuracy, latency, octave error, work budget, and block-size invariance bench. |
| `tools/boost_analyze.cpp` | Offline TONE response, VOICE THD/aliasing, hot cost, click-free switch, and bit-exact transparency bench. |
| `tools/integration_test.cpp` | End-to-end M3/M4 verification suite (7 assertions + live audio-driven UI rasterizer). |

---

## Frozen Architecture (M0)

### 1. Audio Format & Signal Flow
- **Format**: Mono float in-place, `RESONA_RATE_48000` (internal DSP initialized with `sample_rate` for future 44.1 kHz support), arbitrary `frames` in `[1..256]` (bit-identical output across `frames = 1 / 64 / 128 / 256`).
- **Two-Page Gating**:
  - `MODE = 0 (TUNER)` (default): Pitch detector runs on dry input; audio output is `THRU` (bit-identical dry passthrough) or `MUTE` (10 ms ramp to silence).
  - `MODE = 1 (BOOST)`: Pitch detector is completely bypassed (`pitch.push()` not called, 0% tuner CPU). Returning `BOOST -> TUNER` invokes O(1) pitch invalidation (`filled = 0`, filter/display reset; no 20 KB `memset`).
  - Boost chain stays always-hot (~20 MAC + 1 div/sample, ~0.5–1% budget) for zero-transient switching.
- **Unified Output State Machine**:
  - `target_mix  = (MODE == BOOST && BYPASS == 0) ? 1.0f : 0.0f`
  - `target_gate = (MODE == TUNER && TUNE_OUT == MUTE) ? 0.0f : 1.0f`
  - `out[i] = gate * (dry[i] + mix * (proc[i] - dry[i]))`
  - Linear 480-sample (10 ms @ 48 kHz) per-sample ramps with exact `0.0f` / `1.0f` endpoint snap.
  - `proc[i]` passes a finite/flush guard before mixing so `0 * (NaN - dry)` can never poison dry passthrough.
- **Note for `resona-lab render`**: Under default parameters (`MODE=0`, `TUNE OUT=0`), output is bit-identical dry passthrough (`THRU`). Pass `--param 0=1` to audition the Boost page.

### 2. Pitch Engine (`src/pitch.h`)
- **Decimation**: `48 kHz -> 2×biquad LP (2.2 kHz) -> ÷4 (12 kHz) -> 2×biquad LP (1.4 kHz) -> ÷2 (6 kHz)`.
- **Coarse Stage (6 kHz)**: Window `W = 512` (85.3 ms), `lag = 4..260` (1500 Hz down to 23.08 Hz, covering 5-string bass Low B0 with `DROP = -4` at 24.5 Hz). Single cross-correlation kernel yields both YIN (CMNDF, default first-minimum-below-threshold 0.12–0.15) and MPM (NSDF).
- **Sample-Clock Amortization**: `hop = 256` @ 6 kHz (`2048` @ 48 kHz = 42.667 ms, divisible by 64/128/256). Per-block budget = `frames * K` MAC (`K = 100`, ~27.5 ms/analysis; minimum legal `K = 65`). Single in-flight analysis rule: if a new hop arrives before completion, drop pending work and keep last published reading. If on-device CPU needs reduction, halve hop rate (85 ms) rather than dropping `K < 65`.
- **Fine Stage (48 kHz)**: 8192-float (32 KB) power-of-two ring buffer tapping post-Stage-A (2.2 kHz LPF) 48 kHz stream, enabling adaptive ~3-period Hann-windowed correlation (`512..3072` samples) + sliced `PH_GUARD` 48 kHz octave guard + `±4`-sample (9 candidates) parabolic interpolation with boundary fallback counter. Total module `State`: **43,840 B** in fast SRAM (`16,880 B` device code, `17,680 B` `.rpk`).
- **Note Mapping & Filtering**: `midi_float = 69 + 12 * log2(f / A4) - DROP` (sharp `#` notation only). RMS gate `-50 dBFS` + clarity gate; first valid reading after silence bypasses 3-frame median; steady state uses 3-frame median + hysteresis; 500 ms hold; 800 ms signal-loss timeout; per-sample needle ballistics (attack ~60 ms / release ~250 ms) published via lock-free Ping-Pong double buffer (`__atomic_store_n`/`__atomic_load_n` RELEASE/ACQUIRE).

### 3. Boost Engine (`src/boost.h`)
- **Order**: `VOICE` (fixed operating point) -> `BOOST` (smoothed gain, snaps to `1.0` within `1e-6`) -> `TONE` (`y = x + d * (low - high)`) -> soft limiter (strictly `y = x` below `-1 dBFS`).
- **Voices**:
  - `CLEAN`: no HPF, pure linear path.
  - `WARM`: 40 Hz HPF + EP-3/JFET asymmetric Padé rational saturation (~4 flops) + 8 Hz DC blocker + subtle warmth.
  - `MID`: 110 Hz HPF + mid-hump peak EQ + tighter saturation + 8 Hz DC blocker.
- **Constant-Sum Parallel Blend**: `w0 * x + w1 * y_warm + w2 * y_mid` (`w0 + w1 + w2 = 1`), 10 ms smooth voice transition, hot filters, finite/flush guards on nonlinear branches. `BOOST=0 ∧ TONE=0 ∧ CLEAN ∧ !MUTE` is algebraically bit-identical to input below soft-limiter knee.

### 4. Parameters (8 Total)
| # | Page | Name | Range / Choices | Default |
| --- | --- | --- | --- | --- |
| 0 | Global | `MODE` | `TUNER`, `BOOST` | `TUNER` |
| 1 | Page 1 | `TUNE OUT` | `THRU`, `MUTE` | `THRU` |
| 2 | Page 1 | `A4` | `430..450 Hz` (step 1) | `440 Hz` |
| 3 | Page 1 | `DROP` | `-4, -3, -2, -1, 0` | `0` |
| 4 | Page 2 | `BOOST` | `-12..+24 dB` (step 0.5) | `+6.0 dB` |
| 5 | Page 2 | `TONE` | `-100..+100 %` | `0 %` |
| 6 | Page 2 | `VOICE` | `CLEAN`, `WARM`, `MID` | `CLEAN` |
| 7 | Page 2 | `BYPASS` | `0 (ON)`, `1 (BYP)` | `0` |

### 5. UI & Gestures (320×172 RGB565, <= 65 draw calls/frame)
- `SELECTOR` click: toggle `MODE` (Page 1 `TUNER` <-> Page 2 `BOOST`). Long/double press left to Box OS.
- `SELECTOR` turn: move focus across current page's bottom strip.
- `CUSTOMIZE` turn: adjust selected parameter; click: cycle/toggle discrete parameters (`TUNE OUT`, `DROP`, `VOICE`, `BYPASS`) only; long press: reset selected parameter to default.
- Page 1 (`TUNER`): 3 bottom cells (`TUNE OUT` / `A4` / `DROP`), 5 s auto-focus-return to `TUNE OUT` when idle. Continuous 3-zone cent bar (`±2.5c` green, `±10c` amber, outer coral) + phase-aligned `dotline` tick rail.
- Page 2 (`BOOST`): 4 bottom cells (`BOOST` / `TONE` / `VOICE` / `BYPASS`, cell displays `ON`/`BYP`), hero gain readout + IN/OUT level bar + limiter indicator.

---

## Verification Targets & Commands

### Acceptance Targets
- Synthetic periodic tones (grouped low/mid/high): `|err| <= 0.5 cent`, P95 `<= 1.0 cent`.
- Real plucked strings: mean error `<= 1.0 cent`, P95 `<= 2.0 cent`, 0 octave errors.
- Latency: warm silence -> first valid `<= 150 ms`; cold/page-switch -> first valid `<= 200 ms`; lock-in `<= 200 ms`; hold `500 ms`; loss `<= 800 ms`.
- Boost page pitch work: `pitch.push` call count == 0.
- Bit-identical dry passthrough in `THRU` and `BYPASS` states (`memcmp` exact).
- Click-free switching: 1 kHz sine × 20 page switches + 20 bypass toggles, max sample delta `<= 0.06526`.
- Block-size invariance: bit-identical output across `frames = 1 / 64 / 128 / 256`.
- On-device DSP budget: `<= 5%` (measured in M5 via `resona-lab chain status` / serial console).

### Verified Desktop Results (v1.0.0)
- `pitch_bench`: Pure tone mean `0.049 cent` / RMS `0.179` (0 octave errors / 100 cases); plucked mean `0.164 cent` / RMS `0.346` (0 octave errors / 100 cases); `<= 0.25 cent` across `>= 30.87 Hz` (B0+); first-valid `34–81 ms`, lock `165–207 ms`; `max_work 6416` (`dropped 0`, `stale 0`, `boundary 0`); block-size invariance `1/64/128/256` bit-identical; `+Inf`/`NaN` storm resilient.
- `boost_analyze`: Bit-exact transparency `0/24000` diffs; clockwise-brighter TONE (`±8 dB` extremes, `±5.1 dB` at 800 Hz hinge); WARM H2 `-38..-9.4 dB` touch-responsive; MID H3 `-65.5..-13.2 dB` + 110 Hz HPF + 700 Hz +2.5 dB peak; voice switch ratio `1.013`, boost jump `1.000`; `0` non-finite outputs under `±Inf`/`NaN` storm with `1000/1000` recovery transparency.
- `integration_test` (**run from the project root** so relative `build/live_*.bmp` paths resolve): 0 failures — BOOST page `pitch.push_calls == 0`; `THRU` / `BYPASS` / `CLEAN 0dB` bit-identical (`memcmp`); 60× MODE/BYPASS/MUTE toggles click-free; `frames = 1/64/128/256` bit-identical audio & telemetry; in-place `in == out` TUNER+MUTE verified; 5s TUNER auto-focus-return verified; live UI 41–45 draw calls / 103–131 text bytes.
- `resona-lab`: `build` (36 checks passed), `check` (all gate 1 & 2 passed), `pack build` -> `build/com-livtra-toire-tuneboost.rpk` (`17,680 B`, device code `16,880 B`, state `43,840 B`).

### Build & Preview Commands (Windows)
```powershell
$lab = "E:\LIVTRA Creator Lab\LIVTRA Creator Lab\resona-lab.exe"
& $lab build .
& $lab check .
& $lab render . --param 0=1 --param 4=6
& $lab ui-preview . --scale 3
& $lab ui-preview . --scale 3 --param 0=1
& $lab pack build .
& $lab pack info build\com-livtra-toire-tuneboost.rpk
```
