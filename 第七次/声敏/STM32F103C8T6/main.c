/* STM32F103C8T6 超声测距和温度补偿。使用 8 MHz HSI，SysTick 提供微秒级时间基准。 */
/* 阅读顺序建议从文件末尾的 main 开始。先看硬件初始化，再跳到 common/range_monitor.h 的 monitor_run。
 * 测距时，measure_echo 只负责测时间，共用层的 distance_mm 把时间和温度换算成毫米。
 * 测温时，共用层决定发送哪些命令，本文件的 onewire 系列函数负责让 PA2 产生对应的电平变化。
 * 两个传感器各用自己的信号线。温度影响声速计算，读取温度不会触发超声波。 */
#include "stm32f1xx.h"

/* 共用代码用 ROM 标记常量字符串。STM32 的普通 const 即可，因此这里将 ROM 定义为空。 */
#define ROM
/* PA0 输出 Trig，PA1 读分压后的 Echo，PA2 接 DS18B20 的 DQ，PA3 控制蜂鸣器。 */
/* 1u 表示无符号整数 1。左移 n 位得到只选中第 n 位的掩码。例如 DQ = 0b0100，选中 PA2。
 * 这些掩码用于读写引脚电平。配置引脚模式时每脚占四位，因此 PA2 的配置要左移 2 × 4 = 8 位。 */
#define TRIG (1u << 0)
#define ECHO (1u << 1)
#define DQ (1u << 2)
#define BUZZER (1u << 3)
/* LCD 使用 4 位总线。PB10、PB11 接 RS、E，PB12～PB15 对应 D4～D7。 */
#define LCD_RS (1u << 10)
#define LCD_E (1u << 11)
#define LCD_DATA (15u << 12)

/* 编译前，预处理器根据宏是否已定义选择一段代码。build.ps1 的 -Diagnostic 参数会定义此宏。
 * 即使宏的值写成 0，#ifdef 仍然成立。要编译普通版需去掉该定义。
 * 诊断版同时启用 ADC 判电平和 LCD 故障提示。放宽温度 CRC 检查另由 SOUND_IGNORE_TEMPERATURE_CRC 控制。 */
#ifdef SOUND_DIAGNOSTIC
/* Proteus 工程使用这一构建分支。两行状态文字分别供测距和温度显示使用。 */
static const char *echo_status;
static const char *temperature_status = "T: WAIT";
static char temperature_crc_status[] = "T:0000 C:00/00";
/* 这两个宏只让指针指向新的提示文字。真正写 LCD 的工作留给共用层，避免在测量脉宽时刷新屏幕。 */
#define ECHO_STATUS(message) (echo_status = (message))
#define TEMPERATURE_STATUS(message) (temperature_status = (message))
#define TRIGGER_US 25u
/* CRL 每四位对应一个引脚，从低到高为 PA0～PA3。0x2 为推挽输出，0x0 为模拟输入。 */
#define PORT_A_MODE 0x2002u
#define RESET_LOW_US 540u
#define READ_LOW_US 4u
#define READ_SAMPLE_US 11u
#else
/* 通用构建通过 GPIO 输入寄存器读电平。PA1 为浮空输入，PA2 为开漏输出。 */
#define ECHO_STATUS(message) ((void)0)
#define TRIGGER_US 12u
#define PORT_A_MODE 0x2642u
#define RESET_LOW_US 490u
#define READ_LOW_US 2u
#define READ_SAMPLE_US 12u
#endif

/**
 * @name elapsed_ticks
 * @description 将起始计数减去当前计数，得到经过的 SysTick 节拍数。SysTick 向下计数，取低 24 位可以处理一次回绕。计时区间须短于一个完整计数周期。
 * @param start 开始计时时保存的 SysTick->VAL。
 * @return 经过的节拍数，8 MHz 下每 8 个节拍对应 1 µs。
 */
static inline uint32_t elapsed_ticks(uint32_t start)
{
    /* 例如从 100 数到 76，经过 24 拍，即 3 µs。跨零时，从 2 到 1、0、0xFFFFFF，共经过 3 拍。
     * 无符号减法后只保留低 24 位，第二个例子也得到 3。若已转满一圈，单靠这两个读数无法判断圈数。 */
    return (start - SysTick->VAL) & 0xFFFFFFu;
}

/**
 * @name delay_us
 * @description 把微秒换算为 SysTick 节拍数，循环等待直到达到目标。调用期间处理器停留在该循环。
 * @param microseconds 等待的微秒数，换算后的节拍数须小于 2²⁴。
 */
static inline void delay_us(unsigned int microseconds)
{
    uint32_t start = SysTick->VAL;
    /* 这里的空循环会反复读取硬件计数器。以 delay_us(10) 为例，经过至少 80 拍才退出。
     * 判断条件、调用函数和操作 GPIO 都会耗时，所以实际引脚脉宽可能略长于设定值。 */
    while (elapsed_ticks(start) < microseconds * 8u) { }
}

#ifdef SOUND_DIAGNOSTIC
static unsigned char adc_ready;

/**
 * @name adc_init
 * @description 为 Proteus 仿真版启动 ADC1，复位校准并重新校准，再打开规则通道的软件触发。两次校准等待各有约 1 ms 的上限，全部成功后置位 adc_ready。
 */
static void adc_init(void)
{
    uint32_t start;
    /* RCC 管理外设时钟。用 
     * = 只打开 ADC1 的时钟，保留已开启的 GPIO 时钟。
     * 随后读回寄存器，让时钟使能生效。(void) 表示只需要这次读取，无需保存读数。
     * ADON 让 ADC 上电。先等 10 µs，再开始校准。 */
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;
    ADC1->CR2 = ADC_CR2_ADON;
    delay_us(10);
    /* 先清除旧校准值，再启动本次校准。硬件完成操作后会自行清除对应位。 */
    ADC1->CR2 |= ADC_CR2_RSTCAL;
    start = SysTick->VAL;
    while ((ADC1->CR2 & ADC_CR2_RSTCAL) && elapsed_ticks(start) < 8000u) { }
    /* 循环可能因硬件完成或等待超时而退出。再次检查标志位，若仍为 1 就提前返回。
     * adc_ready 是静态变量，初始为 0。只有两步都成功才会在函数末尾设为 1。 */
    if (ADC1->CR2 & ADC_CR2_RSTCAL) return;
    ADC1->CR2 |= ADC_CR2_CAL;
    start = SysTick->VAL;
    while ((ADC1->CR2 & ADC_CR2_CAL) && elapsed_ticks(start) < 8000u) { }
    if (ADC1->CR2 & ADC_CR2_CAL) return;
    /* EXTSEL 三位置 1 选择软件启动源，EXTTRIG 允许该触发源。每次转换由 pin_high 写 SWSTART 发起。 */
    ADC1->CR2 |= ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG;
    adc_ready = 1;
}

/**
 * @name pin_high
 * @description 切换 ADC1 的单次采样通道，启动转换并等待结果。用约 1.50 V 阈值把模拟读数判定为高低电平。采样超时后清除 adc_ready，供上层报告错误。
 * @param channel ADC1 通道号。通道 1 对应 PA1 的 Echo，通道 2 对应 PA2 的 DQ。
 * @return 采样值达到阈值时返回 1，低于阈值、ADC 未就绪或转换超时时返回 0。
 */
static unsigned char pin_high(unsigned int channel)
{
    uint32_t start;
    if (!adc_ready) return 0;
    /* 规则转换序列只有一个通道，SQR3 的第一项决定本次采样的引脚。 */
    ADC1->SQR3 = channel;
    /* 先清掉上一次转换的状态，再启动新转换。EOC 为 1 表示结果已经写入 DR。
     * 400 拍对应 50 µs。超时返回的 0 与真实低电平相同，因此还要通过 adc_ready 识别故障。 */
    ADC1->SR = 0;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    start = SysTick->VAL;
    while (!(ADC1->SR & ADC_SR_EOC))
        if (elapsed_ticks(start) > 400u) {
            adc_ready = 0;
            return 0;
        }
    /* 12 位 ADC 的读数范围是 0～4095。按 3.3 V 满量程估算，1.50 / 3.30 × 4095 ≈ 1861.36。
     * 取第一个达到阈值的整数 1862。比如 Echo 经 10 kΩ 串联和 15 kΩ 下拉分压后，5 V 变为约 3 V，判为高。 */
    return ADC1->DR >= 1862u;  /* 按 3.30 V 参考电压换算，1862 约等于 1.50 V。 */
}
#define ECHO_HIGH() pin_high(1)
#define DQ_HIGH() pin_high(2)
#else
/* 普通版读取 IDR 的实际引脚状态。与掩码按位相与可忽略其他引脚，再用 != 0 把结果统一为 0 或 1。 */
#define ECHO_HIGH() ((GPIOA->IDR & ECHO) != 0)
#define DQ_HIGH() ((GPIOA->IDR & DQ) != 0)
#endif

/**
 * @name gpio_init
 * @description 打开 GPIOA、GPIOB 的时钟，先设定输出锁存值，再配置端口模式。PA0 输出触发脉冲，PA3 控制报警，PB10～PB15 驱动 LCD。
 */
static void gpio_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN;
    (void)RCC->APB2ENR;
    /* BSRR 的位 0～15 用于置 1，位 16～31 用于清 0。这里预置 PA2 为 1，清除 PA0、PA1、PA3 的输出锁存值。
     * 先设锁存值再切模式，可让 Trig 和蜂鸣器从低电平开始。PA1 配成输入后，外部 Echo 决定其电平。 */
    GPIOA->BSRR = DQ | ((TRIG | ECHO | BUZZER) << 16);
    /* 保留 PA4～PA7 的原配置，只配置 PA0～PA3。 */
    /* 从右往左读十六进制数，每一位依次对应 PA0、PA1、PA2、PA3。四位中高两位为 CNF，低两位为 MODE。
     * 诊断版 0x2002 → PA0 推挽、PA1 模拟输入、PA2 模拟输入、PA3 推挽。
     * 普通版 0x2642 → PA0 推挽、PA1 浮空输入、PA2 开漏、PA3 推挽。两种输出的速度档均为 2 MHz。 */
    GPIOA->CRL = (GPIOA->CRL & 0xFFFF0000u) | PORT_A_MODE;
    GPIOB->BRR = LCD_RS | LCD_E | LCD_DATA;
    /* CRH 从 PB8 起每四位配置一脚。保留 PB8、PB9，PB10～PB15 设为推挽输出。 */
    GPIOB->CRH = (GPIOB->CRH & 0xFFu) | 0x22222200u;
}

/**
 * @name lcd_nibble
 * @description 把参数的低四位送到 PB12～PB15。通过一次 BSRR 写入同时更新四根数据线，再产生 E 脉冲，让 LCD 锁存半字节。
 * @param nibble 待发送的半字节，使用其低四位。
 */
static void lcd_nibble(unsigned char nibble)
{
    /* 例如发送 0xA，左移后得到 0xA000。PB15～PB12 应为 1010。
     * LCD_DATA ^ data 得到 0x5000，选出需要清零的 PB14 和 PB12。其余引脚保持原状。 */
    uint32_t data = (uint32_t)(nibble & 15u) << 12;
    /* BSRR 低半字把需要为 1 的位拉高，高半字把本次剩余的数据位拉低。 */
    GPIOB->BSRR = data | ((LCD_DATA ^ data) << 16);
    delay_us(2);
    /* 数据稳定后拉高 E，再拉低 E。LCD 在 E 的下降沿接收本次的四位数据。 */
    GPIOB->BSRR = LCD_E;
    delay_us(2);
    GPIOB->BRR = LCD_E;
}

/**
 * @name lcd_write
 * @description 根据 is_data 设置 RS，依次发送高四位和低四位。两次 E 脉冲组装成一个完整字节，发送后等待 LCD 执行。
 * @param value 指令码或字符编码。
 * @param is_data 为 0 时写指令，为非 0 时写字符。
 */
static void lcd_write(unsigned char value, unsigned char is_data)
{
    /* 例如显示字符 A，RS 置 1，字符编码 0x41 分两次发送。第一次右移得到 4，第二次由 lcd_nibble 取出 1。
     * R/W 接地时无法读取忙标志，普通写操作后固定等待 60 µs。清屏等慢指令还需要额外等待。 */
    GPIOB->BSRR = is_data ? LCD_RS : LCD_RS << 16;
    lcd_nibble(value >> 4);
    lcd_nibble(value);
    delay_us(60);
}

/**
 * @name lcd_init
 * @description 等待 LCD 上电稳定，通过三次 0x3 半字节同步接口状态，再用 0x2 切换到 4 位传输，最后发 0x28 配置双行显示。
 */
static void lcd_init(void)
{
    /* 上电时主机还不能确定 LCD 正在等高四位还是低四位，因此先单独发送半字节来同步。
     * 最后的 0x28 已按完整字节发送，其中 DL=0 选四位接口，N=1 选双行，F=0 选 5×8 点阵。 */
    delay_us(40000);
    lcd_nibble(3);
    delay_us(5000);
    lcd_nibble(3);
    delay_us(200);
    lcd_nibble(3);
    delay_us(200);
    lcd_nibble(2);
    delay_us(200);
    lcd_write(0x28, 0);
}

/**
 * @name set_alarm
 * @description 更新高电平有效的 PA3 蜂鸣器控制信号。使用 BSRR 的低半字置位，高半字复位。
 * @param on 为非 0 时输出高电平，为 0 时输出低电平。
 */
static void set_alarm(unsigned char on)
{
    /* 例如 on 为 0 时写入的是第 19 位（3 + 16），只清 PA3，不会改变同一端口上的 Trig 和 DQ。 */
    GPIOA->BSRR = on ? BUZZER : BUZZER << 16;
}

/**
 * @name measure_echo
 * @description 检查 Echo 的空闲电平后发出 Trig 脉冲。先等到 Echo 上升沿，再对高电平计时，下降后返回脉宽。等待上升沿和等待下降沿分别设有 30 ms 超时。
 * @return 回波高电平的微秒数。输入未就绪、空闲时为高或等待超时时返回 0。
 */
static unsigned int measure_echo(void)
{
    uint32_t start;
#ifdef SOUND_DIAGNOSTIC
    if (!adc_ready) {
        ECHO_STATUS("D: ADC ERROR");
        return 0;
    }
#endif
    /* 新一轮触发前应看到低电平。如果此时已经为高，就无法确定这个脉冲从何时开始，放弃本轮。 */
    if (ECHO_HIGH()) {
        ECHO_STATUS("D: ECHO HIGH");
        return 0;
    }

    /* PA0 先置高再清零，通知模块发射一次。诊断版保持约 25 µs，普通版约 12 µs。
     * 时间顺序为 Trig 脉冲 → 等待 Echo 变高 → Echo 保持高电平 → Echo 变低。只有中间的高电平宽度用于测距。 */
    GPIOA->BSRR = TRIG;
    delay_us(TRIGGER_US);
    GPIOA->BRR = TRIG;

    /* 超声回波的上升沿是脉宽计时起点。等待回波到来的时间不计入距离。 */
    start = SysTick->VAL;
    while (!ECHO_HIGH())
        if (elapsed_ticks(start) >= 30000u * 8u) {
            ECHO_STATUS("D: NO RISE");
            return 0;
        }
    /* 再次保存起点，丢掉触发后等待上升沿的时间。这里通过循环采样判断电平，检测边沿会有采样延迟。 */
    start = SysTick->VAL;
    while (ECHO_HIGH())
        if (elapsed_ticks(start) >= 30000u * 8u) {
            ECHO_STATUS("D: NO FALL");
            return 0;
        }
    /* 记录脉宽异常时的备用提示。有效脉宽会由共用代码转换并显示为距离。 */
    ECHO_STATUS("D: WIDTH ERROR");
    /* 8 拍为 1 µs，先加半个单位再做整数除法实现四舍五入。例如 8004 拍即 1000.5 µs，返回 1001。
     * 共用层只接受 100～25000 µs。若脉宽在有效范围内，屏幕显示距离，备用提示不会出现。 */
    return (elapsed_ticks(start) + 4u) / 8u;
}

/**
 * @name onewire_drive_low
 * @description 让 PA2 主动将 DQ 拉低。仿真版在输出锁存值置低后切换到输出模式，通用版使用已配置的开漏输出。
 */
static inline void onewire_drive_low(void)
{
    /* 诊断版的 PA2 此时通常为输入。先把输出锁存值清零，再把 CRL 的第 11～8 位改为 0010。
     * 这样切为推挽输出的瞬间就输出低电平，避免主机主动输出高电平时传感器也在拉低总线。 */
    GPIOA->BRR = DQ;
#ifdef SOUND_DIAGNOSTIC
    GPIOA->CRL = (GPIOA->CRL & ~(0xFu << 8)) | (2u << 8);
#endif
}

/**
 * @name onewire_release
 * @description 停止驱动 DQ。仿真版将 PA2 切回模拟输入，通用版将开漏输出锁存位置高。此后总线由 4.7 kΩ 电阻上拉，传感器可以拉低。
 */
static inline void onewire_release(void)
{
#ifdef SOUND_DIAGNOSTIC
    /* 0xF 左移 8 位选中 PA2 的四个配置位，取反后再做按位与，只清这四位。0000 表示模拟输入。
     * 此时 PA2 不再驱动总线，ADC 可以观察到由上拉电阻和 DS18B20 共同决定的电压。 */
    GPIOA->CRL &= ~(0xFu << 8);
#else
    /* 普通版的 PA2 是开漏输出。写 1 关闭内部下拉通路，外部电阻才有机会将 DQ 拉高。 */
    GPIOA->BSRR = DQ;
#endif
}

/**
 * @name onewire_reset
 * @description 先确认 DQ 空闲为高，再发送复位低脉冲并释放总线。DS18B20 通过低电平应答宣告在线，随后应释放总线。仿真版分别等待应答开始和结束。
 * @return 检测到应答且总线恢复时返回 1，否则返回 0。
 */
static unsigned char onewire_reset(void)
{
#ifdef SOUND_DIAGNOSTIC
    uint32_t released;
#else
    unsigned char present;
#endif
#ifdef SOUND_DIAGNOSTIC
    if (!adc_ready) {
        TEMPERATURE_STATUS("T: ADC ERROR");
        return 0;
    }
#endif
    /* 复位前先检查空闲状态。若 DQ 一直为低，后续就分不清传感器应答和总线故障。 */
    if (!DQ_HIGH()) {
#ifdef SOUND_DIAGNOSTIC
        TEMPERATURE_STATUS("T: DQ LOW");
#endif
        return 0;
    }
    onewire_drive_low();
    /* 主机保持低电平约 540 µs（诊断版）或 490 µs（普通版），然后让出总线，等待传感器应答。 */
    delay_us(RESET_LOW_US);
    onewire_release();
#ifdef SOUND_DIAGNOSTIC
    /* 以主机释放 DQ 后保存的时刻为共同起点。下面的 80、320、480 µs 都从这里算起，不能相加。
     * 例如第 40 µs 检测到低、第 180 µs 恢复高，最后还需等待约 300 µs 才能发命令。 */
    released = SysTick->VAL;
    /* DS18B20 在主机释放总线后先等待一段时间，再通过拉低 DQ 发送应答。 */
    delay_us(15);
    while (DQ_HIGH()) {
        if (elapsed_ticks(released) >= 80u * 8u) {
            TEMPERATURE_STATUS("T: NO PRESENCE");
            return 0;
        }
    }
    /* 观察到应答低电平后，还要确认传感器释放了总线。 */
    while (!DQ_HIGH()) {
        if (elapsed_ticks(released) >= 320u * 8u) {
            TEMPERATURE_STATUS("T: DQ LOW");
            return 0;
        }
    }
    /* 补足复位释放后的等待时间，再允许上层发送 1-Wire 命令。 */
    while (elapsed_ticks(released) < 480u * 8u) { }
    return 1;
#else
    /* 普通版在释放后约 66 µs 采样一次，读到低就记为有应答。再等 420 µs 检查 DQ 是否恢复高。
     * 诊断版在时间窗口内连续观察，减少因单次采样错过仿真应答的情况。 */
    delay_us(66);
    present = !DQ_HIGH();
    delay_us(420);
    return DQ_HIGH() ? present : 0;
#endif
}

/**
 * @name onewire_write_bit
 * @description 生成一个 1‑Wire 写时隙。写 1 只拉低约 6 µs，写 0 拉低约 65 µs，剩余时间释放总线。
 * @param value 要发送的位，0 表示写 0，非 0 表示写 1。
 */
static void onewire_write_bit(unsigned char value)
{
    onewire_drive_low();
    /* 每一位都由主机先拉低。传感器在写时隙中采样，主机通过控制释放时刻决定它读到什么。
     * 写 1 时拉低 6 µs 就释放，上拉电阻使总线回高。写 0 时持续拉低 65 µs，覆盖采样时间。
     * 释放后分别等待 65 µs 或 5 µs，让下一位有独立的起始下降沿。 */
    delay_us(value ? 6u : 65u);
    onewire_release();
    delay_us(value ? 65u : 5u);
}

/**
 * @name onewire_read_bit
 * @description 先短暂拉低 DQ 发起读时隙，再释放并按构建版本的采样延时读取总线。采样后留出时间以完成当前时隙。
 * @return 采样到 DQ 为高时返回 1，为低时返回 0。
 */
static unsigned char onewire_read_bit(void)
{
    unsigned char value;
    uint32_t start;
    onewire_drive_low();
    start = SysTick->VAL;
    /* ① 主机刚拉低 DQ 就保存了 start。即使要读 1，也必须先产生这个下降沿，通知传感器发送下一位。
     * ② 诊断版约 4 µs 后释放，普通版约 2 µs 后释放。此时主机停止拉低，传感器可以控制数据线。 */
    delay_us(READ_LOW_US);
    onewire_release();
    /* ③ 仍然使用最初的 start。诊断版等到第 11 µs，前面的 4 µs 已经算在内，理想情况下还剩约 7 µs。
     * 如果切换引脚等操作已经消耗了部分时间，循环只等待剩余时间。普通版的目标是第 12 µs。 */
    while (elapsed_ticks(start) < READ_SAMPLE_US * 8u) { }
    /* ④ 传感器继续拉低表示 0，传感器放开、上拉电阻使 DQ 回高表示 1。
     * 诊断版到达目标时刻才调用 pin_high(2) 启动 ADC，转换本身也耗时。普通版直接读取 PA2 的 IDR 位。 */
    value = DQ_HIGH();
    /* ⑤ 结果已保存在 value 中。再等 55 µs 让当前时隙结束，即使 DQ 随后回高，刚才读到的 0 仍然是 0。 */
    delay_us(55);
    return value;
}

#ifdef SOUND_DIAGNOSTIC
/**
 * @name hex_byte
 * @description 把一个字节拆成两个半字节，查表得到两个大写十六进制字符。
 * @param output 指向至少可写两个字节的位置。函数只写两个字符，结束符由调用方管理。
 * @param value 要转换的字节。
 */
static void hex_byte(char *output, unsigned char value)
{
    static const char digits[] = "0123456789ABCDEF";
    /* 例如 0xAF 右移四位得到 10，查表得到字符 A。与 0x0F 相与得到 15，查表得到字符 F。 */
    output[0] = digits[value >> 4];
    output[1] = digits[value & 15u];
}

/**
 * @name report_temperature_crc
 * @description 把温度原始字和两份 CRC 填入 LCD 的诊断文字。格式 T:HHLL C:RR/CC 中，RR 是收到的 CRC，CC 是计算出的 CRC。
 * @param high 温度原始字的高字节。
 * @param low 温度原始字的低字节。
 * @param received 传感器返回的 CRC。
 * @param calculated STM32 根据前八个字节计算出的 CRC。
 */
static void report_temperature_crc(unsigned char high, unsigned char low,
                                   unsigned char received, unsigned char calculated)
{
    /* 数组下标从 0 开始。以 T:01B0 C:AB/CD 为例，偏移 2、4、9、12 分别指向 01、B0、AB、CD。
     * 温度低字节先收到，显示时把高字节放在前面，便于直接读出原始值 0x01B0（432 ÷ 16 = 27 ℃）。 */
    hex_byte(temperature_crc_status + 2, high);
    hex_byte(temperature_crc_status + 4, low);
    hex_byte(temperature_crc_status + 9, received);
    hex_byte(temperature_crc_status + 12, calculated);
    TEMPERATURE_STATUS(temperature_crc_status);
}
#endif

/* 共用层的 write_byte 和 read_byte 通过上面的位操作收发字节，最低位先传。
 * 第一次复位后发 0xCC 选择总线上唯一的设备，再发 0x44 开始测温。
 * 诊断版等待转换的 800 ms 内仍可测距。读取前再次复位，发 0xCC、0xBE，再读九个字节校验 CRC。 */
#include "../common/range_monitor.h"

/**
 * @name main
 * @description 将 SysTick 配置为使用 8 MHz HSI 的自由运行计数器。初始化 GPIO、仿真版 ADC 和 LCD 后，进入共用监测循环。
 * @return 程序持续运行监测循环，循环结束后才会返回 0。
 */
int main(void)
{
    /* 使用 24 位最大重装值连续计数。CTRL 未置 TICKINT，因此不会产生 SysTick 中断。 */
    /* 本工程沿用 8 MHz 系统时钟。CLKSOURCE 选择处理器时钟，ENABLE 启动计数。
     * LOAD 是数到零后重新装入的值，写 VAL 清除当前计数。完整一圈为 16777216 ÷ 8000000 ≈ 2.097 秒。
     * 先启动计数器，后续 ADC 校准超时、LCD 上电等待和传感器时序都依赖它。改主频时要同步检查所有按 8 拍换算的地方。 */
    SysTick->LOAD = 0xFFFFFFu;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    gpio_init();
#ifdef SOUND_DIAGNOSTIC
    adc_init();
#endif
    lcd_init();
    monitor_run();
    return 0;
}
