# 第六次作业：湿敏/温湿度传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含 SHT10 温湿度采集、LCD1602 显示与阈值指示灯控制的 51/STM32 双方案仿真与工程。

- **传感器类型**：湿敏/温湿度传感器（SHT10）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：SHT10、LCD1602、温湿度阈值指示

## 主要文件索引

- **51 方案**：
  - Proteus 仿真：`第六次/7.51.pdsprj`
  - Keil 工程：`第六次/7.51/7.51.uvproj`
  - 核心源码：`第六次/7.51/main.c`
  - 固件与日志：`第六次/7.51/Objects/7.hex`、`第六次/7.51/Objects/7.build_log.htm`
- **STM32 方案**：
  - Proteus 仿真：`第六次/7.32/7.32.1.pdsprj`、`第六次/7.32/7.32.pdsprj`
  - Keil 工程：`第六次/7.32/32/Project.uvprojx`
  - 核心源码：`第六次/7.32/32/User/main.c`
  - 固件与日志：`第六次/7.32/32/Objects/Project.hex`、`第六次/7.32/32/Objects/Project.build_log.htm`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
