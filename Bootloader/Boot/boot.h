#ifndef __BOOT_H
#define __BOOT_H

#include "main.h"

/* 等待时间，单位：毫秒 */
#define BOOT_WAIT_TIME_MS        (2000U)

/* App基地址，App程序大小 */
#define BOOT_APP_BASE_ADDR       (0x08020000UL)
#define BOOT_APP_SIZE            (0x000C0000UL)
#define BOOT_APP_END_ADDR        (BOOT_APP_BASE_ADDR + BOOT_APP_SIZE)

/* App区对应的扇区 */
#define BOOT_APP_FIRST_SECTOR    FLASH_SECTOR_5
#define BOOT_APP_LAST_SECTOR     FLASH_SECTOR_10
#define BOOT_APP_SECTOR_COUNT    (BOOT_APP_LAST_SECTOR - BOOT_APP_FIRST_SECTOR + 1U)

/* W25Q128 最后一个 4 KiB 扇区，起始地址为 0x00FFF000。 */
#define BOOT_META_ADDR           (W25Q128_SIZE_BYTES - W25Q128_SECTOR_SIZE)
#define BOOT_VERSION_SIZE        (32U)

/* 每槽占 1 MiB，前 768 KiB 存放 APP，其余空间预留。 */
#define BOOT_SLOT_SIZE          (1024UL * 1024UL)
#define BOOT_SLOT_FIRST         1U
#define BOOT_SLOT_LAST          9U
/* 槽 0 用于自动升级，槽 1 至 9 可由菜单选择安装。 */
#define BOOT_AUTO_SLOT          0U
/* 下载目标的特殊值，表示直接写入内部应用区。 */
#define BOOT_TARGET_INTERNAL    0xFFU
#define BOOT_OTA_PENDING        0xAABB1122UL

typedef struct
{
    /* 启动时据此判断是否安装自动升级槽的固件。 */
    uint32_t otaFlag;
    /* 按槽号保存固件字节数，长度为零表示没有可安装的固件。 */
    uint32_t firmwareLength[11];
    /* 持久化保存的版本字符串。 */
    char version[BOOT_VERSION_SIZE];
    /* 各槽整包 CRC32，覆盖实际接收的全部字节（含末包填充）。 */
    uint32_t firmwareCRC32[BOOT_SLOT_LAST + 1U];
} BootOtaInfo_t;

typedef struct
{
	/* 暂存当前通过串口输入的版本文本。 */
	char VersionInput[BOOT_VERSION_SIZE];
	/* 本次已收集的版本字符数。 */
	uint16_t VersionLength;
	/* 记录本行输入是否超过缓冲区容量。 */
	uint8_t VersionOverflow;
} Version_Para_t;	

typedef enum
{
    BOOT_STATE_WAIT_KEY,     /* 正在等用户按 w */
    BOOT_STATE_MENU,         /* 已进入菜单 */
    BOOT_STATE_SET_VERSION,  /* 正在设置 OTA 版本 */
    BOOT_STATE_SELECT_WRITE_SLOT,   /* 已按 5，等待输入目标块号 */
    /* 等待输入要安装到内部应用区的外部槽号。 */
    BOOT_STATE_SELECT_INSTALL_SLOT,
    BOOT_STATE_APP_READY,    /* 等待结束，下一阶段在这里接 App 跳转 */
    BOOT_STATE_RX_ERROR      /* 串口接收异常，等待手动复位 */
}BootState_t;

/* 启动引导程序并进入按键等待状态，返回 HAL 状态码。 */
HAL_StatusTypeDef Boot_Init(void);

/* 由主循环反复调用，处理菜单输入与启动超时。 */
void Boot_Process(void);

#endif


