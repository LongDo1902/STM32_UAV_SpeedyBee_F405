// cc -ITests/imu_acquisition -IModule Tests/imu_acquisition/test_limits.c -o /tmp/imu-limits
#include <stdio.h>

// Distinct limits catch accidental reuse of a deadline even when production defaults coincide.
#define IMU_DMA_TIMEOUT_US       100U
#define IMU_SAMPLE_MAX_AGE_US    600U
#define IMU_WATERMARK_TIMEOUT_US 1500U
#include "realtime/imu_acquisition/imu_acq.c"

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d %s\n", __LINE__, #expr); return 1; } } while (0)

int main(void)
{
    DMA_HandleTypeDef rx = {0}, tx = {0};
    SPI_HandleTypeDef spi = {&rx, &tx};
    GPIO_TypeDef port = {0};
    TIM_HandleTypeDef timer = {0};
    IMU_ACQ_Config_t config = {&spi, &port, 1, 2, &timer};
    IMU_Sample_t sample = {0};
    IMU_ACQ_Status_t status;

    sensor_ready = true;
    CHECK(IMU_ACQ_Init(&config));
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    timer.counter = 99;
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    timer.counter = 599;
    CHECK(IMU_ACQ_ReadLatestSample(&sample));
    timer.counter = 600;
    CHECK(!IMU_ACQ_ReadLatestSample(&sample));
    timer.counter = 1499;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    timer.counter = 1500;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    timer.counter = 1600;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    IMU_ACQ_GetStatus(&status);
    CHECK(status.dma_timeout_count == 1 && status.watermark_timeout_count == 1);
    puts("Independent IMU deadlines passed");
    return 0;
}
