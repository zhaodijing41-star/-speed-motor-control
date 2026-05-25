#include "DSP28x_Project.h"   // 包含DSP28335系列芯片的通用头文件，定义寄存器、外设和系统初始化函数
#include "key.h"              // 包含按键模块的头文件，声明按键初始化及任务处理函数
#include "motor.h"            // 包含电机模块的头文件，声明电机初始化及任务处理函数
#include "lcd1602.h"          // 包含LCD1602液晶显示模块的头文件，声明LCD初始化及任务处理函数

int main(void)                // 主函数入口
{
    InitSysCtrl();            // 初始化系统控制：设置PLL、时钟、外设时钟等（DSP28x_Project提供）
    InitGpio();               // 初始化通用输入输出端口（GPIO）的默认状态

    DINT;                     // 关闭全局中断（汇编指令，等效于__disable_interrupt()）
    InitPieCtrl();            // 初始化PIE（外设中断扩展）控制器，复位所有PIE中断
    IER = 0x0000;             // 清除CPU中断使能寄存器（IER），禁止所有CPU级中断
    IFR = 0x0000;             // 清除CPU中断标志寄存器（IFR），清除所有挂起的中断标志
    InitPieVectTable();       // 初始化PIE向量表，将所有中断向量指向默认的ISR（中断服务程序）

    Motor_Init();             // 调用电机模块初始化函数，配置电机控制所需的GPIO和PWM等
    Key_Init();               // 调用按键模块初始化函数，配置按键输入GPIO（可能使能内部上拉）
    LCD1602_Init();           // 调用LCD1602初始化函数，配置控制引脚和显示模式，清屏

    EINT;                     // 使能全局中断（汇编指令，等效于__enable_interrupt()）
    ERTM;                     // 使能实时调试模式（Real-Time Mode），允许调试器在中断中设置断点

    while (1)                 // 主循环，无限执行
    {
        Key_Task();           // 调用按键任务函数，检测按键状态并执行相应动作（如设置电机转速、LCD显示内容）
        Motor_Task();         // 调用电机任务函数，根据按键控制指令更新电机驱动信号（PWM占空比等）
        LCD1602_Task();       // 调用LCD显示任务函数，刷新屏幕显示当前电机状态、转速等参数
    }
}

