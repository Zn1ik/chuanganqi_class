/* 共用测距逻辑。两种主控的 main.c 分别提供 LCD 写入、1-Wire 位时序、Echo 计时及报警驱动。 */
#ifndef ALARM_MM
#define ALARM_MM 300u  /* 报警距离为 300 mm，即 30.0 cm。只有有效距离小于该值才报警。 */
#endif

#define DEFAULT_TEMP16 (20 * 16)  /* 默认 20 °C。以 1/16 °C 为单位存储。 */

/**
 * @name write_byte
 * @description 按 1‑Wire 规定的最低位优先顺序发送一个字节。每发出一位就右移数据，准备发送下一位。
 * @param value 发送给 DS18B20 的命令或数据字节。
 */
static void write_byte(unsigned char value)
{
    unsigned char bit;
    for (bit = 0; bit < 8; ++bit) {
        onewire_write_bit(value & 1u);
        value >>= 1;
    }
}

/**
 * @name read_byte
 * @description 用八个读时隙接收一个字节。每次先右移已有数据，再把最新读取的位放进最高位，八次后还原原始位序。
 * @return 从 1‑Wire 总线读到的字节。
 */
static unsigned char read_byte(void)
{
    unsigned char bit, value = 0;
    for (bit = 0; bit < 8; ++bit) {
        value >>= 1;
        if (onewire_read_bit()) value |= 0x80u;
    }
    return value;
}

/**
 * @name start_conversion
 * @description 复位 1‑Wire 总线并确认从机应答。总线上只有一只独立供电的传感器，因此先发 0xCC 跳过 ROM 寻址，再发 0x44 开始温度转换。
 * @return 复位通过且命令已发送时返回 1，否则返回 0。转换结果由稍后的读取步骤取得。
 */
static unsigned char start_conversion(void)
{
    if (!onewire_reset()) return 0;
    write_byte(0xCC);  /* Skip ROM，跳过 ROM 地址选择。 */
    write_byte(0x44);  /* Convert T，开始测温。 */
    return 1;
}

/**
 * @name read_temperature
 * @description 复位总线并发送 0xCC、0xBE，从 DS18B20 读取九字节暂存器。根据前八字节计算 Dallas CRC‑8，并把前两个字节组合成有符号的温度原始字。
 * @param temperature16 接收经过检查的温度，单位为 1/16 °C。
 * @return 返回 0 表示读取失败，返回 1 表示 CRC 通过。允许忽略 CRC 的仿真版返回 2 时，表示已取得通过重复值检查的读数。
 */
static unsigned char read_temperature(int *temperature16)
{
    unsigned char index, bit, value, crc = 0, low = 0, high = 0;
    int raw;
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
    unsigned char bits_set = 0, bits_common = 0xFFu;
    static unsigned char previous_unchecked;
    static int previous_raw;
#endif
    if (!onewire_reset()) return 0;
    write_byte(0xCC);
    write_byte(0xBE);  /* Read Scratchpad，读取包含温度与 CRC 的暂存器。 */
    for (index = 0; index < 8; ++index) {
        value = read_byte();
        if (index == 0) low = value;
        if (index == 1) high = value;
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
        bits_set |= value;
        bits_common &= value;
#endif
        /* 逐位计算最低位优先的 Dallas CRC‑8，0x8C 是按该位序表示的多项式。 */
        crc ^= value;
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0x8Cu : 0u);
    }
    value = read_byte();
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
    /* 总线全高或全低时，整帧可能只读到 FF 或 00。排除这两种无效帧。 */
    if ((bits_common & value) == 0xFFu || (bits_set | value) == 0) {
        previous_unchecked = 0;
        TEMPERATURE_STATUS("T: NO DATA");
        return 0;
    }
#else
    if (value != crc) {
#ifdef SOUND_DIAGNOSTIC
        report_temperature_crc(high, low, value, crc);
#endif
        return 0;
    }
#endif

    /* 暂存器先给低字节，再给高字节。最高位为 1 时按 16 位补码恢复负温度。 */
    raw = (int)((unsigned int)high << 8) | low;
    if (high & 0x80u) raw = (int)(low + ((int)high - 256) * 256);
    if (raw < -55 * 16 || raw > 125 * 16) {
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
        previous_unchecked = 0;
#endif
#ifdef SOUND_DIAGNOSTIC
        TEMPERATURE_STATUS("T: RANGE ERROR");
#endif
        return 0;
    }
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
    if (value != crc) {
        unsigned char matches = previous_unchecked && raw == previous_raw;
        previous_raw = raw;
        previous_unchecked = 1;
        if (!matches) {
            report_temperature_crc(high, low, value, crc);
            return 0;
        }
        *temperature16 = raw;
        return 2;
    }
    previous_unchecked = 0;
#endif
    *temperature16 = raw;
    return 1;
}

/**
 * @name distance_mm
 * @description 用教材的声速公式估算回波距离。只对参与声速计算的温度做 14～26 °C 限幅，使用整数换算并对结果四舍五入。
 * @param echo_us Echo 的高电平脉宽，单位为 µs。
 * @param temperature16 温度原始值，单位为 1/16 °C。
 * @return 探头到目标的单程距离，单位为 mm。
 */
static unsigned int distance_mm(unsigned int echo_us, int temperature16)
{
    unsigned long speed;  /* 声速以 0.1 m/s 为单位保存。 */
    if (temperature16 < 14 * 16) temperature16 = 14 * 16;
    if (temperature16 > 26 * 16) temperature16 = 26 * 16;
    /* v = 334.1 + 0.61 × T。T 的存储值除以 16 才是摄氏度。 */
    speed = 3341u + (61u * (unsigned int)temperature16 + 80u) / 160u;
    /* 微秒换秒、米换毫米，再除以 2 取得单程距离。加分母的一半实现取整。 */
    return (unsigned int)((echo_us * speed + 10000ul) / 20000ul);
}

/**
 * @name lcd_text
 * @description 从当前光标位置起逐个写入字符，直到遇到 C 字符串的结束符。C51 上的 ROM 宏指定字符串存放在程序存储区。
 * @param text 待显示的字符串。
 */
static void lcd_text(const ROM char *text)
{
    while (*text) lcd_write(*text++, 1);
}

/**
 * @name lcd_digit
 * @description 将 0～9 的数值加上字符 '0' 的编码，得到对应的十进制字符并写入 LCD。
 * @param digit 需要显示的单个数字，范围为 0～9。
 */
static void lcd_digit(unsigned char digit)
{
    lcd_write('0' + digit, 1);
}

#ifdef SOUND_DIAGNOSTIC
/**
 * @name lcd_status
 * @description 在当前行写入最多 16 个状态字符，然后用空格补满该行，清除上一条状态可能留下的尾部字符。
 * @param text 待显示的故障或等待状态。
 */
static void lcd_status(const char *text)
{
    unsigned char column = 0;
    while (*text && column < 16u) {
        lcd_write(*text++, 1);
        ++column;
    }
    while (column++ < 16u) lcd_write(' ', 1);
}
#endif

/**
 * @name show_distance
 * @description 将 LCD 光标移到第一行，显示厘米值及报警状态。整数毫米的个位作为厘米的小数位，因此无需浮点格式化。
 * @param mm 有效距离，单位为 mm。0 表示本轮没有有效回波。
 */
static void show_distance(unsigned int mm)
{
    lcd_write(0x80, 0);  /* 将 LCD 地址设到第一行开头。 */
    if (!mm) {
#ifdef SOUND_DIAGNOSTIC
        lcd_status(echo_status);
#else
        lcd_text("D: NO ECHO      ");
#endif
        return;
    }
    lcd_text("D: ");
    lcd_write(mm >= 1000u ? '0' + mm / 1000u : ' ', 1);
    lcd_write(mm >= 100u ? '0' + (mm / 100u) % 10u : ' ', 1);
    lcd_digit((mm / 10u) % 10u);
    lcd_write('.', 1);
    lcd_digit(mm % 10u);
    lcd_text(mm < ALARM_MM ? "cm NEAR " : "cm OK   ");
}

/**
 * @name show_temperature
 * @description 将 LCD 光标移到第二行。有效读数先四舍五入为 0.1 °C，再输出符号、整数和小数位。读取失败时显示对应状态。
 * @param temperature16 温度原始值，单位为 1/16 °C。
 * @param valid 对应 read_temperature 的状态码，0 为无效，1 为 CRC 通过，2 为仿真版接受的读数。
 */
static void show_temperature(int temperature16, unsigned char valid)
{
    unsigned int tenths;
    lcd_write(0xC0, 0);  /* 将 LCD 地址设到第二行开头。 */
    if (!valid) {
#ifdef SOUND_DIAGNOSTIC
        lcd_status(temperature_status);
#else
        lcd_text("T: -- (20C used)");
#endif
        return;
    }
    tenths = ((temperature16 < 0 ? -temperature16 : temperature16) * 10u + 8u) / 16u;
    lcd_text("T: ");
    lcd_write(temperature16 < 0 && tenths != 0 ? '-' : ' ', 1);
    lcd_write(tenths >= 1000u ? '0' + tenths / 1000u : ' ', 1);
    lcd_write(tenths >= 100u ? '0' + (tenths / 100u) % 10u : ' ', 1);
    lcd_digit((tenths / 10u) % 10u);
    lcd_write('.', 1);
    lcd_digit(tenths % 10u);
#ifdef SOUND_IGNORE_TEMPERATURE_CRC
    lcd_text(valid == 2 ? "C CRC? " : "C      ");
#else
    lcd_text("C      ");
#endif
}

/**
 * @name monitor_run
 * @description 配置 LCD 的显示方式并进入主循环。温度转换期间持续做超声测距，等到转换时间满足后再读取温度。每轮根据有效距离更新报警和显示，温度无效时使用 20 °C 计算声速。
 */
static void monitor_run(void)
{
#ifdef SOUND_DIAGNOSTIC
    uint32_t conversion_started;
    volatile unsigned char temperature_valid = 0, converting;
#else
    unsigned char frames = 0;
    unsigned char temperature_valid = 0, converting;
#endif
    unsigned int echo_us, mm;
    int temperature16 = DEFAULT_TEMP16;

    /* 关闭显示、清屏、设置地址自增，再打开显示。清屏比普通写入需要更长的时间。 */
    lcd_write(0x08, 0);
    lcd_write(0x01, 0);
    delay_us(2000);
    lcd_write(0x06, 0);
    lcd_write(0x0C, 0);
    converting = start_conversion();
#ifdef SOUND_DIAGNOSTIC
    conversion_started = SysTick->VAL;
#endif

    for (;;) {
#ifdef SOUND_DIAGNOSTIC
        /* 等待 800 ms，覆盖 DS18B20 在 12 位分辨率下最长 750 ms 的转换。 */
        if (elapsed_ticks(conversion_started) >= 800000u * 8u) {
            if (converting) {
                TEMPERATURE_STATUS("T: READ");
                temperature_valid = read_temperature(&temperature16);
            } else {
                temperature_valid = 0;
                TEMPERATURE_STATUS("T: CONV FAIL");
            }
#else
        /* 通用构建使用循环计数。每轮至少延时 80 ms，十轮后可读取转换结果。 */
        if (frames == 10) {
            temperature_valid = converting && read_temperature(&temperature16);
#endif
            if (!temperature_valid) temperature16 = DEFAULT_TEMP16;
            converting = start_conversion();
#ifdef SOUND_DIAGNOSTIC
            conversion_started = SysTick->VAL;
#else
            frames = 0;
#endif
        }
        echo_us = measure_echo();
        /* 对回波脉宽做范围检查，过滤过短脉冲及超出测距范围的回波。 */
        mm = (echo_us >= 100u && echo_us <= 25000u)
            ? distance_mm(echo_us, temperature16) : 0;
        set_alarm(mm != 0 && mm < ALARM_MM);
        show_distance(mm);
        show_temperature(temperature16, temperature_valid);
        delay_us(40000);
        delay_us(40000);
#ifndef SOUND_DIAGNOSTIC
        ++frames;
#endif
    }
}
