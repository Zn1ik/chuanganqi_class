# 第二次作业：压力传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含 MPX4115 气压采样、ADC0832 模数转换与 4 位数码管显示的 51/STM32 双方案仿真与工程。

- **传感器类型**：压力传感器（MPX4115）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：MPX4115、ADC0832、4 位数码管

## 主要文件索引

- **51 方案**：
  - Proteus 仿真：`第二次/51_pro.pdsprj`、`第二次/51.pdsprj`
  - Keil 工程：`第二次/51.uvproj`
  - 核心源码：`第二次/main.c`
  - 固件与日志：`第二次/Objects/51.hex`、`第二次/Objects/51.build_log.htm`
- **STM32 方案**：
  - Proteus 仿真：`第二次/32.pdsprj`
  - Keil 工程：`第二次/2-1 STM32工程模板 - 副本/Project.uvprojx`
  - 核心源码：`第二次/2-1 STM32工程模板 - 副本/User/main.c`
  - 固件与日志：`第二次/2-1 STM32工程模板 - 副本/Objects/Project.hex`、`第二次/2-1 STM32工程模板 - 副本/Objects/Project.build_log.htm`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
