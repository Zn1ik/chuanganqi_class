# 第七次作业：声敏/超声波测距传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含超声波测距（SRF04/HC-SR04）、DS18B20 温度补偿声速、LCD1602 显示与蜂鸣器报警的 51/STM32 多版本仿真与工程。

- **传感器类型**：声敏/超声波测距传感器（HC-SR04/SRF04）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：SRF04/HC-SR04、DS18B20 温度补偿、LCD1602、蜂鸣器报警

## 主要文件索引

- **51 方案（Keil C51）**：
  - Proteus 仿真：`第七次/8.51.pdsprj`
  - Keil 工程：`第七次/8.51/8.51.uvproj`
  - 核心源码：`第七次/8.51/main.c`
  - 固件与日志：`第七次/8.51/Objects/8.hex`、`第七次/8.51/Objects/8.build_log.htm`
- **STM32 方案（Keil MDK）**：
  - Proteus 仿真：`第七次/8.32.pdsprj`、`第七次/32声敏(2)/32声敏/新工程.pdsprj`
  - Keil 工程：`第七次/8.32/Project.uvprojx`、`第七次/32声敏(2)/32声敏/32/Project.uvprojx`
  - 核心源码：`第七次/8.32/User/main.c`、`第七次/32声敏(2)/32声敏/32/User/main.c`
  - 固件与日志：`第七次/8.32/Objects/Project.hex`、`第七次/32声敏(2)/32声敏/32/Objects/Project.hex`
- **声敏独立双平台版本（SDCC + ARM-GCC）**：
  - 说明文档：`第七次/声敏/README.md`、`第七次/声敏/调试问题总结.md`
  - 仿真与源码：`第七次/声敏/AT89C51.pdsprj`、`第七次/声敏/STM32F103.pdsprj`、`第七次/声敏/AT89C51/main.c`、`第七次/声敏/STM32F103C8T6/main.c`、`第七次/声敏/common/range_monitor.h`
  - 构建脚本：`第七次/声敏/build.ps1`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
