# 第四次作业：磁敏传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含霍尔脉冲测速/里程计算与 LCD1602 显示的 51/STM32 双方案仿真与工程。

- **传感器类型**：磁敏传感器（霍尔测速）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：霍尔传感器、LCD1602 测速/里程显示

## 主要文件索引

- **51 方案**：
  - Proteus 仿真：`第四次/51.pdsprj`
  - Keil 工程：`第四次/4.51.uvproj`
  - 核心源码：`第四次/main.c`
  - 固件与日志：`第四次/Objects/4.hex`、`第四次/Objects/4.build_log.htm`
- **STM32 方案**：
  - Proteus 仿真：`第四次/4.32.pdsprj`
  - Keil 工程：`第四次/4.32/Project.uvprojx`
  - 核心源码：`第四次/4.32/User/main.c`
  - 固件与日志：`第四次/4.32/Objects/Project.hex`、`第四次/4.32/Objects/Project.build_log.htm`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
