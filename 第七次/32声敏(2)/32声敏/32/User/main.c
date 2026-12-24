#include "stm32f10x.h"

#define LCD_RS         (1U<<1)
#define LCD_RW         (1U<<2)
#define LCD_EN         (1U<<3)
#define LCD_DATA_MASK  0x0FF0U

#define TRIG_HIGH() (GPIOB->BSRR=(1U<<14))
#define TRIG_LOW()  (GPIOB->BRR=(1U<<14))
#define ECHO_READ() (GPIOA->IDR&1U)

#define SYS_MHZ       72U
#define SYSTICK_MASK  0xFFFFFFU
#define TIMEOUT_US    30000U
#define TRIG_TIME     50U
#define MEASURE_MS    60U

/* 软件延时 */
static void LCD_Delay_us(unsigned int us)
{
    volatile unsigned int i;
    while(us--)
    {
        for(i=0;i<12;i++)
        {
            __NOP();
            __NOP();
            __NOP();
            __NOP();
            __NOP();
            __NOP();
        }
    }
}

static void LCD_Delay_ms(unsigned int ms)
{
    while(ms--) LCD_Delay_us(1000);
}

/* GPIO初始化 */
void GPIO_Configuration(void)
{
    RCC->APB2ENR|=RCC_APB2ENR_IOPAEN|
                  RCC_APB2ENR_IOPBEN;
    (void)RCC->APB2ENR;

    /* PA0浮空输入，PA1~PA7推挽输出 */
    GPIOA->CRL=0x22222224;

    /* PA8~PA11推挽输出 */
    GPIOA->CRH=(GPIOA->CRH&0xFFFF0000)|0x00002222;

    /* PB14推挽输出 */
    GPIOB->CRH=(GPIOB->CRH&0xF0FFFFFF)|0x02000000;

    /* PB0运行指示 */
    GPIOB->CRL=(GPIOB->CRL&0xFFFFFFF0)|0x00000002;

    GPIOA->BRR=LCD_RS|LCD_RW|LCD_EN|LCD_DATA_MASK;
    GPIOB->BRR=(1U<<14)|(1U<<0);
}

/* SysTick初始化 */
void SysTick_Init(void)
{
    SysTick->CTRL=0;
    SysTick->LOAD=0xFFFFFF;
    SysTick->VAL=0;
    SysTick->CTRL=5;
    __NOP();
    __NOP();
}

/* 获取经过的时钟周期 */
uint32_t SysTick_Elapsed(uint32_t start)
{
    return (start-SysTick->VAL)&SYSTICK_MASK;
}

/* 微秒延时 */
void Delay_us(uint32_t us)
{
    uint32_t start=SysTick->VAL;
    uint32_t ticks=us*SYS_MHZ;

    while(SysTick_Elapsed(start)<ticks);
}

/* 毫秒延时 */
void Delay_ms(uint32_t ms)
{
    while(ms--) Delay_us(1000);
}

/* LCD数据总线 */
void LCD_SetData(unsigned char Data)
{
    GPIOA->BRR=LCD_DATA_MASK;
    GPIOA->BSRR=((unsigned int)Data<<4);
}

/* LCD写命令 */
void LCD_WriteCmd(unsigned char Cmd)
{
    GPIOA->BRR=LCD_RS|LCD_RW|LCD_EN;
    LCD_SetData(Cmd);
    LCD_Delay_us(2);
    GPIOA->BSRR=LCD_EN;
    LCD_Delay_us(2);
    GPIOA->BRR=LCD_EN;
    LCD_Delay_us(50);

    if(Cmd==0x01||Cmd==0x02)
        LCD_Delay_ms(2);
}

/* LCD写数据 */
void LCD_WriteData(unsigned char Data)
{
    GPIOA->BSRR=LCD_RS;
    GPIOA->BRR=LCD_RW|LCD_EN;
    LCD_SetData(Data);
    LCD_Delay_us(2);
    GPIOA->BSRR=LCD_EN;
    LCD_Delay_us(2);
    GPIOA->BRR=LCD_EN;
    LCD_Delay_us(50);
}

/* LCD初始化 */
void LCD_Init(void)
{
    LCD_Delay_ms(20);
    LCD_WriteCmd(0x30);
    LCD_Delay_ms(5);
    LCD_WriteCmd(0x30);
    LCD_Delay_ms(1);
    LCD_WriteCmd(0x30);
    LCD_WriteCmd(0x38);
    LCD_WriteCmd(0x08);
    LCD_WriteCmd(0x01);
    LCD_WriteCmd(0x06);
    LCD_WriteCmd(0x0C);
}

/* 设置光标 */
void LCD_SetCursor(unsigned char x,unsigned char y)
{
    LCD_WriteCmd((y?0xC0:0x80)+x);
}

/* 显示字符 */
void LCD_ShowChar(unsigned char x,unsigned char y,unsigned char Char)
{
    LCD_SetCursor(x,y);
    LCD_WriteData(Char);
}

/* 显示字符串 */
void LCD_ShowString(unsigned char x,unsigned char y,const char *String)
{
    LCD_SetCursor(x,y);
    while(*String!='\0'&&x<16)
    {
        LCD_WriteData(*String++);
        x++;
    }
}

/* 第二行居中显示三位数距离（单位：cm） */
void LCD_ShowDistanceCenter(uint32_t Distance)
{
    uint32_t cm = Distance / 10U;

    if(cm > 999U)
        cm = 999U;

    LCD_ShowString(0, 1, "     ");

    if(cm >= 100U)
        LCD_WriteData((cm / 100U) % 10U + '0');
    else
        LCD_WriteData(' ');

    if(cm >= 10U)
        LCD_WriteData((cm / 10U) % 10U + '0');
    else
        LCD_WriteData(' ');

    LCD_WriteData((cm % 10U) + '0');
    LCD_ShowString(8, 1, "cm      ");
}

/* 第二行居中显示状态文字 */
void LCD_ShowLine2Center(const char *msg)
{
    LCD_ShowString(0, 1, "                ");
    {
        unsigned char len = 0;
        const char *p = msg;
        while(*p++ != '\0') len++;
        if(len < 16)
            LCD_ShowString((16 - len) / 2, 1, msg);
        else
            LCD_ShowString(0, 1, msg);
    }
}

/* LCD清屏 */
void LCD_Clear(void)
{
    LCD_WriteCmd(0x01);
}

/* 超声波触发 */
void SRF04_Trigger(void)
{
    TRIG_LOW();
    Delay_us(10);
    TRIG_HIGH();
    Delay_us(TRIG_TIME);
    TRIG_LOW();
}

/* 超声波回波测量 */
uint8_t SRF04_GetEcho(uint32_t *EchoTime)
{
    uint32_t start;
    uint32_t ticks;

    *EchoTime=0;

    /* 等待PA0恢复低电平 */
    start=SysTick->VAL;
    while(ECHO_READ())
    {
        if(SysTick_Elapsed(start)>=TIMEOUT_US*SYS_MHZ)
            return 3;
    }

    /* PB14发送触发脉冲 */
    SRF04_Trigger();

    /* 等待PA0上升沿 */
    start=SysTick->VAL;
    while(!ECHO_READ())
    {
        if(SysTick_Elapsed(start)>=TIMEOUT_US*SYS_MHZ)
            return 1;
    }

    /* 记录高电平开始时间 */
    start=SysTick->VAL;

    /* 等待PA0下降沿 */
    while(ECHO_READ())
    {
        if(SysTick_Elapsed(start)>=TIMEOUT_US*SYS_MHZ)
            return 2;
    }

    /* 计算回波时间 */
    ticks=SysTick_Elapsed(start);
    *EchoTime=(ticks+SYS_MHZ/2)/SYS_MHZ;

    return 0;
}

/* 距离计算，单位0.1cm */
uint32_t SRF04_GetDistance(uint32_t EchoTime)
{
    return (EchoTime*10U+29U)/58U;
}

/* 主函数 */
int main(void)
{
    uint32_t EchoTime=0;
    uint32_t Distance=0;
    uint8_t Status=0;

    GPIO_Configuration();
    LCD_Init();
    SysTick_Init();

    LCD_ShowString(0,0,"    SRF04 V3    ");
    LCD_ShowString(0,1,"    PB14-PA0    ");

    Delay_ms(20);

    LCD_Clear();
    LCD_ShowString(0,0,"   Distance:    ");

    while(1)
    {
        /* 运行状态指示 */
        GPIOB->ODR^=(1U<<0);

        /* 获取回波时间 */
        Status=SRF04_GetEcho(&EchoTime);

        if(Status==0)
        {
            Distance=SRF04_GetDistance(EchoTime);
            LCD_ShowDistanceCenter(Distance);
        }
        else if(Status==1)
        {
            LCD_ShowLine2Center("NO ECHO");
        }
        else if(Status==2)
        {
            LCD_ShowLine2Center("TIMEOUT");
        }
        else
        {
            LCD_ShowLine2Center("ECHO HIGH");
        }

        Delay_ms(MEASURE_MS);
    }
}
