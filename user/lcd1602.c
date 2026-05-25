#include "lcd1602.h"      // 包含LCD1602模块的头文件，声明外部函数和全局变量
#include "motor.h"        // 包含电机模块的头文件，获取电机状态全局变量（如位置、方向、运行标志等）
#include "key.h"          // 包含按键模块的头文件，获取系统解锁状态、密码输入索引等全局变量

// 定义LCD1602控制引脚对应的GPIO编号（基于DSP28335）
#define LCD_RS_GPIO 17U   // 寄存器选择引脚：GPIO17，高电平表示数据，低电平表示命令
#define LCD_E_GPIO  18U   // 使能引脚：GPIO18，产生下降沿时执行数据/命令写入
#define LCD_D4_GPIO 19U   // 数据线D4：GPIO19，4位数据总线的高4位之一（实际是第1位）
#define LCD_D5_GPIO 28U   // 数据线D5：GPIO28
#define LCD_D6_GPIO 29U   // 数据线D6：GPIO29
#define LCD_D7_GPIO 34U   // 数据线D7：GPIO34

#define LCD_COLS       20U   // LCD1602每行可显示的字符数（本模块支持20列，实际1602通常16列，但代码按20列处理）
#define LCD_REFRESH_MS 80UL  // LCD刷新的最小时间间隔（毫秒），避免过快刷新

// 静态全局变量：记录上次刷新时显示的内容和状态，用于差分更新（只改变变化的字符）
static Uint32 lcd_last_refresh = 0UL;          // 上次刷新时的系统滴答值（毫秒）
static char lcd_last_line1[LCD_COLS + 1U];     // 上次显示的第1行字符串（+1用于结尾'\0'）
static char lcd_last_line2[LCD_COLS + 1U];     // 上次显示的第2行字符串
static char lcd_last_line3[LCD_COLS + 1U];     // 上次显示的第3行字符串（LCD1602只有两行，此处第三行实际未用？但代码中多处出现第三行）
static Uint16 lcd_last_ui_message = 0xFFFFU;   // 上次显示的电机UI消息类型（初始为无效值0xFFFF）
static Uint32 lcd_last_ui_deadline = 0UL;      // 上次显示的UI消息截止时间
static long lcd_last_position = 0L;            // 上次显示的位置值（用于增量更新显示位置数字）
static char lcd_pos_digits[4] = {'0', '0', '0', '0'};  // 位置数值的4位数字字符（千、百、十、个位）
static char lcd_pos_sign = ' ';                 // 位置数值的符号：空格表示正，'-'表示负

// 静态函数声明（内部使用）
static void LCD_GpioInit(void);                // 初始化LCD控制引脚为GPIO输出模式
static void LCD_WriteNibble(Uint16 nibble);    // 向LCD写入一个4位数据（半字节）
static void LCD_WriteByte(Uint16 rs, Uint16 data); // 向LCD写入一个字节，rs=0命令，rs=1数据
static void LCD_WriteCommand(Uint16 cmd);      // 向LCD写入命令字节
static void LCD_WriteData(Uint16 data);        // 向LCD写入数据字节
static void LCD_SetCursor(Uint16 row, Uint16 col); // 设置光标位置（行:0~3，列:0~19）
static void LCD_WriteLineDiff(Uint16 row, const char *new_text, char *old_text); // 差分更新一整行
static void LCD_Pad16(char *dst, const char *src);   // 将src字符串填充空格到20字符，存入dst
static void LCD_BuildLines(char *line1, char *line2, char *line3); // 根据系统状态构建三行显示内容
static void LCD_FormatPosition(char *line, long value); // 格式化位置字符串存入line
static void LCD_UpdatePosition(long value);       // 更新位置显示缓存（内部数字增量更新）

/**
 * @brief LCD1602初始化函数
 */
void LCD1602_Init(void)
{
    Uint16 i;            // 循环变量

    LCD_GpioInit();      // 初始化GPIO引脚为输出，并置低电平
    DELAY_US(30000U);    // 延时30ms，等待LCD上电稳定

    // 4位模式初始化序列（按照HD44780数据手册）
    LCD_WriteNibble(0x03U); // 发送0x03高4位（3）
    DELAY_US(8000U);        // 延时8ms
    LCD_WriteNibble(0x03U); // 再次发送0x03
    DELAY_US(3000U);        // 延时3ms
    LCD_WriteNibble(0x03U); // 第三次发送0x03
    DELAY_US(1000U);        // 延时1ms
    LCD_WriteNibble(0x02U); // 发送0x02，切换到4位模式
    DELAY_US(1000U);        // 延时1ms

    // 功能设置：8位？实际是4位模式，但命令0x28表示4位模式、2行、5x8点阵
    LCD_WriteCommand(0x28U); // 4位模式，2行，5x8字体
    LCD_WriteCommand(0x0CU); // 显示开，光标关，闪烁关
    LCD_WriteCommand(0x06U); // 输入模式：地址自动加1，不移动屏幕
    LCD_WriteCommand(0x01U); // 清屏
    DELAY_US(5000U);         // 清屏需要较长时间，延时5ms

    // 初始化缓存数组：全部清空
    for (i = 0U; i < LCD_COLS; i++)
    {
        lcd_last_line1[i] = '\0'; // 第1行清空
        lcd_last_line2[i] = '\0'; // 第2行清空
        lcd_last_line3[i] = '\0'; // 第3行清空
    }
    lcd_last_line1[LCD_COLS] = '\0'; // 保证结尾终止符
    lcd_last_line2[LCD_COLS] = '\0';
    lcd_last_line3[LCD_COLS] = '\0';
    lcd_last_position = g_motor_position_steps; // 记录当前电机位置步数
    lcd_pos_digits[0] = '0';  // 复位显示数字
    lcd_pos_digits[1] = '0';
    lcd_pos_digits[2] = '0';
    lcd_pos_digits[3] = '0';
    lcd_pos_sign = ' ';        // 正号（显示空格）

    // 首次显示默认界面：密码输入提示
    LCD_WriteLineDiff(0U, "PASSWORD REQUIRED", lcd_last_line1); // 第1行显示"PASSWORD REQUIRED"
    LCD_WriteLineDiff(1U, "KEY:F U D R", lcd_last_line2);        // 第2行显示按键功能提示
    LCD_WriteLineDiff(2U, "INPUT:0/4", lcd_last_line3);          // 第3行显示密码输入进度
    lcd_last_refresh = 0UL;  // 强制刷新计时器置0
}

/**
 * @brief LCD1602任务函数，在主循环中周期性调用，负责刷新显示内容
 */
void LCD1602_Task(void)
{
    char line1[21];      // 临时存储第1行字符串（20字符+结尾符）
    char line2[21];      // 临时存储第2行字符串
    char line3[21];      // 临时存储第3行字符串
    Uint16 force_refresh = 0U; // 强制刷新标志

    // 检查电机UI消息或截止时间是否发生变化
    if ((lcd_last_ui_message != g_motor_ui_message) ||
        (lcd_last_ui_deadline != g_motor_ui_message_deadline))
    {
        lcd_last_ui_message = g_motor_ui_message;           // 更新缓存值
        lcd_last_ui_deadline = g_motor_ui_message_deadline;
        force_refresh = 1U;                                 // 需要强制刷新
    }

    // 如果不是强制刷新，且距离上次刷新时间未达到LCD_REFRESH_MS，则跳过本次刷新
    if ((force_refresh == 0U) &&
        ((Uint32)(g_ms_tick - lcd_last_refresh) < LCD_REFRESH_MS))
    {
        return;          // 未到刷新时间，直接返回
    }
    lcd_last_refresh = g_ms_tick;    // 更新上次刷新时间戳

    LCD_UpdatePosition(g_motor_position_steps); // 更新位置显示缓存（增量更新数字）

    LCD_BuildLines(line1, line2, line3);        // 根据当前系统状态构建三行显示内容
    LCD_WriteLineDiff(0U, line1, lcd_last_line1); // 差分更新第1行（仅改变变化的字符）
    LCD_WriteLineDiff(1U, line2, lcd_last_line2); // 差分更新第2行
    LCD_WriteLineDiff(2U, line3, lcd_last_line3); // 差分更新第3行
}

/**
 * @brief 初始化LCD控制引脚为通用输出，并置低电平
 */
static void LCD_GpioInit(void)
{
    EALLOW;  // 关闭写保护，允许修改GPIO寄存器

    // 将各引脚配置为普通GPIO功能（而非外设功能）
    GpioCtrlRegs.GPAMUX2.bit.GPIO17 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO18 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO19 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO28 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO29 = 0;
    GpioCtrlRegs.GPBMUX1.bit.GPIO34 = 0;

    // 配置方向为输出（1=输出）
    GpioCtrlRegs.GPADIR.bit.GPIO17 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO18 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO19 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO28 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO29 = 1;
    GpioCtrlRegs.GPBDIR.bit.GPIO34 = 1;

    // 将所有输出引脚初始化为低电平（通过CLEAR寄存器）
    GpioDataRegs.GPACLEAR.bit.GPIO17 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO18 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO19 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO28 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO29 = 1;
    GpioDataRegs.GPBCLEAR.bit.GPIO34 = 1;

    EDIS;    // 恢复写保护
}

/**
 * @brief 向LCD写入一个4位半字节（高4位有效）
 * @param nibble 低4位有效，将被输出到D4~D7
 */
static void LCD_WriteNibble(Uint16 nibble)
{
    // 先将所有数据线拉低（清0）
    GpioDataRegs.GPACLEAR.bit.GPIO19 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO28 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO29 = 1;
    GpioDataRegs.GPBCLEAR.bit.GPIO34 = 1;

    // 根据nibble的位设置对应的数据线为高电平
    if ((nibble & 0x01U) != 0U) { GpioDataRegs.GPASET.bit.GPIO19 = 1; }  // 位0 -> D4
    if ((nibble & 0x02U) != 0U) { GpioDataRegs.GPASET.bit.GPIO28 = 1; }  // 位1 -> D5
    if ((nibble & 0x04U) != 0U) { GpioDataRegs.GPASET.bit.GPIO29 = 1; }  // 位2 -> D6
    if ((nibble & 0x08U) != 0U) { GpioDataRegs.GPBSET.bit.GPIO34 = 1; }  // 位3 -> D7

    // 产生使能脉冲：E引脚拉高，延时，再拉低
    GpioDataRegs.GPASET.bit.GPIO18 = 1;   // E = 1
    DELAY_US(5U);                          // 延时至少5us（数据建立时间）
    GpioDataRegs.GPACLEAR.bit.GPIO18 = 1; // E = 0（下降沿触发写入）
    DELAY_US(30U);                         // 延时至少30us（保持时间）
}

/**
 * @brief 向LCD写入一个字节（命令或数据）
 * @param rs 寄存器选择：0=命令，1=数据
 * @param data 要写入的8位数据
 */
static void LCD_WriteByte(Uint16 rs, Uint16 data)
{
    // 设置RS引脚：数据模式置高，命令模式置低
    if (rs != 0U) { GpioDataRegs.GPASET.bit.GPIO17 = 1; }   // RS=1
    else { GpioDataRegs.GPACLEAR.bit.GPIO17 = 1; }          // RS=0

    // 4位模式下，先发送高4位，再发送低4位
    LCD_WriteNibble((Uint16)((data >> 4U) & 0x0FU)); // 高4位
    LCD_WriteNibble((Uint16)(data & 0x0FU));         // 低4位
}

/**
 * @brief 向LCD写入命令
 * @param cmd 命令字节
 */
static void LCD_WriteCommand(Uint16 cmd)
{
    LCD_WriteByte(0U, cmd);         // RS=0，命令
    // 某些命令（清屏、归位）需要较长执行时间
    if ((cmd == 0x01U) || (cmd == 0x02U)) { DELAY_US(2500U); } // 清屏或归位延时2.5ms
    else { DELAY_US(50U); }                                     // 其他命令延时50us
}

/**
 * @brief 向LCD写入数据（显示字符）
 * @param data 要显示的字符ASCII码
 */
static void LCD_WriteData(Uint16 data)
{
    LCD_WriteByte(1U, data);        // RS=1，数据
    DELAY_US(50U);                  // 延时50us，等待LCD内部处理
}

/**
 * @brief 设置LCD光标位置（DDRAM地址）
 * @param row 行号：0~3（实际LCD1602一般只有两行，但代码支持最多4行地址映射）
 * @param col 列号：0~19
 */
static void LCD_SetCursor(Uint16 row, Uint16 col)
{
    // 行地址映射：第0行起始0x80，第1行起始0xC0，第2行起始0x94，第3行起始0xD4（常见1602扩展）
    static const Uint16 row_addr[4] = {0x80U, 0xC0U, 0x94U, 0xD4U};
    if (row > 3U)                  // 若行号超出范围，则默认第0行
    {
        row = 0U;
    }
    LCD_WriteCommand((Uint16)(row_addr[row] + col)); // 写入DDRAM地址命令
}

/**
 * @brief 差分更新一行显示：仅当字符变化时才重新写入，减少LCD通信量
 * @param row     行号（0~2）
 * @param new_text 新的字符串（以'\0'结尾，长度不超过LCD_COLS）
 * @param old_text 上一次显示的字符串缓存（输出参数，会被更新）
 */
static void LCD_WriteLineDiff(Uint16 row, const char *new_text, char *old_text)
{
    Uint16 i;
    Uint16 end_seen = 0U;   // 标记是否已遇到字符串结尾
    char new_char;

    for (i = 0U; i < LCD_COLS; i++)   // 遍历每一列
    {
        // 从new_text中获取当前列应显示的字符，若已结束则用空格填充
        if ((end_seen == 0U) && (new_text[i] != '\0'))
        {
            new_char = new_text[i];   // 正常字符
        }
        else
        {
            end_seen = 1U;            // 遇到结尾，后续全部填充空格
            new_char = ' ';
        }

        // 如果新字符与旧缓存不同，则更新
        if (new_char != old_text[i])
        {
            LCD_SetCursor(row, i);        // 移动光标到该位置
            LCD_WriteData((Uint16)new_char); // 写入新字符
            old_text[i] = new_char;       // 更新缓存
        }
    }
    old_text[LCD_COLS] = '\0'; // 确保缓存以'\0'结尾
}

/**
 * @brief 将源字符串填充空格至LCD_COLS长度，存入目标缓冲区
 * @param dst 目标缓冲区（长度至少LCD_COLS+1）
 * @param src 源字符串（以'\0'结尾）
 */
static void LCD_Pad16(char *dst, const char *src)
{
    Uint16 i = 0U;

    // 复制src中的有效字符
    while ((i < LCD_COLS) && (src[i] != '\0'))
    {
        dst[i] = src[i];
        i++;
    }
    // 剩余位置填充空格
    while (i < LCD_COLS)
    {
        dst[i] = ' ';
        i++;
    }
    dst[LCD_COLS] = '\0';   // 添加字符串结束符
}

/**
 * @brief 根据系统全局状态构建三行显示内容（未解码成填充字符串）
 * @param line1 输出第1行填充字符串
 * @param line2 输出第2行填充字符串
 * @param line3 输出第3行填充字符串
 */
static void LCD_BuildLines(char *line1, char *line2, char *line3)
{
    Uint16 level;   // 电机速度等级

    // 系统未解锁状态（需要输入密码）
    if (g_system_unlocked == 0U)
    {
        // 如果有密码错误标志，显示错误提示；否则显示需要密码
        if (g_password_error != 0U)
        {
            LCD_Pad16(line1, "PASSWORD ERROR");
        }
        else
        {
            LCD_Pad16(line1, "PASSWORD REQUIRED");
        }
        // 第二行显示按键功能提示
        LCD_Pad16(line2, "KEY:F U D R");
        // 第三行显示密码输入进度："INPUT:X/4"
        line3[0] = 'I';
        line3[1] = 'N';
        line3[2] = 'P';
        line3[3] = 'U';
        line3[4] = 'T';
        line3[5] = ':';
        line3[6] = (char)('0' + g_password_index); // 已输入位数
        line3[7] = '/';
        line3[8] = '4';
        line3[9] = '\0';
        LCD_Pad16(line3, line3);   // 填充到20字符
        return;
    }

    // 系统已解锁：显示电机相关内容
    // 如果当前时间在UI消息有效期内，显示临时消息
    if (g_ms_tick < g_motor_ui_message_deadline)
    {
        switch (g_motor_ui_message)
        {
            case MOTOR_UI_FWD:   LCD_Pad16(line1, "MOTOR FORWARD"); break;
            case MOTOR_UI_REV:   LCD_Pad16(line1, "MOTOR REVERSE"); break;
            case MOTOR_UI_ACCEL: LCD_Pad16(line1, "ACCELERATING");  break;
            case MOTOR_UI_DECEL: LCD_Pad16(line1, "DECELERATING");  break;
            case MOTOR_UI_MAX:   LCD_Pad16(line1, "SPEED MAXIMUM"); break;
            case MOTOR_UI_MIN:   LCD_Pad16(line1, "SPEED MINIMUM"); break;
            case MOTOR_UI_STOP:  LCD_Pad16(line1, "MOTOR STOP");    break;
            default:             LCD_Pad16(line1, "STEPPER MOTOR"); break;
        }
    }
    else
    {
        // 默认显示"STEPPER MOTOR"
        LCD_Pad16(line1, "STEPPER MOTOR");
    }

    // 构建第二行：显示速度等级、方向、运行状态
    level = Motor_GetSpeedLevelDisplay();   // 获取当前电机速度等级（0~20或更大，用于显示）
    line2[0] = 'L';
    line2[1] = 'V';
    // 将速度等级拆分为十位和个位（假设等级最大99）
    if (level >= 20U)
    {
        line2[2] = '2';                      // 十位显示'2'
        line2[3] = (char)('0' + (level - 20U)); // 个位 = level - 20
    }
    else if (level >= 10U)
    {
        line2[2] = '1';                      // 十位为'1'
        line2[3] = (char)('0' + (level - 10U));
    }
    else
    {
        line2[2] = '0';                      // 十位为'0'
        line2[3] = (char)('0' + level);
    }
    line2[4] = ' ';     // 空格分隔
    line2[5] = 'D';
    line2[6] = 'I';
    line2[7] = 'R';
    line2[8] = ':';
    line2[9] = (g_motor_dir == MOTOR_DIR_REV) ? 'R' : 'F'; // R=反转，F=正转
    line2[10] = ' ';
    line2[11] = 'R';
    line2[12] = 'U';
    line2[13] = 'N';
    line2[14] = ':';
    line2[15] = (g_motor_running != 0U) ? 'Y' : 'N'; // Y=运行中，N=停止
    line2[16] = '\0';
    LCD_Pad16(line2, line2);    // 填充至20字符

    // 第三行：显示电机位置（调用格式化函数）
    LCD_FormatPosition(line3, g_motor_position_steps);
}

/**
 * @brief 格式化位置显示字符串（固定前缀 + 符号 + 4位数字）
 * @param line  输出缓冲区（应至少有20字符）
 * @param value 当前电机位置步数（用于更新缓存，但实际不直接使用value，而是使用全局缓存lcd_pos_sign和lcd_pos_digits）
 */
static void LCD_FormatPosition(char *line, long value)
{
    // 注意：参数value未使用，位置数字已在LCD_UpdatePosition中维护
    line[0] = 'P';
    line[1] = 'O';
    line[2] = 'S';
    line[3] = ':';
    line[4] = lcd_pos_sign;          // 符号：空格或'-'
    line[5] = lcd_pos_digits[0];     // 千位
    line[6] = lcd_pos_digits[1];     // 百位
    line[7] = lcd_pos_digits[2];     // 十位
    line[8] = lcd_pos_digits[3];     // 个位
    line[9] = '\0';
    LCD_Pad16(line, line);           // 填充到20字符
}

/**
 * @brief 根据新位置值增量更新位置显示缓存（避免每次重新计算整个数字）
 * @param value 当前电机位置步数（绝对步数）
 */
static void LCD_UpdatePosition(long value)
{
    long diff;

    diff = value - lcd_last_position;   // 计算步数变化量（正：增加，负：减少）

    // 正向变化：增加数字
    while (diff > 0L)
    {
        lcd_pos_sign = ' ';             // 正数不显示负号
        lcd_pos_digits[3]++;            // 个位加1
        if (lcd_pos_digits[3] > '9')
        {
            lcd_pos_digits[3] = '0';    // 个位进位
            lcd_pos_digits[2]++;        // 十位加1
            if (lcd_pos_digits[2] > '9')
            {
                lcd_pos_digits[2] = '0';
                lcd_pos_digits[1]++;    // 百位加1
                if (lcd_pos_digits[1] > '9')
                {
                    lcd_pos_digits[1] = '0';
                    lcd_pos_digits[0]++; // 千位加1
                    if (lcd_pos_digits[0] > '9')
                    {
                        lcd_pos_digits[0] = '0'; // 超过9999则回绕（实际不会）
                    }
                }
            }
        }
        lcd_last_position++; // 更新上次记录的位置
        diff--;              // 剩余变化量减1
    }

    // 负向变化：减少数字
    while (diff < 0L)
    {
        lcd_pos_sign = '-';              // 显示负号
        if (lcd_pos_digits[3] == '0')
        {
            lcd_pos_digits[3] = '9';     // 个位借位
            if (lcd_pos_digits[2] == '0')
            {
                lcd_pos_digits[2] = '9';
                if (lcd_pos_digits[1] == '0')
                {
                    lcd_pos_digits[1] = '9';
                    if (lcd_pos_digits[0] == '0')
                    {
                        lcd_pos_digits[0] = '9'; // 千位也借位，变成负数但数字表示仍为正显示（显示负号）
                    }
                    else
                    {
                        lcd_pos_digits[0]--;    // 千位减1
                    }
                }
                else
                {
                    lcd_pos_digits[1]--;        // 百位减1
                }
            }
            else
            {
                lcd_pos_digits[2]--;            // 十位减1
            }
        }
        else
        {
            lcd_pos_digits[3]--;                // 个位直接减1
        }
        lcd_last_position--; // 更新上次记录的位置
        diff++;              // 剩余变化量加1（因为diff为负，加1趋向0）
    }
}
