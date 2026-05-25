#include "key.h"      // 包含按键模块的头文件，声明外部接口和全局变量
#include "motor.h"    // 包含电机模块的头文件，用于调用电机控制函数（正反转、加减速、停止）

// 定义按键数量（5个按键：正转、反转、加速、减速、停止）
#define KEY_COUNT              5U
// 按键消抖延时（单位：毫秒），等待按键电平稳定
#define KEY_DEBOUNCE_TICKS     1U
// 长按连发开始前的等待时间（单位：毫秒），按下后经过80ms开始重复触发
#define KEY_REPEAT_START_TICKS 80U
// 长按连发间隔（单位：毫秒），每次重复触发间隔35ms
#define KEY_REPEAT_NEXT_TICKS  35U

// 按键ID定义（索引0~4）
#define KEY_FWD   0U   // 正转键（GPIO4）
#define KEY_REV   1U   // 反转键（GPIO5）
#define KEY_UP    2U   // 加速键（GPIO6）
#define KEY_DOWN  3U   // 减速键（GPIO7）
#define KEY_STOP  4U   // 停止键（GPIO16）
#define KEY_NONE  0xFFFFU   // 表示没有按键按下

// 密码长度（4位）
#define PASSWORD_LEN 4U

// 按键状态结构体，用于消抖和状态跟踪
typedef struct
{
    Uint16 last_level;       // 上一次采样到的电平（0表示按下，1表示释放）
    Uint32 next_valid_tick;  // 该按键下次允许生效的系统毫秒时刻（用于消抖）
} KEY_STATE;

// 静态全局变量：每个按键的状态数组
static KEY_STATE g_keys[KEY_COUNT];
// 上次有效按下的按键ID（用于长按连发判断）
static Uint16 g_last_key = KEY_NONE;
// 长按连发下次触发时刻（毫秒）
static Uint32 g_hold_repeat_tick = 0UL;

// 全局变量（供其他模块访问）
volatile Uint16 g_system_unlocked = 0U;   // 系统是否已解锁（0=锁定，1=解锁）
volatile Uint16 g_password_index = 0U;    // 当前已输入的密码位数（0~4）
volatile Uint16 g_password_error = 0U;    // 密码输入错误标志（0=无错误，1=错误）

// 正确的密码序列（4个按键顺序：正转->加速->减速->反转）
static const Uint16 g_password[PASSWORD_LEN] =
{
    KEY_FWD,   // 第1位：正转键
    KEY_UP,    // 第2位：加速键
    KEY_DOWN,  // 第3位：减速键
    KEY_REV    // 第4位：反转键
};

// 静态函数声明
static Uint16 Key_ReadRaw(Uint16 key_id);          // 读取指定按键的原始电平（0/1）
static void Key_HandlePress(Uint16 key_id);        // 处理已解锁状态下的按键动作
static Uint16 Key_FindSingleRawPressed(void);      // 扫描所有按键，返回当前唯一按下的键（多键同时按下返回NONE）
static void Key_HandlePassword(Uint16 key_id);     // 处理锁定状态下的密码输入

/**
 * @brief 按键模块初始化函数
 */
void Key_Init(void)
{
    Uint16 i;   // 循环变量

    EALLOW;     // 关闭寄存器写保护

    // 使能GPIO输入时钟
    SysCtrlRegs.PCLKCR3.bit.GPIOINENCLK = 1;

    // 将按键对应的GPIO引脚配置为普通GPIO功能（而非外设复用）
    GpioCtrlRegs.GPAMUX1.bit.GPIO4 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO5 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO6 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO7 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO16 = 0;

    // 配置GPIO方向为输入（0=输入）
    GpioCtrlRegs.GPADIR.bit.GPIO4 = 0;
    GpioCtrlRegs.GPADIR.bit.GPIO5 = 0;
    GpioCtrlRegs.GPADIR.bit.GPIO6 = 0;
    GpioCtrlRegs.GPADIR.bit.GPIO7 = 0;
    GpioCtrlRegs.GPADIR.bit.GPIO16 = 0;

    // 使能内部上拉电阻（0=使能上拉，1=禁用）。这里设置为0，即启用上拉，按键按下时引脚拉低
    GpioCtrlRegs.GPAPUD.bit.GPIO4 = 0;
    GpioCtrlRegs.GPAPUD.bit.GPIO5 = 0;
    GpioCtrlRegs.GPAPUD.bit.GPIO6 = 0;
    GpioCtrlRegs.GPAPUD.bit.GPIO7 = 0;
    GpioCtrlRegs.GPAPUD.bit.GPIO16 = 0;

    // 配置输入量化：选择3（6个采样周期）以增强抗干扰
    GpioCtrlRegs.GPAQSEL1.bit.GPIO4 = 3;
    GpioCtrlRegs.GPAQSEL1.bit.GPIO5 = 3;
    GpioCtrlRegs.GPAQSEL1.bit.GPIO6 = 3;
    GpioCtrlRegs.GPAQSEL1.bit.GPIO7 = 3;
    GpioCtrlRegs.GPAQSEL2.bit.GPIO16 = 3;
    EDIS;   // 恢复写保护

    // 初始化每个按键的状态缓存
    for (i = 0U; i < KEY_COUNT; i++)
    {
        g_keys[i].last_level = Key_ReadRaw(i);   // 读取当前电平作为初始值
        g_keys[i].next_valid_tick = g_ms_tick;   // 允许立即生效
    }

    // 清空全局状态
    g_last_key = KEY_NONE;
    g_hold_repeat_tick = 0UL;
    g_system_unlocked = 0U;      // 初始为锁定状态
    g_password_index = 0U;       // 未输入任何密码字符
    g_password_error = 0U;       // 无错误
}

/**
 * @brief 按键任务函数，在主循环中周期性调用，处理消抖、密码输入和电机控制
 */
void Key_Task(void)
{
    Uint16 i;                  // 循环变量
    Uint16 single_pressed;     // 当前唯一按下的按键ID（若多键则返回NONE）
    Uint16 sample;             // 当前采样到的电平
    Uint32 now_tick;           // 当前系统毫秒时间

    now_tick = g_ms_tick;      // 获取当前时间

    // 1. 扫描所有按键，更新电平状态和消抖时间
    for (i = 0U; i < KEY_COUNT; i++)
    {
        sample = Key_ReadRaw(i);   // 读取原始电平（0=按下，1=释放）
        if (sample != g_keys[i].last_level)   // 电平发生变化
        {
            g_keys[i].last_level = sample;              // 更新缓存电平
            g_keys[i].next_valid_tick = now_tick + KEY_DEBOUNCE_TICKS; // 设置下次生效时刻（消抖延时）
        }
    }

    // 2. 获取当前唯一有效的按键（多键同时按下被视为无效）
    single_pressed = Key_FindSingleRawPressed();

    // 如果没有按键按下，清空连发状态并返回
    if (single_pressed == KEY_NONE)
    {
        g_last_key = KEY_NONE;
        g_hold_repeat_tick = 0UL;
        return;
    }

    // 3. 消抖检查：若当前时间尚未到达该按键允许生效的时刻，则忽略此次按下
    if (now_tick < g_keys[single_pressed].next_valid_tick)
    {
        return;
    }

    // 4. 处理新按键或重复触发
    if (g_last_key != single_pressed)   // 这是一个新的按键（不是长按重复）
    {
        // 根据系统是否解锁，分别处理密码输入或电机控制
        if (g_system_unlocked == 0U)
        {
            Key_HandlePassword(single_pressed);   // 锁定状态：处理密码输入
        }
        else
        {
            Key_HandlePress(single_pressed);      // 解锁状态：执行电机动作
        }
        g_last_key = single_pressed;              // 记录本次按键

        // 如果是解锁状态下的加速或减速键，准备长按连发
        if ((g_system_unlocked != 0U) &&
            ((single_pressed == KEY_UP) || (single_pressed == KEY_DOWN)))
        {
            g_hold_repeat_tick = now_tick + KEY_REPEAT_START_TICKS; // 设置首次连发延时
        }
        else
        {
            g_hold_repeat_tick = 0UL;   // 其他按键不支持连发
        }
        return;
    }

    // 5. 处理长按连发（同一按键持续按下）
    // 仅在解锁状态下，加速/减速键，且已设置连发计时，且当前时间达到连发触发时刻
    if (((single_pressed == KEY_UP) || (single_pressed == KEY_DOWN)) &&
        (g_system_unlocked != 0U) &&
        (g_hold_repeat_tick != 0UL) &&
        (now_tick >= g_hold_repeat_tick))
    {
        Key_HandlePress(single_pressed);                 // 再次执行电机动作
        g_hold_repeat_tick = now_tick + KEY_REPEAT_NEXT_TICKS; // 设置下一次连发间隔
    }
}

/**
 * @brief 扫描所有按键，返回当前唯一被按下的按键ID（电平为0表示按下）
 * @return 若只有一个按键按下返回其ID，否则返回KEY_NONE
 */
static Uint16 Key_FindSingleRawPressed(void)
{
    Uint16 i;
    Uint16 found = KEY_NONE;   // 记录找到的按键

    for (i = 0U; i < KEY_COUNT; i++)
    {
        if (g_keys[i].last_level == 0U)   // 电平为0表示按下（因为上拉，按下接地）
        {
            if (found != KEY_NONE)        // 已经找到了一个按下的按键，现在又发现另一个 → 多键同时按下
            {
                return KEY_NONE;          // 返回无效
            }
            found = i;                    // 记录第一个按下的按键
        }
    }

    return found;   // 可能为KEY_NONE或单个按键ID
}

/**
 * @brief 直接读取指定按键的GPIO电平（原始值）
 * @param key_id 按键ID（0~4）
 * @return 1=释放，0=按下
 */
static Uint16 Key_ReadRaw(Uint16 key_id)
{
    switch (key_id)
    {
        case KEY_FWD:  return (Uint16)GpioDataRegs.GPADAT.bit.GPIO4;   // GPIO4 电平
        case KEY_REV:  return (Uint16)GpioDataRegs.GPADAT.bit.GPIO5;   // GPIO5
        case KEY_UP:   return (Uint16)GpioDataRegs.GPADAT.bit.GPIO6;   // GPIO6
        case KEY_DOWN: return (Uint16)GpioDataRegs.GPADAT.bit.GPIO7;   // GPIO7
        case KEY_STOP: return (Uint16)GpioDataRegs.GPADAT.bit.GPIO16;  // GPIO16
        default:       return 1U;   // 无效ID，默认返回释放状态
    }
}

/**
 * @brief 处理解锁状态下的按键：调用电机模块对应功能
 * @param key_id 按键ID
 */
static void Key_HandlePress(Uint16 key_id)
{
    switch (key_id)
    {
        case KEY_FWD:  Motor_StartForward(); break;   // 正转
        case KEY_REV:  Motor_StartReverse(); break;   // 反转
        case KEY_UP:   Motor_SpeedUp();      break;   // 加速
        case KEY_DOWN: Motor_SpeedDown();    break;   // 减速
        case KEY_STOP: Motor_StopNow();      break;   // 停止
        default: break;
    }
}

/**
 * @brief 处理锁定状态下的密码输入
 * @param key_id 按下的按键ID
 */
static void Key_HandlePassword(Uint16 key_id)
{
    // 停止键用于重置密码输入状态
    if (key_id == KEY_STOP)
    {
        g_password_index = 0U;   // 清空已输入位数
        g_password_error = 0U;   // 清除错误标志
        return;
    }

    // 检查当前输入的按键是否与密码中对应位置的按键匹配
    if (key_id == g_password[g_password_index])
    {
        g_password_index++;       // 匹配成功，指针后移
        g_password_error = 0U;    // 清除错误标志
        if (g_password_index >= PASSWORD_LEN)   // 所有位数都输入正确
        {
            g_system_unlocked = 1U;      // 系统解锁
            g_password_index = PASSWORD_LEN;  // 保持索引在末尾
        }
    }
    else
    {
        // 输入错误：清空已输入位数，并置错误标志
        g_password_index = 0U;
        g_password_error = 1U;
    }
}
