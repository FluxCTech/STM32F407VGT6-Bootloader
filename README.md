# STM32F407VGT6 Bootloader

通过 USART1 更新 STM32F407VGT6 的应用程序。可以直接下载到片内 Flash，也可以将多个版本存入 W25Q128，按槽号手动安装或在重启时自动安装。三种方式的固件上限均为 **768 KiB**。

- **快速验证硬件**　烧录 Bootloader 后，使用[预编译 LED 测试固件](Application/Test/README.md)，无需先编译 APP。
- **运行示例工程**　按下方步骤编译 Application，安装后通过串口控制 PB2 上的 LED。

## 工程与接线

| 工程 | Keil 入口 | 主要代码 |
| --- | --- | --- |
| Bootloader | [Test.uvprojx](Bootloader/MDK-ARM/Test.uvprojx) | [启动与升级](Bootloader/Boot/boot.c) · [分区配置](Bootloader/Boot/boot.h) |
| 示例 APP | [Test.uvprojx](Application/MDK-ARM/Test.uvprojx) | [应用任务](Application/App/task.cpp) · [串口协议](Application/Protocol/protocol.cpp) |

两个工程均使用 STM32 HAL、Keil MDK 和 ARM Compiler 5.06 update 5。各自目录中的 `Test.ioc` 可用 STM32CubeMX 打开。

> **目标芯片为 STM32F407VGT6（LQFP100）。** Bootloader 和示例 APP 在 Keil 与 STM32CubeMX 中均选用 `STM32F407VGTx`，外部高速时钟（HSE）设为 8 MHz。烧录前请核对板卡引脚和外部时钟。

| 接口 | STM32 引脚 | 连接或用途 |
| --- | --- | --- |
| USART1 TX / RX | PA9 / PA10 | PA9 接 USB 转串口模块 RX，PA10 接 TX，双方共地 |
| W25Q128（软件 SPI） | PA4 / PA5 / PA6 / PA7 | 依次接 CS、SCK、MISO、MOSI，由 GPIO 模拟 SPI，无需配置硬件 SPI 外设 |
| LED | PB2 | 示例 APP 控制输出 |

串口参数为 **921600、8N1、无流控**。Bootloader 菜单使用文本，传输固件使用 XMODEM-CRC，示例 APP 控制指令使用 HEX。

## 首次烧录

1. 用 Keil 打开 [Bootloader 工程](Bootloader/MDK-ARM/Test.uvprojx)，编译并用调试器烧录到 `0x08000000`。
2. 编译 [Application 工程](Application/MDK-ARM/Test.uvprojx)，得到 `Application/MDK-ARM/App_Test.bin`。如果未生成文件，在 **Options for Target → User → After Build/Rebuild** 中把 `fromelf.exe` 路径改为本机安装路径。
3. 打开串口并复位开发板。在 `Press w within 2 seconds to enter the menu.` 出现后 2 秒内，以文本方式发送小写 `w`。
4. 发送 `2`。**此操作会先擦除现有 APP**，无需另按 `1`。等到 `Send App .bin now` 后，用串口工具的 **XMODEM-CRC，128 字节分包** 发送 `App_Test.bin`。不支持 XMODEM-1K 或裸文件发送。
5. 看到 `App CRC32 OK` 后等待自动复位，这次不要按 `w`。出现 `Starting App` 后，切到 HEX 模式发送 `AA 00 00 03 FD 61 CF`。LED 应翻转一次，串口返回 `AA 00 02 80 03 00 B1 18 CF`。

## 升级方式与菜单

| 目的 | 菜单操作 | 结果 |
| --- | --- | --- |
| 直接更新 | `2` → 发送固件 | 取消槽 0 的待升级请求，擦除原 APP 并接收固件，校验通过后重启 |
| 保存并手动安装 | `5` → 选 `1`–`9` → 发送固件，随后 `6` → 选同一槽 | 先检查外部固件，通过后才取消槽 0 的待升级请求并替换 APP。安装后槽内固件保留 |
| 下次启动自动安装 | `5` → `0` → 发送固件 → `7` | 重启后不按 `w`，等待 2 秒。安装成功后清除升级标志并再次重启 |

菜单 `5` 会覆盖所选槽的旧固件。槽 0 专用于自动安装。启动时若没有待升级请求，Bootloader 检查片内 APP 的栈指针和复位向量后跳转。

| 其他按键 | 功能 |
| --- | --- |
| `1` | 擦除片内 APP 所在的扇区 5–10 |
| `3` | 保存版本字符串，例如 `VER=1.0.0-2026/12/04-12:00`，按回车结束 |
| `4` | 查询版本字符串。所有槽共用该字符串，升级决策不依赖版本号 |
| `7` | 软件复位，重新进入启动等待 |

## 固件校验

1. **接收**　每个 XMODEM 数据包先校验 CRC16。成功写入的新包参与整包 CRC32 计算，重传的重复包不会重复计入 CRC32。菜单 `5` 将长度和 CRC32 一起存入 W25Q128。
2. **安装前**　自动和手动安装都会先检查长度、向量表和外部镜像的 CRC32。校验失败时保留片内 APP。
3. **写入后**　将暂存的初始栈指针与片内读回的其余数据一起计算 CRC32。通过后才写入初始栈指针，直接下载也执行此检查。

CRC32 覆盖 XMODEM 末包的填充字节。若文件大小不是 128 字节的整数倍，设备显示的长度和 CRC32 可能与原文件不同。CRC32 用于检测数据损坏，不能验证固件来源。OTA 元数据保存在单个扇区，擦写时请保持供电。

## 示例 APP 串口协议

使用 HEX 发送完整帧，不附加回车或换行。帧格式为 `AA | 数据长度（2 字节）| 命令 | 数据 | CRC16（2 字节）| CF`。长度和 CRC 均高字节在前。CRC16/MODBUS 的计算范围从帧头到数据末尾。

| 操作 | 完整发送帧（HEX） |
| --- | --- |
| 点亮 | `AA 00 00 01 3C E0 CF` |
| 熄灭 | `AA 00 00 02 3D A0 CF` |
| 翻转 | `AA 00 00 03 FD 61 CF` |
| 亮 500 ms、灭 500 ms | `AA 00 04 04 01 F4 01 F4 51 7A CF` |

闪烁命令的 4 字节数据依次为亮、灭时长，各占 2 字节，高字节在前，单位为毫秒，均须大于 0。点亮、熄灭或翻转会停止闪烁。

应答命令码为 `0x80`，数据依次为原命令码和执行结果（`0x00` 成功，`0x01` 失败）。建议收到应答后再发送下一条命令。发生 UART 错误或接收溢出时，APP 尝试重启 DMA，丢弃未完成的帧和待发送的应答。

## Flash 分区与 APP 移植

| 片内 Flash | 扇区 | 地址范围（含末地址） | 容量 |
| --- | --- | --- | --- |
| Bootloader | 0–4 | `0x08000000` – `0x0801FFFF` | 128 KiB |
| APP | 5–10 | `0x08020000` – `0x080DFFFF` | 768 KiB |
| APP 擦除范围之外 | 11 | `0x080E0000` – `0x080FFFFF` | 128 KiB |

移植自己的 APP 时，Keil 的 IROM1 起始地址设为 `0x08020000`，大小设为 `0x000C0000`。在 [system_stm32f4xx.c](Application/Core/Src/system_stm32f4xx.c) 中启用向量表重定位，并将偏移量设为 `0x00020000`，确保 APP 启动后中断向量表指向 `0x08020000`。

```c
#define USER_VECT_TAB_ADDRESS
#define VECT_TAB_OFFSET  0x00020000U
```

W25Q128 共 16 MiB。槽 `0`–`9` 各占 **1 MiB**，首地址为 `槽号 × 0x100000`。下载前擦除槽内前 12 个 64 KiB 块，尾部 256 KiB 预留。最后一个 4 KiB 扇区从 `0x00FFF000` 开始，保存升级标志、固件长度、版本字符串和各槽 CRC32。

## 常见问题

| 现象 | 处理方法 |
| --- | --- |
| 未进入菜单 | 检查串口参数、TX/RX 交叉接线及共地。复位后在 2 秒内以文本发送 `w` |
| 菜单只有 `7` | 检查 W25Q128 供电和 SPI 接线。支持的 JEDEC ID 为 `0xEF4018` 和 `0xEF7018`。检测失败时禁用擦除和升级。复位后不按 `w` 仍可启动有效的片内 APP |
| `Slot CRC32 mismatch` | 用菜单 `5` 重新下载目标槽。旧版未记录 CRC32 的固件也要重新下载 |
| `Invalid App` 或 `App CRC32 mismatch` | 核对链接地址、文件和大小。片内 APP 已擦除时，重新直接下载或安装有效槽中的固件 |
| 传输中断 | 菜单 `2` 已擦除原 APP，需重新下载。菜单 `5` 未完成的目标槽不能安装，重传即可 |
