# Clock模块

紧凑型 Eurorack **时钟（Clock）模块**，用于给音序器/鼓机/采样/调制“打拍子”。
**已定向：用 Raspberry Pi Pico 做“纯时钟发生器”**——设定 BPM，多路输出各分频/倍频，点阵 LCD 显示（JP-8080 像素风）。

> **状态：方案 B（Pico）定向（2026-11-26）；功能集已定，输出路数/面板待定（未冻结）。**
> 详细决定、GPIO/运放预算见 [`设计决定日志.md`](设计决定日志.md) 第 8 节，
> 候选物料见 [`BOM-物料清单.txt`](BOM-物料清单.txt)。按仓库约定，EDA 文件需作者确认后再动。

## 已确认功能集

- 主控：Pico（RP2040）；内部 BPM（屏幕/编码器设），也可当从机。
- 输入：外部 Clock In、Run 启停、Reset、**CV 控 BPM**。
- 输出：多路时钟（每路自由选分频）+ **Run Out** + **Reset Out**。
- 分频：音符时值 1/16~1/1，含三连/附点、小节倍数；每路独立可配。
- 脉冲：每路软件可选（短触发 ~1-10ms / 50% gate）。
- 电平：**0~+10V（10Vpp）**。GPIO 3.3V → **OPA4171 轨到轨运放**放大（不用 TL074，
  ±12V 下 TL074 到不了干净 +10V）→ 1k + BAT54S 保护。
- 显示：像素风 **128×64 单色点阵 LCD（UC1701/ST7565，SPI）** 为建议；想要 JP-8080 那种颗粒感，
  可选 16×2 HD44780 字符 LCD 或 Nokia 5110；最复古发光可用 VFD（详见日志 8.7）。

## 待定

- 输出路数（看面板放不放得下）、面板宽度、屏幕尺寸、完整分频表、CV→BPM 映射。

## 时钟模块的几类（详见日志第 2 节）

| 类型 | 作用 | 代表 |
| --- | --- | --- |
| 主时钟 / 时钟发生器 | 自己产生 BPM（旋钮/tap），是“总拍子” | ALM Pamela's Workout、Erica Black VC Clock、Noise Engineering Horologic Solum |
| 时钟分频器 | 把输入时钟 ÷2 ÷3 …（分出慢速拍） | Doepfer A-160、4ms RCD |
| 时钟倍频器 | 把输入时钟 ×2 …（分出快速拍） | Doepfer A-160-5、4ms SCM |
| 时钟序列器 | 把分频结果变成 8 步循环触发 | Doepfer A-161 |
| 分频/倍频一体 | 每路独立 ÷/× + CV + reset | 4ms QCD、Instruo Gloc |
| 可编程/多功能 | 多路、多波形、Euclidean、swing、存预设 | ALM Pamela's（8 路）、Instruo Gloc |

## 实现方式（详见日志第 3 节）

- **纯数字 CMOS**（分频）：CD4024/4040 计数器 + 输入比较器 + 输出驱动。便宜、无固件。
- **MCU + 固件**（主时钟/多功能）：RP2040/AVR/STM32 计数与分频，输出经三极管/缓冲抬到 0/5V；BPM 用 ADC 旋钮或编码器；可加屏幕。
- **倍频难点**：要“预测未来”，只能测量/平均过去几个周期，所以**有延迟、只适合稳定或缓变时钟**；业界更常用“高速主时钟 + 分频”。

## 调研参考（公开资料）

- Doepfer A-160（分频）、A-161（时钟序列器）、A-160-5（压控倍频/ratcheting）
- 4ms RCD（旋转分频）、SCM（shuffle 倍频，Arduino 兼容）、QCD + Expander（4 路分频/倍频 + PW/延迟/swing）
- Noise Engineering Horologic Solum（4HP 主时钟 + 4 输出 + 2/0/4 分频模式）
- Instruo Gloc（4HP，7 输出，spread 分频阵列 + 概率密度掩码 + tap + 存设置）
- ALM Pamela's New Workout / Pro Workout（8 路 BPM 时钟 + 波形 + Euclidean + swing + CV）
- Erica Synths Black VC Clock v2（压控 BPM + 分频/倍频 + shuffle + BPM 显示）
- Bigzun Simply Clock Scaler（4HP，2 输出 /128~x8 + OLED）
- SynthSync（Pico 开源主时钟，8 触发输出，三极管电平转换到 5V）

## 文件

- [`设计决定日志.md`](设计决定日志.md) — 分类、各家实现、芯片、倍频原理、候选方案、待定分叉点（主要文档）
- [`BOM-物料清单.txt`](BOM-物料清单.txt) — 候选物料量级（未冻结）

## 待办

- [x] 新建 Clock 模块目录
- [x] 调研时钟模块类型、各家实现与倍频原理
- [x] 定方向：Pico 纯时钟发生器 + 功能集（Clock In/Run/Reset/CV BPM、0~10V 输出、OLED）
- [ ] 看面板定输出路数与 HP、屏幕尺寸、分频表、CV→BPM 映射
- [ ] 冻结方案，整理正式 BOM
- [ ] 画原理图（作者本人，AI 给对照说明）
- [ ] PCB 布局 + 打样 + 实测

## 协议

- 硬件设计文件：CERN-OHL-S-2.0
- 文档随本仓库
- 参考的第三方设计保留各自出处与许可
