# TOiRE-TuneBoost

专为 Resona Box 打造的双页 **高精度半音调音表 + 音乐性三音色 Boost** 算法包。开箱默认 `BOOST = 0.0 dB`（逐位干声直通）并进入全屏调音页；短按 `SELECTOR` 一键切换至 Boost 页（同时完全旁通调音引擎以节省算力）。

A dedicated two-page **precision chromatic tuner and musical 3-voice boost** pack for the Resona Box. Ships at `BOOST = 0.0 dB` (bit-identical unity dry passthrough) on the full-screen chromatic tuner page; click `SELECTOR` to switch to the Boost page (completely bypassing the pitch detector to save DSP budget).

![TOiRE-TuneBoost Tuner Page](images/screen-tuner.png)

## How to use it / 使用方法

1. 将本算法包安装到 Resona Box 的任意预设槽位并启用（开箱 `BOOST = 0.0 dB`、`MUTE = OFF`，逐位透明直通，弹弦即可听声调音）。
   Install this pack onto any preset slot on your Resona Box. It ships at `BOOST = 0.0 dB` and `MUTE = OFF` (bit-identical dry passthrough) so you hear your instrument immediately.
2. **调音页（Page 1 · TUNER，默认页）**：
   - 默认焦点停留在 `MUTE`（`OFF` = 直通，`ON` = 10 ms 平滑静音调音），**短按 `CUSTOMIZE`** 即可一键静音调音。
   - 旋转 `SELECTOR` 可调节 `A4`（430–450 Hz）与 `DROP`（`0` 至 `-4` 半音降调显示，界面内独立设置）；5 秒无操作后焦点自动回到 `MUTE`，随时保持一键静音体验。
   - 音准在 `±2.5 cent` 内连续锁定即亮起翠绿色 `IN TUNE`。
   - **TUNER page (default)**: `MUTE` is focused by default—click `CUSTOMIZE` to toggle `OFF` (live) and `ON` (10 ms silent tuning). Turn `SELECTOR` to adjust `A4` or `DROP` (in-screen semitone offset); focus automatically returns to `MUTE` after 5 seconds of idle time.
3. **短按 `SELECTOR` 切换至 Boost 页（Page 2 · BOOST）**：
   - 切入 Boost 页后调音引擎自动关闭（零调音算力占用），屏幕切换为大号增益读数、800 Hz 支点水平仪、实时 `IN`/`OUT` 电平表与软限幅指示。
   - 旋转 `SELECTOR` 在 `BOOST`、`TONE`（界面内独立倾斜均衡，实时显示 `H+X.XDB` / `L+X.XDB`）、`VOICE`（1–3）与 `BYPASS`（`OFF`/`ON`）之间移动焦点；旋转 `CUSTOMIZE` 调节数值，短按 `CUSTOMIZE` 切换 `VOICE` 或 `BYPASS`，长按任意项恢复默认值。
   - **Click `SELECTOR` to switch to Page 2 (BOOST)**: the pitch detector is bypassed while on the Boost page. Turn `SELECTOR` across `BOOST`, `TONE` (in-screen 800 Hz tilt EQ with live spirit-level and `H/L dB` readout), `VOICE` (1–3), and `BYPASS` (`OFF`/`ON`).
4. **工厂一级页操作**：首页即展示 `EFFECT` | `BOOST` | `MUTE`，第二页展示 `VOICE` | `BYPASS` | `A4`，全部参数直接实时生效（`MUTE` 全局生效，任意页面均立即可静音）。
   **Factory Preset Screen**: Page 1 shows `EFFECT`, `BOOST`, and `MUTE`; Page 2 shows `VOICE`, `BYPASS`, and `A4`. Every parameter takes immediate effect globally.

![TOiRE-TuneBoost Muted Tuning](images/screen-tuner-mute.png)

![TOiRE-TuneBoost Boost Page](images/screen-boost.png)

## Controls / 参数说明

### Host & Factory Screen Parameters / 工厂页与自定义界面同步参数（5 项）

| # | Control / 参数 | Range / 范围 | What it does / 功能说明 |
| --- | --- | --- | --- |
| 0 | **BOOST** | `-12 – +24 dB` (step `0.5`, def `0.0 dB`) | 主激励/衰减增益（默认 `0.0 dB` 配合 `VOICE 1` 为逐位透明直通）。<br>Main boost/cut gain in 0.5 dB steps (`0.0 dB` with `VOICE 1` is bit-identical unity). |
| 1 | **MUTE** | `OFF` / `ON` (def `OFF`) | 全局 10 ms 平滑静音开关（在工厂页、调音页与 Boost 页均即时生效）。<br>Global 10 ms click-free mute toggle (works identically on all screens). |
| 2 | **VOICE** | `1 (CLEAN)` / `2 (WARM)` / `3 (MID)` (def `1`) | 置于增益前的固定工作点音色：`1 CLEAN` 纯线性透明；`2 WARM` 为 40 Hz 低切 + 触键响应型 JFET 偶次谐波；`3 MID` 为 110 Hz 收紧低切 + 700 Hz 中频突出 + 轻奇次润色。<br>Pre-gain voicing: `1 CLEAN` (linear), `2 WARM` (40 Hz HPF + touch-sensitive JFET even harmonics), `3 MID` (110 Hz tight HPF + 700 Hz mid push + light odd saturation). |
| 3 | **BYPASS** | `OFF` / `ON` (def `OFF`) | Boost 逐位数字直通开关（`OFF` = Boost 生效，`ON` = 10 ms 无咔哒切换至纯干声直通）。<br>Boost bit-identical dry passthrough toggle (`OFF` = active, `ON` = dry passthrough). |
| 4 | **A4** | `430 – 450 Hz` (step `1`, def `440 Hz`) | 调音基准频率校准（1 Hz 步进）。<br>Tuner reference pitch calibration in 1 Hz steps. |

### Custom Screen Local Controls / 自定义界面专属控制（不占工厂页）

- **Page Switch（`SELECTOR` 短按）**：在 Page 1（调音页）与 Page 2（Boost 页，旁通调音引擎）之间一键切换。
- **DROP ST（Page 1，`0` 至 `-4` 半音）**：整体降半音调音显示偏置。
- **TONE（Page 2，`-100` 至 `+100%`，5% 步进）**：800 Hz 铰链倾斜均衡，带实时水平仪与 `H+X.XDB` / `L+X.XDB` 频段增益读数（顺时针更亮，逆时针更暖）。

### Tuning Range & Headroom / 音域与动态说明
- 调音侧链内置 20 Hz 高通 + 50 Hz / 100 Hz 极窄工频陷波与 `-52 / -62 dBFS` 滞回电平门，有效屏蔽电吉他松手时的 50 Hz 市电交流声，同时精准覆盖五弦贝斯 Low B（30.87 Hz）至吉他高把位 1500 Hz（稳态误差 `< 0.25 cent`，49 Hz / 98 Hz 邻近真音误差 `< 0.05 cent`）；Boost 输出级内置 `-1 dBFS` 安全软限幅，大推力下不产生刺耳数字硬削波。
- The tuner sidechain features a 20 Hz HPF, narrow 50/100 Hz mains-hum notches, and a `-52/-62 dBFS` hysteresis gate to reject 50 Hz pickup hum while tracking 5-string bass Low B (30.87 Hz) up to 1500 Hz (`< 0.25 cent` accuracy). The Boost stage includes a smooth `-1 dBFS` safety soft limiter.

## Changes / 更新日志

- **1.0.1**:
  - 调音侧链新增 20 Hz 高通 + 50 Hz / 100 Hz 窄带工频陷波滤波与 `-52 / -62 dBFS` 滞回电平门，消除电吉他松手 50 Hz 交流声误触发，无损保留 49 Hz / 98 Hz 精度。
  - 调音页改为纯净 `CENT` 主显示（`A4` 固定用 Hz）；Boost 页新增 800 Hz 支点水平仪与 `TONE` 格 `H+X.XDB` / `L+X.XDB` 实时频段增益读数。
  - 精简并重构工厂一级页 5 项核心参数顺序（首页 `EFFECT` / `BOOST` / `MUTE`，次页 `VOICE` / `BYPASS` / `A4`），`BOOST` 默认 `0.0 dB`，`MUTE` 改为全局即时生效，`BOOST PG` / `DROP` / `TONE` 收归自定义界面内部操作，两套界面 100% 一致零困扰。
- **1.0.0**: 首个正式版。双页独立操作（默认全屏调音页 + 独立 Boost 页旁通调音引擎）、6 kHz/48 kHz 双级样本时钟摊销音高检测、三档 `CLEAN`/`WARM`/`MID` 前级音色与倾斜均衡、统一 10 ms 线性斜坡逐位直通切换。

---

Author / 作者: **KianaMirayi** · License / 协议: **GPL-3.0** ([LICENSE](LICENSE)) · Source: https://github.com/KianaMirayi/TOiRE-TuneBoost-Resona
