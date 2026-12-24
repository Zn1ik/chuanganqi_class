#include "stm32f10x.h"
#include <stdio.h>

/* ================== 宏定义 ================== */
#define L 50                  // 车轮周长 50cm
#define LCD_RS  GPIO_Pin_3    // PB3
#define LCD_EN  GPIO_Pin_4    // PB4
#define LCD_D4  GPIO_Pin_5    // PB5
#define LCD_D5  GPIO_Pin_6    // PB6
#define LCD_D6  GPIO_Pin_7    // PB7
#define LCD_D7  GPIO_Pin_8    // PB8

#define TICK_US       100UL       // SysTick 每 100us 中断一次
#define TIMEOUT_US    2000000UL   // 超过 2 秒无脉冲则速度归零
#define MIN_PERIOD_US 200UL       // 最小有效脉冲周期 200us

/* ================== 全局变量 ================== */
volatile uint32_t sys_tick_100us = 0;       // 系统运行时间计数（单位：100us）
volatile uint32_t last_pulse_tick = 0;      // 上次下降沿时刻（单位：100us）
volatile uint32_t pulse_period_us = 0;      // 两次下降沿间隔（单位：us）
volatile uint8_t  new_data_flag = 0;
volatile uint8_t  has_pulse_flag = 0;
uint32_t speed = 0;

/* ================== 函数声明 ================== */
void Delay_us(uint32_t us);
void Delay_ms(uint32_t ms);
void GPIO_Config(void);
void SysTick_100us_Config(void);
void EXTI0_Config(void);
void LCD_Init(void);
void LCD_Write_Nibble(uint8_t nibble);
void LCD_Write_Cmd(uint8_t cmd);
void LCD_Write_Data(uint8_t data);
void LCD_SetCursor(uint8_t x, uint8_t y);
void LCD_PrintString(char *str);
void LCD_ShowSpeed(uint32_t spd_centi);

/* ================== 延时函数 ================== */
void Delay_us(uint32_t us) {
    volatile uint32_t i;
    for (i = 0; i < us * 15; i++);
}

void Delay_ms(uint32_t ms) {
    uint32_t i;
    for (i = 0; i < ms; i++) {
        Delay_us(1000);
    }
}

/* ================== GPIO 初始化 ================== */
void GPIO_Config(void) {
    GPIO_InitTypeDef GPIO_InitStructure;

    // 禁用 JTAG 功能，释放 PB3 和 PB4（保留 SWD）
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);

    // 配置 PB3 ~ PB8 为推挽输出
    GPIO_InitStructure.GPIO_Pin = LCD_RS | LCD_EN | LCD_D4 | LCD_D5 | LCD_D6 | LCD_D7;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
}

/* ================== SysTick 配置 (100us 中断一次) ================== */
void SysTick_100us_Config(void) {
    // 72MHz 下，100us 对应的计数值为 7200
    SysTick_Config(7200);
    NVIC_SetPriority(SysTick_IRQn, 1);
}

/* ================== EXTI0 配置 ================== */
void EXTI0_Config(void) {
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    // PA0 设为浮空输入，适配外部方波发生器直接驱动
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);

    EXTI_ClearITPendingBit(EXTI_Line0);

    EXTI_InitStructure.EXTI_Line = EXTI_Line0;
    EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Falling;
    EXTI_InitStructure.EXTI_LineCmd = ENABLE;
    EXTI_Init(&EXTI_InitStructure);

    NVIC_InitStructure.NVIC_IRQChannel = EXTI0_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
}

/* ================== 中断服务函数 ================== */
void EXTI0_IRQHandler(void) {
    if (EXTI_GetITStatus(EXTI_Line0) != RESET) {
        uint32_t now_tick = sys_tick_100us;

        if (has_pulse_flag) {
            uint32_t diff_ticks = now_tick - last_pulse_tick;
            uint32_t dt_us = diff_ticks * TICK_US;

            if (dt_us >= MIN_PERIOD_US) {
                pulse_period_us = dt_us;
                new_data_flag = 1;
                last_pulse_tick = now_tick;
            }
        } else {
            has_pulse_flag = 1;
            last_pulse_tick = now_tick;
        }

        EXTI_ClearITPendingBit(EXTI_Line0);
    }
}

/* ================== LCD1602 驱动 ================== */
void LCD_Write_Nibble(uint8_t nibble) {
    if (nibble & 0x01) GPIOB->BSRR = LCD_D4; else GPIOB->BRR = LCD_D4;
    if (nibble & 0x02) GPIOB->BSRR = LCD_D5; else GPIOB->BRR = LCD_D5;
    if (nibble & 0x04) GPIOB->BSRR = LCD_D6; else GPIOB->BRR = LCD_D6;
    if (nibble & 0x08) GPIOB->BSRR = LCD_D7; else GPIOB->BRR = LCD_D7;

    GPIOB->BSRR = LCD_EN;
    Delay_us(50);
    GPIOB->BRR = LCD_EN;
    Delay_us(50);
}

void LCD_Write_Cmd(uint8_t cmd) {
    GPIOB->BRR = LCD_RS;
    LCD_Write_Nibble(cmd >> 4);
    LCD_Write_Nibble(cmd & 0x0F);
    Delay_ms(2);
}

void LCD_Write_Data(uint8_t data) {
    GPIOB->BSRR = LCD_RS;
    LCD_Write_Nibble(data >> 4);
    LCD_Write_Nibble(data & 0x0F);
    Delay_ms(2);
}

void LCD_Init(void) {
    Delay_ms(50);
    GPIOB->BRR = LCD_RS;
    GPIOB->BRR = LCD_EN;

    LCD_Write_Nibble(0x03); Delay_ms(5);
    LCD_Write_Nibble(0x03); Delay_us(150);
    LCD_Write_Nibble(0x03); Delay_ms(5);
    LCD_Write_Nibble(0x02); Delay_ms(5);

    LCD_Write_Cmd(0x28); // 4位数据总线，2行显示，5x7点阵
    LCD_Write_Cmd(0x0C); // 开显示，关光标，不闪烁
    LCD_Write_Cmd(0x06); // 读写后地址自动加1
    LCD_Write_Cmd(0x01); // 清屏
    Delay_ms(5);
}

void LCD_SetCursor(uint8_t x, uint8_t y) {
    uint8_t addr = (y == 0) ? (0x80 + x) : (0xC0 + x);
    LCD_Write_Cmd(addr);
}

void LCD_PrintString(char *str) {
    while (*str) {
        LCD_Write_Data(*str++);
    }
}

void LCD_ShowSpeed(uint32_t spd_centi) {
    char lcd_buf[8];
    if (spd_centi > 99999UL) {
        spd_centi = 99999UL;
    }
    sprintf(lcd_buf, "%03lu.%02lu",
            (unsigned long)(spd_centi / 100UL),
            (unsigned long)(spd_centi % 100UL));
    LCD_SetCursor(6, 0);
    LCD_PrintString(lcd_buf);
}

/* ================== 主函数 ================== */
int main(void) {
    uint32_t last_shown_speed = 0xFFFFFFFFUL;

    SystemInit();

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
    for (volatile uint32_t i = 0; i < 200000; i++);

    GPIO_Config();
    EXTI0_Config();
    SysTick_100us_Config();
    LCD_Init();

    LCD_SetCursor(0, 0);
    LCD_PrintString("Speed:      km/h");
    LCD_ShowSpeed(0);
    last_shown_speed = 0;

    while (1) {
        uint32_t cur_period;
        uint8_t  got_new;

        __disable_irq();
        cur_period = pulse_period_us;
        got_new = new_data_flag;
        new_data_flag = 0;
        __enable_irq();

        if (got_new && cur_period > 0) {
            speed = 180000000UL / cur_period;
            if (speed > 99999UL) {
                speed = 99999UL;
            }
            if (speed != last_shown_speed) {
                LCD_ShowSpeed(speed);
                last_shown_speed = speed;
            }
        } else if (has_pulse_flag) {
            uint32_t now_tick;
            uint32_t last_tick;

            __disable_irq();
            now_tick = sys_tick_100us;
            last_tick = last_pulse_tick;
            __enable_irq();

            if ((now_tick - last_tick) * TICK_US > TIMEOUT_US) {
                speed = 0;
                has_pulse_flag = 0;
                if (last_shown_speed != 0) {
                    LCD_ShowSpeed(0);
                    last_shown_speed = 0;
                }
            }
        }
    }
}