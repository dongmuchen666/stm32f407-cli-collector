# STM32F407 串口命令行数据采集器

M144Z-M4 开发板（STM32F407ZGT6）上的一个裸机小工具：串口敲命令，板子执行并回数据。
无 RTOS，全部裸机 + HAL 驱动。

## 硬件

- 开发板：M144Z-M4 V1.0（STM32F407ZGT6，LQFP144）
- 时钟：HSI 16MHz（未开 PLL），APB2 = 16MHz
- 串口：USART1，PA9(TX)/PA10(RX)，115200 8N1
- 红灯：PF9（TIM14_CH1 PWM，**低电平点亮**）
- 信号源：TIM3_CH1 → PA6（1kHz / 50% 方波）
- 输入捕获：TIM2_CH1 → PA5
- **测频接线**：PA6 —杜邦线→ PA5，并接 GND 共地

## 命令表

> 所有命令以回车（`\r\n`）结束。串口助手需勾「加回车换行」。

| 命令 | 作用 | 例子与输出 |
|---|---|---|
| `led on` | 红灯全亮 | `led on` → `OK: LED ON` |
| `led off` | 红灯全灭 | `led off` → `OK: LED OFF` |
| `blink <ms>` | 按毫秒闪烁（`0` = 停） | `blink 200` → `OK: BLINK 200 ms` |
| `pwm <0-100>` | 设亮度百分比 | `pwm 30` → `OK: PWM 30%  (CCR1=700)` |
| `stat` | 队列状态 | `stat` → `STAT: count=0  overflow=0` |
| `adc` | 读 ADC（DMA 连续采样） | `adc` → `RAW=915,MV=737` |
| `freq` | 测输入方波频率 | `freq` → `FREQ: 1000 Hz  (period=1000)` |
| `rx` | 收字节统计 + BRR | `rx` → `RX: total=2006  overflow=0  count=1  BRR=0x8B` |
| 其他 | 未知命令兜底 | `abc` → `ERR: unknown command` |

## 数据流

- USART1 接收中断 → `rb_put()` 入队
- 环形队列 `s_buf[256]`（单生产者 / 单消费者，`head`/`tail` 无锁）
- 主循环 `rb_get()` 取出 → 攒进 `line_buf[32]`
- 遇到 `\r` 或 `\n` → 调 `CLI_Handle()`
- `sscanf` 拆词 → `strcmp` 分发 → 执行命令

## 实现要点

- **接收**：中断里只做「入队 + 重新武装」，耗时 < 2µs（115200 下字节间隔 87µs）
- **队列**：256 字节环形，`(index + 1) & (256 - 1)` 实现回绕；满时 `rb_put` 返 -1 并计入 `overflow`
- **命令**：`sscanf(line, "%7s %7s", cmd, arg)` 拆词，`strcmp` 逐条匹配，未知走 `else` 兜底
- **ADC**：ADC1 IN16（内部温度传感器）+ DMA2_Stream0 Circular，32 字缓冲；ADC 时钟 8MHz、采样 480 周期
- **PWM**：TIM14 CH1，PSC=15 / ARR=999 → 1kHz；因低电平点亮，亮度取反写入 CCR：`CCR1 = (100 − n) × 10`
- **测频**：TIM2 CH1 上升沿捕获，PSC=15（1MHz 计数），`freq = 1000000 / period`（整数运算），16 位回绕用 `& 0xFFFF` 处理
- **计数对账**：`g_rx_total` 统计硬件收到的全部字节，`g_overflow` 统计队列满丢弃数，两者相减 = 真正入队数

## 实测数据

- **连续灌入 2002 字节（2000 个字符 + `\r\n`）零丢失**：`RX: total=2006  overflow=0`（2006 = 2002 + `rx` 命令自身 4 字节），接收层与队列层均无丢失
- **`freq` 读 TIM3 的 1kHz 方波**：`FREQ: 1000 Hz  (period=1000)`，受 1µs 计数分辨率限制，1kHz 下约 ±1Hz
- **`rx` 读波特率寄存器**：`BRR=0x8B`(139)，实际 115,108 bps，误差 −0.08%
  （手算：16MHz ÷ (16 × 115200) = 8.6875 → 整数 8、小数 11/16 → BRR = (8 << 4) | 11 = 139）
- **`adc` 读内部温度传感器**：`RAW=915,MV=737`（0.737V）。按 F4 手册 V25≈0.76V、斜率 2.5mV/℃ 折算约 **16℃**，与室温相符，验证了参考电压与换算公式

## 已知限制

- `adc` 读的是芯片**内部温度传感器**，读数随芯片温度变化，**不是精确温度计**（±1.5℃ 以上）；电压按 3.3V 参考折算
- `freq` 计数分辨率 1µs；低于约 15Hz 会被 16 位计数器溢出影响
- `pwm` 参数 n 是**亮度百分比**，内部取反后写入 CCR
- 串口未单独检测 ORE（溢出），极端阻塞下可能静默丢字节

## 踩坑记录

1. **CubeMX 的「引脚绑定」和「通道模式」是两处设置**：清掉引脚会连带清掉通道模式，`MX_TIMx_Init` 里只剩 `HAL_TIM_Base_Init`、没有 `HAL_TIM_PWM_ConfigChannel`，现象是"CCR 写得对但引脚不输出"。判据：生成后必须搜到对应 `HAL_xxx_ConfigChannel`。
2. **CubeMX 默认值不报错**：TIM3 的 `ARR=65535 / Pulse=0` 会让引脚恒低、没有边沿，`freq` 永远无信号。
3. **串口中断里不能阻塞发送**：回调里做 `HAL_UART_Transmit` 会吃掉下一个字节（115200 下字节间隔 87µs），表现为命令少字符。
4. **计数器位置**：`g_rx_total++` 必须无条件执行，放进 `if (rb_put() == 0)` 里会在队列满时漏计，导致 `total` 与发送字节数对不上。
5. **Keil 不自动重载外部修改**：CubeMX Generate 后 Keil 里显示的可能是旧副本，判据是看 `main.c` 的修改时间。

## 构建

1. 用 STM32CubeMX 打开 `w3_uart.ioc`，`GENERATE CODE`（生成 `Drivers/` 目录）
2. 用 Keil MDK 打开 `MDK-ARM/w3_uart.uvprojx`，`Rebuild`，用 CMSIS-DAP 烧录
3. 串口助手 115200 8N1，勾「加回车换行」

> `Drivers/`（ST HAL 库）未纳入版本库，由 CubeMX 按 `.ioc` 生成。
