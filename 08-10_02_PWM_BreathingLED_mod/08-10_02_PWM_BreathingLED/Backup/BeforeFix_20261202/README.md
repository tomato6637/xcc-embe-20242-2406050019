# 08-10_02_PWM_BreathingLED

STM32F407ZET6 HAL 实验工程：K1（PE0，下降沿 EXTI）循环切换常亮、闪烁、呼吸，L7（PF6，TIM10_CH1 AF3，低有效）由 PWM 比较值调光。

## 打开与复现

1. 用 STM32CubeMX 6.13 打开 `08-10_02_PWM_BreathingLED.ioc`，确认芯片、PE0、PF6、TIM6、TIM10 和 SWD 配置。
2. 用 Keil MDK 打开 `MDK-ARM/08-10_02_PWM_BreathingLED.uvprojx`。工程脚本 `Tools/Prepare-Keil.ps1` 生成 6 个目标：`Breathing_2s`、`Breathing_4s`、`Fixed_0`、`Fixed_200`、`Fixed_400`、`Fixed_800`。
3. `Tests/run-tests.ps1` 是不接硬件的主机行为测试；它覆盖消抖、长按、模式循环、两种呼吸速度和四档固定 CCR。它不是板上电气测量。

Keil 工程按 ARM Compiler 5 配置，生成代码使用 STM32F4 HAL。若 CubeMX 重新生成覆盖了 `app.c` 的接入，请重新运行 `Tools/Prepare-Keil.ps1` 并将 `Core/Src/app.c` 加回 Application/User/Core 组。

已修复 CubeMX 的 MDK 工程生成错误：`MDK-ARM` 现在是标准单目标 CubeMX 工程。此前自定义的多目标工程保存在 `MDK-ARM_CustomTargets_20261117`，其中的多个 Target 会触发 CubeMX 6.13 `KeilGenerator.removeFiles()` 空指针。重新生成代码后，若需要恢复实验 PWM 初始化，请保留 `Core/Src/tim.c` 中的 TIM10 段，并确认 `main.c` 的用户代码区仍调用 `MX_TIM10_Init()`。

## 参数计算

采用 HSI=16 MHz、PLL M=16/N=336/P=2，SYSCLK=168 MHz；APB1=42 MHz 时 TIM6 定时器时钟为 84 MHz，APB2=84 MHz 时 TIM10 定时器时钟为 168 MHz。实板若使用不同外部时钟或课程时钟树，应以 CubeMX Clock Configuration 为准。

| 项目 | 计算 | 结果 |
| --- | --- | --- |
| TIM6 节拍 | `(83+1)*(999+1)/84 MHz` | 1 ms |
| PWM 频率 | `168 MHz/[(20+1)*(799+1)]` | 10 kHz |
| PWM 周期 | `1/10 kHz` | 100 us |
| CCR1=0/200/400/800 | `CCR1/(ARR+1)` | 0%、25%、50%、100% 有效低电平占空比 |
| 基础呼吸 | `2*(800/4)*5 ms` | 2 s |
| 4 s 呼吸 | `2*(800/4)*10 ms` | 4 s |

L7 为低有效，CCR 增大表示低电平有效时间增大，通常更亮。示波器若读高电平占空比，其值约为 `1 - CCR1/800`；0%/100% 是恒定电平。

## 程序分工

- EXTI0 回调只置 `key_candidate` 候选标志。
- TIM6 更新回调只递增 1 ms `app_tick_ms`。
- 主循环取走标志，连续 20 个 1 ms 采样确认按下或释放，再改变模式和 CCR1。
- TIM10 硬件以 10 kHz PWM 持续驱动 PF6，不使用 TIM10 中断。

长按不会重复切换；主循环若被阻塞，连续采样会中断，程序会清除未观察到的样本而不是假设输入状态。

## 上板记录

请在报告中补充姓名学号、P8 的 2-3 短接状态、下载/复位情况、固定 CCR 亮度观察、模式循环、长按、2 s/4 s 视频或仪器证据。理论计算、视频观察和仪器实测要分开写。AI 使用记录可引用本工程的参数核对建议，并以 CubeMX 配置、Keil 编译和上板现象核验。
