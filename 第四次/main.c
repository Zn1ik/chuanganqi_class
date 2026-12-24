#include <reg51.h>       // 定义单片机SFR头文件
#include <intrins.h>     // 内部函数库文件

sbit LCM_RS = P3^0;      // P3.0控制液晶的RS引脚
sbit LCM_RW = P3^1;      // P3.1控制液晶的RW引脚
sbit LCM_EN = P3^7;      // P3.7控制液晶的EN引脚

#define BUSY  0x80       // 液晶“忙”标志
#define DATAPORT P1      // 液晶数据口P1

#define uchar unsigned char // 无符号字符变量
#define uint  unsigned int  // 无符号整型变量

#define L 50             // 设定车轮周长 50cm

uchar str0[16], str1[16];
uint count;
uint speed;              // 速度类型
unsigned long time;      // 定时时间(微秒)

void delay(uint k);
void lcd_wait(void);
void display();
void initLCM();
void WriteCommandLCM(uchar WCLCM, uchar BusyC);
void WriteDataLCM(uchar WDLCM);
void STR();
void account();

/*********外部中断0：车轮转一圈触发一次*********/
void int0_isr(void) interrupt 0 
{
    unsigned int temp;
    TR0 = 0; // 关定时器0
    
    temp = TH0;
    temp = ((temp << 8) | TL0); 
    
    // 修正1：减去定时器的初值 0x3caf(15535)，得到真实流逝的计数值。
    // 每次溢出真实时间为 65536 - 15535 = 50001 微秒。
    // 必须强制转换为 unsigned long，防止 count*50001 溢出16位。
    time = (unsigned long)count * 50001 + (temp - 0x3caf); 
    
    count = 0;       // 清零溢出次数
    TH0 = 0x3c;      // 重新赋初值
    TL0 = 0xaf;
    TR0 = 1;         // 启动定时器
}

/*********定时器0中断：每次溢出约50ms*********/
void time0_isr(void) interrupt 1 
{
    TH0 = 0x3c;
    TL0 = 0xaf;
    count++;         // 溢出次数+1
}

void main(void)
{
    TMOD = 0x01;     // TMOD T0选用方式1(16位定时器)
    IP |= 0x01;      // INT0 中断优先
    TCON |= 0x11;    // IT0=1(下降沿触发), TR0=1(启动定时器)
    IE |= 0x83;      // EA=1(总中断), EX0=1(外部中断0), ET0=1(定时器0中断)
    
    TH0 = 0x3c;      // T0初值高8位
    TL0 = 0xaf;      // T0初值低8位
    
    initLCM();       // 液晶初始化
    WriteCommandLCM(0x01, 1); // 清屏
    
    for(;;)
    {
        account();
        display();
    }
}

/*********速度计算函数*********/
void account()
{
    if (time > 0) 
    {
        // 修正2：真实速度(km/h) = 1800000 / time。
        // 为了在屏幕显示两位小数，放大100倍，即 180000000 / time
        // 加上 UL 后缀强制按无符号长整型计算，防止数据溢出
        speed = 180000000UL / time; 
    }
    else 
    {
        speed = 0; 
    }
}

/*********格式化显示字符串*********/
void STR()
{
    str0[0] = 'S'; str0[1] = 'p'; str0[2] = 'e'; str0[3] = 'e'; str0[4] = 'd'; str0[5] = ':';
    
    // 修正3：正确的取位逻辑，从放大100倍的速度中提取各位
    str0[6] = (speed / 10000) % 10 + 0x30; // 百位
    str0[7] = (speed / 1000) % 10 + 0x30;  // 十位
    str0[8] = (speed / 100) % 10 + 0x30;   // 个位
    str0[9] = '.';                         // 小数点
    str0[10] = (speed / 10) % 10 + 0x30;   // 十分位
    str0[11] = speed % 10 + 0x30;          // 百分位
    
    str0[12] = 'k'; str0[13] = 'm'; str0[14] = '/'; str0[15] = 'h';
}

/*********延时函数(约k毫秒)*********/
void delay(uint k)
{
    uint i, j;
    for(i = 0; i < k; i++)
    {
        for(j = 0; j < 60; j++);
    }
}

/*********写命令到LCD子函数*********/
void WriteCommandLCM(uchar WCLCM, uchar BusyC)
{
    if(BusyC) lcd_wait();  // 若液晶“忙”，等待
    DATAPORT = WCLCM;      // 写命令
    LCM_RS = 0;            // 选中指令寄存器
    LCM_RW = 0;            // 写模式
    LCM_EN = 1;            // 使能有效
    _nop_(); _nop_(); _nop_();
    LCM_EN = 0;
}

/*********写数据到LCD子函数*********/
void WriteDataLCM(uchar WDLCM)
{
    lcd_wait();            // 检测忙信号
    DATAPORT = WDLCM;      // 写数据
    LCM_RS = 1;            // 选中数据寄存器
    LCM_RW = 0;            // 写模式
    LCM_EN = 1;
    _nop_(); _nop_(); _nop_();
    LCM_EN = 0;
}

/*********lcd内部等待函数*********/
void lcd_wait(void)
{
    DATAPORT = 0xff;
    LCM_EN = 1;
    LCM_RS = 0;
    LCM_RW = 1;
    _nop_(); _nop_(); _nop_();
    while(DATAPORT & BUSY) // 检测忙标志位
    {  
        LCM_EN = 0;
        _nop_(); _nop_();
        LCM_EN = 1;
        _nop_(); _nop_();
    }
    LCM_EN = 0;
}

/*********LCD初始化子函数*********/
void initLCM()
{
    DATAPORT = 0;
    delay(15);             // 修正4：原代码 ddelay 拼写错误
    WriteCommandLCM(0x38, 0); // 三次显示模式设置，不检测忙信号
    delay(5);
    WriteCommandLCM(0x38, 0);
    delay(5);
    WriteCommandLCM(0x38, 0);
    delay(5);
    WriteCommandLCM(0x38, 1); // 8bit数据传送，2行显示，5×7字型
    WriteCommandLCM(0x08, 1); // 关闭显示
    WriteCommandLCM(0x01, 1); // 清屏
    WriteCommandLCM(0x06, 1); // 显示光标右移设置
    WriteCommandLCM(0x0c, 1); // 显示屏打开，光标不显示，不闪烁
}

/*********显示指定坐标的一个字符*********/
void DisplayOneChar(uchar X, uchar Y, uchar DData)
{
    Y &= 1;
    X &= 15;
    if(Y) X |= 0x40;      // 若y为1（显示第二行），地址码+0x40
    X |= 0x80;            // 指令码为地址码+0x80
    WriteCommandLCM(X, 0);
    WriteDataLCM(DData);
}

/*********显示指定坐标的一串字符*********/
void DisplayListChar(uchar X, uchar Y, uchar *DData)
{
    uchar ListLength = 0;
    Y &= 0x01;
    X &= 0x0f;
    while(X < 16)
    {
        DisplayOneChar(X, Y, DData[ListLength]);
        ListLength++;
        X++;
    }
}

/*********界面刷新函数*********/
void display()
{
    STR(); 
    DisplayListChar(0, 0, str0);
    // DisplayListChar(0, 1, str1); // 如果你的下排没有内容，这句可以注销掉
}