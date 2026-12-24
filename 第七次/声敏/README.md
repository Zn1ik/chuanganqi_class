# 声敏传感器实验 · 超声测距仪

对应教材 §8.5、第 212–216 页和[图 8‑24](IMG_20261210_153451.jpg)。MCU 周期性触发超声模块，测量 Echo 的高电平宽度，用 DS18B20 温度补偿声速。LCD1602 第一行显示距离和状态，第二行显示温度。当前 HEX 的报警条件为**有效距离小于 30.0 cm**。

[调试问题、修复记录与验收状态](调试问题总结.md)

| Proteus 主控 | Program File | 时钟 |
| --- | --- | --- |
| `AT89C51`（DIP40） | [ultrasonic_c51.hex](AT89C51/ultrasonic_c51.hex) | **12 MHz** |
| `STM32F103C8`（LQFP48） | [ultrasonic_stm32_diagnostic.hex](STM32F103C8T6/ultrasonic_stm32_diagnostic.hex) | **内部 HSI 8 MHz**，外部 OSC、OSC32 均可保持 0 |

## 1. 器件选型

| 器件 | 选型与用途 |
| --- | --- |
| 超声模块 | 本机 Proteus 自带 **`SRF04`**，来自 `TRXD.LIB`，用来模拟教材 HC‑SR04 的 Trig/Echo。实物使用 5 V **HC‑SR04** |
| 温度 | **`DS18B20`**，采用 VDD、DQ、GND 三线独立供电。DQ 用 **4.7 kΩ** 上拉 |
| 显示 | **`LM016L`**：LCD1602。用 **`POT-HG` 10 kΩ** 调对比度 |
| 报警 | **`BUZZER`** 5 V 有源型，仿真设置 Operating Voltage = 5 V、Load Resistance = 1 kΩ。51 版用 **`2N3906`**，STM32 版用 **`2N3904`** 驱动 |
| 电平转换 | STM32 用 **`74HCT245`** 将 LCD 和 Trig 的 3.3 V 信号转成 5 V。Echo 单独用 **10 kΩ＋15 kΩ** 分压 |
| 51 最小系统 | **`CRYSTAL`** 12 MHz、22 pF ×2、10 µF、10 kΩ、可选 **`BUTTON`**。P0 用 4.7 kΩ 上拉 ×8 或 8 路共端排阻 |
| 通用 | `RES`、`CAP`、`CAP-ELEC`、电源和地端子。各 IC 的电源旁放 100 nF 去耦 |

SRF04 符号的 **TR、ECHO、VCC、GND** 对应 HC‑SR04 的 **TRIG、ECHO、5V、GND**。双击 SRF04 设置初始距离，运行时用器件上的加减按钮调节。默认 Calibration Factor 为 58 µs/cm。如果你放的是教材同款第三方五脚模型，**IN 接 Trig、OUT 为 Echo**，**RV** 接一只 10 kΩ 电位器的滑片，外端接 5 V 和地。四脚实物和 SRF04 自带模型无需这只电位器。 [HC‑SR04 手册](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf)

共用 LCD 供电为 **VSS（1）→ GND、VDD（2）→ 5 V、VEE（3）→ 对比度电位器滑片**，电位器外端接 5 V 和地，启动时滑片调向地。DS18B20 按符号的 **VCC/VDD、DQ、GND** 接线。TO‑92 实物正面朝向自己、引脚向下时，从左到右为 **GND（1）、DQ（2）、VDD（3）**。 [DS18B20 手册](https://www.analog.com/media/en/technical-documentation/data-sheets/ds18b20.pdf)

## 2. AT89C51 接线

- **VCC（40）和 EA（31）接 5 V，GND（20）接地**。PSEN（29）和 ALE（30）悬空。晶振跨 XTAL1（19）与 XTAL2（18），两端各经 22 pF 到地。
- **RST（9）** 经 10 kΩ 接地，10 µF 正极接 5 V、负极接 RST。可选复位按钮跨接 RST 与 5 V。
- 教材图 8‑24 和第 215 页正文的超声引脚标注有差异，**本版按图 8‑24 接线**。

| 用途 | AT89C51 DIP40 | 接法 |
| --- | --- | --- |
| LCD 数据 | P0.0～P0.7（39、38、37、36、35、34、33、32） | 依次接 D0～D7（7～14），八条线各经 **4.7 kΩ 上拉至 5 V** |
| LCD 控制 | P2.0（21）、P2.1（22）、P2.2（23） | 依次接 RS（4）、RW（5）、E（6） |
| 超声 Trig | **P2.7（28）** | 接 SRF04 的 TR 或 HC‑SR04 的 TRIG/IN |
| 超声 Echo | **P2.6（27）** | 接 SRF04 的 ECHO 或 HC‑SR04 的 ECHO/OUT |
| DS18B20 | **P1.7（8）** | 接 DQ，DQ 经 4.7 kΩ 上拉到 5 V，传感器以 5 V 供电 |
| 蜂鸣器 | **P3.0（10）**，低有效 | 经 4.7 kΩ 接 2N3906 的 B，B 经 10 kΩ 上拉至 5 V。E 接 5 V，C 接蜂鸣器正端，蜂鸣器负端接地 |

## 3. STM32F103C8T6 接线

- **VDD（24、36、48）、VDDA（9）、VBAT（1）接 3.3 V**。VSS（23、35、47）、VSSA（8）接地。5 V 与 3.3 V 共地。在 **Design → Configure Power Rails** 中核对隐藏电源网，MCU 的 VDD 为 3.3 V，74HCT245 的 VCC 为 5 V。
- BOOT0（44）和 PB2/BOOT1（20）分别经 10 kΩ 接地。NRST（7）经 10 kΩ 接 3.3 V，OSC_IN、OSC_OUT 留空。
- 74HCT245 的 VCC（20）、DIR（1）接 5 V，GND（10）、/OE（19）接地。第八路 A 端（9）接地、B 端（11）留空。以下通道按首路的物理脚号对应，有些 Proteus 符号从 `A0/B0` 开始编号。LCD 的 RW（5）接地，D0～D3（7～10）留空。 [STM32F103C8 手册](https://www.st.com/resource/en/datasheet/stm32f103c8.pdf) · [74HCT245 手册](https://www.ti.com/lit/ds/symlink/sn74hct245.pdf)

| STM32 LQFP48 | 74HCT245 输入脚 → 输出脚 | 目的端 |
| --- | --- | --- |
| PB10（21） | 2 → 18 | LCD RS（4） |
| PB11（22） | 3 → 17 | LCD E（6） |
| PB12（25） | 4 → 16 | LCD D4（11） |
| PB13（26） | 5 → 15 | LCD D5（12） |
| PB14（27） | 6 → 14 | LCD D6（13） |
| PB15（28） | 7 → 13 | LCD D7（14） |
| **PA0（10）** | 8 → 12 | 超声 TR/TRIG/IN |

| 用途 | STM32 LQFP48 | 接法 |
| --- | --- | --- |
| 超声 Echo | **PA1（11）** | Echo → **10 kΩ** → PA1，PA1 → **15 kΩ** → GND。Echo 高电平为 5 V 时，PA1 约 3.0 V |
| DS18B20 | **PA2（12）** | 接 DQ，DQ 经 4.7 kΩ 上拉至 **3.3 V**，传感器以 3.3 V 供电 |
| 蜂鸣器 | **PA3（13）**，高有效 | 经 1 kΩ 接 2N3904 的 B，B 经 10 kΩ 下拉到地。E 接地，C 接蜂鸣器负端，蜂鸣器正端接 5 V |

## 4. 仿真验收

1. 将 DS18B20 初始温度设为 **24°C**，将 SRF04 初始距离设为 **100 cm**。上电后 LCD 先以 20°C 计算，约一秒后第二行显示 `T:   24.0C`。LCD 只显示黑块时检查 VEE、LCD 控制与数据线，以及 MCU 是否加载了对应 HEX。
2. 改变 SRF04 距离，检查 `OK`、`NEAR` 与蜂鸣器。SRF04 默认按 58 µs/cm 生成 Echo，程序按当前温度重新换算，因此 LCD 与模型面板距离会有小幅差异。报警以 **LCD 显示的距离** 为准。
3. 断开超声模块的 Echo，再把 MCU 的 Echo 输入端接地，可模拟无回波。断开 DS18B20 的 DQ 时，保留 MCU 一侧的 4.7 kΩ 上拉，C51 LCD 会显示 `T: -- (20C used)`，STM32 会显示对应的温度诊断状态。两版均以 20°C 继续计算距离。

| 输入条件 | LCD 预期 | 蜂鸣器 |
| --- | --- | --- |
| SRF04 100 cm，DS18B20 24°C | 距离约 **101 cm**，`OK` | 停 |
| SRF04 20 cm，DS18B20 24°C | 距离约 **20 cm**，`NEAR` | 响 |
| SRF04 从 29 cm 调到 31 cm | 经过 30.0 cm 报警线，比较 LCD 读数 | 响 → 停 |
| 保持 SRF04 100 cm，温度从 14°C 调到 26°C | 距离约从 **99.4 cm** 变为 **101.5 cm** | 停 |
| Echo 持续为低 | C51 显示 `D: NO ECHO`，STM32 显示 `D: NO RISE` | 停 |

调试时用示波器看 Trig 和 Echo。Trig 高电平至少 10 µs，触发间隔超过 80 ms。SRF04 设为 100 cm 时 Echo 高电平约 5.8 ms。STM32 可同时查看分压前后的幅度。没有 Echo 上升沿或 Echo 超时会结束当次测量。

## 5. 补偿与编译

两版按教材计算 `v = 334.1 + 0.61 × T`（m/s），再以 `距离 = v × Echo高电平时间 / 2` 换算成距离。用于补偿的温度限制在 14–26°C，LCD 显示 DS18B20 的实际读数。程序校验 DS18B20 的温度帧 CRC。启动、无应答或 CRC 错误时，用 20°C 暂代，并在 LCD 上标出。默认报警距离由 [range_monitor.h](common/range_monitor.h) 中的 `ALARM_MM` 给出。

在课程目录执行 `& './声敏/build.ps1' -Target stm32 -Diagnostic` 重编译当前 STM32 仿真固件，或执行 `& './声敏/build.ps1' -Target c51` 重编译 C51 固件。51 版用 SDCC，STM32 版用 ARM GCC，复用同一工作区气敏实验的 ST 启动文件和链接脚本。
