# 第三次作业：光敏传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含光敏电阻光照采样、ADC0831 模数转换与共阴极数码管显示的 51/STM32 双方案仿真、工程与截图。

- **传感器类型**：光敏传感器（光敏电阻）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：光敏电阻、ADC0831、共阴极数码管（含电路/仿真截图）

## 主要文件索引

- **51 方案**：
  - Proteus 仿真：`第三次/3.51.pdsprj`
  - Keil 工程：`第三次/3.51代码/3.51.uvproj`
  - 核心源码：`第三次/3.51代码/main.c`
  - 固件与日志：`第三次/3.51代码/Objects/3.hex`、`第三次/3.51代码/Objects/3.build_log.htm`
- **STM32 方案**：
  - Proteus 仿真：`第三次/3.32.pdsprj`
  - Keil 工程：`第三次/3.32/Project.uvprojx`
  - 核心源码：`第三次/3.32/User/main.c`
  - 固件与日志：`第三次/3.32/Objects/Project.hex`、`第三次/3.32/Objects/Project.build_log.htm`
- **电路与仿真截图**：`第三次/51电路图.png`、`第三次/51仿真结果.png`、`第三次/32电路图.png`、`第三次/32仿真结果.png`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
