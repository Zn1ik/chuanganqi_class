#include <reg52.h>

#define uchar unsigned char
#define uint  unsigned int
#define ulong unsigned long

/* LCD1602 引脚 */
sbit LCD_RS = P2^0;
sbit LCD_RW = P2^1;
sbit LCD_EN = P2^2;

/* ADC0808 控制引脚 */
sbit ADC_EOC = P3^4;
sbit ADC_ST  = P3^5;
sbit ADC_OE  = P3^6;
sbit ADC_XA  = P3^7;

/* 指示灯、蜂鸣器与按键 */
sbit LED1    = P2^3;
sbit LED2    = P2^4;
sbit BUZZER  = P2^5;
sbit KEY_CH4 = P2^6;

uchar code DISP_TITLE[]    = "    CH4 Data    ";
uchar code DISP_TEMPLATE[] = "CH4:         ppm";
uchar code NUM_TABLE[]     = "0123456789";

uchar ad_value = 0;
ulong gas_conc = 0;

void delay_ms(uint z)
{
    uint x, y;
    for(x = z; x > 0; x--)
        for(y = 110; y > 0; y--);
}

void lcd_write_cmd(uchar cmd)
{
    LCD_RS = 0;
    LCD_RW = 0;
    P0 = cmd;
    delay_ms(1);
    LCD_EN = 1;
    delay_ms(1);
    LCD_EN = 0;
    delay_ms(1);
}

void lcd_write_data(uchar dat)
{
    LCD_RS = 1;
    LCD_RW = 0;
    P0 = dat;
    delay_ms(1);
    LCD_EN = 1;
    delay_ms(1);
    LCD_EN = 0;
    delay_ms(1);
}

void lcd_show_str(uchar row, uchar col, uchar code *str)
{
    uchar addr = (row == 0) ? (0x80 + col) : (0x80 + 0x40 + col);
    lcd_write_cmd(addr);
    while(*str != '\0')
    {
        lcd_write_data(*str);
        str++;
    }
}

void lcd_init(void)
{
    LCD_EN = 0;
    LCD_RW = 0;
    BUZZER = 1;
    LED1 = 0;
    LED2 = 1;
    delay_ms(20);

    lcd_write_cmd(0x38);
    lcd_write_cmd(0x0C);
    lcd_write_cmd(0x06);
    lcd_write_cmd(0x01);
    delay_ms(5);
}

void disp_ch4_conc(ulong conc)
{
    uchar wan, qian, bai, shi, ge;

    if(conc > 99999)
    {
        conc = 99999;
    }

    wan  = (uchar)(conc / 10000);
    qian = (uchar)((conc % 10000) / 1000);
    bai  = (uchar)((conc % 1000) / 100);
    shi  = (uchar)((conc % 100) / 10);
    ge   = (uchar)(conc % 10);

    lcd_write_cmd(0x80 + 0x40 + 5);
    lcd_write_data(NUM_TABLE[wan]);
    lcd_write_cmd(0x80 + 0x40 + 6);
    lcd_write_data(NUM_TABLE[qian]);
    lcd_write_cmd(0x80 + 0x40 + 7);
    lcd_write_data(NUM_TABLE[bai]);
    lcd_write_cmd(0x80 + 0x40 + 8);
    lcd_write_data(NUM_TABLE[shi]);
    lcd_write_cmd(0x80 + 0x40 + 9);
    lcd_write_data(NUM_TABLE[ge]);
}

/* 直接启动 ADC0808 转换并读取 P1（无额外校准步骤） */
uchar adc0808_read_ch0(void)
{
    uchar val;
    uint wait_cnt = 0;

    P1 = 0xFF;
    ADC_XA = 0;
    ADC_OE = 0;

    ADC_ST = 0;
    delay_ms(1);
    ADC_ST = 1;
    delay_ms(1);
    ADC_ST = 0;

    /* 带超时等待转换完成，避免仿真中 EOC 未翻转导致卡死 */
    while((ADC_EOC == 0) && (wait_cnt < 5000))
    {
        wait_cnt++;
    }

    ADC_OE = 1;
    delay_ms(1);
    val = P1;
    ADC_OE = 0;

    return val;
}

void wait_key_start(void)
{
    KEY_CH4 = 1;
    while(1)
    {
        if(KEY_CH4 == 0)
        {
            delay_ms(15);
            if(KEY_CH4 == 0)
            {
                while(!KEY_CH4);
                break;
            }
        }
    }
}

void main(void)
{
    lcd_init();
    lcd_show_str(0, 0, DISP_TITLE);
    lcd_show_str(1, 0, DISP_TEMPLATE);

    wait_key_start();

    while(1)
    {
        ad_value = adc0808_read_ch0();
        gas_conc = (ulong)ad_value * 40;
        disp_ch4_conc(gas_conc);

        if(gas_conc > 5000)
        {
            LED1 = 1;
            LED2 = 0;
            BUZZER = 0;
        }
        else
        {
            LED1 = 0;
            LED2 = 1;
            BUZZER = 1;
        }

        delay_ms(200);
    }
}