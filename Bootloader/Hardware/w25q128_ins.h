#ifndef __W25Q128_INS_H
#define __W25Q128_INS_H

/* 读取 JEDEC 标识的指令，随后依次读出厂商、类型和容量。 */
#define W25Q128_JEDEC_ID                   0x9Fu
/* JEDEC 返回的厂商 ID 及支持的类型、容量组合。 */
#define W25Q128_MANUFACTURER_ID            0xEFu
#define W25Q128_DEVICE_ID                  0x4018u
#define W25Q128_DEVICE_ID_ALT              0x7018u

#define W25Q128_WRITE_ENABLE               0x06u
#define W25Q128_READ_STATUS_REGISTER       0x05u



#define W25Q128_SIZE_BYTES         0x01000000u  // 16 MiB
/* 页大小限制单次编程长度，扇区大小决定擦除粒度。 */
#define W25Q128_PAGE_SIZE          256u
#define W25Q128_SECTOR_SIZE        4096u
#define W25Q128_BLOCK_SIZE         (64UL * 1024UL)

#define W25Q128_CMD_WRITE_ENABLE   0x06u
#define W25Q128_CMD_READ_STATUS1   0x05u
#define W25Q128_CMD_PAGE_PROGRAM   0x02u
#define W25Q128_CMD_SECTOR_ERASE   0x20u
#define W25Q128_CMD_BLOCK_ERASE    0xD8u
#define W25Q128_CMD_READ_DATA      0x03u
/* 读操作时发送占位字节，以产生 SPI 时钟。 */
#define W25Q128_DUMMY_BYTE         0xFFu
/* 状态寄存器 1 的最低位为 1 表示芯片仍在执行擦写。 */
#define W25Q128_BUSY_MASK          0x01u

/* 编程和擦除各有独立的忙等待上限，单位为毫秒。 */
#define W25Q128_PROGRAM_TIMEOUT_MS 10u
#define W25Q128_ERASE_TIMEOUT_MS   1000u
#define W25Q128_BLOCK_ERASE_TIMEOUT_MS  3000u



#endif
