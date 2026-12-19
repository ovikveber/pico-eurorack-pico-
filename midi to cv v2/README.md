<a id="chinese"></a>
# midi to cv v2

[中文](#chinese) | [English](#english)

RP2040 **裸片**重画的 USB-MIDI → 8×CV/Gate 转换器（v1 的重画版）。v1 直接插 Pico 开发板，
v2 把 RP2040 最小系统（晶振、QSPI Flash、3.3V LDO、USB-C）画进板上，输出级重新设计：
**Gate 0–10V（GPIO → OPA4171 ×3）**、**CV ±10V（DAC8568 → OPA4188 差分 ×4）**。

> **状态：设计中（未画板）。** 只冻结方案和文档，原理图/PCB 由作者本人绘制。
> 面板目标 **12HP**（16 个 3.5mm 座两列 + 1.3" 屏 + 编码器的最小可行宽度）。

## 相对 v1 的主要改动

- 不再插 Pico 开发板：RP2040 QFN-56 + 12MHz 晶振 + W25Q128（16MB）+ 3.3V LDO + USB-C
- 输出级落地：v1 的运放只放在 EDA 里没接线，v2 从原理图开始就带完整输出级
- Gate：GPIO 3.3V → OPA4171 同相 ×3 → 0–10V，1k 串阻 + BAT54S 钳位
- CV：DAC 0–5V → OPA4188 差分（R1=R3=10k、R2=R4=40.2k，VREF=2.5V）→ ±10V
- 去掉 U20（Gate 用的 74AHCT541）；只保留 U19 给 DAC 的 SPI 做 3.3V→5V 电平转换
- 电源入口保护沿用 v34 方案（+5V P-MOS + TVS，±12V SS54 + TVS，所有输出 1k + BAT54S）
- 3.3V 由 +5V 经 LDO 产生（RP2040 的 1.1V 用内部 LDO，只需 2×1µF）

## 功能（与 v1 一致的部分）

- 8 个声部、每声部独立 MIDI 通道（EEPROM 保存）
- 8×CV（1V/oct）+ 8×Gate（极性可设）
- ST7789 1.3" 240×240 + EC11 编码器，单列可滚动 UI
- MIDI 模式 / Clock 模式（C1–C8）
- USB-MIDI（TinyUSB），固定 VID/PID/序列号
- 私有数字总线（GP14）保留
- 固件沿用 v1 的 GPIO 编号，只改输出标定（NOTE0、DAC 偏置、Gate 极性）

## 引脚（沿用 v1，便于固件复用）

| 信号 | GPIO |
| --- | --- |
| DAC SCLK / DIN / SYNC | GP28 / GP27 / GP26 |
| Gate V1..V8（经 OPA4171） | GP22 GP21 GP20 GP19 GP15 GP16 GP17 GP18 |
| 编码器 A / B / SW | GP13 / GP12 / GP11 |
| 数字总线 | GP14 |
| 显示 SCL / SDA / RST / DC / CS / BL | GP10 / GP9 / GP8 / GP7 / GP6 / GP5 |
| BOOTSEL（QSPI_SS 经 1k） | — |
| 预留按键 IO23 / IO24 | GP23 / GP24 |

## 电源

| 轨 | 来源 | 用途 |
| --- | --- | --- |
| +12V | 16pin → SS54 → SMBJ15CA | OPA4171 / OPA4188 V+ |
| −12V | 16pin → SS54 → SMBJ15CA | OPA4171 / OPA4188 V− |
| +5V | 16pin → Q1 AO3401A → SMBJ5.0CA | DAC8568、74AHCT541、LDO |
| +3.3V | +5V → SPX3819M5-L-3-3（SOT-23-5，500mA，EN 接 5V） | RP2040、OLED、编码器上拉 |
| +1.1V | RP2040 内部 LDO（VREG_VOUT→DVDD，2×1µF） | 内核 |

## 输出电平

- Gate：0V / 9.9V（3.3V × 3.0；OPA4171 轨到轨，±12V 下余量充足；要正好 10V 把 Rf 改 20.5k）
- CV：−10.0V … +10.0V（4.02 × (Vin − 2.5V)），C4 = 0V
- 所有输出串 1k（0.1%），座子处 BAT54S 钳位（CV → ±12V，Gate → GND/+12V）

## 文件

```
README.md                本文件
设计决定日志.md          需求、计算、选型、待办、变更记录（主文档）
```

原理图/PCB/面板 EDA 由作者绘制；按仓库约定 AI 不新建、不改动 EDA 文件。
物料以 EDA 工程里作者录入的器件为准，本目录不再维护 BOM 文件。

## 协议

固件和软件：GPL-3.0-or-later。硬件设计文件：CERN-OHL-S-2.0。

---

<a id="english"></a>
# midi to cv v2

[中文](#chinese) | [English](#english)

A from-scratch redraw of the USB-MIDI → 8×CV/Gate converter using a **bare RP2040**.
The v1 board plugged in a Pico module; v2 puts the RP2040 minimum system (crystal, QSPI
flash, 3.3V LDO, USB-C) on the board and redesigns the output stage: **Gate 0–10V
(GPIO → OPA4171 ×3)** and **CV ±10V (DAC8568 → OPA4188 difference ×4)**.

> **Status: design (no PCB yet).** Only the architecture and documents are frozen; the
> schematic/PCB are drawn by the author. Target panel: **12HP** (minimum that fits 16 jacks
> in two columns plus the 1.3" display and encoder).

## Main changes vs v1

- No Pico module: RP2040 QFN-56 + 12MHz crystal + W25Q128 (16MB) + 3.3V LDO + USB-C
- Output stage is part of the design from the start (v1 had the op-amps placed but unwired)
- Gate: GPIO 3.3V → OPA4171 non-inverting ×3 → 0–10V, 1k series + BAT54S clamp
- CV: DAC 0–5V → OPA4188 difference amp (R1=R3=10k, R2=R4=40.2k, VREF=2.5V) → ±10V
- Drop U20 (the gate 74AHCT541); keep one 74AHCT541 only for the DAC SPI level shift
- Same input protection as v34 (+5V P-MOS + TVS, ±12V SS54 + TVS, 1k + BAT54S on every output)
- 3.3V from +5V through an LDO; the RP2040 1.1V rail uses the internal LDO (2×1µF only)

## Features (unchanged from v1)

- 8 voices, independent MIDI channel per voice (EEPROM)
- 8×CV (1V/oct) + 8×Gate (polarity selectable)
- ST7789 1.3" 240×240 + EC11 encoder, single-column scrolling UI
- MIDI mode / Clock mode (C1–C8)
- USB-MIDI (TinyUSB), fixed VID/PID/serial
- Private digital bus (GP14) reserved
- Firmware keeps v1 GPIO numbers; only output calibration changes

## Power

| Rail | Source | Loads |
| --- | --- | --- |
| +12V | 16pin → SS54 → SMBJ15CA | OPA4171 / OPA4188 V+ |
| −12V | 16pin → SS54 → SMBJ15CA | OPA4171 / OPA4188 V− |
| +5V | 16pin → Q1 AO3401A → SMBJ5.0CA | DAC8568, 74AHCT541, LDO |
| +3.3V | +5V → SPX3819M5-L-3-3 (SOT-23-5, 500mA, EN tied to 5V) | RP2040, OLED, encoder pull-ups |
| +1.1V | RP2040 internal LDO (VREG_VOUT→DVDD, 2×1µF) | core |

## Output levels

- Gate: 0V / 9.9V (3.3V × 3.0; OPA4171 is rail-to-rail, ample headroom on ±12V; Rf 20.5k for exactly 10V)
- CV: −10.0V … +10.0V (4.02 × (Vin − 2.5V)), C4 = 0V
- Every output has a 1k (0.1%) series resistor and a BAT54S clamp at the jack (CV → ±12V, Gate → GND/+12V)

## Files

```
README.md                this file
设计决定日志.md          requirements, calculations, choices, to-do, change log (main doc)
```

The schematic/PCB/panel EDA files are drawn by the author; per the repo rules the AI does
not create or modify EDA files. The BOM lives in the EDA project as entered by the author.

## License

Firmware and software: GPL-3.0-or-later. Hardware design files: CERN-OHL-S-2.0.
