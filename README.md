# DSP Stepper Motor Controller

基于 `TMS320F28027` 的步进电机控制课程项目。

该项目使用 DSP 作为控制核心，实现步进电机的正转、反转、调速、停止以及 `LCD1602` 状态显示功能。当前项目主要用于课程设计与仿真验证，代码采用 `Code Composer Studio (CCS)` 工程结构组织。

## Features

- 基于 `TMS320F28027` 的步进电机控制
- `ULN2003A` 驱动接口
- 五按键控制
- `LCD1602` 状态显示
- 定时中断驱动步进时序
- 支持加减速与安全换向逻辑

## Project Structure

```text
motor_cotorl/
├─ include/                # 头文件与芯片支持文件
├─ lib/                    # 库文件
├─ cmd/                    # 链接命令文件相关目录
├─ user/                   # 用户代码
│  ├─ main.c
│  ├─ motor.c
│  ├─ motor.h
│  ├─ key.c
│  ├─ key.h
│  ├─ lcd1602.c
│  └─ lcd1602.h
├─ 28027_RAM_lnk2.cmd      # 链接脚本
├─ .project
├─ .cproject
└─ .ccsproject
```

## Main Modules

### `main.c`

系统初始化与主循环调度。

### `motor.c / motor.h`

步进电机驱动、方向控制、调速控制、定时中断控制。

### `key.c / key.h`

按键扫描、消抖、密码解锁、按键事件分发。

### `lcd1602.c / lcd1602.h`

`LCD1602` 初始化、数据显示与状态刷新。

## Development Environment

- `Code Composer Studio (CCS)`
- `TMS320F28027`
- C language

## Notes

- 本仓库当前主要保存课程项目代码。
- 工程中包含 `CCS` 工程文件，可直接在对应环境中导入。
- 当前实现以仿真验证为主。

## License

This project is for learning and academic use.
