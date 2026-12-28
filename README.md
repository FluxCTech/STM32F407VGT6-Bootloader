# STM32F407ZGT6 Bootloader

通过 USART1 给 STM32F407 更新应用固件。Bootloader 使用 XMODEM-CRC 接收 `.bin` 文件，可以直接写入片内 Flash，也可以先存入 W25Q128，再选择要安装的版本。仓库附带一个串口控制 LED 的 APP，可用来验证固件下载、启动跳转和串口收发。

**首次试用**建议先用菜单 `2` 直接下载 APP。复位后看到 `Starting App`，再发送下方的 LED 翻转指令，就能检查 APP 是否正常运行。

## 工程与硬件

| 工程 | Keil 入口 | 主要代码 |
| --- | --- | --- |
| Bootloader | [Test.uvprojx](Bootloader/Bootloader/MDK-ARM/Test.uvprojx) | [启动与升级](Bootloader/Bootloader/Boot/boot.c) · [分区配置](Bootloader/Bootloader/Boot/boot.h) |
| 示例 APP | [Test.uvprojx](App_Test/Application/MDK-ARM/Test.uvprojx) | [应用任务](App_Test/Application/App/task.cpp) · [串口协议](App_Test/Application/Protocol/protocol.cpp) |

两个工程均使用 STM32 HAL、Keil MDK 和 ARM Compiler 5.06 update 5。各自目录中的 `Test.ioc` 可用 STM32CubeMX 打开。

> **烧录前请核对芯片型号。** 仓库名标注 STM32F407ZGT6，当前两个 Keil 工程选择的是 STM32F407VGTx，CubeMX 配置为 STM32F407V(E-G)Tx。请按实际板卡核对器件、封装、引脚和外部时钟。工程中的 HSE 配置为 8 MHz。

| 接口 | STM32 引脚 | 连接或用途 |
| --- | --- | --- |
| USART1 TX / RX | PA9 / PA10 | PA9 接 USB 转串口模块 RX，PA10 接 TX，双方共地 |
| W25Q128 | PA4 / PA5 / PA6 / PA7 | 依次接 CS、SCK、MISO、MOSI |
| LED | PB2 | 示例 APP 控制输出 |

串口设为 **921600 波特、8 位数据、无校验、1 位停止位、无流控**。启动时 Bootloader 会读取 W25Q128 中的升级信息，即使直接下载到片内 Flash，也要检查外部 Flash 的连接。

## 首次烧录与串口升级

1. 打开 **Bootloader** 工程，编译后用调试器下载到 `0x08000000`。
2. 打开 **示例 APP** 工程并编译。在 APP 的 `MDK-ARM` 目录中找到 `App_Test.bin`。若未生成，检查 Keil 的 **Options for Target → User → After Build/Rebuild**，将 `D:\Keil_v5\ARM\ARMCC\bin\fromelf.exe` 改为本机安装路径。
3. 用支持 XMODEM-CRC 的串口工具打开端口并复位开发板。看到 `Press w within 2 seconds to enter the menu.` 后，在 2 秒内以文本方式发送小写 `w`。
4. 发送字符 `2`。该操作会先擦除原 APP，无需另按 `1`。等到串口提示 `Send App .bin now`，再通过文件传输功能发送 **APP 的 `App_Test.bin`**，选择 **XMODEM-CRC，128 字节分包**。不要选择 XMODEM-1K 或直接发送原始文件。
5. 传输成功后设备自动复位。这次不按 `w`，等待 Bootloader 检查 APP 的初始栈指针和复位向量。看到 `Starting App` 后，按下一节验证运行结果。

### 验证 APP

保持串口参数不变，切换到 **HEX 发送和显示**，一次发送完整帧，不附加回车或换行。

| 操作 | 十六进制字节 |
| --- | --- |
| 发送 LED 翻转命令 | `AA 00 00 03 FD 61 CF` |
| 预期成功应答 | `AA 00 02 80 03 00 B1 18 CF` |

每发送一次，PB2 的输出状态应翻转一次。APP 帧格式为 `AA | 数据长度（2 字节）| 命令 | 数据 | CRC16（2 字节）| CF`。长度和 CRC 均高字节在前，CRC16/MODBUS 从帧头计算到数据末尾。此协议仅用于 APP，Bootloader 菜单使用文本字符。

## Bootloader 菜单

| 按键 | 功能 | 操作说明 |
| --- | --- | --- |
| `1` | 擦除 APP | 擦除片内扇区 5–10，原 APP 将丢失 |
| `2` | 直接升级 | 擦除 APP 后接收 XMODEM-CRC 固件，成功后复位 |
| `3` | 保存版本 | 输入如 `VER=1.0.0-2026/12/04-12:00`，按回车保存 |
| `4` | 查询版本 | 读取 W25Q128 中保存的版本字符串 |
| `5` | 保存固件 | 输入槽号 `0`–`9`，再通过 XMODEM-CRC 发送固件 |
| `6` | 安装固件 | 输入槽号 `1`–`9`，安装到片内 APP 区并重启 |
| `7` | 重启 | 软件复位，再次进入 2 秒启动等待 |

**自动安装**时，按 `5` 再选 `0`。传输完成后复位，等待 2 秒，设备会将槽 0 的固件复制到 APP 区，清除升级标志并重启。**手动安装**时，按 `5` 再选 `1`–`9` 保存固件，之后按 `6` 选择同一槽号安装。

## Flash 分区

| 片内 Flash | 扇区 | 地址范围（含末地址） | 容量 |
| --- | --- | --- | --- |
| Bootloader | 0–4 | `0x08000000` – `0x0801FFFF` | 128 KiB |
| APP | 5–10 | `0x08020000` – `0x080DFFFF` | 768 KiB |
| APP 擦除范围之外 | 11 | `0x080E0000` – `0x080FFFFF` | 128 KiB |

移植自己的 APP 时，Keil 的 IROM1 起始地址设为 `0x08020000`，大小设为 `0x000C0000`。同时检查 [system_stm32f4xx.c](App_Test/Application/Core/Src/system_stm32f4xx.c) 中的 `VECT_TAB_OFFSET` 为 `0x00020000`，确保启动后中断向量表仍指向 APP。

W25Q128 的每个固件槽为 **64 KiB**，起始地址为 `槽号 × 0x10000`。最后一个 4 KiB 扇区从 `0x00FFF000` 开始，保存升级标志、固件长度和版本信息。**超过 64 KiB 的 APP** 请用菜单 `2` 直接下载，最大 768 KiB。

## 常见问题

- **看不到菜单**：确认 PA9、PA10 交叉接线并共地，串口设为 921600，复位后及时发送文本字符 `w`。
- **提示 `Read OTA info failed.`**：检查 W25Q128 的供电、片选和 SPI 接线。启动时读取升级信息失败会返回菜单。
- **提示 `Invalid App MSP` 或 `Invalid App reset vector`**：检查发送的文件是否为按 APP 地址链接的二进制文件。若传输中断，重新进入菜单并按 `2` 下载。
