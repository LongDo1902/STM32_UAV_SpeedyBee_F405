// cc -ITests/imu_acquisition -IModule Tests/imu_acquisition/test.c -o /tmp/imu-test
#include <stdio.h>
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

    timer.running = true;
    CHECK(!IMU_ACQ_Init(&config));
    CHECK(timer.running);
    timer.running = false;
    CHECK(!IMU_ACQ_Init(&config));
    CHECK(!timer.running);
    sensor_ready = true;
    CHECK(IMU_ACQ_Init(&config));

    // No first interrupt. A single recovery covers the entire silent interval.
    timer.counter = UINT32_MAX - 500;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    IMU_ACQ_GetStatus(&status);
    CHECK(status.watermark_timeout_count == 1);

    // A second watermark masks EXTI. No callback arrives, even across timer wrap.
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    timer.counter += IMU_OUTPUT_PERIOD_US;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_RECOVERY_REQUESTED);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    CHECK(!cs_high);
    timer.counter += IMU_TIMEOUT_US - IMU_OUTPUT_PERIOD_US;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(cs_high && (exti.IMR & 2));
    CHECK(!IMU_ACQ_On_SPI_DMA_Complete(&spi));
    IMU_ACQ_GetStatus(&status);
    CHECK(status.dma_timeout_count == 1);
    CHECK(status.fifo_recovery_count == 2 && status.recovery_discarded_slot_count == 1);

    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(!sample.healthy && (sample.fault_flags & IMU_FAULT_EXTI_WHILE_DMA_ACTIVE));

    CHECK(sample.fault_flags & IMU_FAULT_DMA_TIMEOUT);

    // The next timely batch is healthy.
    timer.counter += IMU_OUTPUT_PERIOD_US;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(sample.healthy && sample.sequence == 2 && sample.dt_us == IMU_OUTPUT_PERIOD_US);

    // A recovery request during decode must not consume a sequence or the DMA fault.
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    error_during_decode = &spi;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(sample.sequence == 2 && !IMU_ACQ_ReadLatestSample(&sample));
    IMU_ACQ_GetStatus(&status);
    CHECK(status.published_sample_count == 2 && status.dma_transfer_error_count == 1);
    CHECK(status.bad_dt_count == 0);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(sample.sequence == 3 && !sample.healthy && sample.fault_flags == IMU_FAULT_DMA_TRANSFER);
    CHECK(sample.dt_us == 250);

    // No interrupts arrive. Readers must reject expired data before the worker runs.
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(sample.sequence == 4 && sample.healthy);
    timer.counter += 999;
    CHECK(IMU_ACQ_ReadLatestSample(&sample));
    timer.counter++;
    uint32_t last = 3;
    sample.sequence = 99;
    CHECK(!IMU_ACQ_ReadNewSample(&sample, &last));
    CHECK(!IMU_ACQ_ReadLatestSample(&sample) && sample.sequence == 99 && last == 3);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    timer.counter += 2000000;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    CHECK(!IMU_ACQ_ReadLatestSample(&sample));
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(!sample.healthy && sample.sequence == 5 && sample.dt_us == 250);

    CHECK(sample.fault_flags == IMU_FAULT_WATERMARK_TIMEOUT);
    IMU_ACQ_GetStatus(&status);
    CHECK(status.watermark_timeout_count == 2);

    // DMA may still finish before its abort deadline, but its data has already expired.
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    timer.counter += IMU_TIMEOUT_US - 1;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);
    CHECK(!cs_high && !IMU_ACQ_ReadLatestSample(&sample));
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(sample.sequence == 5 && !IMU_ACQ_ReadLatestSample(&sample));
    IMU_ACQ_GetStatus(&status);
    CHECK(status.dma_timeout_count == 1 && status.watermark_timeout_count == 3);

    // The oldest batch can expire while a more recent watermark is still fresh.
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    timer.counter += 250;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    timer.counter += 750;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(sample.sequence == 5 && !IMU_ACQ_ReadLatestSample(&sample));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_NONE);

    IMU_ACQ_GetStatus(&status);
    CHECK(status.stale_batch_count == 1);
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    CHECK(IMU_ACQ_On_SPI_DMA_Complete(&spi));
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_PUBLISHED);
    CHECK(sample.sequence == 6 && !sample.healthy);
    CHECK(sample.fault_flags == (IMU_FAULT_STALE_BATCH | IMU_FAULT_WATERMARK_TIMEOUT));

    // A late edge can beat the worker wakeup. Reject the discontinuous FIFO timeline.
    timer.counter += 1000;
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_RECOVERY_REQUESTED);
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    IMU_ACQ_GetStatus(&status);
    CHECK(status.watermark_timeout_count == 4);

    // Missing callback and no second watermark. An unconfirmed abort is fatal.
    CHECK(IMU_ACQ_On_EXTI(2) == IMU_ACQ_EXTI_DMA_STARTED);
    dma_ready = false;
    timer.counter += IMU_TIMEOUT_US;
    CHECK(IMU_ACQ_ProcessNextBatch(&sample) == IMU_ACQ_PROCESS_DROPPED);
    CHECK(IMU_ACQ_IsFatalStopped() && !IMU_ACQ_IsInitialized());
    CHECK(!IMU_ACQ_ReadLatestSample(&sample) && !IMU_ACQ_Init(&config));
    puts("IMU acquisition tests passed");
    return 0;
}
