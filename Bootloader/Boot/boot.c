#include "boot.h"
#include "uart.h"
#include "usart.h"
#include "tim.h"
#include "flash.h"
#include "xmodem_crc.h"
#include <string.h>
#include "w25q128.h"
#include "w25q128_ins.h"

static Version_Para_t Version_Para;

static BootState_t Boot_State;
static uint32_t BootStartTick;
static uint8_t W25Q128_Ready = 0U;

/* 启动时核对外部 Flash 的厂商、类型和容量。 */
static HAL_StatusTypeDef Boot_CheckW25Q128(void)
{
    uint8_t MID = 0U;
    uint16_t DID = 0U;

    W25Q128_ReadID(&MID, &DID);
    U1_Printf("W25Q128 ID: MID=0x%02X, DID=0x%04X\r\n",
              (unsigned int)MID, (unsigned int)DID);

    if ((MID == 0xFFU && DID == 0xFFFFU) ||
        (MID == 0x00U && DID == 0x0000U))
    {
        U1_Printf("W25Q128 not responding. Check power and SPI connections.\r\n");
        return HAL_ERROR;
    }

    if (MID != W25Q128_MANUFACTURER_ID ||
        (DID != W25Q128_DEVICE_ID && DID != W25Q128_DEVICE_ID_ALT))
    {
        U1_Printf("W25Q128 ID mismatch.\r\n");
        return HAL_ERROR;
    }

    U1_Printf("W25Q128 detected successfully.\r\n");
    return HAL_OK;
}

/* 切换到菜单状态并输出可用命令。 */
static void Boot_EnterMenu(void)
{
    Boot_State = BOOT_STATE_MENU;
    
    U1_Printf("\r\n--------Bootloader menu--------\r\n");	// 菜单名字
    if (!W25Q128_Ready)
    {
        U1_Printf("W25Q128 unavailable. Check hardware and restart.\r\n");
        U1_Printf("[7] Restart\r\n");
        return;
    }
    U1_Printf("[1] Erase App\r\n");          				// 擦除 APP
    U1_Printf("[2] Download App via XMODEM-CRC\r\n");		// 串口升级
    U1_Printf("[3] Set OTA version\r\n");    	 			// 设置版本信息
    U1_Printf("[4] Show OTA version\r\n");   				// 展示版本信息
    U1_Printf("[5] Download image to W25Q128\r\n");			// 下载固件
    U1_Printf("[6] Install image from W25Q128\r\n");		// 安装固件
    U1_Printf("[7] Restart\r\n");							// 重启
}	

/* 检查版本字符串是否符合本模块接受的格式。 */
static uint8_t Boot_VersionIsValid(const char *text)
{
    static const char pattern[] = "VER=#.#.#-####/##/##-##:##";
    uint16_t i;

    for (i = 0U; pattern[i] != '\0'; i++)
    {
        if (pattern[i] == '#')
        {
            if ((text[i] < '0') || (text[i] > '9'))
            {
                return 0U;
            }
        }
        else if (text[i] != pattern[i])
        {
            return 0U;
        }
    }

    return (text[i] == '\0') ? 1U : 0U;
}

/* 从外部 Flash 的元数据区读取升级记录。 */
static HAL_StatusTypeDef Boot_ReadOtaInfo(BootOtaInfo_t *info)
{
    const uint8_t *raw = (const uint8_t *)info;
    uint32_t i;

    if (W25Q128_ReadData(BOOT_META_ADDR, (uint8_t *)info, sizeof(*info)) != HAL_OK)
        return HAL_ERROR;

    for (i = 0U; i < sizeof(*info); i++)
    {
        if (raw[i] != 0xFFU)
            return HAL_OK;
    }

    memset(info, 0, sizeof(*info));
    return HAL_OK;
}

/* 擦除元数据扇区、写入新记录，再读回比较。 */
static HAL_StatusTypeDef Boot_WriteOtaInfo(const BootOtaInfo_t *info)
{
    BootOtaInfo_t verify;

    if (W25Q128_SectorErase(BOOT_META_ADDR) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (W25Q128_Write(BOOT_META_ADDR, (const uint8_t *)info,
                      sizeof(*info)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    if (W25Q128_ReadData(BOOT_META_ADDR, (uint8_t *)&verify,
                         sizeof(verify)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    return (memcmp(info, &verify, sizeof(*info)) == 0)
           ? HAL_OK : HAL_ERROR;
}

/* 取消槽 0 的待升级请求，保留固件长度和版本信息。 */
static HAL_StatusTypeDef Boot_CancelPendingUpdate(void)
{
    BootOtaInfo_t info;

    if (Boot_ReadOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("Read OTA info failed.\r\n");
        return HAL_ERROR;
    }

    /* 没有待升级请求时，避免重复擦写元数据扇区。 */
    if (info.otaFlag != BOOT_OTA_PENDING)
    {
        return HAL_OK;
    }

    info.otaFlag = 0U;
    if (Boot_WriteOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("Clear OTA flag failed.\r\n");
        return HAL_ERROR;
    }

    U1_Printf("Pending auto update cancelled.\r\n");
    return HAL_OK;
}

/* 读取现有记录，更新版本字段后写回。 */
static HAL_StatusTypeDef Boot_SaveVersion(const char *version)
{
    BootOtaInfo_t info;

    if (Boot_ReadOtaInfo(&info) != HAL_OK)
        return HAL_ERROR;

    memset(info.version, 0, sizeof(info.version));
    memcpy(info.version, version, strlen(version));
    return Boot_WriteOtaInfo(&info);
}

/* 长度和整包 CRC32 一起保存，槽 0 的长度同时决定待升级标志。 */
static HAL_StatusTypeDef Boot_SetSlotInfo(uint8_t slot, uint32_t length, uint32_t crc32)
{
    BootOtaInfo_t info;

    if (slot > BOOT_SLOT_LAST || length > BOOT_APP_SIZE)
        return HAL_ERROR;

    if (Boot_ReadOtaInfo(&info) != HAL_OK)
        return HAL_ERROR;

    info.firmwareLength[slot] = length;
    info.firmwareCRC32[slot] = crc32;
    if (slot == BOOT_AUTO_SLOT)
    {
        /* Length zero invalidates the previous request before erasing slot 0. */
        info.otaFlag = (length == 0U) ? 0U : BOOT_OTA_PENDING;
    }
    return Boot_WriteOtaInfo(&info);
}

/* 先清零有效长度，再擦除 APP 可用的 12 个块，保留槽尾 256 KiB。 */
static HAL_StatusTypeDef Boot_PrepareSlot(uint8_t slot)
{
    uint32_t offset;
    uint32_t base = (uint32_t)slot * BOOT_SLOT_SIZE;
    HAL_StatusTypeDef status;

    if (Boot_SetSlotInfo(slot, 0U, 0U) != HAL_OK)
        return HAL_ERROR;

    for (offset = 0U; offset < BOOT_APP_SIZE; offset += W25Q128_BLOCK_SIZE)
    {
        status = W25Q128_BlockErase(base + offset);
        if (status != HAL_OK)
        {
            U1_Printf("Block erase failed: 0x%08lX\r\n", (unsigned long)(base + offset));
            return status;
        }
    }
    return HAL_OK;
}

/* 写入一个数据包，读回后与原数据比较。 */
static HAL_StatusTypeDef Boot_WriteSlotPacket(uint32_t address, const uint8_t *data)
{
    uint8_t check[XM_DATA_SIZE];

    if (W25Q128_Write(address, data, sizeof(check)) != HAL_OK ||
        W25Q128_ReadData(address, check, sizeof(check)) != HAL_OK)
        return HAL_ERROR;

    return memcmp(check, data, sizeof(check)) == 0 ? HAL_OK : HAL_ERROR;
}

/* 读取并检查已保存的版本，再通过串口报告结果。 */
static void Boot_ShowVersion(void)
{
    BootOtaInfo_t info;

    if (Boot_ReadOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("Read OTA info failed.\r\n");
        return;
    }

    if (((uint8_t)info.version[0] == 0xFFU) ||
        (info.version[0] == '\0'))
    {
        U1_Printf("Version not set.\r\n");
        return;
    }

    if (Boot_VersionIsValid(info.version) == 0U)
    {
        U1_Printf("Stored version is invalid.\r\n");
        return;
    }

    U1_Printf("OTA Version: %s\r\n", info.version);
}

/* 逐字节收集版本输入，行结束时检查并保存版本。 */
static void Boot_VersionInputByte(uint8_t ch, Version_Para_t *p_Version_Para)
{
    if ((ch == '\r') || (ch == '\n'))
    {
        /* 用户发送菜单命令 "3\r\n" 时，忽略随 3 到来的换行。 */
        if ((p_Version_Para->VersionLength == 0U) && (p_Version_Para->VersionOverflow == 0U))
        {
            return;
        }

        p_Version_Para->VersionInput[p_Version_Para->VersionLength] = '\0';

        if ((p_Version_Para->VersionOverflow != 0U) ||
            (Boot_VersionIsValid(p_Version_Para->VersionInput) == 0U))
        {
            U1_Printf("Invalid format. Example: "
                      "VER=1.0.0-2026/12/04-12:00\r\n");
            U1_Printf("Enter version again:\r\n");

            p_Version_Para->VersionLength = 0U;
            p_Version_Para->VersionOverflow = 0U;
            return;
        }

        if (Boot_SaveVersion(p_Version_Para->VersionInput) == HAL_OK)
        {
            U1_Printf("Version saved.\r\n");
        }
        else
        {
            U1_Printf("Save version failed.\r\n");
        }

        Boot_EnterMenu();
        return;
    }

    /* 一行过长时，丢弃后续字符，等回车后统一提示重新输入。 */
    if (p_Version_Para->VersionLength >= sizeof(p_Version_Para->VersionInput) - 1U)
    {
        p_Version_Para->VersionOverflow = 1U;
        return;
    }

    p_Version_Para->VersionInput[p_Version_Para->VersionLength++] = (char)ch;
}

/* 擦除为内部应用程序分配的全部扇区。 */
static HAL_StatusTypeDef Boot_EraseApp(void)
{
    return STM32_EraseFlash(BOOT_APP_FIRST_SECTOR, BOOT_APP_SECTOR_COUNT);
}

/*
 * 当前工程使用 Keil ARM Compiler 5。
 * 按 ARM 调用约定，第一个参数在 R0，第二个参数在 R1。
 * 切换 MSP 后直接进入 App 的 Reset_Handler。
 */
/* 使用应用向量表提供的栈顶和复位入口移交执行权。 */
static __asm void Boot_StartApp(uint32_t appStack, uint32_t appReset)
{
    MSR     MSP, R0
    ISB
    CPSIE   I
    BX      R1
}

static uint8_t Boot_ValidStack(uint32_t sp)
{
    return ((sp & 7U) == 0U) &&
           ((sp > 0x20000000UL && sp <= 0x20020000UL) ||
            (sp > 0x10000000UL && sp <= 0x10010000UL));
}

/* 复位入口必须是 Thumb 地址，且位于镜像前两个向量之后。 */
static uint8_t Boot_ValidReset(uint32_t vector, uint32_t length)
{
    uint32_t address = vector & ~1UL;
    return (vector & 1U) && address >= BOOT_APP_BASE_ADDR + 8U &&
           address < BOOT_APP_BASE_ADDR + length;
}

#define BOOT_CRC32_INIT  0xFFFFFFFFUL
#define BOOT_CRC32_POLY  0xEDB88320UL

/* CRC-32/ISO-HDLC，全部数据累计完成后由调用方取反一次。 */
static uint32_t Boot_CRC32Update(uint32_t crc, const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            crc = (crc & 1U) ? ((crc >> 1U) ^ BOOT_CRC32_POLY) : (crc >> 1U);
        }
    }
    return crc;
}

/* 保持 MSP 擦除状态，用暂存的首字和片内读回数据校验完整镜像。 */
static HAL_StatusTypeDef Boot_VerifyAndCommitApp(uint32_t firstStackWord,
                                                uint32_t length, uint32_t expectedCRC)
{
    uint32_t crc = BOOT_CRC32_INIT;

    if (length < 8U || length > BOOT_APP_SIZE ||
        !Boot_ValidStack(firstStackWord) ||
        !Boot_ValidReset(*(volatile const uint32_t *)(BOOT_APP_BASE_ADDR + 4U), length))
    {
        U1_Printf("Invalid App vectors.\r\n");
        return HAL_ERROR;
    }

    crc = Boot_CRC32Update(crc, (const uint8_t *)&firstStackWord, sizeof(firstStackWord));
    crc = ~Boot_CRC32Update(crc,
                            (const uint8_t *)(BOOT_APP_BASE_ADDR + sizeof(firstStackWord)),
                            length - sizeof(firstStackWord));
    if (crc != expectedCRC)
    {
        U1_Printf("App CRC32 mismatch! Expected: 0x%08lX, Actual: 0x%08lX\r\n",
                  (unsigned long)expectedCRC, (unsigned long)crc);
        return HAL_ERROR;
    }

    if (STM32_WriteFlash(BOOT_APP_BASE_ADDR, &firstStackWord, sizeof(firstStackWord)) != HAL_OK)
    {
        U1_Printf("Write App MSP failed.\r\n");
        return HAL_ERROR;
    }
    return HAL_OK;
}

/* 通过 XMODEM 接收固件，按目标写入内部应用区或外部槽位。 */
static HAL_StatusTypeDef Boot_DownloadApp(uint8_t slot)
{
    /* 下载只在主循环执行，包缓冲区不占用 1 KiB 主栈。 */
    static uint8_t body[XM_BODY_SIZE];
    static uint32_t words[XM_DATA_SIZE / sizeof(uint32_t)];
    uint32_t firstStackWord = 0xFFFFFFFFUL;
    uint32_t written = 0U;
    uint32_t crc32 = BOOT_CRC32_INIT;
    uint8_t expectedBlock = 1U;
    uint8_t retries = 0U;
    uint8_t reply = XM_CRC_REQUEST;
    uint8_t header;
    uint16_t receivedCrc;
    HAL_StatusTypeDef status;

    uint32_t slotBase = 0U;

    if (slot == BOOT_TARGET_INTERNAL)
    {
        U1_Printf("Erasing App...\r\n");
        status = Boot_EraseApp();
    }
    else
    {
        slotBase = (uint32_t)slot * BOOT_SLOT_SIZE;
        U1_Printf("Erasing W25Q128 slot %u...\r\n", (unsigned int)slot);
        status = Boot_PrepareSlot(slot);
    }

    if (status != HAL_OK)
    {
        U1_Printf("Download area preparation failed.\r\n");
        return HAL_ERROR;
    }

    U1_Printf("Send App .bin now: XMODEM, CRC, 128-byte blocks.\r\n");

    for (;;)
    {
        /* 首包前发 'C'；之后发上一包的 ACK 或 NAK。 */
        if (Boot_XmSend(reply) != HAL_OK)
        {
            break;
        }

        status = Boot_XmRead(&header, 1U, 1000U);

        /*
         * 菜单命令可能由串口助手附带 CR/LF。
         * 只在等待第一包时忽略它们。
         */
        while ((status == HAL_OK) && (written == 0U) &&
               ((header == '\r') || (header == '\n')))
        {
            status = Boot_XmRead(&header, 1U, 1000U);
        }

        if (status == HAL_ERROR)
        {
            break;
        }

        if (status == HAL_TIMEOUT)
        {
            if (++retries >= XM_MAX_RETRIES)
            {
                break;
            }

            reply = (written == 0U) ? XM_CRC_REQUEST : XM_NAK;
            continue;
        }

        /* 传输结束后才写入内部应用的初始栈指针，或登记外部槽位的有效长度。 */
        if (header == XM_EOT)
        {
            /* 收到至少一个完整数据包，才能提交向量表首字。 */
            if (written == 0U)
            {
                break;
            }

            crc32 = ~crc32;
            if (slot == BOOT_TARGET_INTERNAL)
                status = Boot_VerifyAndCommitApp(firstStackWord, written, crc32);
            else
                status = Boot_SetSlotInfo(slot, written, crc32);

            if (status != HAL_OK)
            {
                break;
            }

            status = Boot_XmSend(XM_ACK);
            if (status == HAL_OK && slot == BOOT_TARGET_INTERNAL)
                U1_Printf("\r\nApp CRC32 OK: 0x%08lX\r\n", (unsigned long)crc32);
            else if (status == HAL_OK)
            {
                U1_Printf("\r\nSlot %u saved, %lu bytes.\r\n", (unsigned int)slot, (unsigned long)written);
                U1_Printf("Firmware CRC32: 0x%08lX\r\n", (unsigned long)crc32);
            }
            return status;
        }

        /* 收到取消符或不支持的长包头时终止传输。 */
        if (header == XM_CAN || header == XM_STX)
        {
            /* CAN 表示发送端取消；STX 表示选成了 1K 模式。 */
            break;
        }

        if (header != XM_SOH)
        {
            /* 帧边界已不明确，结束本次传输。 */
            break;
        }

        /*
         * body[0]       包号
         * body[1]       包号补码
         * body[2..129]  128 字节固件
         * body[130..131] CRC，高字节在前
         */
        status = Boot_XmRead(body, sizeof(body), 1000U);
        if (status != HAL_OK)
        {
            /* 半包超时后终止，避免把残留数据当成下一包的包头。 */
            break;
        }

        receivedCrc = (uint16_t)(((uint16_t)body[130] << 8) | body[131]);

        if (((uint8_t)(body[0] ^ body[1]) != 0xFFU) ||
            (Boot_XmCrc16(&body[2], XM_DATA_SIZE) != receivedCrc))
        {
            if (++retries >= XM_MAX_RETRIES)
            {
                break;
            }

            reply = XM_NAK;
            continue;
        }

        /* 上一包的 ACK 丢失时，发送端会重发同一包。 */
        if ((written != 0U) &&
            (body[0] == (uint8_t)(expectedBlock - 1U)))
        {
            if (++retries >= XM_MAX_RETRIES)
            {
                break;
            }

            reply = XM_ACK;
            continue;
        }

        if ((body[0] != expectedBlock) ||
            (written > BOOT_APP_SIZE - XM_DATA_SIZE))
        {
            break;
        }

        if (slot != BOOT_TARGET_INTERNAL)
        {
            status = Boot_WriteSlotPacket(slotBase + written, &body[2]);
        }
        else
        {
            memcpy(words, &body[2], sizeof(words));

            if (written == 0U)
            {
                firstStackWord = words[0];

                /* 首包先写后 124 字节，应用向量表的初始栈指针留到收到 EOT 后再写入。 */
                status = STM32_WriteFlash(BOOT_APP_BASE_ADDR + 4U,
                                          &words[1], XM_DATA_SIZE - 4U);
            }
            else
            {
                status = STM32_WriteFlash(BOOT_APP_BASE_ADDR + written,
                                          words, XM_DATA_SIZE);
            }
        }

        if (status != HAL_OK)
        {
            break;
        }

        /* 重发包已在前面跳过，仅累计成功写入的新包。 */
        crc32 = Boot_CRC32Update(crc32, &body[2], XM_DATA_SIZE);
        written += XM_DATA_SIZE;
        expectedBlock = (uint8_t)(expectedBlock + 1U);
        retries = 0U;
        reply = XM_ACK;
    }

    /* 通知发送端终止；失败路径不会主动提交首字。 */
    (void)Boot_XmSend(XM_CAN);
    (void)Boot_XmSend(XM_CAN);
    return HAL_ERROR;
}

/* 复用安装缓冲区，擦除 APP 前重新读取整个外部镜像。 */
static HAL_StatusTypeDef Boot_VerifySlotCRC32(uint32_t base, uint32_t length,
                                             uint32_t expectedCRC, uint8_t *buffer)
{
    uint32_t crc = BOOT_CRC32_INIT;
    uint32_t offset;

    /* 调用方已检查长度是 XM_DATA_SIZE 的整数倍。 */
    for (offset = 0U; offset < length; offset += XM_DATA_SIZE)
    {
        if (W25Q128_ReadData(base + offset, buffer, XM_DATA_SIZE) != HAL_OK)
        {
            U1_Printf("Read slot failed.\r\n");
            return HAL_ERROR;
        }
        crc = Boot_CRC32Update(crc, buffer, XM_DATA_SIZE);
    }
    crc = ~crc;
    if (crc != expectedCRC)
    {
        U1_Printf("Slot CRC32 mismatch! Expected: 0x%08lX, Actual: 0x%08lX\r\n",
                  (unsigned long)expectedCRC, (unsigned long)crc);
        return HAL_ERROR;
    }
    U1_Printf("Slot CRC32 OK: 0x%08lX\r\n", (unsigned long)crc);
    return HAL_OK;
}

/* 先检查外部固件长度、向量表和 CRC32，再复制到内部应用区。 */
static HAL_StatusTypeDef Boot_InstallSlot(uint8_t slot)
{
    BootOtaInfo_t info;
    uint32_t vectors[2];
    static uint32_t buffer[XM_DATA_SIZE / sizeof(uint32_t)];
    uint32_t base, length, offset, count;

    if (slot > BOOT_SLOT_LAST ||
        Boot_ReadOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("Cannot read slot metadata.\r\n");
        return HAL_ERROR;
    }

    length = info.firmwareLength[slot];
    base = (uint32_t)slot * BOOT_SLOT_SIZE;
    if (length == 0U || length > BOOT_APP_SIZE ||
        length % XM_DATA_SIZE != 0U)
    {
        U1_Printf("Slot %u has no valid image.\r\n", (unsigned int)slot);
        return HAL_ERROR;
    }

    if (W25Q128_ReadData(base, (uint8_t *)vectors, sizeof(vectors)) != HAL_OK)
    {
        U1_Printf("Cannot read image vectors.\r\n");
        return HAL_ERROR;
    }

    if (!Boot_ValidStack(vectors[0]) || !Boot_ValidReset(vectors[1], length))
    {
        U1_Printf("Invalid slot image vectors.\r\n");
        return HAL_ERROR;
    }

    U1_Printf("Checking slot CRC32...\r\n");
    if (Boot_VerifySlotCRC32(base, length, info.firmwareCRC32[slot],
                             (uint8_t *)buffer) != HAL_OK)
    {
        U1_Printf("Installation cancelled.\r\n");
        return HAL_ERROR;
    }

    /* 手动安装通过镜像检查后再取消请求，槽 0 仍在安装成功后清除标志。 */
    if (slot != BOOT_AUTO_SLOT && Boot_CancelPendingUpdate() != HAL_OK)
    {
        return HAL_ERROR;
    }

    U1_Printf("Installing slot %u, %lu bytes. Erasing App...\r\n",
              (unsigned int)slot, (unsigned long)length);
    if (Boot_EraseApp() != HAL_OK)
    {
        U1_Printf("App erase failed.\r\n");
        return HAL_ERROR;
    }

    /* Keep the initial MSP erased until the complete image has been copied. */
    for (offset = sizeof(uint32_t); offset < length; offset += count)
    {
        count = length - offset;
        if (count > sizeof(buffer))
            count = sizeof(buffer);

        if (W25Q128_ReadData(base + offset, (uint8_t *)buffer, count) != HAL_OK ||
            STM32_WriteFlash(BOOT_APP_BASE_ADDR + offset, buffer, count) != HAL_OK)
        {
            U1_Printf("Copy failed at offset %lu.\r\n", (unsigned long)offset);
            return HAL_ERROR;
        }
    }

    U1_Printf("Checking App CRC32...\r\n");
    if (Boot_VerifyAndCommitApp(vectors[0], length, info.firmwareCRC32[slot]) != HAL_OK)
    {
        return HAL_ERROR;
    }
    U1_Printf("App CRC32 OK: 0x%08lX\r\n", (unsigned long)info.firmwareCRC32[slot]);
    return HAL_OK;
}

/* 检查栈顶和复位入口，清理外设并切换向量表后启动应用。 */
static void Boot_JumpToApp(void)
{
    uint32_t appStack;
    uint32_t appReset;
    uint32_t irqGroups;
    uint32_t i;

    /*
     * App 向量表的第 0 项是初始 MSP，第 1 项是复位入口。
     * 在 Keil Memory 窗口里也能直接看到这两个 32 位值。
     */
    appStack = *(volatile const uint32_t *)BOOT_APP_BASE_ADDR;
    appReset = *(volatile const uint32_t *)(BOOT_APP_BASE_ADDR + 4U);

    /*
     * 与 App 的 scatter 文件对应：
     * SRAM     0x20000000 起，128 KiB
     * CCM RAM  0x10000000 起， 64 KiB
     *
     * Cortex-M 栈向低地址增长，所以初始栈顶可以等于 RAM 末端的
     * 下一地址。例如 0x20020000 是合法的初始栈顶。
     */
    if (!Boot_ValidStack(appStack))
    {
        U1_Printf("Invalid App MSP: 0x%08lX\r\n",
                  (unsigned long)appStack);
        Boot_EnterMenu();
        return;
    }

    /*
     * Cortex-M4 的复位向量最低位必须为 1，表示 Thumb 状态。
     * 做地址范围检查时去掉这一位，真正跳转时保留原值。
     */
    if (!Boot_ValidReset(appReset, BOOT_APP_SIZE))
    {
        U1_Printf("Invalid App reset vector: 0x%08lX\r\n",
                  (unsigned long)appReset);
        Boot_EnterMenu();
        return;
    }

    U1_Printf("Starting App: MSP=0x%08lX, Reset=0x%08lX\r\n",
              (unsigned long)appStack,
              (unsigned long)appReset);

    /*
     * 至此才开始拆除 Bootloader 使用的外设。
     * U1_Printf 使用阻塞发送，上一行输出完成后再关闭 USART1。
     * HAL 的部分清理操作依赖 HAL_GetTick，因此此处保留 SysTick。
     */
    if (HAL_UART_DMAStop(&huart1) != HAL_OK)
    {
        NVIC_SystemReset();
    }

    if (HAL_UART_DeInit(&huart1) != HAL_OK)
    {
        NVIC_SystemReset();
    }

    if (HAL_TIM_Base_DeInit(&htim2) != HAL_OK)
    {
        NVIC_SystemReset();
    }

    if (HAL_RCC_DeInit() != HAL_OK)
    {
        NVIC_SystemReset();
    }

    /* 从这里开始不再调用依赖 HAL 时基的函数。 */
    __disable_irq();

    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL  = 0U;

    /* 每组 NVIC 寄存器管理 32 个外部中断。 */
    irqGroups = (SCnSCB->ICTR & 0x0FU) + 1U;

    for (i = 0U; i < irqGroups; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFUL;
        NVIC->ICPR[i] = 0xFFFFFFFFUL;
    }

    /* SysTick 和 PendSV 是内核异常，挂起位在 ICSR 中。 */
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk |
                SCB_ICSR_PENDSVCLR_Msk;

    SCB->VTOR = BOOT_APP_BASE_ADDR;
    __DSB();
    __ISB();

    Boot_StartApp(appStack, appReset);
}

/* 根据升级标志选择直接启动应用或安装槽 0 的固件。 */
static void Boot_StartOrUpdate(void)
{
    BootOtaInfo_t info;

    /* 外部 Flash 异常时仍允许启动有效的片内 APP。 */
    if (!W25Q128_Ready)
    {
        U1_Printf("Skipping OTA check.\r\n");
        Boot_JumpToApp();
        return;
    }

    if (Boot_ReadOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("Read OTA info failed.\r\n");
        Boot_EnterMenu();
        return;
    }

    if (info.otaFlag != BOOT_OTA_PENDING)
    {
        Boot_JumpToApp();
        return;
    }

    U1_Printf("Pending update found in slot 0, %lu bytes.\r\n",
              (unsigned long)info.firmwareLength[BOOT_AUTO_SLOT]);
    if (Boot_InstallSlot(BOOT_AUTO_SLOT) != HAL_OK)
    {
        U1_Printf("Auto install failed.\r\n");
        Boot_EnterMenu();
        return;
    }

    info.otaFlag = 0U;
    if (Boot_WriteOtaInfo(&info) != HAL_OK)
    {
        U1_Printf("App installed, but clearing OTA flag failed.\r\n");
        Boot_EnterMenu();
        return;
    }

    U1_Printf("Auto install complete. Restarting...\r\n");
    NVIC_SystemReset();
}

/* 初始化引导程序使用的外设，记录按键等待的起始时刻。 */
HAL_StatusTypeDef Boot_Init(void)
{
    HAL_StatusTypeDef Status;

    /* 此时 main() 已完成 GPIO、DMA 和 USART1 的初始化 */
    Status = BootUart_Init(&huart1);
    if (Status != HAL_OK)
    {
        U1_Printf("Boot UART init failed: %d\r\n", (int)Status);
        return Status;
    }

    Status = HAL_TIM_Base_Start_IT(&htim2);
    if (Status != HAL_OK)
    {
        U1_Printf("Boot TIM2 start failed: %d\r\n", (int)Status);
        return Status;
    }

    U1_Printf("\r\nBootloader started.\r\n");

    W25Q128_Init();
    W25Q128_Ready = (Boot_CheckW25Q128() == HAL_OK) ? 1U : 0U;
    if (!W25Q128_Ready)
    {
        U1_Printf("External Flash unavailable. OTA functions disabled.\r\n");
    }

    U1_Printf("Press w within 2 seconds to enter the menu.\r\n");

    /* 提示输出完毕后开始计时，给用户完整的 2 秒 */
    BootStartTick = HAL_GetTick();
    Boot_State = BOOT_STATE_WAIT_KEY;

    return HAL_OK;
}

/* 处理当前状态下的串口输入，并在等待超时后启动应用或升级。 */
void Boot_Process(void)
{
    uint8_t rxData[32];
    uint16_t rxCount;
    uint16_t i;

    /* 这两个状态在本阶段都已处理完毕 */
    if ((Boot_State == BOOT_STATE_APP_READY) ||
        (Boot_State == BOOT_STATE_RX_ERROR))
    {
        return;
    }

    if (BootUart_HasError() != 0U)
    {
        Boot_State = BOOT_STATE_RX_ERROR;
        U1_Printf("Boot UART RX error. Reset the board to retry.\r\n");
        return;
    }

    /* 环形缓冲区有多少就读多少，最多取 32 字节，无数据时返回 0 */
    rxCount = BootUart_Read(rxData, sizeof(rxData));

    for (i = 0U; i < rxCount; i++)
    {
        if (Boot_State == BOOT_STATE_WAIT_KEY)
        {
            if (rxData[i] == 'w')
            {
                Boot_EnterMenu();
            }
        }
        else if (Boot_State == BOOT_STATE_MENU)
        {
            /* 无法确认或取消槽 0 请求时，禁止擦除和升级。 */
            if (!W25Q128_Ready && rxData[i] >= '1' && rxData[i] <= '6')
            {
                U1_Printf("W25Q128 unavailable. Check hardware and restart.\r\n");
                continue;
            }

            if(rxData[i] == '1')
            {
                U1_Printf("Erasing App sectors 5 to 10...\r\n");

                if (Boot_EraseApp() == HAL_OK)
                {
                    U1_Printf("App erased.\r\n");
                }
                else
                {
                    U1_Printf("App erase failed.\r\n");
                }

                Boot_EnterMenu();
            }
			else if (rxData[i] == '2')
			{
				/* 直接升级前先取消槽 0 的待升级请求。 */
				if (Boot_CancelPendingUpdate() != HAL_OK)
				{
					Boot_EnterMenu();
					continue;
				}

				if (Boot_DownloadApp(BOOT_TARGET_INTERNAL) == HAL_OK)
				{
					/* EOT 的 ACK 已经通过阻塞式串口发送完成。 */
					NVIC_SystemReset();
				}
				else
				{
					/*
					 * 结束本次下载后复位，清空 DMA 和环形缓冲区，
					 * 避免残留固件字节被菜单解释成 '1'、'2' 或 '7'。
					 */
					U1_Printf("\r\nDownload failed. Restarting.\r\n");
					NVIC_SystemReset();
				}

				return;
			}
            else if(rxData[i] == '3')
            {
                Version_Para.VersionLength = 0u;
                Version_Para.VersionOverflow = 0u;
                Boot_State = BOOT_STATE_SET_VERSION;
                
                U1_Printf("Enter version, then press Enter.\r\n");
                U1_Printf("Example: VER=1.0.0-2026/12/04-12:00\r\n");
            }
            else if(rxData[i] == '4')
            {
                /* 显示当前版本 */
                Boot_ShowVersion();
                /* 进入菜单 */
                Boot_EnterMenu();
            }
            else if (rxData[i] == '5')
            {
                Boot_State = BOOT_STATE_SELECT_WRITE_SLOT;
                U1_Printf("Select slot: 0=auto update, 1-9=manual image.\r\n");
            }
            else if (rxData[i] == '6')
            {
                Boot_State = BOOT_STATE_SELECT_INSTALL_SLOT;
                U1_Printf("Select slot to install (1-9). App will be replaced:\r\n");
            }
            else if (rxData[i] == '7')
            {
                U1_Printf("Restarting...\r\n");
                NVIC_SystemReset();
            }
        }
        else if (Boot_State == BOOT_STATE_SELECT_WRITE_SLOT ||
                 Boot_State == BOOT_STATE_SELECT_INSTALL_SLOT)
        {
            uint8_t slot;

            if (rxData[i] == '\r' || rxData[i] == '\n')
                continue;

            if (rxData[i] < '0' || rxData[i] > '9')
            {
                U1_Printf("Invalid slot number.\r\n");
                continue;
            }

            slot = (uint8_t)(rxData[i] - '0');
            if (Boot_State == BOOT_STATE_SELECT_INSTALL_SLOT)
            {
                if (slot < BOOT_SLOT_FIRST)
                {
                    U1_Printf("Slot 0 is for auto update. Enter 1-9:\r\n");
                    continue;
                }
                if (Boot_InstallSlot(slot) == HAL_OK)
                {
                    U1_Printf("Install complete. Restarting...\r\n");
                    NVIC_SystemReset();
                }
            }
            else if (Boot_DownloadApp(slot) != HAL_OK)
            {
                U1_Printf("\r\nSlot download failed. Restarting.\r\n");
                NVIC_SystemReset();
            }
            else if (slot == BOOT_AUTO_SLOT)
            {
                U1_Printf("Auto update ready. Reset or power-cycle to install.\r\n");
            }
            Boot_EnterMenu();
            return;
        }
        else if(Boot_State == BOOT_STATE_SET_VERSION)
        {
            Boot_VersionInputByte(rxData[i], &Version_Para);
        }
    }

    /* 即使一个字节也没收到，也要检查超时 */
    if ((Boot_State == BOOT_STATE_WAIT_KEY) &&
        ((HAL_GetTick() - BootStartTick) >= BOOT_WAIT_TIME_MS))
    {
        Boot_State = BOOT_STATE_APP_READY;
        Boot_StartOrUpdate();
    }
}
