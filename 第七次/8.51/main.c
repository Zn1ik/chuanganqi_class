#include <reg51.h>   // 预处理命令，定义SFR的头文件
#include <math.h>
#include <intrins.h> // 内部函数库文件

#define uchar unsigned char // 定义缩写字符uchar
#define uint  unsigned int  // 定义缩写字符uint
#define lcd_data P0         // 定义LCD1602接口P0

sbit DQ     = P1^7;  // 将18B20 DQ位定义为P1.7引脚
sbit lcd_RS = P2^0;  // 将LCD1602 RS位定义为P2.0引脚
sbit lcd_RW = P2^1;  // 将LCD1602 RW位定义为P2.1引脚
sbit lcd_EN = P2^2;  // 将LCD1602 EN位定义为P2.2引脚
sbit BEEP   = P3^0;  // 测量超出指定范围，报警
sbit Trig   = P2^5;  // HC-SR04触发信号输入
sbit Echo   = P2^6;  // HC-SR04回响信号输出

uint Distance;       // 测量的距离值
uint SPEEDSOUND;     // 声速
uint t[2];           // 存放温度及距离转换时的中间变量

uchar Buffer1[12] = {0x20, 0x20, 0x20, 0x20, 0x63, 0x6d, '\0'}; // 距离显示 "    cm"
uchar tab[16]     = {0x20, 0x20, 0x20, 0x20, 0x44, 0x69, 0x73, 0x74, 0x61, 0x6e, 0x63, 0x65, '\0'}; // 显示 "    Distance"

/********** LCD显示子程序 ************/
void delay20us(void) // 20us延时
{
    unsigned char a;
    for(a = 100; a > 0; a--);
}

void delay_20ms(void) // 延时20ms函数
{
    uchar i, temp;
    for(i = 20; i > 0; i--)
    {
        temp = 248;
        while(--temp);
        temp = 248;
        while(--temp);
    }
}

void delay_38us(void) // 延时38us函数
{
    uchar temp;
    temp = 18;
    while(--temp);
}

void delay_1520us(void) // 延时1520us函数
{
    uchar i, temp;
    for(i = 3; i > 0; i--)
    {
        temp = 252;
        while(--temp);
    }
}

uchar lcd_rd_status(void) // 读取LCD1602的状态，主要用于判断忙
{
    uchar tmp_sts;
    lcd_data = 0xff; // 初始化P0口
    lcd_RW = 1;      // RW=1 读
    lcd_RS = 0;      // RS=0 命令，合起来表示读状态
    lcd_EN = 1;      // EN=1，打开EN
    tmp_sts = lcd_data; // 读取状态到tmp_sts
    lcd_EN = 0;      // 关掉LCD1602
    lcd_RW = 0;      // 把LCD1602设置成写
    return tmp_sts;
}

void lcd_wr_com(uchar command) // 写一个命令到LCD1602
{
    while(0x80 & lcd_rd_status()); // 判断LCD1602是否忙
    lcd_RW = 0;
    lcd_RS = 0;         // RW=0，RS=0 写命令
    lcd_data = command; // 把需要写的命令写到数据线上
    lcd_EN = 1;
    lcd_EN = 0;         // EN输出高电平脉冲，命令写入
}

void lcd_wr_data(uchar sjdata) // 写一个显示数据到LCD1602
{
    while(0x80 & lcd_rd_status()); // 判断LCD1602是否忙
    lcd_RW = 0;
    lcd_RS = 1;        // RW=0，RS=1 写显示数据
    lcd_data = sjdata; // 把需要写的显示数据写到数据线上
    lcd_EN = 1;
    lcd_EN = 0;        // EN输出高电平脉冲，数据写入
    lcd_RS = 0;
}

void Init_lcd(void) // 初始化LCD1602
{
    delay_20ms();
    lcd_wr_com(0x38); // 设置16×2格式，5×8点阵，8位数据接口
    delay_38us();
    lcd_wr_com(0x0c); // 开显示，不显示光标
    delay_38us();
    lcd_wr_com(0x01); // 清屏
    delay_1520us();
    lcd_wr_com(0x06); // 显示一个数据后光标自动+1
}

void GotoXY(uchar x, uchar y) // 设定位置，x为列，y为行
{
    if(y == 0)
        lcd_wr_com(0x80 | x); // 第一行
    if(y == 1)
        lcd_wr_com(0xc0 | x); // 第二行
}

void Print(uchar *str) // 显示字符串函数
{
    while(*str != '\0')
    {
        lcd_wr_data(*str);
        str++;
    }
}

void LCD_Print(uchar x, uchar y, uchar *str) // 在指定位置显示字符串
{
    GotoXY(x, y);
    Print(str);
}

/**** 温度转换函数，2字节转换为1字节 *****************/
uchar convert1(void) // 温度转化程序，返回转换后的整数温度值
{
    uchar x = 0x00;
    if(t[1] > 0x07) // 判断温度为负值
    {
        x = 14;
    }
    else            // 温度为正值
    {
        t[1] <<= 4;          // 将高字节左移4位
        t[1] = t[1] & 0x70;  // 取出高字节的3个有效数字位
        x = t[0];            // 将t[0]暂存到x
        x >>= 4;             // 右移4位
        x = x & 0x0f;        // 取出t[0]的高四位
        t[1] = t[1] | x;     // 将高低字节的有效值的整数部分拼成一个字节
        x = t[1];
    }
    return x;
}

/******************* DS18B20驱动函数 **********************/
void delay_18B20(uint i) // 延时程序
{
    while(i--);
}

void Init_DS18B20(void) // DS18B20初始化函数
{
    uchar x = 0;
    DQ = 1;          // DQ复位
    delay_18B20(8);  // 稍做延时
    DQ = 0;          // 单片机将DQ拉低
    delay_18B20(80); // 精确延时大于480us
    DQ = 1;          // 拉高总线
    delay_18B20(14);
    x = DQ;          // 若x=0则初始化成功，若x=1则初始化失败
    delay_18B20(20);
}

uchar ReadOneChar(void) // DS18B20读一个字节函数
{
    unsigned char i = 0;
    unsigned char dat0 = 0;
    for(i = 8; i > 0; i--)
    {
        DQ = 0;          // 读前总线保持为低
        dat0 >>= 1;
        DQ = 1;          // 开始读总线释放
        if(DQ)           // 从DS18B20总线读得一位
            dat0 |= 0x80;
        delay_18B20(4);  // 延时一段时间
    }
    return dat0;
}

void WriteOneChar(uchar dat1) // DS18B20写一个字节函数
{
    uchar i = 0;
    for(i = 8; i > 0; i--)
    {
        DQ = 0;          // 开始写入前总线拉低
        DQ = dat1 & 0x01;// 写入下一位
        delay_18B20(5);
        DQ = 1;          // 重新释放总线
        dat1 >>= 1;      // 移位准备下一位
    }
}

void ReadTemperature(void) // 读取DS18B20当前温度
{
    delay_18B20(80);
    Init_DS18B20();
    WriteOneChar(0xCC); // 跳过读序号列号的操作
    WriteOneChar(0x44); // 启动温度转换
    delay_18B20(80);
    Init_DS18B20();     // DS18B20初始化
    WriteOneChar(0xCC); // 跳过读序号列号的操作
    WriteOneChar(0xBE); // 读取温度寄存器
    delay_18B20(80);
    t[0] = ReadOneChar(); // 读取温度值低位
    t[1] = ReadOneChar(); // 读取温度值高位
}

/******************* HC-SR04超声波测距函数 **********************/
void HCSR04_Initialize(void) // HC-SR04初始化
{
    SPEEDSOUND = 334.1 + 25 * 0.61; // 温度为25°C时声速的值
    Trig = 0;
    Echo = 1;    // 51单片机作为输入口必须先置1
    TMOD = 0x01; // T0定时方式1
}

float MeasuringDistance(void) // 测量距离（带超时保护）
{
    uint timeout = 0;
    TH0 = 0;
    TL0 = 0;       // 定时器清零
    Echo = 1;      // 确保Echo处于高阻输入状态
    Trig = 1;      // 生成触发脉冲
    delay20us();
    Trig = 0;

    // 等待回响信号变高电平，加入超时防止死等
    while(!Echo)
    {
        timeout++;
        if(timeout > 30000) return 0; // 超时未收到信号，返回0
    }

    TR0 = 1;       // 启动定时器0
    timeout = 0;

    // 等待回响信号变低电平，加入超时防止死等
    while(Echo)
    {
        timeout++;
        if(timeout > 60000)
        {
            TR0 = 0;
            return 0; // 超时返回0
        }
    }
    TR0 = 0;       // 关闭定时器0

    return ((float)SPEEDSOUND * (TH0 * 256.0 + TL0)) / 2000.0; // 返回距离值mm
}

void DisplayDistance(void) // 显示距离
{
    Distance = (uint)MeasuringDistance();
    if(Distance < 20 && Distance > 0) // 距离小于20mm且有效时报警
    {
        BEEP = 0;
    }
    else
    {
        BEEP = 1;
    }
    t[1] = Distance / 10;                  // 转换为cm
    Buffer1[1] = t[1] / 100 + 0x30;        // 百位转ASCII
    Buffer1[2] = (t[1] % 100) / 10 + 0x30; // 十位转ASCII
    Buffer1[3] = (t[1] % 100) % 10 + 0x30; // 个位转ASCII
    LCD_Print(4, 1, Buffer1);              // 在第二行显示距离
}

/************************* main主程序 *********************/
void main(void)
{
    uchar x;
    BEEP = 1;        // 关闭报警
    delay_20ms();    // 系统延时20ms启动
    Init_lcd();      // 调用LCD初始化函数
    delay_20ms();
    LCD_Print(0, 0, tab);
    HCSR04_Initialize(); // HC-SR04初始化

    while(1)
    {
        ReadTemperature(); // 测温度，存放在t[1]、t[0]
        delay_18B20(100);
        x = convert1();    // 温度转换，获取结果存入x
        if(x < 14)         // 温度界限判断
            x = 14;
        else if(x > 26)
            x = 26;
        SPEEDSOUND = 334.1 + x * 0.61; // 声速修正(m/s)
        DisplayDistance();             // 显示距离值
        delay_20ms();                  // 适当延时，防止屏幕刷新过快和超声波余波干扰
        delay_20ms();
        delay_20ms();
    }
}