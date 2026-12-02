# 课堂实验 3：PWM 调光与按键控制呼吸灯

按课程实验 3 核对，2026-12-02 更新。

## 当前状态

六个版本均用 Keil ARM Compiler 5.06 编译通过，零错误、零警告；主机测试、六版本烧录回读和板上寄存器验证通过。2 s/4 s 升降亮度与闪烁通过调试器切换模式状态验证。板上目前为 Breathing_2s，复位默认常亮，用户确认 L7 亮。

**实物 K1 验收尚未通过：用户无法确认 P8 位置与 2–3 短接状态，K1 未能切换模式。调试验证不代替实物按键验收。**

## 硬件

- K1：PE0，上拉，下降沿 EXTI0。
- K1 所在行：课程要求 P8 的 2、3 脚短接到地；不要同时接 1 脚。1 脚为 PE4，本工程不驱动 PE4。
- L7：PF6，AF3_TIM10_CH1，低电平点亮。
- 下载：板载 CMSIS-DAP，SWD，1 MHz。

照片已确认 P8 在 RST1 下方、纽扣电池右侧，且已有蓝色跳线帽，但跨针编号看不清。真正 K1 是矩阵键盘最下面一排最左侧、下方印 PE0 的按键；左侧单独按键为 RST1。见 docs/按键位置说明.md 和标注图；先保持帽子原位，测试正确 K1。

## 打开与复现

Keil 六目标入口：MDK-ARM/Experiment3.uvprojx。CubeMX 使用单目标 MDK-ARM/08-10_02_PWM_BreathingLED.uvprojx，避免旧生成器处理多目标时出错。

本机 uVision 批处理入口出现过异常退出，可靠的复现方式是直接调用同一套 Keil ARM Compiler 5：

```powershell
.\Tools\Build-Armcc.ps1
.\Tests\run-tests.ps1
.\Tools\Flash-OpenOCD.ps1 -Variant Breathing_2s
```

编译脚本默认查找 C:/Keil_v5/ARM/ARMCC/bin，可用 -Toolchain 修改。下载所需 OpenOCD 已放在 Tools/openocd。下载前退出其他工程的调试连接。

| 版本/目标 | 参数 | 固件 |
| --- | --- | --- |
| Breathing_2s | 更新 5 ms，步长 4 | Firmware/Breathing_2s/firmware.hex |
| Breathing_4s | 更新 10 ms，步长 4 | Firmware/Breathing_4s/firmware.hex |
| Fixed_0 | 固定 CCR1=0，灯效停用 | Firmware/Fixed_0/firmware.hex |
| Fixed_200 | 固定 CCR1=200，灯效停用 | Firmware/Fixed_200/firmware.hex |
| Fixed_400 | 固定 CCR1=400，灯效停用 | Firmware/Fixed_400/firmware.hex |
| Fixed_800 | 固定 CCR1=800，灯效停用 | Firmware/Fixed_800/firmware.hex |

普通单目标默认使用 Core/Inc/app_config.h 的 5 ms、步长 4 参数，固定占空比关闭。改为 4 s 时只把呼吸更新间隔改为 10 ms，不改变 TIM6 的 1 ms 节拍。

## CubeMX 再生成

.ioc 已补齐 TIM10、内部时钟虚拟引脚、PWM1、PSC=20、ARR=799、Pulse=800 和低极性。已在独立目录实际再生成，确认 TIM10 初始化和 PF6 AF3 均保留。

App_Init、App_Process 和 app.h 引用处于用户代码区。再生成后运行 Tools/Prepare-Keil.ps1，恢复独立六目标实验工程及 app.c 引用；它不把 CubeMX 单目标改成多目标。

## 参数与证据

HSI=16 MHz，PLL M=16/N=336/P=2，SYSCLK=168 MHz。TIM6 输入 84 MHz，PSC=83/ARR=999，对应 1 ms；TIM10 输入 168 MHz，PSC=20/ARR=799，对应理论 PWM 10 kHz、100 us。

有效低电平占空比为 CCR1/800；四档为 0%、25%、50%、100%。呼吸周期为 2×(800/4)×5 ms=2 s，改速为 2×(800/4)×10 ms=4 s。

实验报告.md 包含计算、关键代码、思考题和真实测试状态。docs/board-verification.json 为寄存器与调试验证，docs/openocd-*.log 为烧录记录，docs/host-tests-20261202.log 为主机测试结果。10 kHz 是按配置计算，未接示波器。

修改前源码与板上原始 1 MB Flash 在 Backup/BeforeFix_20261202。MDK-ARM_CustomTargets_20261117 是历史备份，不作为本次实验入口。提交前补齐报告中的姓名、学号、实物 K1 测试和演示视频。

