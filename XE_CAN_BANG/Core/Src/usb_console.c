#include "usb_console.h"

#include "usbd_cdc.h"
#include "usbd_ctlreq.h"

static USBD_HandleTypeDef device;
static USBD_CDC_HandleTypeDef cdc_storage;
static volatile uint32_t session;
static uint8_t rx_packet[CDC_DATA_FS_MAX_PACKET_SIZE] __ALIGNED(4);
static uint8_t tx_packet[256] __ALIGNED(4);
static uint32_t rx_size;
static uint32_t rx_index;
static volatile bool rx_pending;
static uint8_t line_coding[] = {0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08};

void *UsbCdc_Allocate(uint32_t size)
{
    return size <= sizeof(cdc_storage) ? &cdc_storage : NULL;
}

void UsbCdc_Free(void *memory)
{
    (void)memory;
}

static int8_t CdcInit(void)
{
    ++session;
    rx_pending = false;
    return (int8_t)USBD_CDC_SetRxBuffer(&device, rx_packet);
}

static int8_t CdcDeInit(void)
{
    ++session;
    rx_pending = false;
    return (int8_t)USBD_OK;
}

static int8_t CdcControl(uint8_t command, uint8_t *buffer, uint16_t length)
{
    if (command == CDC_SET_LINE_CODING && length == sizeof(line_coding))
    {
        memcpy(line_coding, buffer, sizeof(line_coding));
    }
    else if (command == CDC_GET_LINE_CODING && length >= sizeof(line_coding))
    {
        memcpy(buffer, line_coding, sizeof(line_coding));
    }
    return (int8_t)USBD_OK;
}

static int8_t CdcReceive(uint8_t *buffer, uint32_t *size)
{
    (void)buffer;
    /* Leave OUT unarmed until the foreground drains this packet. The host
       sees NAK and retries instead of losing bytes during a control cycle. */
    rx_index = 0U;
    rx_size = *size <= sizeof(rx_packet) ? *size : 0U;
    rx_pending = true;
    return (int8_t)USBD_OK;
}

static USBD_CDC_ItfTypeDef cdc_interface = {
    .Init = CdcInit,
    .DeInit = CdcDeInit,
    .Control = CdcControl,
    .Receive = CdcReceive
};

/* Use the STM32Cube CDC example identifiers for this development board. */
static uint8_t device_descriptor[] __ALIGNED(4) = {
    18, USB_DESC_TYPE_DEVICE, 0x00, 0x02,
    0x02, 0x02, 0x00, USB_MAX_EP0_SIZE,
    0x83, 0x04, 0x40, 0x57, 0x00, 0x01, 1, 2, 3, 1
};

static uint8_t language_descriptor[] __ALIGNED(4) = {
    4, USB_DESC_TYPE_STRING, 0x09, 0x04
};

static uint8_t string_descriptor[64] __ALIGNED(4);

static uint8_t *GetDevice(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(device_descriptor);
    return device_descriptor;
}

static uint8_t *GetLanguage(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    *length = sizeof(language_descriptor);
    return language_descriptor;
}

static uint8_t *GetString(const char *value, uint16_t *length)
{
    /* The STM32 library reads the ASCII input without modifying it. */
    USBD_GetString((uint8_t *)value, string_descriptor, length);
    return string_descriptor;
}

static uint8_t *GetManufacturer(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    return GetString("TWIP", length);
}

static uint8_t *GetProduct(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    return GetString("TWIP USB Console", length);
}

static uint8_t *GetSerial(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    static const char hex[] = "0123456789ABCDEF";
    const uint32_t uid[] = {HAL_GetUIDw0(), HAL_GetUIDw1(), HAL_GetUIDw2()};
    char serial[25] = {0};
    for (unsigned word = 0; word < 3; ++word)
    {
        for (unsigned digit = 0; digit < 8; ++digit)
        {
            serial[8 * word + digit] = hex[(uid[word] >> (28 - 4 * digit)) & 0xFU];
        }
    }
    return GetString(serial, length);
}

static uint8_t *GetConfiguration(USBD_SpeedTypeDef speed, uint16_t *length)
{
    (void)speed;
    return GetString("CDC", length);
}

static USBD_DescriptorsTypeDef descriptors = {
    .GetDeviceDescriptor = GetDevice,
    .GetLangIDStrDescriptor = GetLanguage,
    .GetManufacturerStrDescriptor = GetManufacturer,
    .GetProductStrDescriptor = GetProduct,
    .GetSerialStrDescriptor = GetSerial,
    .GetConfigurationStrDescriptor = GetConfiguration,
    .GetInterfaceStrDescriptor = GetConfiguration
};

HAL_StatusTypeDef UsbConsole_Start(void)
{
    if (USBD_Init(&device, &descriptors, 0U) != USBD_OK ||
        USBD_RegisterClass(&device, &USBD_CDC) != USBD_OK ||
        USBD_CDC_RegisterInterface(&device, &cdc_interface) != USBD_OK ||
        USBD_Start(&device) != USBD_OK)
    {
        return HAL_ERROR;
    }
    return HAL_OK;
}

uint32_t UsbConsole_Session(void)
{
    return session;
}

bool UsbConsole_Read(uint8_t *byte)
{
    if (!rx_pending)
    {
        return false;
    }

    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    const bool available = rx_pending && rx_index < rx_size;
    if (available)
    {
        *byte = rx_packet[rx_index++];
    }
    if (rx_pending && rx_index == rx_size && device.dev_state == USBD_STATE_CONFIGURED)
    {
        rx_pending = USBD_CDC_ReceivePacket(&device) != USBD_OK;
    }
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return available;
}

bool UsbConsole_Write(const char *message)
{
    const size_t length = strlen(message);
    if (length == 0U || length >= sizeof(tx_packet))
    {
        return false;
    }

    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    USBD_CDC_HandleTypeDef *cdc = device.pClassDataCmsit[0];
    bool sent = false;
    if (device.dev_state == USBD_STATE_CONFIGURED && cdc != NULL && cdc->TxState == 0U)
    {
        memcpy(tx_packet, message, length);
        USBD_CDC_SetTxBuffer(&device, tx_packet, (uint32_t)length);
        sent = USBD_CDC_TransmitPacket(&device) == USBD_OK;
    }
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return sent;
}
