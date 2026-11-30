# TOiRE-TuneBoost

专为 Resona Box 打造的双页 **高精度半音调音表 + 音乐性三音色 Boost** 算法包。默认打开即为全屏调音页，短按 `SELECTOR` 一键切换至 Boost 页（同时完全旁通调音引擎以节省算力）；两个页面均提供 **逐位数字直通（Bit-Identical Dry Passthrough）** 与 10 ms 零咔哒平滑切换。

A dedicated two-page **precision chromatic tuner and musical 3-voice boost** pack for the Resona Box. Opens on a full-screen chromatic tuner by default; a single click of `SELECTOR` switches to the Boost page (completely bypassing the pitch detector to save DSP budget). Both pages support **bit-identical digital dry passthrough** with click-free 10 ms linear transitions.

![TOiRE-TuneBoost Tuner Page](images/screen-tuner.png)

## How to use it / 使用方法

1. 将本算法包安装到 Resona Box 的任意预设槽位并启用（默认进入 **Page 1 · 调音页**，输出默认为 `THRU` 干声直通，弹弦即可听声调音）。
   Install this pack onto any preset slot on your Resona Box. It opens on **Page 1 (TUNER)** in `THRU` dry passthrough mode so you hear your instrument immediately.
2. **调音页（Page 1 · TUNER）**：
   - 默认焦点停留在 `TUNE OUT`，**短按 `CUSTOMIZE`** 即可在 `THRU`（干声直通）与 `MUTE`（10 ms 平滑静音调音）之间一键切换。
   - 旋转 `SELECTOR` 可调节 `A4`（430–450 Hz）与 `DROP`（`STD` 至 `-4` 半音降调显示）；5 秒无操作后焦点自动回到 `TUNE OUT`，随时保持一键静音体验。
   - 音准在 `±2.5 cent` 内连续锁定即亮起翠绿色 `IN TUNE`。
   - **TUNER page**: `TUNE OUT` is focused by default—click `CUSTOMIZE` to toggle `THRU` (dry passthrough) and `MUTE` (silent tuning). Turn `SELECTOR` to adjust `A4` or `DROP`; focus automatically returns to `TUNE OUT` after 5 seconds of idle time.
3. **短按 `SELECTOR` 切换至 Boost 页（Page 2 · BOOST）**：
   - 切入 Boost 页后调音引擎自动关闭（零调音算力占用），屏幕切换为大号增益读数、实时 `IN`/`OUT` 电平表与软限幅指示。
   - 旋转 `SELECTOR` 在 `BOOST`、`TONE`、`VOICE`、`BYPASS` 之间移动焦点；旋转 `CUSTOMIZE` 调节数值，短按 `CUSTOMIZE` 切换 `VOICE` 或 `BYPASS`（长按任意项恢复默认值）。
   - **Click `SELECTOR` to switch to Page 2 (BOOST)**: the pitch detector is bypassed while on the Boost page. Turn `SELECTOR` to choose `BOOST`, `TONE`, `VOICE`, or `BYPASS`; turn `CUSTOMIZE` to edit, click `CUSTOMIZE` on discrete controls (`VOICE`/`BYPASS`), or hold `CUSTOMIZE` to reset any control to default.
4. **预设记忆提示**：`MODE`（当前页）与 `TUNE OUT` 会随预设一起保存；若希望载入预设时直接出声，保存前请留意顶部 `THRU` / `MUTED` 状态徽章。
   **Preset note**: `MODE` and `TUNE OUT` are saved with the preset—check the top `THRU`/`MUTED` badge before saving if you want the preset to recall unmuted.

![TOiRE-TuneBoost Muted Tuning](images/screen-tuner-mute.png)

![TOiRE-TuneBoost Boost Page](images/screen-boost.png)

## Controls / 参数说明

| Page / 页面 | Control / 参数 | Range / 范围 | What it does / 功能说明 |
| --- | --- | --- | --- |
| Global / 全局 | **MODE** | `TUNER` / `BOOST` (def `TUNER`) | 当前工作页面（短按 `SELECTOR` 切换）。<br>Active page (toggled via `SELECTOR` click). |
| Page 1 (TUNER) | **TUNE OUT** | `THRU` / `MUTE` (def `THRU`) | 调音页输出模式：`THRU` 为逐位干声直通，`MUTE` 为 10 ms 平滑静音调音。<br>Tuner page output: `THRU` (bit-identical dry passthrough) or `MUTE` (10 ms silent tuning). |
| Page 1 (TUNER) | **A4** | `430 – 450 Hz` (def `440 Hz`) | 基准音校准频率（1 Hz 步进）。<br>Reference pitch calibration in 1 Hz steps. |
| Page 1 (TUNER) | **DROP** | `-4 – 0 st` (def `0 / STD`) | 降半音显示偏置（如 `-2` 时全音降调琴的 D2 显示为名义弦名 E2 居中）。<br>Semitone drop-tuning display offset (`STD` down to `-4` semitones). |
| Page 2 (BOOST) | **BOOST** | `-12 – +24 dB` (def `+6.0 dB`) | 主激励/衰减增益（0.5 dB 步进；`0 dB` 配合 `CLEAN` 与 `TONE 0%` 为逐位透明直通）。<br>Main boost/cut gain in 0.5 dB steps (`0 dB` with `CLEAN` & `TONE 0%` is bit-identical unity). |
| Page 2 (BOOST) | **TONE** | `-100 – +100 %` (def `0 %`) | 带 800 Hz 中频铰链的倾斜均衡：顺时针更明亮紧致，逆时针更温暖厚实。<br>Tilt EQ hinged around 800 Hz: clockwise brightens, counter-clockwise warms. |
| Page 2 (BOOST) | **VOICE** | `CLEAN` / `WARM` / `MID` (def `CLEAN`) | 置于增益前的固定工作点音色：`CLEAN` 纯线性透明；`WARM` 为 40 Hz 低切 + 触键响应型 JFET 偶次谐波（弹得越重越暖）；`MID` 为 110 Hz 收紧低切 + 700 Hz 中频突出 + 轻奇次润色。<br>Pre-gain voicing: `CLEAN` (pure linear), `WARM` (40 Hz HPF + touch-sensitive JFET even harmonics), `MID` (110 Hz tight HPF + 700 Hz mid push + light odd saturation). |
| Page 2 (BOOST) | **BYPASS** | `ON` / `BYP` (def `ON`) | Boost 页独立逐位数字直通开关（10 ms 无咔哒切换，便于 A/B 对比）。<br>Boost page bit-identical dry passthrough toggle (10 ms click-free crossfade). |

### Tuning Range & Headroom / 音域与动态说明
- 调音表覆盖标准五弦贝斯 Low B（30.87 Hz）至吉他高把位 1500 Hz（稳态误差 `< 0.25 cent`），并向下延伸支持至 24.5 Hz 以便降调参考；内置输入安全软限幅（`-1 dBFS` 以上柔和收峰），大推力下不产生刺耳数字硬削波。
- Covers standard 5-string bass Low B (30.87 Hz) up to 1500 Hz (`< 0.25 cent` steady-state accuracy), extending down to 24.5 Hz for drop-tuned reference. Built-in safety soft limiter smoothly rounds peaks above `-1 dBFS` so heavy boost never hard-clips.

## Changes / 更新日志

- **1.0.0**: 首个正式版。双页独立操作（默认全屏调音页 + 独立 Boost 页旁通调音引擎）、6 kHz/48 kHz 双级样本时钟摊销音高检测、三档 `CLEAN`/`WARM`/`MID` 前级音色与倾斜均衡、统一 10 ms 线性斜坡逐位直通切换。
  Initial release with dedicated two-page workflow (default full-screen Tuner + Boost page with bypassed pitch detector), sample-clock-amortized 6 kHz/48 kHz pitch detection, 3-voice Boost with tilt EQ and soft limiter, and click-free 10 ms bit-identical dry passthrough.

---

Author / 作者: **KianaMirayi** · License / 协议: **GPL-3.0** ([LICENSE](LICENSE)) · Source: https://github.com/KianaMirayi/TOiRE-TuneBoost-Resona
