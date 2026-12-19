# Output模块

Eurorack 的**收尾/出声模块**：**立体声平衡线路输出 + 耳机监听 + 可当简易 mixer**，
纯模拟、±12V、16pin。把多路 10Vpp 音频求和后，既能平衡地送去声卡/调音台/PA，
又能直接戴耳机听。

> **状态：立项 / 需求梳理（2026-11-26），方案未冻结。**
> 详细决定、方案对比和待办见 [`设计决定日志.md`](设计决定日志.md)，
> 候选物料见 [`BOM-物料清单.txt`](BOM-物料清单.txt)。按仓库约定，EDA 文件需作者确认后再动。
> 三个待拍板分叉：路由方案 A/B、耳机放大（运放 vs 专用芯片）、平衡驱动（运放 vs THAT1646/DRV134）。

## 功能

- **混音**：4 路单声道输入 + 1 组立体声输入（L/R），可替代小 mixer。
- **立体声平衡线路输出**：TRS 或 XLR（待定），可接录音接口/调音台/PA。
- **耳机输出**：能推 32~300Ω 耳机（放大方案待定）。
- **主音量**；耳机音量可独立或联动（待定）。
- 输入 10Vpp，输入阻抗 ≈100k，保护沿用仓库习惯（1k + BAT54S）。
- 纯模拟，无 MCU，无固件。
- ±12V，16pin 总线。

## 待定

- 路由方案：A（单声道汇总 + Pan 双联，面板省） vs B（每通道独立 Pan，更宽）。
- 耳机放大：运放直推（只用 ±12V） vs 专用芯片（TPA6120A2 等；单电源款可能需 +5V）。
- 平衡输出：运放阻抗平衡 vs THAT1646 / DRV134；插座 TRS vs XLR。
- 面板宽度（目标 8~12HP）、材料、是否加电平 LED。

## 路由（方案 A 示意）

```
4× 单声道 ─ Level ─┐
                   ├─ 单声道求和 ─ Pan(双联) ─┬─ L 总线
立体声 L/R ─ Level ─┴─(L→L, R→R 直通) ────────┴─ R 总线
                                                   └─ Master 音量 → 平衡输出 / 耳机
```

## 电平

| 信号 | 电平 |
| --- | --- |
| 音频输入 | 10Vpp（±5V），Eurorack 标准 |
| 平衡线路输出 | 差分可调，名义 +4dBu ~ 10Vpp（待定；注意差分≈2×单端） |
| 耳机输出 | 按耳机负载，够响即可 |
| 电源 | +12V / −12V（16pin） |

## 文件

- [`设计决定日志.md`](设计决定日志.md) — 需求、路由方案、平衡/耳机方案对比、待办（主要文档）
- [`BOM-物料清单.txt`](BOM-物料清单.txt) — 候选物料（未冻结）

## 待办

- [x] 新建 Output 模块目录
- [x] 定大方向：立体声平衡输出 + 耳机 + 简易 mixer，纯模拟
- [ ] 定路由方案 A / B
- [ ] 查专用耳放芯片价格 → 定耳机路线
- [ ] 定平衡输出方案与插座（TRS/XLR）
- [ ] 定面板宽度与材料
- [ ] 冻结方案，整理正式 BOM
- [ ] 画原理图（作者本人，AI 给对照说明）
- [ ] PCB 布局 + 打样 + 实测

## 协议

- 硬件设计文件：CERN-OHL-S-2.0
- 文档随本仓库
- 参考的第三方设计保留各自出处与许可

---

## English summary

A **stereo output + headphone + simple-mixer** module for Eurorack. It sums four mono
inputs plus one stereo (L/R) input, then drives a **balanced stereo line output**
(TRS/XLR) and a **headphone output**, all pure analog on ±12V. Input level, master
volume, and an optional pan. Status: project started, design not frozen (2026-11-26);
routing scheme, headphone amp (op-amp vs dedicated IC), and balanced driver
(op-amp vs THAT1646/DRV134) are still open.
