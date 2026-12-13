#pragma once
#include "imu/core/icm42688_types.h"
#include "imu/sensors/icm42688_data.h"

static bool sensor_ready, cs_high = true;
static bool raw_read_ok = true, fifo_flush_ok = true;
#define ICM42688_Init(...) sensor_ready
#define ICM42688_Get_Temp_Accel_Gyro_Raw(...) raw_read_ok
#define ICM42688_Set_INT_CONFIG1(...) true
#define ICM42688_Set_Int1_FIFO_Threshold_Enable(...) true
#define ICM42688_Set_Int1_DataReady_Enable(...) true
#define ICM42688_Set_Int1_FIFO_Full_Enable(...) true
#define ICM42688_Set_Int1_ResetDone_Enable(...) true
#define ICM42688_Set_Int1_Config(...) true
#define ICM42688_Set_FIFO_Watermark(...) true
#define ICM42688_Set_FIFO_WM_GT_THS(...) true
#define ICM42688_FIFO_Flush(...) fifo_flush_ok
#define ICM42688_ReadRegs_DMA_Start(...) (cs_high = false, true)
#define ICM42688_DMA_End(...) (cs_high = true)
// Simulate a DMA interrupt while the worker is decoding the other slot.
static SPI_HandleTypeDef *error_during_decode;
static bool calibrate_frame(void)
{
    if (error_during_decode) {
        SPI_HandleTypeDef *spi = error_during_decode;
        error_during_decode = NULL;
        return IMU_ACQ_On_SPI_DMA_Error(spi);
    }
    return true;
}
#define ICM42688_Calibrate_FIFO_Frame(...) calibrate_frame()
#define ICM42688_FIFO_Parse_One_Byte_Frame(handle, frame, bytes, size, pos) \
    ((void)(bytes), (frame)->accel_valid = (frame)->gyro_valid = (frame)->temp_valid = true, \
     (frame)->packet_size = 16, *(pos) += 16, true)
