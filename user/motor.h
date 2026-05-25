#ifndef MOTOR_H
#define MOTOR_H

#include "DSP28x_Project.h"

#define MOTOR_DIR_FWD 0U
#define MOTOR_DIR_REV 1U

#define MOTOR_STATE_STOP 0U
#define MOTOR_STATE_RUN  1U

#define MOTOR_UI_BOOT   0U
#define MOTOR_UI_FWD    1U
#define MOTOR_UI_REV    2U
#define MOTOR_UI_ACCEL  3U
#define MOTOR_UI_DECEL  4U
#define MOTOR_UI_MAX    5U
#define MOTOR_UI_MIN    6U
#define MOTOR_UI_STOP   7U

extern volatile Uint32 g_ms_tick;
extern volatile Uint16 g_motor_state;
extern volatile Uint16 g_motor_dir;
extern volatile Uint16 g_motor_running;
extern volatile Uint16 g_motor_speed_level;
extern volatile long g_motor_position_steps;
extern volatile int16 g_motor_speed_signed;
extern volatile Uint16 g_motor_ui_message;
extern volatile Uint32 g_motor_ui_message_deadline;

void Motor_Init(void);
void Motor_Task(void);
void Motor_StartForward(void);
void Motor_StartReverse(void);
void Motor_SpeedUp(void);
void Motor_SpeedDown(void);
void Motor_StopHome(void);
void Motor_StopNow(void);
Uint16 Motor_GetSpeedLevelDisplay(void);

__interrupt void cpu_timer0_isr(void);

#endif
