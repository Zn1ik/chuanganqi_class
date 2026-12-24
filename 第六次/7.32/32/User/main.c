#include "stm32f10x.h"

/* =========================================================================
 * 1. 引脚宏定义（适配 7.32.1.pdsprj 原理图，STM32F103C6 / R6 通用）
 * ========================================================================= */
// LCD1602 控制引脚 (PB0: RS, PB1: E) & 数据引脚 (PB15:D0 ~ PB8:D7 逆序映射)
#define LCD_RS_H()      GPIO_SetBits(GPIOB, GPIO_Pin_0)
#define LCD_RS_L()      GPIO_ResetBits(GPIOB, GPIO_Pin_0)
#define LCD_E_H()       GPIO_SetBits(GPIOB, GPIO_Pin_1)
#define LCD_E_L()       GPIO_ResetBits(GPIOB, GPIO_Pin_1)

// SHT10 温湿度传感器引脚 (PB6: SCK, PB7: DATA)
#define SHT_SCK_H()     GPIO_SetBits(GPIOB, GPIO_Pin_6)
#define SHT_SCK_L()     GPIO_ResetBits(GPIOB, GPIO_Pin_6)
#define SHT_DATA_READ() GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_7)

// 三个实体按键 (PA11: 设置键, PA12: 加键, PB5: 减键，按下为低电平)
#define KEY_SET         GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_11)
#define KEY_UP          GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_12)
#define KEY_DOWN        GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_5)

// 状态指示灯 (PA4 ~ PA7，低电平点亮)
#define LED_D1(x)       ((x) ? GPIO_SetBits(GPIOA, GPIO_Pin_4) : GPIO_ResetBits(GPIOA, GPIO_Pin_4))
#define LED_D2(x)       ((x) ? GPIO_SetBits(GPIOA, GPIO_Pin_5) : GPIO_ResetBits(GPIOA, GPIO_Pin_5))
#define LED_D3(x)       ((x) ? GPIO_SetBits(GPIOA, GPIO_Pin_6) : GPIO_ResetBits(GPIOA, GPIO_Pin_6))
#define LED_D4(x)       ((x) ? GPIO_SetBits(GPIOA, GPIO_Pin_7) : GPIO_ResetBits(GPIOA, GPIO_Pin_7))

// 4路电机 PWM 输出引脚 (PA0 ~ PA3)
#define PWMZ_H()        GPIO_SetBits(GPIOA, GPIO_Pin_0)
#define PWMZ_L()        GPIO_ResetBits(GPIOA, GPIO_Pin_0)
#define PWMF_H()        GPIO_SetBits(GPIOA, GPIO_Pin_1)
#define PWMF_L()        GPIO_ResetBits(GPIOA, GPIO_Pin_1)
#define PWMZ2_H()       GPIO_SetBits(GPIOA, GPIO_Pin_2)
#define PWMZ2_L()       GPIO_ResetBits(GPIOA, GPIO_Pin_2)
#define PWMF2_H()       GPIO_SetBits(GPIOA, GPIO_Pin_3)
#define PWMF2_L()       GPIO_ResetBits(GPIOA, GPIO_Pin_3)

// 蜂鸣器报警 (PC13，低电平触发)
#define ALARM_OFF()     GPIO_SetBits(GPIOC, GPIO_Pin_13)
#define ALARM_TOGGLE()  (GPIOC->ODR ^= GPIO_Pin_13)

// SHT10 命令常量
#define noACK           0
#define ACK             1
#define MEASURE_TEMP    0x03
#define MEASURE_HUMI    0x05

/* =========================================================================
 * 2. 全局变量
 * ========================================================================= */
uint8_t selectnum       = 0;  // 0:主界面 1:温度上限 2:温度下限 3:湿度上限 4:湿度下限
uint8_t temp_alarm_flag = 1;
uint8_t rh_alarm_flag   = 1;

// 按键边沿检测状态
uint8_t key_set_last  = 1;
uint8_t key_up_last   = 1;
uint8_t key_down_last = 1;

// 电机方向状态 (0:停止, 1:正转升温/加湿, 2:反转降温/除湿)
uint8_t temp_motor_dir = 0;
uint8_t humi_motor_dir = 0;
uint8_t pwm_cycle      = 10;
uint8_t pwm_duty       = 5;   // 50% 占空比

// 默认报警阈值（放大10倍存储：26.0℃, 24.0℃, 70.0%RH, 50.0%RH）
uint16_t Alarm_temp_up      = 260;
uint16_t Alarm_temp_low     = 240;
uint16_t Alarm_humidity_up  = 700;
uint16_t Alarm_humidity_low = 500;

// 温湿度实测值（放大10倍存储）
uint16_t wendu     = 250;
uint16_t shidu     = 600;
uint8_t  sht_valid = 0;       // 是否已成功读取过至少一次有效数据

// SHT10 非阻塞采样状态机
typedef enum {
    SHT_IDLE = 0,
    SHT_WAIT_TEMP,
    SHT_WAIT_HUMI
} sht_state_t;

sht_state_t sht_state = SHT_IDLE;
uint16_t    sht_raw_t = 0;
uint16_t    sht_raw_h = 0;
uint16_t    sht_wait  = 0;

/* =========================================================================
 * 3. 延时函数（适配内部 8MHz HSI 时钟）
 * ========================================================================= */
void delay_us(uint32_t us)
{
    uint32_t i;
    while (us--)
    {
        for (i = 0; i < 2; i++)
            __NOP();
    }
}

void delay_ms(uint32_t ms)
{
    while (ms--)
        delay_us(1000);
}

/* =========================================================================
 * 4. 强制内部 8MHz HSI 时钟与 GPIO 初始化
 * ========================================================================= */
void System_Clock_HSI_8M(void)
{
    RCC_DeInit();
    RCC_HSICmd(ENABLE);
    while (RCC_GetFlagStatus(RCC_FLAG_HSIRDY) == RESET);
    RCC_SYSCLKConfig(RCC_SYSCLKSource_HSI);
    while (RCC_GetSYSCLKSource() != 0x00);
    RCC_HCLKConfig(RCC_SYSCLK_Div1);
    RCC_PCLK1Config(RCC_HCLK_Div1);
    RCC_PCLK2Config(RCC_HCLK_Div1);
}

static void SHT_DATA_H(void)
{
    // 释放 DATA 总线并切为上拉输入，避免与 SHT10 开漏应答产生总线冲突
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
}

static void SHT_DATA_L(void)
{
    // 推挽拉低 DATA 总线
    GPIO_InitTypeDef GPIO_InitStructure;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
    GPIO_ResetBits(GPIOB, GPIO_Pin_7);
}

void System_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    System_Clock_HSI_8M();

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO, ENABLE);

    // 1. PA0~PA3 电机 PWM，PA4~PA7 LED 状态灯
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_2 | GPIO_Pin_3 |
                                    GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_ResetBits(GPIOA, GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_2 | GPIO_Pin_3);
    GPIO_SetBits(GPIOA, GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7);

    // 2. 三个实体按键 PA11(设置), PA12(加), PB5(减) 上拉输入
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_11 | GPIO_Pin_12;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_5;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    // 3. LCD1602 控制引脚 PB0, PB1 & 数据引脚 PB8 ~ PB15 推挽输出
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0 | GPIO_Pin_1 |
                                    GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 | GPIO_Pin_11 |
                                    GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    // 4. SHT10: PB6(SCK) 推挽输出, PB7(DATA) 默认释放为上拉输入
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_6;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);
    SHT_SCK_L();
    SHT_DATA_H();

    // 5. 蜂鸣器 PC13 推挽输出
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_13;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOC, &GPIO_InitStructure);
    ALARM_OFF();
}

/* =========================================================================
 * 5. LCD1602 驱动程序 (已适配 PB15:D0 ~ PB8:D7 逆序映射)
 * ========================================================================= */
static void LCD_Write_Bus(uint8_t dat)
{
    uint16_t port_val;

    dat = ((dat & 0xF0) >> 4) | ((dat & 0x0F) << 4);
    dat = ((dat & 0xCC) >> 2) | ((dat & 0x33) << 2);
    dat = ((dat & 0xAA) >> 1) | ((dat & 0x55) << 1);

    port_val = GPIO_ReadOutputData(GPIOB);
    port_val = (port_val & 0x00FF) | ((uint16_t)dat << 8);
    GPIO_Write(GPIOB, port_val);
}

void LCD_Write_Command(uint8_t cmd)
{
    LCD_RS_L();
    LCD_E_L();
    LCD_Write_Bus(cmd);
    delay_us(30);
    LCD_E_H();
    delay_us(80);
    LCD_E_L();
    delay_us(150);
}

void LCD_Write_Data(uint8_t dat)
{
    LCD_RS_H();
    LCD_E_L();
    LCD_Write_Bus(dat);
    delay_us(30);
    LCD_E_H();
    delay_us(80);
    LCD_E_L();
    delay_us(150);
}

void LCD_Init(void)
{
    delay_ms(20);
    LCD_Write_Command(0x38);
    delay_ms(2);
    LCD_Write_Command(0x38);
    delay_ms(2);
    LCD_Write_Command(0x0C);
    delay_ms(2);
    LCD_Write_Command(0x06);
    delay_ms(2);
    LCD_Write_Command(0x01);
    delay_ms(5);
}

void LCD_Disp_Char(uint8_t x, uint8_t y, uint8_t dat)
{
    uint8_t addr = (y == 0) ? (0x80 + x) : (0xC0 + x);
    if (x > 15) return;
    LCD_Write_Command(addr);
    LCD_Write_Data(dat);
}

void LCD_Disp_Str(uint8_t x, uint8_t y, char *str)
{
    uint8_t addr = (y == 0) ? (0x80 + x) : (0xC0 + x);
    if (x > 15) return;
    LCD_Write_Command(addr);
    while (*str != '\0')
    {
        LCD_Write_Data(*str++);
    }
}

void LCD_Disp_Num(uint8_t x, uint8_t y, uint16_t num)
{
    LCD_Disp_Char(x,     y, (num % 1000) / 100 + '0');
    LCD_Disp_Char(x + 1, y, (num % 100) / 10 + '0');
    LCD_Disp_Str(x + 2,  y, ".");
    LCD_Disp_Char(x + 3, y, (num % 10) + '0');
}

void Refresh_Main_Screen(void)
{
    if (!sht_valid) return;
    LCD_Disp_Num(6, 0, wendu);
    LCD_Disp_Char(10, 0, 0xDF);
    LCD_Disp_Str(11, 0, "C  ");

    LCD_Disp_Num(6, 1, shidu);
    LCD_Disp_Str(10, 1, "%RH");
}

/* =========================================================================
 * 6. SHT10 温湿度传感器驱动（动态方向切换 + 非阻塞状态机 + 定点换算）
 * ========================================================================= */
void s_transstart(void)
{
    SHT_DATA_H();
    SHT_SCK_L();
    delay_us(2);
    SHT_SCK_H();
    delay_us(2);
    SHT_DATA_L();
    delay_us(2);
    SHT_SCK_L();
    delay_us(5);
    SHT_SCK_H();
    delay_us(2);
    SHT_DATA_H();
    delay_us(2);
    SHT_SCK_L();
}

void s_connectionreset(void)
{
    uint8_t i;
    SHT_DATA_H();
    SHT_SCK_L();
    for (i = 0; i < 9; i++)
    {
        SHT_SCK_H();
        delay_us(2);
        SHT_SCK_L();
        delay_us(2);
    }
    s_transstart();
}

uint8_t s_write_byte(uint8_t value)
{
    uint8_t i, err = 0;
    for (i = 0x80; i > 0; i >>= 1)
    {
        if (i & value) SHT_DATA_H();
        else           SHT_DATA_L();
        delay_us(2);
        SHT_SCK_H();
        delay_us(4);
        SHT_SCK_L();
    }
    SHT_DATA_H();
    delay_us(2);
    SHT_SCK_H();
    delay_us(2);
    err = SHT_DATA_READ();
    SHT_SCK_L();
    SHT_DATA_H();
    return err;
}

uint8_t s_read_byte(uint8_t ack)
{
    uint8_t i, val = 0;
    SHT_DATA_H();
    for (i = 0x80; i > 0; i >>= 1)
    {
        delay_us(2);
        SHT_SCK_H();
        delay_us(2);
        if (SHT_DATA_READ()) val |= i;
        SHT_SCK_L();
    }
    if (ack == ACK) SHT_DATA_L();
    else            SHT_DATA_H();
    delay_us(2);
    SHT_SCK_H();
    delay_us(4);
    SHT_SCK_L();
    delay_us(2);
    SHT_DATA_H();
    return val;
}

static void SHT10_Calc_Fixed(uint16_t raw_t, uint16_t raw_h)
{
    int32_t t_x10;
    int64_t rh = (int64_t)raw_h;
    int64_t rh_lin_x10;
    int64_t rh_comp_x10;
    int64_t rh_true_x10;

    // 3.3V 供电下温度换算: T = raw_t * 0.01 - 39.7 (放大10倍)
    t_x10 = ((int32_t)raw_t + 5) / 10 - 397;
    if (t_x10 < 0)   t_x10 = 0;
    if (t_x10 > 999) t_x10 = 999;

    // 湿度线性化与温度补偿（全整数定点，避免浮点库开销）
    rh_lin_x10  = (-20468000LL + 367000LL * rh - 16LL * rh * rh) / 1000000LL;
    rh_comp_x10 = ((int64_t)(t_x10 - 250) * (10000LL + 80LL * rh)) / 1000000LL;
    rh_true_x10 = rh_lin_x10 + rh_comp_x10;

    if (rh_true_x10 < 1)   rh_true_x10 = 1;
    if (rh_true_x10 > 999) rh_true_x10 = 999;

    wendu     = (uint16_t)t_x10;
    shidu     = (uint16_t)rh_true_x10;
    sht_valid = 1;
}

/* =========================================================================
 * 7. 按键菜单、报警控制与软件 PWM
 * ========================================================================= */
void Switch_Next_Page(void)
{
    selectnum++;
    if (selectnum > 4) selectnum = 0;
    LCD_Write_Command(0x01);
    delay_ms(5);

    switch (selectnum)
    {
        case 0:
            LCD_Disp_Str(0, 0, "Temp:           ");
            LCD_Disp_Str(0, 1, "Humi:           ");
            Refresh_Main_Screen();
            break;
        case 1:
            LCD_Disp_Str(0, 0, "Set Temp High:  ");
            LCD_Disp_Num(5, 1, Alarm_temp_up);
            break;
        case 2:
            LCD_Disp_Str(0, 0, "Set Temp Low:   ");
            LCD_Disp_Num(5, 1, Alarm_temp_low);
            break;
        case 3:
            LCD_Disp_Str(0, 0, "Set Humi High:  ");
            LCD_Disp_Num(5, 1, Alarm_humidity_up);
            break;
        case 4:
            LCD_Disp_Str(0, 0, "Set Humi Low:   ");
            LCD_Disp_Num(5, 1, Alarm_humidity_low);
            break;
    }
}

void Key_Function_Scan(void)
{
    uint8_t key_set_now  = KEY_SET;
    uint8_t key_up_now   = KEY_UP;
    uint8_t key_down_now = KEY_DOWN;

    // 1. 设置键 (PA11) 下降沿切换页面
    if (key_set_last == 1 && key_set_now == 0)
    {
        Switch_Next_Page();
    }

    // 2. 加键 (PA12) 下降沿在设置页加 0.1
    if (key_up_last == 1 && key_up_now == 0 && selectnum != 0)
    {
        if (selectnum == 1) { if (++Alarm_temp_up > 999) Alarm_temp_up = 0; LCD_Disp_Num(5, 1, Alarm_temp_up); }
        if (selectnum == 2) { if (++Alarm_temp_low > 999) Alarm_temp_low = 0; LCD_Disp_Num(5, 1, Alarm_temp_low); }
        if (selectnum == 3) { if (++Alarm_humidity_up > 999) Alarm_humidity_up = 0; LCD_Disp_Num(5, 1, Alarm_humidity_up); }
        if (selectnum == 4) { if (++Alarm_humidity_low > 999) Alarm_humidity_low = 0; LCD_Disp_Num(5, 1, Alarm_humidity_low); }
    }

    // 3. 减键 (PB5) 下降沿在设置页减 0.1
    if (key_down_last == 1 && key_down_now == 0 && selectnum != 0)
    {
        if (selectnum == 1) { Alarm_temp_up = (Alarm_temp_up == 0) ? 999 : (Alarm_temp_up - 1); LCD_Disp_Num(5, 1, Alarm_temp_up); }
        if (selectnum == 2) { Alarm_temp_low = (Alarm_temp_low == 0) ? 999 : (Alarm_temp_low - 1); LCD_Disp_Num(5, 1, Alarm_temp_low); }
        if (selectnum == 3) { Alarm_humidity_up = (Alarm_humidity_up == 0) ? 999 : (Alarm_humidity_up - 1); LCD_Disp_Num(5, 1, Alarm_humidity_up); }
        if (selectnum == 4) { Alarm_humidity_low = (Alarm_humidity_low == 0) ? 999 : (Alarm_humidity_low - 1); LCD_Disp_Num(5, 1, Alarm_humidity_low); }
    }

    key_set_last  = key_set_now;
    key_up_last   = key_up_now;
    key_down_last = key_down_now;
}

void Motor_PWM_Tick(void)
{
    static uint8_t cnt = 0;

    if (temp_motor_dir == 1)
    {
        PWMF_L();
        if (cnt < pwm_duty) PWMZ_H(); else PWMZ_L();
    }
    else if (temp_motor_dir == 2)
    {
        PWMZ_L();
        if (cnt < pwm_duty) PWMF_H(); else PWMF_L();
    }
    else
    {
        PWMZ_L(); PWMF_L();
    }

    if (humi_motor_dir == 1)
    {
        PWMF2_L();
        if (cnt < pwm_duty) PWMZ2_H(); else PWMZ2_L();
    }
    else if (humi_motor_dir == 2)
    {
        PWMZ2_L();
        if (cnt < pwm_duty) PWMF2_H(); else PWMF2_L();
    }
    else
    {
        PWMZ2_L(); PWMF2_L();
    }

    if (++cnt >= pwm_cycle) cnt = 0;
}

void Alarm_Limit(void)
{
    if (!sht_valid) return;

    if (wendu <= Alarm_temp_low)
    {
        LED_D1(0); LED_D2(1);
        temp_alarm_flag = 0;
        temp_motor_dir  = 1;
    }
    else if (wendu >= Alarm_temp_up)
    {
        LED_D2(0); LED_D1(1);
        temp_alarm_flag = 0;
        temp_motor_dir  = 2;
    }
    else
    {
        LED_D1(1); LED_D2(1);
        temp_alarm_flag = 1;
        temp_motor_dir  = 0;
    }

    if (shidu <= Alarm_humidity_low)
    {
        LED_D3(0); LED_D4(1);
        rh_alarm_flag  = 0;
        humi_motor_dir = 1;
    }
    else if (shidu >= Alarm_humidity_up)
    {
        LED_D4(0); LED_D3(1);
        rh_alarm_flag  = 0;
        humi_motor_dir = 2;
    }
    else
    {
        LED_D3(1); LED_D4(1);
        rh_alarm_flag  = 1;
        humi_motor_dir = 0;
    }

    if (temp_alarm_flag == 0 || rh_alarm_flag == 0)
    {
        ALARM_TOGGLE();
    }
    else
    {
        ALARM_OFF();
    }
}

void SHT10_Task_Tick(void)
{
    static uint16_t idle_cnt = 80;
    uint8_t msb, lsb;

    switch (sht_state)
    {
        case SHT_IDLE:
            if (++idle_cnt >= 100) // 每约 500ms 启动一轮采集
            {
                idle_cnt = 0;
                s_transstart();
                if (s_write_byte(MEASURE_TEMP) == 0)
                {
                    sht_wait  = 0;
                    sht_state = SHT_WAIT_TEMP;
                }
                else
                {
                    s_connectionreset();
                }
            }
            break;

        case SHT_WAIT_TEMP:
            if (SHT_DATA_READ() == 0)
            {
                msb = s_read_byte(ACK);
                lsb = s_read_byte(ACK);
                (void)s_read_byte(noACK);
                sht_raw_t = ((uint16_t)msb << 8) | lsb;

                // 紧接着启动湿度测量
                s_transstart();
                if (s_write_byte(MEASURE_HUMI) == 0)
                {
                    sht_wait  = 0;
                    sht_state = SHT_WAIT_HUMI;
                }
                else
                {
                    s_connectionreset();
                    sht_state = SHT_IDLE;
                }
            }
            else if (++sht_wait >= 200) // 最长等待 ~1s，不阻塞按键
            {
                s_connectionreset();
                sht_state = SHT_IDLE;
            }
            break;

        case SHT_WAIT_HUMI:
            if (SHT_DATA_READ() == 0)
            {
                msb = s_read_byte(ACK);
                lsb = s_read_byte(ACK);
                (void)s_read_byte(noACK);
                sht_raw_h = ((uint16_t)msb << 8) | lsb;

                SHT10_Calc_Fixed(sht_raw_t, sht_raw_h);
                if (selectnum == 0)
                {
                    Refresh_Main_Screen();
                }
                Alarm_Limit();
                sht_state = SHT_IDLE;
            }
            else if (++sht_wait >= 200)
            {
                s_connectionreset();
                sht_state = SHT_IDLE;
            }
            break;
    }
}

/* =========================================================================
 * 8. 主函数
 * ========================================================================= */
int main(void)
{
    uint16_t alarm_tick = 0;

    System_GPIO_Init();
    LCD_Init();
    s_connectionreset();

    LCD_Disp_Str(0, 0, "Temp:           ");
    LCD_Disp_Str(0, 1, "Humi:           ");

    // 等待 Proteus 上电稳定并同步初始按键电平，防止误触发进入设置页
    delay_ms(200);
    key_set_last  = KEY_SET;
    key_up_last   = KEY_UP;
    key_down_last = KEY_DOWN;

    while (1)
    {
        Key_Function_Scan();
        Motor_PWM_Tick();
        SHT10_Task_Tick();
        delay_ms(5);

        // 定期刷新报警蜂鸣器脉冲
        if (++alarm_tick >= 60)
        {
            alarm_tick = 0;
            Alarm_Limit();
        }
    }
}
