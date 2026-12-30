# LED 升级测试固件

这四个文件适用于本项目的 STM32F407VGT6，APP 起始地址为 `0x08020000`。启动后 PB2 自动闪烁，表中间隔是每次亮灭切换的时间。测试固件来自此前的示例 APP，日常开发请使用当前工程编译生成的 `Application/MDK-ARM/App_Test.bin`。

| 固件 | 字节数 | 翻转间隔 | 用途 |
| --- | ---: | ---: | --- |
| [V1_200ms.bin](V1_200ms.bin) | 10020 | 200 ms | 快闪 |
| [V2_1000ms.bin](V2_1000ms.bin) | 10020 | 1000 ms | 区分手动升级和自动升级 |
| [V3_3000ms.bin](V3_3000ms.bin) | 10020 | 3000 ms | 慢闪 |
| [V1_200ms_128KiB.bin](V1_200ms_128KiB.bin) | 131072 | 200 ms | 跨 64 KiB 块下载和 CRC32 校验 |

## 验证跨块下载和 CRC32

先按[主工程说明](../../README.md)烧录 Bootloader，并接好 W25Q128。下面的操作会覆盖槽 1 和当前片内 APP。

1. 串口设为 921600、8N1。复位后 2 秒内发送小写 `w`。
2. 依次发送 `5`、`1`。等到 `Send App .bin now`，用 XMODEM-CRC（128 字节分包）发送 128 KiB 版本。
3. 确认保存长度为 131072 字节，CRC32 为 `0xFEFBCB39`。
4. 依次发送 `6`、`1` 安装。确认 `Slot CRC32 OK` 和 `App CRC32 OK` 均显示该值。等待自动重启，PB2 应每 200 ms 翻转一次。

128 KiB 版本在 V1 末尾追加了测试数据。其长度恰好是 128 字节的整数倍。其余三个文件的末包需要填充，设备计算的 CRC32 会包含填充字节。

## 验证手动升级优先级

1. 在 Bootloader 菜单依次发送 `5`、`0`，将 V1 快闪固件保存到槽 0。看到 `Auto update ready` 后保持上电，先不要复位。
2. 发送 `2`，确认出现 `Pending auto update cancelled.`，再用 XMODEM-CRC 发送 V2。
3. 等待自动复位，不按 `w`。PB2 应每 1000 ms 翻转一次。再次复位后仍应保持该间隔。

## 恢复示例 APP

重新编译 [Application 工程](../MDK-ARM/Test.uvprojx)，通过菜单 `2` 发送生成的 `App_Test.bin`。重启后使用主工程说明中的 HEX 指令控制 LED。
