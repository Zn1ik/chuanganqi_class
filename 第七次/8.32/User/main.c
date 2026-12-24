#include "stm32f10x.h"

/* =========================================================================
 * 1. 引脚宏定义（沿用你当前已接好的线，完全不用改线！）
 *    - SRF04 Echo  -> PA0 (ADC1 通道 0，用 ADC 判电平绕过 Proteus IDR 缺陷)
 *    - DS18B20 DQ  -> PB0 (ADC1 通道 8，驱动拉低用推挽，释放读电平用 ADC)
 *    - SRF04 Trig  -> PB12
 *    - 蜂鸣器 BEEP -> PB14 (PNP 低电平导通)
 *    - LCD1602     -> D0:PB6, D1~D7:PA1~PA7, RS:PB11, RW:PB1, EN:PB5
 * ========================================================================= */
#define LCD_RS_H()      GPIO_SetBits(GPIOB, GPIO_Pin_11)
#define LCD_RS_L()      GPIO_ResetBits(GPIOB, GPIO_Pin_11)
#define LCD_RW_H()      GPIO_SetBits(GPIOB, GPIO_Pin_1)
#define LCD_RW_L()      GPIO_ResetBits(GPIOB, GPIO_Pin_1)
#define LCD_EN_H()      GPIO_SetBits(GPIOB, GPIO_Pin_5)
#define LCD_EN_L()      GPIO_ResetBits(GPIOB, GPIO_Pin_5)

#define TRIG_H()        GPIO_SetBits(GPIOB, GPIO_Pin_12)
#define TRIG_L()        GPIO_ResetBits(GPIOB, GPIO_Pin_12)

#define BEEP_ON()       GPIO_ResetBits(GPIOB, GPIO_Pin_14)
#define BEEP_OFF()      GPIO_SetBits(GPIOB, GPIO_Pin_14)

/* =========================================================================
 * 2. 全局变量
 * ========================================================================= */
static uint8_t  adc_ready   = 0;
static uint16_t Distance_mm = 0;
static uint8_t  Temp_C      = 25;

static char Line0[17] = "Distance  T:25C ";
static char Line1[17] = "     000cm      ";

/* =========================================================================
 * 3. SysTick 自由运行计时器（8MHz HSI -> 8 拍 = 1us，不依赖 COUNTFLAG）
 * ========================================================================= */
static void SysTick_FreeRun_Init(void)
{
    SysTick->LOAD = 0xFFFFFFu;
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

static __inline uint32_t elapsed_ticks(uint32_t start)
{
    return (start - SysTick->VAL) & 0xFFFFFFu;
}

static void Delay_us(uint32_t us)
{
    uint32_t start = SysTick->VAL;
    while (elapsed_ticks(start) < us * 8u) { }
}

static void Delay_ms(uint16_t ms)
{
    while (ms--)
    {
        Delay_us(1000u);
    }
}

/* =========================================================================
 * 4. ADC1 初始化与模拟判电平（>= 1.50V 判为高电平 1，绕过 Proteus GPIO IDR 缺陷）
 * ========================================================================= */
static void ADC1_Init_Simple(void)
{
    uint32_t start;

    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;

    ADC1->CR2 = ADC_CR2_ADON;
    Delay_us(10u);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    start = SysTick->VAL;
    while ((ADC1->CR2 & ADC_CR2_RSTCAL) && elapsed_ticks(start) < 8000u) { }
    if (ADC1->CR2 & ADC_CR2_RSTCAL) return;

    ADC1->CR2 |= ADC_CR2_CAL;
    start = SysTick->VAL;
    while ((ADC1->CR2 & ADC_CR2_CAL) && elapsed_ticks(start) < 8000u) { }
    if (ADC1->CR2 & ADC_CR2_CAL) return;

    ADC1->CR2 |= ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG;
    adc_ready = 1;
}

static uint8_t pin_high(uint32_t channel)
{
    uint32_t start;
    if (!adc_ready) return 0;

    ADC1->SQR3 = channel;
    ADC1->SR   = 0;
    ADC1->CR2 |= ADC_CR2_SWSTART;

    start = SysTick->VAL;
    while (!(ADC1->SR & ADC_SR_EOC))
    {
        if (elapsed_ticks(start) > 400u)
        {
            adc_ready = 0;
            return 0;
        }
    }
    return (ADC1->DR >= 1862u) ? 1 : 0; // 3.3V 参考下 1862 ≈ 1.50V
}

#define ECHO_HIGH()     pin_high(0u)  // PA0 -> ADC1_IN0
#define DQ_HIGH()       pin_high(8u)  // PB0 -> ADC1_IN8

/* =========================================================================
 * 5. GPIO 初始化
 * ========================================================================= */
static void Hardware_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    SysTick_FreeRun_Init();

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);

    // 1. PA0 (SRF04 Echo) 模拟输入（供 ADC1_IN0 采样）
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    // 2. PA1~PA7 (LCD1602 D1~D7) 推挽输出
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_1 | GPIO_Pin_2 | GPIO_Pin_3 |
                                    GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    // 3. PB0 (DS18B20 DQ) 默认模拟输入（释放总线，供 ADC1_IN8 采样）
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    // 4. PB1(RW), PB5(E), PB6(D0), PB11(RS), PB12(Trig), PB14(BEEP) 推挽输出
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_1 | GPIO_Pin_5 | GPIO_Pin_6 |
                                    GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_14;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    TRIG_L();
    BEEP_OFF();

    ADC1_Init_Simple();
}

/* =========================================================================
 * 6. LCD1602 驱动函数 (D0 -> PB6, D1~D7 -> PA1~PA7)
 * ========================================================================= */
static void LCD_WriteByte(uint8_t dat)
{
    GPIOA->ODR = (GPIOA->ODR & 0xFF01u) | (dat & 0xFEu);
    if (dat & 0x01u)
        GPIO_SetBits(GPIOB, GPIO_Pin_6);
    else
        GPIO_ResetBits(GPIOB, GPIO_Pin_6);
}

static void lcd_wr_com(uint8_t command)
{
    LCD_RS_L();
    LCD_RW_L();
    LCD_WriteByte(command);
    Delay_us(5u);
    LCD_EN_H();
    Delay_us(10u);
    LCD_EN_L();
    Delay_ms(2u);
}

static void lcd_wr_data(uint8_t sjdata)
{
    LCD_RS_H();
    LCD_RW_L();
    LCD_WriteByte(sjdata);
    Delay_us(5u);
    LCD_EN_H();
    Delay_us(10u);
    LCD_EN_L();
    Delay_us(80u);
}

static void Init_lcd(void)
{
    Delay_ms(40u);
    lcd_wr_com(0x38u);
    Delay_ms(5u);
    lcd_wr_com(0x38u);
    Delay_ms(2u);
    lcd_wr_com(0x0Cu);
    lcd_wr_com(0x01u);
    Delay_ms(5u);
    lcd_wr_com(0x06u);
}

static void LCD_Print(uint8_t x, uint8_t y, const char *str)
{
    if (y == 0)
        lcd_wr_com((uint8_t)(0x80u | x));
    else
        lcd_wr_com((uint8_t)(0xC0u | x));

    while (*str != '\0')
    {
        lcd_wr_data((uint8_t)(*str++));
    }
}

/* =========================================================================
 * 7. DS18B20 温度传感器驱动（PB0：推挽拉低 + 模拟输入 ADC1_IN8 采样）
 * ========================================================================= */
static __inline void onewire_drive_low(void)
{
    GPIOB->BRR = GPIO_Pin_0;
    GPIOB->CRL = (GPIOB->CRL & ~0x0000000Fu) | 0x00000002u; // PB0 推挽输出 2MHz
}

static __inline void onewire_release(void)
{
    GPIOB->CRL &= ~0x0000000Fu; // PB0 模拟输入 (0000)，由外部 4.7k 上拉
}

static uint8_t DS18B20_Reset(void)
{
    uint32_t released;

    if (!adc_ready) return 0;
    if (!DQ_HIGH()) return 0; // 空闲应为高

    onewire_drive_low();
    Delay_us(540u);
    onewire_release();

    released = SysTick->VAL;
    Delay_us(15u);

    while (DQ_HIGH())
    {
        if (elapsed_ticks(released) >= 80u * 8u)
            return 0; // 无应答
    }
    while (!DQ_HIGH())
    {
        if (elapsed_ticks(released) >= 320u * 8u)
            return 0; // 总线未释放
    }
    while (elapsed_ticks(released) < 480u * 8u) { }
    return 1;
}

static void DS18B20_WriteBit(uint8_t val)
{
    onewire_drive_low();
    Delay_us(val ? 6u : 65u);
    onewire_release();
    Delay_us(val ? 65u : 5u);
}

static uint8_t DS18B20_ReadBit(void)
{
    uint8_t val;
    uint32_t start;

    onewire_drive_low();
    start = SysTick->VAL;
    Delay_us(4u);
    onewire_release();
    while (elapsed_ticks(start) < 11u * 8u) { }
    val = DQ_HIGH();
    Delay_us(55u);
    return val;
}

static void DS18B20_WriteByte(uint8_t dat)
{
    uint8_t i;
    for (i = 0; i < 8; i++)
    {
        DS18B20_WriteBit(dat & 0x01u);
        dat >>= 1;
    }
}

static uint8_t DS18B20_ReadByte(void)
{
    uint8_t i, dat = 0;
    for (i = 0; i < 8; i++)
    {
        dat >>= 1;
        if (DS18B20_ReadBit())
            dat |= 0x80u;
    }
    return dat;
}

static void DS18B20_StartConvert(void)
{
    if (!DS18B20_Reset()) return;
    DS18B20_WriteByte(0xCCu);
    DS18B20_WriteByte(0x44u);
}

static uint8_t DS18B20_ReadTempInt(void)
{
    uint8_t tl, th;
    int16_t raw;
    int16_t temp_c;

    if (!DS18B20_Reset())
        return Temp_C;

    DS18B20_WriteByte(0xCCu);
    DS18B20_WriteByte(0xBEu);
    tl = DS18B20_ReadByte();
    th = DS18B20_ReadByte();

    raw = (int16_t)(((uint16_t)th << 8) | tl);
    if (raw == 0 || raw == (int16_t)0xFFFF)
        return Temp_C;

    if (raw < 0)
    {
        temp_c = 14;
    }
    else
    {
        temp_c = raw >> 4;
        if (temp_c < 14) temp_c = 14;
        if (temp_c > 26) temp_c = 26;
    }

    DS18B20_StartConvert();
    return (uint8_t)temp_c;
}

/* =========================================================================
 * 8. SRF04 超声波测距（Trig: PB12, Echo: PA0/ADC1_IN0）与显示报警
 * ========================================================================= */
static uint16_t Measure_Distance_mm(uint8_t temp_c)
{
    uint32_t start;
    uint32_t pulse_us;
    uint32_t speed_x100;
    uint32_t dist_mm;

    if (!adc_ready) return 0;
    if (ECHO_HIGH()) return 0;

    // 发出 25us 触发高脉冲
    TRIG_H();
    Delay_us(25u);
    TRIG_L();

    // 等待 Echo(PA0) 上升沿，最长 30ms
    start = SysTick->VAL;
    while (!ECHO_HIGH())
    {
        if (elapsed_ticks(start) >= 30000u * 8u)
            return 0;
    }

    // 记录上升沿时刻，等待 Echo(PA0) 下降沿，最长 30ms
    start = SysTick->VAL;
    while (ECHO_HIGH())
    {
        if (elapsed_ticks(start) >= 30000u * 8u)
            return 0;
    }

    pulse_us = (elapsed_ticks(start) + 4u) / 8u;

    // 声速温度补偿: v = 334.1 + 0.61 * T (m/s)
    speed_x100 = 33410UL + (uint32_t)temp_c * 61UL;
    dist_mm    = (uint32_t)(((uint64_t)pulse_us * (uint64_t)speed_x100) / 200000ULL);

    if (dist_mm > 9990UL) dist_mm = 9990UL;
    return (uint16_t)dist_mm;
}

static void Display_Distance(uint16_t dist_mm, uint8_t temp_c)
{
    uint16_t dist_cm = dist_mm / 10u;
    if (dist_cm > 999u) dist_cm = 999u;

    // 距离有效且小于 20mm 时报警（与 8.51 一致）
    if (dist_mm > 0 && dist_mm < 20u)
    {
        BEEP_ON();
    }
    else
    {
        BEEP_OFF();
    }

    Line0[12] = (char)((temp_c / 10u) + '0');
    Line0[13] = (char)((temp_c % 10u) + '0');
    LCD_Print(0, 0, Line0);

    Line1[5] = (char)((dist_cm / 100u) + '0');
    Line1[6] = (char)(((dist_cm % 100u) / 10u) + '0');
    Line1[7] = (char)((dist_cm % 10u) + '0');
    LCD_Print(0, 1, Line1);
}

/* =========================================================================
 * 9. 主函数
 * ========================================================================= */
int main(void)
{
    uint8_t temp_tick = 0;

    Hardware_Init();
    Init_lcd();

    LCD_Print(0, 0, Line0);
    LCD_Print(0, 1, Line1);

    DS18B20_StartConvert();
    Delay_ms(100u);

    while (1)
    {
        // 每 8 轮测距读一次温度（约 800ms，给 DS18B20 足够转换时间）
        if (++temp_tick >= 8u)
        {
            temp_tick = 0;
            Temp_C = DS18B20_ReadTempInt();
        }

        Distance_mm = Measure_Distance_mm(Temp_C);
        Display_Distance(Distance_mm, Temp_C);
        Delay_ms(80u);
    }
}
