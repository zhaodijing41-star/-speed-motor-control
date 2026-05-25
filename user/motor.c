#include "motor.h"   // 包含电机模块的头文件，声明对外接口和全局变量

// 定义电机控制GPIO的掩码（低4位：GPIO0~GPIO3用于步进电机的A、B、C、D相）
#define MOTOR_GPIO_MASK          0x000FU
#define MOTOR_TIMER_CPU_MHZ      60.0f    // DSP CPU主频，用于配置定时器（单位MHz）
#define MOTOR_STEP_COUNT         8U       // 步进电机整步序列长度（8拍）
#define MOTOR_SPEED_COUNT        16U      // 可用的速度等级数量（0~15共16级）
#define MOTOR_START_ALIGN_TICKS  3U       // 启动时初始对齐的定时器节拍数（避免丢步）
#define MOTOR_START_PERIOD_TICKS 114U     // 启动时的初始步进周期（对应较低转速）
#define MOTOR_ACCEL_UPDATE_TICKS 2U       // 加减速调节的间隔节拍数（每2个节拍调整一次周期）
#define MOTOR_HIGH_SPEED_LIMIT   50U      // 高速阈值（周期小于50时认为处于高速区域）
#define MOTOR_REVERSE_SAFE_TICKS 114U     // 电机反转时先减速到此周期值，再平稳换向
#define MOTOR_PENDING_NONE       0xFFFFU  // 表示没有待处理的反转请求
#define MOTOR_ISR_PERIOD_US      200U     // 定时器中断周期（微秒），用于产生步进时序
#define MOTOR_MS_DIVIDER         5U       // 毫秒计数分频因子：200us * 5 = 1ms

// 步进电机励磁相序表（8步双四拍，A~D对应GPIO0~3）
static const Uint16 g_step_table[MOTOR_STEP_COUNT] =
{
    0x0001U,   // 步序0：A相导通
    0x0003U,   // 步序1：A+B相
    0x0002U,   // 步序2：B相
    0x0006U,   // 步序3：B+C相
    0x0004U,   // 步序4：C相
    0x000CU,   // 步序5：C+D相
    0x0008U,   // 步序6：D相
    0x0009U    // 步序7：D+A相
};

// 全局变量（供其他模块访问）
volatile Uint32 g_ms_tick = 0UL;               // 系统毫秒计数器（由定时器中断更新）
volatile Uint16 g_motor_state = MOTOR_STATE_STOP;   // 电机状态：运行或停止
volatile Uint16 g_motor_dir = MOTOR_DIR_FWD;        // 当前转动方向：正转或反转
volatile Uint16 g_motor_running = 0U;               // 电机是否正在运行（0停止，1运行）
volatile Uint16 g_motor_speed_level = 2U;           // 当前速度等级（0~15，映射到步进周期）
volatile long g_motor_position_steps = 0L;          // 累计位置步数（有符号，正转增加，反转减少）
volatile int16 g_motor_speed_signed = 0;            // 带符号的速度值（正转正，反转负，停止为0）
volatile Uint16 g_motor_ui_message = MOTOR_UI_BOOT; // 用于LCD显示的临时消息ID
volatile Uint32 g_motor_ui_message_deadline = 3000UL; // 临时消息的截止时间（毫秒）

// 静态变量（模块内部使用）
static Uint16 g_step_index = 0U;           // 当前步序索引（0~7）
static Uint32 g_tick_base = 0UL;           // 定时器节拍计数器（每200us递增）
static Uint16 g_isr_ms_divider = 0U;       // 毫秒分频计数器（累加到5产生1ms）
static Uint32 g_next_step_tick = 0UL;      // 下一次步进动作的节拍值
static Uint32 g_next_accel_tick = 0UL;     // 下一次加减速调节的节拍值
static Uint16 g_motor_current_period = 125U;   // 当前的步进周期（节拍数，单位200us）
static Uint16 g_motor_target_period = 125U;    // 目标步进周期（对应期望速度）
static Uint16 g_motor_pending_dir = MOTOR_PENDING_NONE; // 待处理的反转方向请求

// 静态函数声明
static void Motor_GpioInit(void);          // 初始化电机控制GPIO
static void Motor_TimerInit(void);         // 初始化CPU定时器0中断
static void Motor_Output(Uint16 pattern);  // 输出步进相序到GPIO
static void Motor_OutputOff(void);         // 关闭所有相输出（电机断电）
static void Motor_SetRunIndicator(Uint16 running); // 设置运行指示灯（GPIO12）
static void Motor_SetStoppedState(void);   // 将电机设置为停止状态（清空所有状态）
static void Motor_Start(Uint16 dir);       // 启动电机（处理正向/反向及反转请求）
static void Motor_StartImmediate(Uint16 dir); // 立即启动电机（不等待反向安全）
static void Motor_RunOneStep(void);        // 执行一步步进（更新位置和相序）
static Uint16 Motor_GetPeriodTicks(void);  // 根据当前速度等级计算目标步进周期
static void Motor_UpdateSignedSpeed(void); // 更新带符号速度值（供外部查询）
static void Motor_ApplySpeedLevel(Uint16 new_level); // 应用新的速度等级
static void Motor_UpdatePeriodRamp(void);  // 加减速斜坡处理（逐步改变步进周期）
static Uint16 Motor_GetRampStep(Uint16 current_period, Uint16 target_period); // 计算加减速步长
static void Motor_SetUiMessage(Uint16 message, Uint32 hold_ms); // 设置LCD临时消息

/**
 * @brief 电机模块初始化函数
 */
void Motor_Init(void)
{
    Motor_GpioInit();          // 配置GPIO0~3为输出，GPIO12为指示灯
    Motor_TimerInit();         // 配置CPU定时器0，中断周期200us

    // 初始化所有全局状态变量
    g_motor_state = MOTOR_STATE_STOP;
    g_motor_dir = MOTOR_DIR_FWD;
    g_motor_running = 0U;
    g_motor_speed_level = 2U;
    g_motor_position_steps = 0L;
    g_motor_speed_signed = 0;
    g_motor_ui_message = MOTOR_UI_BOOT;
    g_motor_ui_message_deadline = 3000UL;
    g_step_index = 0U;
    g_tick_base = 0UL;
    g_isr_ms_divider = 0U;
    g_next_step_tick = 0UL;
    g_next_accel_tick = 0UL;
    g_motor_current_period = Motor_GetPeriodTicks(); // 根据速度等级计算初始周期
    g_motor_target_period = g_motor_current_period;
    g_motor_pending_dir = MOTOR_PENDING_NONE;

    Motor_SetStoppedState();   // 停止电机，关闭输出
    Motor_SetUiMessage(MOTOR_UI_BOOT, 3000UL); // 显示启动消息3秒
}

/**
 * @brief 外部调用：电机正转启动
 */
void Motor_StartForward(void)
{
    Motor_Start(MOTOR_DIR_FWD);         // 启动正转
    Motor_SetUiMessage(MOTOR_UI_FWD, 1200UL); // 显示"FORWARD"消息1.2秒
}

/**
 * @brief 外部调用：电机反转启动
 */
void Motor_StartReverse(void)
{
    Motor_Start(MOTOR_DIR_REV);         // 启动反转
    Motor_SetUiMessage(MOTOR_UI_REV, 1200UL);
}

/**
 * @brief 外部调用：加速（提高速度等级）
 */
void Motor_SpeedUp(void)
{
    if (g_motor_speed_level < (MOTOR_SPEED_COUNT - 1U))  // 未达到最高等级
    {
        Motor_ApplySpeedLevel((Uint16)(g_motor_speed_level + 1U)); // 等级+1
        if (g_motor_speed_level >= (MOTOR_SPEED_COUNT - 1U))       // 已达最高
        {
            Motor_SetUiMessage(MOTOR_UI_MAX, 1200UL);
        }
        else
        {
            Motor_SetUiMessage(MOTOR_UI_ACCEL, 800UL);
        }
    }
    else
    {
        Motor_SetUiMessage(MOTOR_UI_MAX, 1200UL);
    }
}

/**
 * @brief 外部调用：减速（降低速度等级）
 */
void Motor_SpeedDown(void)
{
    if (g_motor_speed_level > 0U)        // 未达到最低等级
    {
        Motor_ApplySpeedLevel((Uint16)(g_motor_speed_level - 1U)); // 等级-1
        if (g_motor_speed_level == 0U)   // 已达最低
        {
            Motor_SetUiMessage(MOTOR_UI_MIN, 1200UL);
        }
        else
        {
            Motor_SetUiMessage(MOTOR_UI_DECEL, 800UL);
        }
    }
    else
    {
        Motor_SetUiMessage(MOTOR_UI_MIN, 1200UL);
    }
}

/**
 * @brief 停止电机（软停止，带减速过程由中断自动完成）
 */
void Motor_StopHome(void)
{
    Motor_SetStoppedState();             // 立即停止并关闭输出
    Motor_SetUiMessage(MOTOR_UI_STOP, 1200UL);
}

/**
 * @brief 立即停止电机（与StopHome相同，提供别名）
 */
void Motor_StopNow(void)
{
    Motor_SetStoppedState();
    Motor_SetUiMessage(MOTOR_UI_STOP, 1200UL);
}

/**
 * @brief 电机任务函数（主循环调用，本实现为空，所有工作由中断完成）
 */
void Motor_Task(void)
{
    /* Step timing is interrupt-driven. */  // 步进时序完全由定时器中断驱动
}

/**
 * @brief 获取用于显示的电机速度等级（1~16）
 * @return 显示用速度等级 = 内部等级+1
 */
Uint16 Motor_GetSpeedLevelDisplay(void)
{
    return (Uint16)(g_motor_speed_level + 1U);
}

/**
 * @brief CPU定时器0中断服务函数（每200us触发一次）
 */
__interrupt void cpu_timer0_isr(void)
{
    g_tick_base++;    // 节拍计数器递增（每200us一次）

    // 产生毫秒计数：每5个节拍（200us*5=1ms）增加g_ms_tick
    g_isr_ms_divider++;
    if (g_isr_ms_divider >= MOTOR_MS_DIVIDER)
    {
        g_isr_ms_divider = 0U;
        g_ms_tick++;
    }

    // 如果电机处于运行状态（非停止）
    if (g_motor_state != MOTOR_STATE_STOP)
    {
        Motor_UpdatePeriodRamp();   // 更新加减速斜坡（调整当前周期）

        // 检查是否到达下一次步进的时间
        if (g_tick_base >= g_next_step_tick)
        {
            Motor_RunOneStep();     // 执行一步
            // 计算下一次步进的节拍值 = 当前节拍 + 当前步进周期
            g_next_step_tick = g_tick_base + (Uint32)g_motor_current_period;
        }
    }

    // 清除定时器中断标志
    CpuTimer0Regs.TCR.bit.TIF = 1;
    // 应答PIE组1中断
    PieCtrlRegs.PIEACK.all = PIEACK_GROUP1;
}

/**
 * @brief 初始化电机控制相关GPIO
 */
static void Motor_GpioInit(void)
{
    EALLOW;   // 关闭寄存器写保护

    SysCtrlRegs.PCLKCR3.bit.GPIOINENCLK = 1;   // 使能GPIO输入时钟

    // 配置GPIO0~3为普通GPIO（非外设复用）
    GpioCtrlRegs.GPAMUX1.bit.GPIO0 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO1 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO2 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO3 = 0;
    GpioCtrlRegs.GPAMUX1.bit.GPIO12 = 0;   // GPIO12作为运行指示灯

    // 配置GPIO0~3和GPIO12为输出方向
    GpioCtrlRegs.GPADIR.bit.GPIO0 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO1 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO2 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO3 = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO12 = 1;

    // 初始输出低电平（电机相线关闭），指示灯先熄灭（高电平熄灭，低电平点亮，取决于硬件）
    GpioDataRegs.GPACLEAR.bit.GPIO0 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO1 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO2 = 1;
    GpioDataRegs.GPACLEAR.bit.GPIO3 = 1;
    GpioDataRegs.GPASET.bit.GPIO12 = 1;    // 指示灯初始高电平（熄灭）

    EDIS;    // 恢复写保护
}

/**
 * @brief 初始化CPU定时器0，配置为200us周期中断
 */
static void Motor_TimerInit(void)
{
    EALLOW;
    PieVectTable.TINT0 = &cpu_timer0_isr;  // 设置中断向量
    EDIS;

    PieCtrlRegs.PIECTRL.bit.ENPIE = 1;      // 使能PIE
    InitCpuTimers();                        // 初始化CPU定时器（清零）
    // 配置定时器0周期：CPU频率60MHz，定时200us
    ConfigCpuTimer(&CpuTimer0, MOTOR_TIMER_CPU_MHZ, (float)MOTOR_ISR_PERIOD_US);
    CpuTimer0Regs.TCR.all = 0x4001;         // 启动定时器（TSS=0，使能中断）
    CpuTimer0Regs.TCR.bit.TSS = 0;          // 确保计时器运行

    IER |= M_INT1;                          // CPU使能中断组1
    PieCtrlRegs.PIEIER1.bit.INTx7 = 1;      // PIE使能定时器0中断（属于INT1.7）
}

/**
 * @brief 输出步进电机的相序模式
 * @param pattern 低4位有效，对应GPIO0~3
 */
static void Motor_Output(Uint16 pattern)
{
    GpioDataRegs.GPACLEAR.all = MOTOR_GPIO_MASK;   // 先清除所有相输出
    GpioDataRegs.GPASET.all = (pattern & MOTOR_GPIO_MASK); // 根据pattern设置相应位
}

/**
 * @brief 关闭所有相输出（电机断电）
 */
static void Motor_OutputOff(void)
{
    GpioDataRegs.GPACLEAR.all = MOTOR_GPIO_MASK;
}

/**
 * @brief 设置运行指示灯状态
 * @param running 0=熄灭，非0=点亮
 */
static void Motor_SetRunIndicator(Uint16 running)
{
    if (running != 0U)
    {
        GpioDataRegs.GPACLEAR.bit.GPIO12 = 1;   // 低电平点亮
    }
    else
    {
        GpioDataRegs.GPASET.bit.GPIO12 = 1;     // 高电平熄灭
    }
}

/**
 * @brief 设置电机为停止状态（清空所有运行标志，关闭输出）
 */
static void Motor_SetStoppedState(void)
{
    g_motor_state = MOTOR_STATE_STOP;
    g_motor_running = 0U;
    g_motor_pending_dir = MOTOR_PENDING_NONE;
    g_motor_target_period = Motor_GetPeriodTicks();  // 目标周期设为当前速度对应的周期
    g_motor_current_period = g_motor_target_period;
    g_next_step_tick = g_tick_base;
    g_next_accel_tick = g_tick_base;
    Motor_OutputOff();          // 关闭相输出
    Motor_SetRunIndicator(0U);  // 指示灯熄灭
    Motor_UpdateSignedSpeed();  // 更新带符号速度为0
}

/**
 * @brief 启动电机（处理正在运行时的反向请求）
 * @param dir 方向：MOTOR_DIR_FWD 或 MOTOR_DIR_REV
 */
static void Motor_Start(Uint16 dir)
{
    // 如果电机正在运行且请求的方向与当前相反
    if ((g_motor_running != 0U) && (g_motor_dir != dir))
    {
        g_motor_pending_dir = dir;                      // 记录待反转方向
        g_motor_target_period = MOTOR_REVERSE_SAFE_TICKS; // 先减速到安全周期
        g_next_accel_tick = g_tick_base;                // 立即开始减速
        Motor_SetUiMessage((dir == MOTOR_DIR_FWD) ? MOTOR_UI_FWD : MOTOR_UI_REV, 1200UL);
        return;
    }

    // 否则立即启动
    Motor_StartImmediate(dir);
}

/**
 * @brief 立即启动电机（不处理反向等待）
 * @param dir 方向
 */
static void Motor_StartImmediate(Uint16 dir)
{
    // 如果电机已经以相同方向运行，仅重新调整加速度
    if ((g_motor_running != 0U) && (g_motor_dir == dir))
    {
        g_motor_target_period = Motor_GetPeriodTicks();      // 恢复目标周期
        g_motor_current_period = MOTOR_START_PERIOD_TICKS;   // 从启动周期开始加速
        if (g_motor_current_period < g_motor_target_period)  // 确保不会低于目标
        {
            g_motor_current_period = g_motor_target_period;
        }
        Motor_Output(g_step_table[g_step_index]);            // 保持当前相序
        g_next_accel_tick = g_tick_base;                     // 立即开始加速
        g_next_step_tick = g_tick_base + (Uint32)MOTOR_START_ALIGN_TICKS; // 对齐步进时序
        Motor_UpdateSignedSpeed();
        return;
    }

    // 全新启动或方向改变后的启动
    g_motor_dir = dir;
    g_motor_state = MOTOR_STATE_RUN;
    g_motor_running = 1U;
    Motor_SetRunIndicator(1U);

    Motor_Output(g_step_table[g_step_index]);                // 输出当前步序
    g_motor_target_period = Motor_GetPeriodTicks();
    g_motor_current_period = MOTOR_START_PERIOD_TICKS;       // 从慢速启动
    if (g_motor_current_period < g_motor_target_period)      // 如果目标周期更小（更快），则直接从目标开始
    {
        g_motor_current_period = g_motor_target_period;
    }

    g_next_accel_tick = g_tick_base;
    g_next_step_tick = g_tick_base + (Uint32)MOTOR_START_ALIGN_TICKS;
    Motor_UpdateSignedSpeed();
}

/**
 * @brief 执行一步步进（更新步序索引和位置）
 */
static void Motor_RunOneStep(void)
{
    if (g_motor_dir == MOTOR_DIR_FWD)   // 正转
    {
        g_step_index++;                 // 步序索引递增
        if (g_step_index >= MOTOR_STEP_COUNT)
        {
            g_step_index = 0U;          // 循环
        }
        g_motor_position_steps++;       // 位置+1
    }
    else                                // 反转
    {
        if (g_step_index == 0U)
        {
            g_step_index = MOTOR_STEP_COUNT - 1U; // 步序索引递减到头则跳到末尾
        }
        else
        {
            g_step_index--;
        }
        g_motor_position_steps--;       // 位置-1
    }

    Motor_Output(g_step_table[g_step_index]); // 输出新的相序
}

/**
 * @brief 应用新的速度等级
 * @param new_level 新的等级（0~15）
 */
static void Motor_ApplySpeedLevel(Uint16 new_level)
{
    g_motor_speed_level = new_level;
    g_motor_target_period = Motor_GetPeriodTicks(); // 重新计算目标周期

    if (g_motor_running != 0U)          // 如果电机正在运行，立即启动加减速调节
    {
        g_next_accel_tick = g_tick_base;
    }

    Motor_UpdateSignedSpeed();
}

/**
 * @brief 根据当前速度等级计算目标步进周期（单位：200us节拍数）
 * @return 周期值（越小速度越快）
 */
static Uint16 Motor_GetPeriodTicks(void)
{
    // 公式：周期 = 132 - 速度等级 * 6；等级0周期132（最慢），等级15周期42（最快）
    return (Uint16)(132U - (g_motor_speed_level * 6U));
}

/**
 * @brief 加减速斜坡处理，在中断中调用，逐步将当前周期调整到目标周期
 */
static void Motor_UpdatePeriodRamp(void)
{
    Uint16 step_ticks;

    if (g_motor_running == 0U)   // 未运行则无需调整
    {
        return;
    }

    if (g_tick_base < g_next_accel_tick) // 未到调节时刻
    {
        return;
    }

    g_next_accel_tick = g_tick_base + (Uint32)MOTOR_ACCEL_UPDATE_TICKS; // 下次调节间隔2个节拍

    // 需要减速（当前周期 > 目标周期）
    if (g_motor_current_period > g_motor_target_period)
    {
        step_ticks = Motor_GetRampStep(g_motor_current_period, g_motor_target_period);
        if ((Uint16)(g_motor_current_period - g_motor_target_period) > step_ticks)
        {
            g_motor_current_period -= step_ticks; // 逐步减小周期（加速）
        }
        else
        {
            g_motor_current_period = g_motor_target_period; // 直接到达目标
        }
    }
    // 需要加速（当前周期 < 目标周期）
    else if (g_motor_current_period < g_motor_target_period)
    {
        step_ticks = Motor_GetRampStep(g_motor_target_period, g_motor_current_period);
        if ((Uint16)(g_motor_target_period - g_motor_current_period) > step_ticks)
        {
            g_motor_current_period += step_ticks; // 逐步增大周期（减速）
        }
        else
        {
            g_motor_current_period = g_motor_target_period;
        }
    }

    // 处理待反转请求：当当前周期已经减速到安全值（>=114）时，执行方向切换
    if ((g_motor_pending_dir != MOTOR_PENDING_NONE) &&
        (g_motor_current_period >= MOTOR_REVERSE_SAFE_TICKS))
    {
        g_motor_dir = g_motor_pending_dir;               // 切换方向
        g_motor_pending_dir = MOTOR_PENDING_NONE;
        g_motor_target_period = Motor_GetPeriodTicks();  // 恢复目标周期（原速度等级）
        g_motor_current_period = MOTOR_START_PERIOD_TICKS; // 从安全周期开始加速
        if (g_motor_current_period < g_motor_target_period)
        {
            g_motor_current_period = g_motor_target_period;
        }
        Motor_Output(g_step_table[g_step_index]);        // 保持当前步序
        g_next_step_tick = g_tick_base + (Uint32)MOTOR_START_ALIGN_TICKS; // 重新对齐步进
        g_next_accel_tick = g_tick_base + (Uint32)MOTOR_ACCEL_UPDATE_TICKS;
        Motor_UpdateSignedSpeed();
    }
}

/**
 * @brief 更新带符号速度值（供外部读取，显示速度方向和等级）
 */
static void Motor_UpdateSignedSpeed(void)
{
    int16 speed_value;

    if (g_motor_running == 0U)
    {
        g_motor_speed_signed = 0;
        return;
    }

    speed_value = (int16)(g_motor_speed_level + 1U); // 速度数值1~16
    if (g_motor_dir == MOTOR_DIR_REV)
    {
        speed_value = -speed_value;                  // 反转取负
    }

    g_motor_speed_signed = speed_value;
}

/**
 * @brief 计算加减速的步长（每次调节变化的周期值）
 * @param current_period 当前周期
 * @param target_period  目标周期
 * @return 每次应调整的节拍数（1或2）
 */
static Uint16 Motor_GetRampStep(Uint16 current_period, Uint16 target_period)
{
    Uint16 diff;

    diff = (current_period > target_period) ?
           (Uint16)(current_period - target_period) :
           (Uint16)(target_period - current_period);

    // 如果目标周期小于高速阈值（50）且差值较大（>=14），则每次步进2，否则每次步进1
    if ((target_period > MOTOR_HIGH_SPEED_LIMIT) && (diff >= 14U)) { return 2U; }
    return 1U;
}

/**
 * @brief 设置LCD显示的临时消息（带超时）
 * @param message 消息ID（如MOTOR_UI_FWD等）
 * @param hold_ms 保持时间（毫秒）
 */
static void Motor_SetUiMessage(Uint16 message, Uint32 hold_ms)
{
    g_motor_ui_message = message;
    g_motor_ui_message_deadline = g_ms_tick + hold_ms;
}
