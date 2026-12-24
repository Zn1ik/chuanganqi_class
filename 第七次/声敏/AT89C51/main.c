/* AT89C51 超声测距和温度补偿。12 MHz 晶振下，Timer 0 每 1 µs 加 1。 */
#include <8051.h>

/* SDCC 的 __code 将常量字符串放入程序存储区。 */
#define ROM __code
/* LCD 使用 P0 的 8 位数据总线，P2.0～P2.2 负责控制。 */
#define LCD_RS P2_0
#define LCD_RW P2_1
#define LCD_E P2_2
/* Trig 和 Echo 按教材图 8-24 接线。DQ 使用 P1.7，蜂鸣器由 P3.0 低电平启动。 */
#define TRIG P2_7
#define ECHO P2_6
#define DQ P1_7
#define BUZZER_N P3_0

/**
 * @name timer_load
 * @description 把 16 位初值的高、低字节分别写入 TH0 和 TL0，并清除上一次的溢出标志。调用者在定时器未运行时装载。
 * @param initial 定时器的 16 位初值。
 */
static void timer_load(unsigned int initial)
{
    TH0 = initial >> 8;
    TL0 = initial;
    TF0 = 0;
}

/**
 * @name delay_us
 * @description 用 Timer 0 产生阻塞延时。12 MHz 下每次计数约为 1 µs。将计数器预装为 65536 − microseconds，计满溢出后停表。
 * @param microseconds 等待的微秒数，单次范围为 1～65535。
 */
static void delay_us(unsigned int microseconds)
{
    timer_load(0u - microseconds);
    TR0 = 1;
    while (!TF0) { }
    TR0 = 0;
}

/**
 * @name lcd_strobe
 * @description 将一字节数据放在 P0 的八根线上，留出建立时间后产生 E 脉冲。LCD 在 E 下降沿锁存数据。P0 的高电平由外部上拉电阻提供。
 * @param value 发到 LCD 数据线的字节。
 */
static void lcd_strobe(unsigned char value)
{
    P0 = value;
    delay_us(2);
    LCD_E = 1;
    delay_us(2);
    LCD_E = 0;
}

/**
 * @name lcd_write
 * @description 设置 RS 后向 LCD 写入一个字节。写完等待约 60 µs，清屏等慢指令由调用者另行等待。
 * @param value 指令码或字符编码。
 * @param is_data 为 0 时写指令，为非 0 时写字符。
 */
static void lcd_write(unsigned char value, unsigned char is_data)
{
    LCD_RS = is_data != 0;
    lcd_strobe(value);
    delay_us(60);
}

/**
 * @name lcd_init
 * @description 上电等待后连续发送 0x30，使 LCD 进入已知的 8 位接口状态，再用 0x38 选择双行显示。
 */
static void lcd_init(void)
{
    delay_us(40000);
    lcd_strobe(0x30);
    delay_us(5000);
    lcd_strobe(0x30);
    delay_us(200);
    lcd_strobe(0x30);
    delay_us(200);
    lcd_write(0x38, 0);
}

/**
 * @name set_alarm
 * @description 控制 P3.0 上的低电平有效蜂鸣器驱动。调用方传入的是报警状态，写到引脚时取反。
 * @param on 为非 0 时启动报警，为 0 时关闭报警。
 */
static void set_alarm(unsigned char on)
{
    BUZZER_N = !on;
}

/**
 * @name measure_echo
 * @description 发出 Trig 脉冲，使用同一个 Timer 0 分别记录 Echo 的上升沿和下降沿。用两个计数值相减得到回波高电平持续时间。
 * @return 回波脉宽，单位为 µs。Echo 起始为高、电平转换超时或计数器溢出时返回 0。
 */
static unsigned int measure_echo(void)
{
    unsigned int start, end;
    unsigned char high, low;
    if (ECHO) return 0;

    TRIG = 1;
    delay_us(12);
    TRIG = 0;

    timer_load(0);
    TR0 = 1;
    /* TH0 到达 117 对应约 117 × 256 µs，用来限制等待上升沿的时间。 */
    while (!ECHO && TH0 < 117u) { }
    if (!ECHO) {
        TR0 = 0;
        return 0;
    }

    /* 计时器继续运行。若读取低字节时恰好向高字节进位，就重新取样。 */
    do {
        high = TH0;
        low = TL0;
    } while (high != TH0);
    while (ECHO && !TF0) { }
    TR0 = 0;
    if (TF0) return 0;
    start = ((unsigned int)high << 8) | low;
    end = ((unsigned int)TH0 << 8) | TL0;
    return end - start;
}

/**
 * @name onewire_reset
 * @description 将 DQ 拉低约 490 µs，释放后延时约 65 µs，采样 DS18B20 的低电平应答。随后再检查总线是否恢复高电平。
 * @return 检测到应答且总线恢复时返回 1，否则返回 0。
 */
static unsigned char onewire_reset(void)
{
    unsigned char present;
    if (!DQ) return 0;
    DQ = 0;
    delay_us(490);
    timer_load(0u - 65u);
    /* 51 的准双向口写 1 后释放总线，外部上拉电阻使 DQ 恢复为高。 */
    DQ = 1;
    TR0 = 1;
    while (!TF0) { }
    present = !DQ;
    TR0 = 0;
    delay_us(420);
    return present && DQ;
}

/**
 * @name onewire_write_bit
 * @description 生成一个 1‑Wire 写时隙。写 1 时快速释放 DQ，写 0 时将 DQ 拉低约 65 µs。时隙结束后留出总线恢复时间。
 * @param value 要发送的位，0 表示写 0，非 0 表示写 1。
 */
static void onewire_write_bit(unsigned char value)
{
    if (value) {
        DQ = 0;
        /* 用 NOP 控制写 1 的短低脉冲，避免定时函数调用占用这段时序。 */
        __asm
            nop
            nop
            nop
            nop
            nop
        __endasm;
        DQ = 1;
        delay_us(65);
    } else {
        DQ = 0;
        delay_us(65);
        DQ = 1;
        delay_us(5);
    }
}

/**
 * @name onewire_read_bit
 * @description 短暂拉低 DQ 发起读时隙，释放后让传感器决定总线电平。使用 NOP 控制短延时，并在时隙结束前等待总线恢复。
 * @return 采样到 DQ 为高时返回 1，为低时返回 0。
 */
static unsigned char onewire_read_bit(void)
{
    unsigned char value;
    DQ = 0;
    __asm
        nop
        nop
    __endasm;
    DQ = 1;
    /* 从读时隙的起始下降沿算起，在约 15 µs 内完成采样。 */
    __asm
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    __endasm;
    value = DQ;
    delay_us(55);
    return value;
}

#include "../common/range_monitor.h"

/**
 * @name main
 * @description 把 Timer 0 配置为 16 位计时模式，设置各引脚的上电状态，初始化 LCD，最后进入共用监测循环。
 */
void main(void)
{
    TMOD = 0x01;  /* Timer 0 模式 1，使用内部时钟驱动 16 位计数器。 */
    LCD_RS = 0;
    LCD_RW = 0;
    LCD_E = 0;
    TRIG = 0;
    ECHO = 1;  /* 将准双向口写 1，以便读取外部 Echo。 */
    DQ = 1;
    set_alarm(0);
    lcd_init();
    monitor_run();
}
