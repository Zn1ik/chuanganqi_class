#include "stm32f10x.h"

/* 报警阈值：5000 ppm */
#define CH4_ALARM_THRESHOLD_PPM   5000U

/* 12位 ADC 满量程对应最大浓度（可按实际量程调整，如 10000 或 5000） */
#define CH4_MAX_PPM               10000U

/*
 * 提示：原理图中 RV1 上端接的是 +5V，若调到 100% 约 5V（超 3.3V），
 * STM32 12 位 ADC 测量范围对应 0~3.3V（0~4095）。
 * 这里按 0~4095 线性映射到 0~CH4_MAX_PPM。
 */
static void delay_ms(uint32_t ms)
{
    uint32_t i, j;
    for (i = 0; i < ms; i++)
    {
        for (j = 0; j < 4000U; j++)
        {
            __NOP();
        }
    }
}

/* 简短翻转延时，用于驱动 SPEAKER 产生报警音调 */
static void beep_toggle_delay(void)
{
    volatile uint32_t k = 1200U;
    while (k--)
    {
        __NOP();
    }
}

/* bit0 -> PA8 (D0), bit1 -> PA9 (D1), bit2~bit7 -> PB2~PB7 (D2~D7) */
static void write_lcd_bus(uint8_t val)
{
    uint32_t pa_set = 0U;
    uint32_t pa_clr = 0U;
    uint32_t pb_set = 0U;
    uint32_t pb_clr = 0U;

    if (val & (1U << 0))
    {
        pa_set |= (1U << 8);
    }
    else
    {
        pa_clr |= (1U << 8);
    }

    if (val & (1U << 1))
    {
        pa_set |= (1U << 9);
    }
    else
    {
        pa_clr |= (1U << 9);
    }

    pb_set = (uint32_t)(val & 0xFCU);
    pb_clr = (uint32_t)((~val) & 0xFCU);

    GPIOA->BSRR = pa_set;
    GPIOA->BRR  = pa_clr;
    GPIOB->BSRR = pb_set;
    GPIOB->BRR  = pb_clr;
}

static void lcd_write_cmd(uint8_t cmd)
{
    GPIOB->BRR = (1U << 12) | (1U << 14); /* RS=0, E=0 */
    delay_ms(1U);
    write_lcd_bus(cmd);
    delay_ms(1U);
    GPIOB->BSRR = (1U << 14);             /* E=1 */
    delay_ms(2U);
    GPIOB->BRR  = (1U << 14);             /* E=0 */
    delay_ms(2U);
}

static void lcd_write_data(uint8_t dat)
{
    GPIOB->BSRR = (1U << 12);             /* RS=1 */
    GPIOB->BRR  = (1U << 14);             /* E=0 */
    delay_ms(1U);
    write_lcd_bus(dat);
    delay_ms(1U);
    GPIOB->BSRR = (1U << 14);             /* E=1 */
    delay_ms(2U);
    GPIOB->BRR  = (1U << 14);             /* E=0 */
    delay_ms(2U);
}

static void lcd_show_str(uint8_t row, uint8_t col, const char *str)
{
    uint8_t addr = (row == 0U) ? (0x80U + col) : (0x80U + 0x40U + col);
    lcd_write_cmd(addr);
    while (*str)
    {
        lcd_write_data((uint8_t)(*str++));
    }
}

static void lcd_init(void)
{
    GPIOB->BRR = (1U << 12) | (1U << 14);
    delay_ms(40U);

    lcd_write_cmd(0x38U);
    delay_ms(5U);
    lcd_write_cmd(0x38U);
    delay_ms(2U);
    lcd_write_cmd(0x38U);
    delay_ms(2U);

    lcd_write_cmd(0x0CU);
    delay_ms(2U);
    lcd_write_cmd(0x06U);
    delay_ms(2U);
    lcd_write_cmd(0x01U);
    delay_ms(10U);
}

static void disp_ch4_conc(uint32_t conc)
{
    char buf[6];
    if (conc > 99999U)
    {
        conc = 99999U;
    }

    buf[0] = (char)('0' + (conc / 10000U) % 10U);
    buf[1] = (char)('0' + (conc / 1000U)  % 10U);
    buf[2] = (char)('0' + (conc / 100U)   % 10U);
    buf[3] = (char)('0' + (conc / 10U)    % 10U);
    buf[4] = (char)('0' + (conc % 10U));
    buf[5] = '\0';

    lcd_show_str(1U, 5U, buf);
}

/* 初始化 ADC1 通道 0（PA0） */
static void adc1_init(void)
{
    volatile uint32_t timeout;

    RCC->APB2ENR |= (1U << 9);          /* 开启 ADC1 时钟 */
    RCC->CFGR &= ~(3U << 14);
    RCC->CFGR |=  (2U << 14);           /* ADC 分频 = PCLK2 / 6 (12MHz) */

    ADC1->SMPR2 &= ~(7U << 0);
    ADC1->SMPR2 |=  (7U << 0);           /* 通道 0 采样时间 239.5 周期 */

    ADC1->SQR1 &= ~(0xFU << 20);        /* 序列长度 1 */
    ADC1->SQR3 &= ~0x1FU;               /* 第 1 转换通道 = 0 (PA0) */

    ADC1->CR2 = 0U;
    ADC1->CR2 |= (1U << 0);             /* 开启 ADC1 */
    delay_ms(1U);

    timeout = 100000U;
    ADC1->CR2 |= (1U << 3);             /* 复位校准 */
    while (((ADC1->CR2 & (1U << 3)) != 0U) && (timeout-- > 0U))
    {
    }

    timeout = 100000U;
    ADC1->CR2 |= (1U << 2);             /* 开始校准 */
    while (((ADC1->CR2 & (1U << 2)) != 0U) && (timeout-- > 0U))
    {
    }
}

/* 读取 PA0（ADC1_IN0）12 位采样值（0~4095） */
static uint16_t adc1_read_pa0(void)
{
    volatile uint32_t timeout = 100000U;

    ADC1->SR &= ~(1U << 1);             /* 清除 EOC 标志 */
    ADC1->CR2 |= (1U << 0);             /* 确保 ADC 处于唤醒状态 */
    ADC1->CR2 |= (1U << 22);            /* 启动规则通道转换 (SWSTART) */

    while (((ADC1->SR & (1U << 1)) == 0U) && (timeout-- > 0U))
    {
    }

    return (uint16_t)(ADC1->DR & 0x0FFFU);
}

/* 简单多次均值采样，减少仿真或电位器抖动 */
static uint32_t read_ad_avg(void)
{
    uint32_t sum = 0U;
    uint8_t i;
    for (i = 0U; i < 4U; i++)
    {
        sum += (uint32_t)adc1_read_pa0();
    }
    return sum / 4U;
}

static void gpio_init(void)
{
    RCC->APB2ENR |= (1U << 0) | (1U << 2) | (1U << 3);
    AFIO->MAPR = (2U << 24);

    /* PA0 设为模拟输入 */
    GPIOA->CRL &= ~0x0000000FU;

    /* PA8、PA9 推挽输出（2MHz），接 LCD D0、D1 */
    GPIOA->CRH &= ~0x000000FFU;
    GPIOA->CRH |=  0x00000022U;

    /* PB2~PB7 推挽输出（2MHz），接 LCD D2~D7 */
    GPIOB->CRL &= ~0xFFFFFF00U;
    GPIOB->CRL |=  0x22222200U;

    /* PB8(D1)、PB9(D2)、PB10(LS1) 推挽输出（2MHz） */
    GPIOB->CRH &= ~0x00000FFFU;
    GPIOB->CRH |=  0x00000222U;

    /* PB11 上拉输入，接启动按键 */
    GPIOB->CRH &= ~(0xFU << 12);
    GPIOB->CRH |=  (0x8U << 12);
    GPIOB->BSRR = (1U << 11);

    /* PB12(RS)、PB14(E) 推挽输出（2MHz） */
    GPIOB->CRH &= ~0x0F0F0000U;
    GPIOB->CRH |=  0x02020000U;

    /* 初始状态：D1 亮（PB8=0），D2 灭（PB9=1），LS1 关（PB10=1） */
    GPIOB->BRR  = (1U << 8);
    GPIOB->BSRR = (1U << 9) | (1U << 10);
}

/* 报警状态下的蜂鸣器间歇发声（约 120ms） */
static void alarm_sound_tick(void)
{
    uint16_t pulses = 120U;
    while (pulses--)
    {
        GPIOB->BRR = (1U << 10);
        beep_toggle_delay();
        GPIOB->BSRR = (1U << 10);
        beep_toggle_delay();
    }
}

int main(void)
{
    uint32_t ad_value = 0U;
    uint32_t gas_conc = 0U;

    gpio_init();
    lcd_init();
    adc1_init();

    lcd_show_str(0U, 0U, "    CH4 Data    ");
    lcd_show_str(1U, 0U, "CH4:         ppm");

    /* 等待 PB11 按键按下并消抖 */
    while (1)
    {
        if ((GPIOB->IDR & (1U << 11)) == 0U)
        {
            delay_ms(15U);
            if ((GPIOB->IDR & (1U << 11)) == 0U)
            {
                break;
            }
        }
    }

    while (1)
    {
        ad_value = read_ad_avg();
        gas_conc = (ad_value * CH4_MAX_PPM) / 4095U;
        disp_ch4_conc(gas_conc);

        if (gas_conc > CH4_ALARM_THRESHOLD_PPM)
        {
            /* 超限（>5000 ppm）：D1 灭，D2 亮，LS1 报警 */
            GPIOB->BSRR = (1U << 8);
            GPIOB->BRR  = (1U << 9);
            alarm_sound_tick();
            delay_ms(180U);
        }
        else
        {
            /* 正常（<=5000 ppm）：D1 亮，D2 灭，LS1 静默 */
            GPIOB->BRR  = (1U << 8);
            GPIOB->BSRR = (1U << 9) | (1U << 10);
            delay_ms(300U);
        }
    }
}