# 理工传感器与应用课程

本仓库用于整理并存档「传感器与应用」课程实践作业的 **51 / STM32 仿真电路与源码工程**。

## 仓库架构

仓库采用「**一个分支一次作业**」的组织方式：

- `main` 分支：仅保留课程总览说明（本文件）与 `.gitignore`。
- `第一次`～`第七次` 分支：每个分支相互独立，仅存放对应一次作业的源码、工程文件、Proteus 仿真电路与编译产物（`.hex`、`*.build_log.htm`）。

## 作业分支导航

| 分支（点击跳转） | 传感器类型 | 主控方案 | 核心器件与主要内容 |
| --- | --- | --- | --- |
| [第一次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E4%B8%80%E6%AC%A1) | 温度传感器（DS18B20） | AT89C51 + STM32F103 | DS18B20、LCD1602、PWM 电机控温 |
| [第二次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E4%BA%8C%E6%AC%A1) | 压力传感器（MPX4115） | AT89C51 + STM32F103 | MPX4115、ADC0832、4 位数码管 |
| [第三次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E4%B8%89%E6%AC%A1) | 光敏传感器（光敏电阻） | AT89C51 + STM32F103 | 光敏电阻、ADC0831、共阴极数码管（含电路/仿真截图） |
| [第四次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E5%9B%9B%E6%AC%A1) | 磁敏传感器（霍尔测速） | AT89C51 + STM32F103 | 霍尔传感器、LCD1602 测速/里程显示 |
| [第五次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E4%BA%94%E6%AC%A1) | 气敏传感器（CH4 检测） | AT89C51 + STM32F103 | CH4 气敏检测、ADC0808/片内 ADC、LCD1602、声光报警 |
| [第六次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E5%85%AD%E6%AC%A1) | 湿敏/温湿度传感器（SHT10） | AT89C51 + STM32F103 | SHT10、LCD1602、温湿度阈值指示 |
| [第七次](https://github.com/Zn1ik/chuanganqi_class/tree/%E7%AC%AC%E4%B8%83%E6%AC%A1) | 声敏/超声波测距传感器（HC-SR04/SRF04） | AT89C51 + STM32F103 | SRF04/HC-SR04、DS18B20 温度补偿、LCD1602、蜂鸣器报警 |

## 开发与仿真环境

- **电路仿真**：Proteus（`*.pdsprj`）
- **51 单片机工程**：Keil C51（`*.uvproj`），第七次 `声敏/` 版本另支持 SDCC
- **STM32 工程**：Keil MDK-ARM（`*.uvprojx`），第七次 `声敏/` 版本另支持 ARM-GCC

## 获取指定作业

```bash
# 仅克隆某一次作业（以第一次为例）
git clone -b 第一次 --single-branch https://github.com/Zn1ik/chuanganqi_class.git

# 或克隆仓库后切换到指定作业分支
git fetch origin
git checkout 第七次
```

## 说明

- 为保持仓库整洁并避免个人隐私信息上传，仓库已通过 `.gitignore` 过滤实验报告（`*.docx`、`*.pdf`）、冗余压缩包（`*.rar`、`*.zip`）、Proteus 备份与工作区（`*.pdsbak`、`*.workspace`）、Keil 界面配置（`*.uvgui*`）以及编译中间产物。
- 各作业目录内部保留原始子目录层级，以确保 Keil 工程与 Proteus 仿真文件中的相对路径正常有效。
