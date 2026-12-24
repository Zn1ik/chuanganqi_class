<#
.SYNOPSIS
编译声敏实验的 AT89C51 和 STM32F103 固件。

.PARAMETER Target
all 编译两种主控，c51 或 stm32 只编译指定的主控。

.PARAMETER Sdcc
SDCC 的可执行文件路径，供 AT89C51 使用。

.PARAMETER ArmBin
ARM GCC 和相关工具所在的 bin 目录，供 STM32F103 使用。

.PARAMETER Diagnostic
生成 Proteus 中实测使用的 STM32 仿真固件，包含 ADC 电平判读和 LCD 诊断信息。

.PARAMETER IgnoreTemperatureCrc
与 Diagnostic 一起使用，额外生成允许有条件接受 CRC 不符温度帧的仿真固件。
#>
param(
    [ValidateSet('all', 'c51', 'stm32')]
    [string]$Target = 'all',
    [string]$Sdcc = 'C:/Program Files/SDCC/bin/sdcc.exe',
    [string]$ArmBin = 'C:/Program Files (x86)/GNU Arm Embedded Toolchain/10 2021.10/bin',
    [switch]$Diagnostic,
    [switch]$IgnoreTemperatureCrc
)

$ErrorActionPreference = 'Stop'
if ($IgnoreTemperatureCrc -and !$Diagnostic) {
    throw 'IgnoreTemperatureCrc requires the STM32 Proteus diagnostic build'
}
# 每次编译使用独立的临时目录，避免汇编文件和链接产物混入源码目录。
$buildRoot = Join-Path ([IO.Path]::GetTempPath()) ('ultrasonic-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $buildRoot | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'common') -Destination $buildRoot -Recurse

if ($Target -in @('all', 'c51')) {
    $source = Join-Path $PSScriptRoot 'AT89C51'
    $work = Join-Path $buildRoot 'AT89C51'
    New-Item -ItemType Directory -Path $work | Out-Null
    Copy-Item -LiteralPath (Join-Path $source 'main.c') -Destination $work
    $previousPath = $env:PATH
    # SDCC 会在 PATH 中查找汇编器等配套工具，结束后恢复环境。
    $env:PATH = "$(Split-Path -Parent $Sdcc);$previousPath"
    Push-Location $work
    try {
        # 按 AT89C51 的 4 KiB 程序空间、128 B 内部 RAM 和无外部 RAM 配置链接。
        & $Sdcc -mmcs51 --model-small --std-sdcc11 --opt-code-size --code-size 4096 --iram-size 128 --xram-size 0 --out-fmt-ihx main.c -o ultrasonic_c51.ihx
        if ($LASTEXITCODE -ne 0) { throw 'AT89C51 build failed' }
        Get-Content -LiteralPath ultrasonic_c51.mem | Select-Object -Last 9
        Copy-Item -LiteralPath ultrasonic_c51.ihx -Destination (Join-Path $source 'ultrasonic_c51.hex') -Force
    } finally {
        Pop-Location
        $env:PATH = $previousPath
    }
}

if ($Target -in @('all', 'stm32')) {
    $source = Join-Path $PSScriptRoot 'STM32F103C8T6'
    $work = Join-Path $buildRoot 'STM32F103C8T6'
    # 直接复用同目录下气敏实验的芯片头文件、启动代码和 Flash 链接脚本。
    $support = Join-Path (Split-Path -Parent $PSScriptRoot) '气敏/STM32F103C8T6'
    New-Item -ItemType Directory -Path $work | Out-Null
    Copy-Item -LiteralPath (Join-Path $source 'main.c') -Destination $work
    foreach ($entry in @('STM32F103C8_FLASH.ld', 'vendor')) {
        Copy-Item -LiteralPath (Join-Path $support $entry) -Destination $work -Recurse
    }
    $flags = @('-mcpu=cortex-m3', '-mthumb', '-std=c11', '-Os', '-ffunction-sections',
        '-fdata-sections', '-Wall', '-Wextra', '-Werror', '-DSTM32F103xB', '-Ivendor/device', '-Ivendor/cmsis')
    $hexName = 'ultrasonic_stm32.hex'
    # 向编译器传递宏以选择诊断分支，每种构建使用独立的 HEX 文件名。
    if ($Diagnostic) {
        $flags += '-DSOUND_DIAGNOSTIC'
        $hexName = 'ultrasonic_stm32_diagnostic.hex'
        if ($IgnoreTemperatureCrc) {
            $flags += '-DSOUND_IGNORE_TEMPERATURE_CRC'
            $hexName = 'ultrasonic_stm32_no_crc.hex'
        }
    }
    Push-Location $work
    try {
        # GCC 生成 ELF 文件，objcopy 再转换为 Proteus 可加载的 Intel HEX。
        & (Join-Path $ArmBin 'arm-none-eabi-gcc.exe') @flags main.c vendor/system_stm32f1xx.c vendor/startup_stm32f103xb.s -T STM32F103C8_FLASH.ld '-Wl,--gc-sections,-Map=ultrasonic_stm32.map' '--specs=nano.specs' '--specs=nosys.specs' -o ultrasonic_stm32.elf
        if ($LASTEXITCODE -ne 0) { throw 'STM32 build failed' }
        & (Join-Path $ArmBin 'arm-none-eabi-objcopy.exe') -O ihex ultrasonic_stm32.elf $hexName
        if ($LASTEXITCODE -ne 0) { throw 'STM32 HEX generation failed' }
        & (Join-Path $ArmBin 'arm-none-eabi-size.exe') ultrasonic_stm32.elf
        if ($LASTEXITCODE -ne 0) { throw 'STM32 size check failed' }
        Copy-Item -LiteralPath $hexName -Destination (Join-Path $source $hexName) -Force
    } finally {
        Pop-Location
    }
}

Write-Output "Build files: $buildRoot"
