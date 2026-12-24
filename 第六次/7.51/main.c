#include <reg52.h>
#include <intrins.h>
#include <math.h>
#include <stdio.h>

#define LCD_DB      P0
sbit LCD_RS    = P1^0;
sbit LCD_RW    = P1^1;
sbit LCD_E     = P1^2;

#define uchar unsigned char
#define uint  unsigned int

// SHT10 通信定义
#define noACK 0
#define ACK   1
#define STATUS_REG_W 0x06
#define STATUS_REG_R 0x07
#define MEASURE_TEMP 0x03
#define MEASURE_HUMI 0x05
#define RESET        0x1e

enum SHT_MODE
{
    TEMP,
    HUMI
};

// 引脚定义
sbit SCK  = P3^2;
sbit DATA = P3^3;
sbit D1   = P3^4; // 低温指示灯
sbit D2   = P3^5; // 高温指示灯
sbit D3   = P3^6; // 低湿指示灯
sbit D4   = P3^7; // 高湿指示灯

sbit key_set  = P1^3;
sbit key_up   = P1^4;
sbit key_down = P1^5;

sbit PWMZ  = P2^0; // 温度调节正转
sbit PWMF  = P2^1; // 温度调节反转
sbit PWMZ2 = P2^3; // 湿度调节正转
sbit PWMF2 = P2^4; // 湿度调节反转
sbit Alarm = P2^5; // 蜂鸣器报警

// 全局变量
uchar selectnum = 0; // 0:正常显示 1:设温度上限 2:设温度下限 3:设湿度上限 4:设湿度下限
bit temp_alarm_flag = 1;
bit rh_alarm_flag   = 1;

unsigned char CYCLE, PWM_ON;
uchar flag;
unsigned char CYCLE2, PWM_ON2;
uchar flag2;

// 报警阈值（放大10倍存储，260代表26.0）
unsigned int Alarm_temp_up      = 260;
unsigned int Alarm_temp_low     = 240;
unsigned int Alarm_humidity_up  = 700;
unsigned int Alarm_humidity_low = 500;

unsigned int wendu, shidu;

typedef union
{
    unsigned int i;
    float f;
} value_t;

value_t humi_val, temp_val;
unsigned char error, checksum;

// 函数声明
void LCD_init(void);
void LCD_write_command(uchar dat);
void LCD_write_data(uchar dat);
void LCD_disp_char(uchar x, uchar y, uchar dat);
void LCD_disp_str(uchar x, uchar y, uchar *str);
void LCD_disp_num(uchar x, uchar y, uint num);
void delay_n10us(uint n);
void delay1ms(uint z);
void Key_function_scan(void);
void calc_dht90(float *p_humidity, float *p_temperature);
void s_transstart(void);
void s_connectionreset(void);
char s_write_byte(unsigned char value);
char s_read_byte(unsigned char ack);
char s_measure(unsigned char *p_value, unsigned char *p_checksum, unsigned char mode);
void Alarm_Limit(void);
void SysInit_two(void);
void dis(void);

// 延时函数
void delay_n10us(uint n)
{
    uint i;
    for(i = n; i > 0; i--)
    {
        _nop_();_nop_();_nop_();_nop_();_nop_();_nop_();
    }
}

void delay1ms(uint z)
{
    uint x, y;
    for(x = z; x > 0; x--)
        for(y = 110; y > 0; y--);
}

// ==========================================
// 高兼容性 LCD1602 驱动函数 (y=0第一行，y=1第二行)
// ==========================================
void LCD_write_command(uchar dat)
{
    LCD_RS = 0;
    LCD_RW = 0;
    LCD_E  = 0;
    LCD_DB = dat;       // 先稳定数据总线，再拉高使能脚
    delay_n10us(10);
    LCD_E  = 1;
    delay_n10us(25);    // 加宽使能脉冲宽度
    LCD_E  = 0;
    delay_n10us(60);    // 等待指令执行完毕
}

void LCD_write_data(uchar dat)
{
    LCD_RS = 1;
    LCD_RW = 0;
    LCD_E  = 0;
    LCD_DB = dat;
    delay_n10us(10);
    LCD_E  = 1;
    delay_n10us(25);
    LCD_E  = 0;
    delay_n10us(60);
}

void LCD_init(void)
{
    delay1ms(30);               // 上电充分延时等待 LCD 内部复位
    LCD_write_command(0x38);    // 16x2显示，5x7点阵，8位数据接口
    delay1ms(5);
    LCD_write_command(0x38);    // 重复发送确保初始化成功
    delay1ms(5);
    LCD_write_command(0x0c);    // 开显示，不显示光标
    delay1ms(5);
    LCD_write_command(0x06);    // 读写后指针自动加1
    delay1ms(5);
    LCD_write_command(0x01);    // 清屏指令
    delay1ms(15);               // 清屏后充分延时，防止首行地址指令(0x80)丢失
}

void LCD_disp_char(uchar x, uchar y, uchar dat)
{
    uchar address;
    if(x > 15) x = 15;
    if(y == 0)
        address = 0x80 + x;     // 第一行起始地址 0x80
    else
        address = 0xc0 + x;     // 第二行起始地址 0xc0
    LCD_write_command(address);
    delay_n10us(20);
    LCD_write_data(dat);
}

void LCD_disp_str(uchar x, uchar y, uchar *str)
{
    uchar address;
    if(x > 15) x = 15;
    if(y == 0)
        address = 0x80 + x;     // 第一行起始地址 0x80
    else
        address = 0xc0 + x;     // 第二行起始地址 0xc0
    LCD_write_command(address);
    delay_n10us(20);
    while(*str != '\0')
    {
        LCD_write_data(*str);
        str++;
    }
}

// 辅助显示函数：显示 XX.X 格式数据
void LCD_disp_num(uchar x, uchar y, uint num)
{
    LCD_disp_char(x,     y, (num % 1000) / 100 + '0');
    LCD_disp_char(x + 1, y, (num % 100) / 10 + '0');
    LCD_disp_str(x + 2,  y, ".");
    LCD_disp_char(x + 3, y, (num % 10) + '0');
}

// ==========================================
// SHT10 温湿度传感器驱动
// ==========================================
void s_transstart(void)
{
    DATA = 1; SCK = 0;
    _nop_();
    SCK = 1;
    _nop_();
    DATA = 0;
    _nop_();
    SCK = 0;
    _nop_();_nop_();_nop_();
    SCK = 1;
    _nop_();
    DATA = 1;
    _nop_();
    SCK = 0;
}

void s_connectionreset(void)
{
    unsigned char i;
    DATA = 1; SCK = 0;
    for(i = 0; i < 9; i++)
    {
        SCK = 1;
        _nop_();
        SCK = 0;
        _nop_();
    }
    s_transstart();
}

char s_write_byte(unsigned char value)
{
    unsigned char i, error = 0;
    for(i = 0x80; i > 0; i /= 2)
    {
        if(i & value) DATA = 1;
        else          DATA = 0;
        SCK = 1;
        _nop_();_nop_();_nop_();
        SCK = 0;
    }
    DATA = 1;
    SCK  = 1;
    error = DATA;
    _nop_();_nop_();_nop_();
    SCK  = 0;
    DATA = 1;
    return error;
}

char s_read_byte(unsigned char ack)
{
    unsigned char i, val = 0;
    DATA = 1;
    for(i = 0x80; i > 0; i /= 2)
    {
        SCK = 1;
        if(DATA) val |= i;
        _nop_();_nop_();_nop_();
        SCK = 0;
    }
    if(ack == 1) DATA = 0;
    else         DATA = 1;
    _nop_();_nop_();_nop_();
    SCK = 1;
    _nop_();_nop_();_nop_();
    SCK = 0;
    _nop_();_nop_();_nop_();
    DATA = 1;
    return val;
}

char s_measure(unsigned char *p_value, unsigned char *p_checksum, unsigned char mode)
{
    unsigned char error = 0;
    unsigned int i;
    s_transstart();
    switch(mode)
    {
        case TEMP: error += s_write_byte(MEASURE_TEMP); break;
        case HUMI: error += s_write_byte(MEASURE_HUMI); break;
        default: break;
    }
    for(i = 0; i < 65535; i++)
        if(DATA == 0) break;
    if(DATA) error += 1;

    // 完整读取16位数据（Keil C51 大端存储：p_value[0]高字节，p_value[1]低字节）
    *(p_value)     = s_read_byte(ACK);   // 读高8位
    *(p_value + 1) = s_read_byte(ACK);   // 读低8位
    *p_checksum    = s_read_byte(noACK); // 读CRC校验
    return error;
}

void calc_dht90(float *p_humidity, float *p_temperature)
{
    const float C1 = -2.0468;
    const float C2 = +0.0367;
    const float C3 = -0.0000015955;
    const float T1 = +0.01;
    const float T2 = +0.00008;

    float rh = *p_humidity;
    float t  = *p_temperature;
    float rh_lin;
    float rh_true;
    float t_C;

    t_C     = t * 0.01 - 40.1;
    rh_lin  = C3 * rh * rh + C2 * rh + C1;
    rh_true = (t_C - 25.0) * (T1 + T2 * rh) + rh_lin;

    if(rh_true > 100.0) rh_true = 100.0;
    if(rh_true < 0.1)   rh_true = 0.1;

    *p_temperature = t_C;
    *p_humidity    = rh_true;
}

// ==========================================
// 按键设置与控制逻辑
// ==========================================
void Key_function_scan(void)
{
    if(key_set == 0)
    {
        delay1ms(15);
        if(key_set == 0)
        {
            selectnum++;
            if(selectnum > 4) selectnum = 0;
            LCD_write_command(0x01);
            delay1ms(10);

            if(selectnum == 0)
            {
                LCD_disp_str(0, 0, "Temp:           ");
                LCD_disp_str(0, 1, "Humi:           ");
            }
            else if(selectnum == 1)
            {
                LCD_disp_str(0, 0, "Set Temp High:  ");
                LCD_disp_num(5, 1, Alarm_temp_up);
            }
            else if(selectnum == 2)
            {
                LCD_disp_str(0, 0, "Set Temp Low:   ");
                LCD_disp_num(5, 1, Alarm_temp_low);
            }
            else if(selectnum == 3)
            {
                LCD_disp_str(0, 0, "Set Humi High:  ");
                LCD_disp_num(5, 1, Alarm_humidity_up);
            }
            else if(selectnum == 4)
            {
                LCD_disp_str(0, 0, "Set Humi Low:   ");
                LCD_disp_num(5, 1, Alarm_humidity_low);
            }
            while(!key_set);
        }
    }

    if(key_up == 0 && selectnum != 0)
    {
        delay1ms(15);
        if(key_up == 0)
        {
            if(selectnum == 1) { if(++Alarm_temp_up > 999) Alarm_temp_up = 0; LCD_disp_num(5, 1, Alarm_temp_up); }
            if(selectnum == 2) { if(++Alarm_temp_low > 999) Alarm_temp_low = 0; LCD_disp_num(5, 1, Alarm_temp_low); }
            if(selectnum == 3) { if(++Alarm_humidity_up > 999) Alarm_humidity_up = 0; LCD_disp_num(5, 1, Alarm_humidity_up); }
            if(selectnum == 4) { if(++Alarm_humidity_low > 999) Alarm_humidity_low = 0; LCD_disp_num(5, 1, Alarm_humidity_low); }
            while(!key_up);
        }
    }

    if(key_down == 0 && selectnum != 0)
    {
        delay1ms(15);
        if(key_down == 0)
        {
            if(selectnum == 1) { if(Alarm_temp_up == 0) Alarm_temp_up = 999; else Alarm_temp_up--; LCD_disp_num(5, 1, Alarm_temp_up); }
            if(selectnum == 2) { if(Alarm_temp_low == 0) Alarm_temp_low = 999; else Alarm_temp_low--; LCD_disp_num(5, 1, Alarm_temp_low); }
            if(selectnum == 3) { if(Alarm_humidity_up == 0) Alarm_humidity_up = 999; else Alarm_humidity_up--; LCD_disp_num(5, 1, Alarm_humidity_up); }
            if(selectnum == 4) { if(Alarm_humidity_low == 0) Alarm_humidity_low = 999; else Alarm_humidity_low--; LCD_disp_num(5, 1, Alarm_humidity_low); }
            while(!key_down);
        }
    }
}

void Alarm_Limit(void)
{
    if(wendu <= Alarm_temp_low)
    {
        D1 = 0; D2 = 1;
        temp_alarm_flag = 0;
        flag = 1;
        PWMF = 0;
        TR0 = 1;
    }
    else if(wendu >= Alarm_temp_up)
    {
        D2 = 0; D1 = 1;
        temp_alarm_flag = 0;
        flag = 0;
        PWMZ = 0;
        TR0 = 1;
    }
    else
    {
        D1 = 1; D2 = 1;
        temp_alarm_flag = 1;
        TR0 = 0;
        PWMZ = 0;
        PWMF = 0;
    }

    if(shidu <= Alarm_humidity_low)
    {
        D3 = 0; D4 = 1;
        rh_alarm_flag = 0;
        flag2 = 1;
        PWMF2 = 0;
        TR1 = 1;
    }
    else if(shidu >= Alarm_humidity_up)
    {
        D4 = 0; D3 = 1;
        rh_alarm_flag = 0;
        flag2 = 0;
        PWMZ2 = 0;
        TR1 = 1;
    }
    else
    {
        D3 = 1; D4 = 1;
        rh_alarm_flag = 1;
        TR1 = 0;
        PWMZ2 = 0;
        PWMF2 = 0;
    }

    if(temp_alarm_flag == 0 || rh_alarm_flag == 0)
    {
        Alarm = ~Alarm;
    }
    else
    {
        Alarm = 1;
    }
}

void SysInit_two(void)
{
    TMOD = 0x11;
    TH0  = (65536 - 1000) / 256;
    TL0  = (65536 - 1000) % 256;
    TR0  = 0;
    ET0  = 1;

    TH1  = (65536 - 1000) / 256;
    TL1  = (65536 - 1000) % 256;
    TR1  = 0;
    ET1  = 1;
    EA   = 1;
}

void dis(void)
{
    error = 0;
    error += s_measure((unsigned char *)&humi_val.i, &checksum, HUMI);
    error += s_measure((unsigned char *)&temp_val.i, &checksum, TEMP);
    if(error != 0)
    {
        s_connectionreset();
    }
    else
    {
        humi_val.f = (float)humi_val.i;
        temp_val.f = (float)temp_val.i;
        calc_dht90(&humi_val.f, &temp_val.f);

        wendu = (unsigned int)(10 * temp_val.f);
        LCD_disp_num(6, 0, wendu);
        LCD_disp_char(10, 0, 0xdf); // 摄氏度符号 °
        LCD_disp_str(11, 0, "C");

        shidu = (unsigned int)(10 * humi_val.f);
        LCD_disp_num(6, 1, shidu);
        LCD_disp_str(10, 1, "%RH");
    }
}

void main(void)
{
    LCD_init();
    SysInit_two();
    s_connectionreset();

    LCD_disp_str(0, 0, "Temp:           ");
    LCD_disp_str(0, 1, "Humi:           ");
    delay1ms(200);

    CYCLE   = 10;
    PWM_ON  = 5;
    CYCLE2  = 10;
    PWM_ON2 = 5;

    while(1)
    {
        Key_function_scan();
        if(selectnum == 0)
        {
            dis();
            Alarm_Limit();
        }
    }
}

void tim(void) interrupt 1 using 1
{
    static unsigned char count = 0;
    TH0 = (65536 - 1000) / 256;
    TL0 = (65536 - 1000) % 256;

    if(flag == 1)
    {
        PWMZ = (count < PWM_ON) ? 1 : 0;
    }
    else
    {
        PWMF = (count < PWM_ON) ? 1 : 0;
    }

    count++;
    if(count >= CYCLE) count = 0;
}

void timer1(void) interrupt 3
{
    static unsigned char count2 = 0;
    TH1 = (65536 - 1000) / 256;
    TL1 = (65536 - 1000) % 256;

    if(flag2 == 1)
    {
        PWMZ2 = (count2 < PWM_ON2) ? 1 : 0;
    }
    else
    {
        PWMF2 = (count2 < PWM_ON2) ? 1 : 0;
    }

    count2++;
    if(count2 >= CYCLE2) count2 = 0;
}
