#include "usbd_core.h"

extern PCD_HandleTypeDef hpcd_USB_OTG_FS;

static USBD_StatusTypeDef UsbStatus(HAL_StatusTypeDef status)
{
    if (status == HAL_OK)
    {
        return USBD_OK;
    }
    return status == HAL_BUSY ? USBD_BUSY : USBD_FAIL;
}

void OTG_FS_IRQHandler(void)
{
    HAL_PCD_IRQHandler(&hpcd_USB_OTG_FS);
}

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_SetupStage(pcd->pData, (uint8_t *)pcd->Setup);
}

void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *pcd, uint8_t ep)
{
    USBD_LL_DataOutStage(pcd->pData, ep, pcd->OUT_ep[ep].xfer_buff);
}

void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *pcd, uint8_t ep)
{
    USBD_LL_DataInStage(pcd->pData, ep, pcd->IN_ep[ep].xfer_buff);
}

void HAL_PCD_ResetCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_SetSpeed(pcd->pData, USBD_SPEED_FULL);
    USBD_LL_Reset(pcd->pData);
}

void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_Suspend(pcd->pData);
}

void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_Resume(pcd->pData);
}

void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_DevConnected(pcd->pData);
}

void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *pcd)
{
    USBD_LL_DevDisconnected(pcd->pData);
}

USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *device)
{
    PCD_HandleTypeDef *pcd = &hpcd_USB_OTG_FS;
    /* The CubeMX-generated MX_USB_OTG_FS_PCD_Init has already run. */
    device->pData = pcd;
    pcd->pData = device;
    /* FIFO sizes in 32-bit words, within the 320-word FS FIFO. */
    if (HAL_PCDEx_SetRxFiFo(pcd, 128U) != HAL_OK ||
        HAL_PCDEx_SetTxFiFo(pcd, 0U, 32U) != HAL_OK ||
        HAL_PCDEx_SetTxFiFo(pcd, 1U, 64U) != HAL_OK ||
        HAL_PCDEx_SetTxFiFo(pcd, 2U, 16U) != HAL_OK)
    {
        return USBD_FAIL;
    }
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *device)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    return UsbStatus(HAL_PCD_DeInit(device->pData));
}

USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *device)
{
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return UsbStatus(HAL_PCD_Start(device->pData));
}

USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *device)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    return UsbStatus(HAL_PCD_Stop(device->pData));
}

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *device, uint8_t address,
                                  uint8_t type, uint16_t size)
{
    return UsbStatus(HAL_PCD_EP_Open(device->pData, address, size, type));
}

USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *device, uint8_t address)
{
    return UsbStatus(HAL_PCD_EP_Close(device->pData, address));
}

USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *device, uint8_t address)
{
    return UsbStatus(HAL_PCD_EP_Flush(device->pData, address));
}

USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *device, uint8_t address)
{
    return UsbStatus(HAL_PCD_EP_SetStall(device->pData, address));
}

USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *device, uint8_t address)
{
    return UsbStatus(HAL_PCD_EP_ClrStall(device->pData, address));
}

uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *device, uint8_t address)
{
    PCD_HandleTypeDef *pcd = device->pData;
    const uint8_t endpoint = address & 0x7FU;
    return (address & 0x80U) != 0U ? pcd->IN_ep[endpoint].is_stall :
           pcd->OUT_ep[endpoint].is_stall;
}

USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *device, uint8_t address)
{
    return UsbStatus(HAL_PCD_SetAddress(device->pData, address));
}

USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *device, uint8_t address,
                                    uint8_t *buffer, uint32_t size)
{
    return UsbStatus(HAL_PCD_EP_Transmit(device->pData, address, buffer, size));
}

USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *device, uint8_t address,
                                          uint8_t *buffer, uint32_t size)
{
    return UsbStatus(HAL_PCD_EP_Receive(device->pData, address, buffer, size));
}

uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *device, uint8_t address)
{
    return HAL_PCD_EP_GetRxCount(device->pData, address);
}

void USBD_LL_Delay(uint32_t delay)
{
    HAL_Delay(delay);
}
