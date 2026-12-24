# 第一次作业：温度传感器

[← 返回仓库总览（main 分支）](https://github.com/Zn1ik/chuanganqi_class/tree/main)

## 作业简介

包含 DS18B20 温度采集、LCD1602 显示与 PWM 电机控温的 51/STM32 双方案仿真与工程。

- **传感器类型**：温度传感器（DS18B20）
- **主控方案**：AT89C51 + STM32F103
- **核心器件**：DS18B20、LCD1602、PWM 电机控温

## 主要文件索引

- **51 方案**：
  - Proteus 仿真：`第一次/chuangganqi0917.pdsprj`、`第一次/1006.pdsprj`
  - Keil 工程：`第一次/first.uvproj`
  - 核心源码：`第一次/Listings/main.c`
  - 固件与日志：`第一次/Objects/first.hex`、`第一次/Objects/first.build_log.htm`
- **STM32 方案**：
  - Proteus 仿真：`第一次/1007.pdsprj`
  - Keil 工程：`第一次/2-1 STM32工程模板 - 副本/2-1 STM32工程模板 - 副本/Project.uvprojx`、`第一次/3201/3201.uvprojx`
  - 核心源码：`第一次/2-1 STM32工程模板 - 副本/2-1 STM32工程模板 - 副本/User/main.c`、`第一次/3201/Listings/`
  - 固件与日志：`第一次/2-1 STM32工程模板 - 副本/2-1 STM32工程模板 - 副本/Objects/Project.hex`、`第一次/3201/Objects/3201.hex`
- **辅助资料**：`第一次/程序流程图_mermaid.md`、`第一次/tools/`

> 为保证工程相对路径有效，目录内部保留了原始层级结构；实验报告、备份文件及编译中间产物未纳入版本控制。
