#ifndef KEY_H
#define KEY_H

#include "DSP28x_Project.h"

void Key_Init(void);
void Key_Task(void);

extern volatile Uint16 g_system_unlocked;
extern volatile Uint16 g_password_index;
extern volatile Uint16 g_password_error;

#endif
