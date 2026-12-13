# Rebuild imu_acq.c from memory

An IMU (inertial measurement unit) measures acceleration and rotation. This module turns **two sensor readings into one timestamped sample**. Its hardest job is deciding when bytes are safe to read and when a result is still worth sharing.

Start with [the interface](Module/realtime/imu_acquisition/imu_acq.h), then [the constants](Module/realtime/imu_acquisition/imu_config.h). Use [the implementation](Module/realtime/imu_acquisition/imu_acq.c) as your answer key. The line numbers below refer to the 1,098-line working copy. Search by function name if they shift. Function names below omit the common `IMU_ACQ_` prefix.

## First ten minutes — follow one sample

Imagine the sensor is already running. Read [freertos.c lines 111–140 and 179–200](Core/Src/freertos.c#L111) and follow this timeline. The times are an example, in microseconds (µs).

| Time | Who runs? | What just became true? |
|---|---|---|
| 1000 | Sensor interrupt → On_EXTI | The sensor's first-in, first-out queue (FIFO) reached its threshold, called the watermark. Slot 0 is ACTIVE. |
| 1040 | On_SPI_DMA_Complete | The SPI serial link has delivered bytes to memory using direct memory access (DMA). Slot 0 is READY. The callback in freertos.c wakes the worker task. |
| 1050 | ProcessNextBatch | The worker claims slot 0 as PROCESSING. It can now decode the bytes without another transfer overwriting them. |
| 1070 | Publish | Slot 0 becomes FREE. The first sample gets sequence 1. Its estimated measurement time is 937 µs. |
| 1250 | Next interrupt | The next midpoint will be 1187 µs. The interval is 250 µs, even if the worker runs a little later. |

Why 937? At 8,000 frames per second, frames are 125 µs apart. Estimate their times as 875 and 1000. The code rounds half the spacing up to 63 and subtracts it from 1000. It uses the interrupt time as an estimate. Publication time tells you when the answer became available.

**Predict before reading on.** What would happen if the worker ran at 1020, with no earlier batches or faults? It would return `IMU_ACQ_PROCESS_NONE`. DMA is still writing. This explains why starting DMA alone doesn't wake the worker.

## Set up a practice copy

From the repository root in Bash, run this once. Keep the terminal open so the variables survive. The reference includes your current local edits.

```bash
lab=$(mktemp -d)
unit=realtime/imu_acquisition
mkdir -p "$lab/$unit"
cp Module/$unit/imu_acq.{c,h} Module/$unit/imu_config.h "$lab/$unit/"
draft="$lab/$unit/imu_acq.c"
cp "$draft" "$lab/reference.c"
echo "$draft"
```

Open the printed path in your editor. For each lesson, read one function, write its steps in plain English, hide the original, erase **only that function's body in the draft**, then rewrite it. Keep all other functions available so the tests can run. Compare after each attempt. Repeat missed functions the next day.

## Lesson 1 — Learn the C by writing a reader (1025–1098)

Read `IMU_Sample_t` in the header. A struct groups fields. An enum names choices. A pointer holds an address. Trace these expressions from ReadNewSample.

| Expression | Meaning |
|---|---|
| `IMU_Sample_t _imu_sample = {0};` | Make a local sample with zero-initialized fields. |
| `&_imu_sample` | Give another function the address where it can write. |
| `_imu_sample.sequence` | Read a field of the local struct. |
| `*pOutSample = _imu_sample;` | Copy the entire struct into the caller's storage. |
| `*lastSequence` | The number remembered by this particular caller. |

Rewrite IsInitialized and IsFatalStopped first. Then write GetStatus, ReadLatestSample and ReadNewSample. ReadLatestSample checks age from the interrupt and copies a coherent snapshot. ReadNewSample also checks whether this reader already saw that sequence.

**Check** — Two readers start at sequence 0. Sample 1 is fresh. Reader A calls twice, then B calls once. Expect true, false, true. A failed read leaves the caller's output alone. A fresh sample can still have `healthy == false`.

## Lesson 2 — Draw the memory and protect it (1–197)

Draw two boxes for `dma_slot_`. Each contains transmit and receive arrays, state, interrupt time and completion order. Two 16-byte packets make 32 payload bytes. SPI also needs a command byte, so each array holds 33 bytes. Draw a separate box for `latest_sample_`. The reader gets a copy, so the slot can be reused.

Rebuild the includes, types and file variables. Group them by hardware, slots, timing, publication and recovery. File-scope `static` keeps names local to this file and storage alive between calls. `volatile` makes the compiler perform accesses to shared fields. It cannot make a multi-step decision indivisible.

Rewrite EnterCritical and ExitCritical as a pair. Save the current interrupt mask (PRIMASK), disable interrupts, use the memory barrier, then on exit use the barrier and restore the saved mask. Restoring matters if interrupts were already disabled. MaskInt1 and EnableInt1 change just the sensor line in the external interrupt (EXTI) mask. NowUs reads the timer.

**Check** — IsSingleGpioPin accepts 8 and rejects 0 and 12. Write the numbers in binary. Subtracting one and ANDing with the original clears the lowest set bit. Why does zero need a separate check?

## Lesson 3 — Start in the right order (198–365)

Read [the board configuration](Core/Src/main.c#L51). Rewrite CalibrateGyroBias using three signed sums, 200 stationary readings and integer division per axis. Keep the 1 ms delay per reading and the helper's count and read-failure checks. Reproduce Config_HighOdrInterruptTiming from the driver call.

Write Init in passes. After each pass, name the failure a caller would see.

1. Reject repeat startup or fatal stop. Validate pointers, single-pin masks and both normal-mode DMA channels.
2. Clear state, mark both slots FREE, copy configuration, mask INT1, zero and start the 1 MHz timer.
3. Connect SPI and chip select, initialize the sensor and calibrate. Track the current failure stage.
4. Recreate the ordered driver calls at lines 328–346. Disable interrupt sources, set timing and pin behavior, configure and flush FIFO, clear pending EXTI, then enable the sensor threshold.
5. Set the watermark time reference and initialized flag before unmasking the MCU line. Rebuild the shared failure cleanup.

**Check** — A timer start failure returns immediately. A calibration failure jumps to `init_failed`, records the stage and stops the timer. Trace both paths with a pencil.

## Lesson 4 — Decide who owns the bytes (366–493)

Draw the normal cycle from memory.

```text
FREE → ACTIVE → READY → PROCESSING → FREE
       EXTI     DMA     worker       Publish
```

Rewrite FindFreeSlotLocked, OrderBefore, TakeOldestReadySlot and ReleaseSlot. A Locked helper expects its caller to have protected the operation. Claiming a slot means selecting it and marking it PROCESSING in the same critical section. The invalid index 0xFF means no slot. Never use it to index the array.

**Check** — Slot 1 finished with order 12 and slot 0 with order 13. Claim slot 1 first. Repeat with 0xFFFFFFFF followed by 0. Inspect the signed difference in OrderBefore. Completion order tracks received batches. Publication sequence counts accepted outputs.

Rewrite RecoveryRequestedLocked and CheckSilenceLocked. Trace how `|=` keeps earlier fault bits, how a request invalidates the latest sample and masks INT1, and how `silence_reported_` prevents repeated reports of one quiet period.

## Lesson 5 — Write the interrupt paths (494–649)

Write On_EXTI from this decision list in order. Ignore an uninitialized module or unrelated pin. Capture time and count the event. Check recovery, active DMA, silence and available space. Reserve the slot under protection **before** asking the driver to start. Undo the reservation if the driver rejects it.

Write DmaExpiredLocked and both SPI callbacks. Reject unrelated SPI handles and missing active transfers. End the transaction and clear the active index. A timely completion assigns completion order and marks READY. An expired completion or transfer error frees the slot and requests recovery.

**Check** — Simulate two interrupts without a completion between them. Expect the active-DMA fault. Now insert a completion after each of two interrupts but never run the worker. A third timely interrupt finds no free slot. Explain why two buffers allow processing and acquisition to overlap while only one transfer runs.

## Lesson 6 — Decode a batch (820–898)

Write DecodeAndAverage. Start at `&pDmaSlot->rx[IMU_SPI_DMA_CMD_BYTES]`. The byte received while sending the command is dummy data. The parser advances a byte position through the payload. Keep a separate frame count. Reject parser failure, excess frames, wrong packet size, missing acceleration, rotation or temperature, and calibration failure.

Sum calibrated values for each of three axes and temperature. Require both the expected frame count and the exact byte count before clearing and filling the output. Divide by the configured frame count.

**Check** — For calibrated X rotation rates of 2 and 6 degrees per second, expect 4. If the second temperature is invalid, reject the whole batch. Find the worker branch that increments the parse error counter and releases the slot.

## Lesson 7 — Decide whether to publish (900–1023)

Rewrite UpdateDtStatus, Publish and ProcessNextBatch. Sketch the worker first. Handle recovery, claim the oldest slot, decode into a local sample, calculate timing, attempt publication, then copy to the caller only on success.

Use 250 µs for the first interval. Otherwise subtract consecutive midpoints using unsigned arithmetic. Convert µs to seconds by multiplying by 0.000001f. In Publish, free the slot and recheck recovery inside the critical section. An interrupt may have requested recovery while decoding. Reject stale data before advancing sequence or consuming pending faults. Commit timing history, counters and the latest copy together.

| Try this | Expected result |
|---|---|
| Interval 175 or 350 µs, no other faults | Healthy publication |
| Interval 351 µs, fresh batch | Published with BAD_DT and unhealthy |
| Age exactly 1000 µs at Publish | Dropped, recovery requested |
| Previous midpoint 0xFFFFFFF0, current 234 | Unsigned elapsed time is 250 µs |

**Check** — Explain why a caller must check both PUBLISHED and `healthy`. Trace where pending faults are cleared and why a dropped batch cannot consume them.

## Lesson 8 — Recover without losing the evidence (650–819)

Rewrite StopSpiDma and RunRecoveryIfNeeded last. Use three separate deadlines even when two have equal values.

| Clock starts at | Limit | Question |
|---|---|---|
| Active slot's interrupt | 500 µs | Has DMA taken too long? |
| Watermark reference | 1000 µs | Has the sensor gone quiet? |
| Sample's interrupt | 1000 µs | Is this result too old? |

Trace the worker's choices. With no request, proceed normally. With a request and unexpired active DMA, wait and return NONE. On timeout detach the active index. For recovery, mask INT1, stop and abort SPI DMA, verify readiness, end a timed-out transaction, disable the threshold, discard occupied slots and invalidate history. Flush FIFO, clear pending EXTI, re-enable the threshold, reset recovery state and unmask INT1. Keep slow driver operations outside the long shared-state updates.

**Check** — Both completed and failed recovery return DROPPED to the worker's caller. Failure also records fatal faults and stops acquisition. After successful recovery the next good batch uses the nominal interval and still reports the pending fault. Predict the health of the following clean batch.

## Final exam — rebuild and verify

In the practice draft, start from a blank file. Keep the headers available. Rebuild in source order using the lesson headings as prompts. Do a final pass without prompts. Use the tests below from the same shell with a host C compiler. Each test includes the C file directly. The practice directory must come first so you exercise your rewrite.

```bash
for name in test test_limits; do
  cc -I"$lab" -ITests/imu_acquisition -IModule \
    "Tests/imu_acquisition/$name.c" -o "$lab/$name" &&
    "$lab/$name" || break
done
diff -u "$lab/reference.c" "$draft"
cmp "$lab/reference.c" "$draft" && echo "Byte-for-byte match"
```

[The main test](Tests/imu_acquisition/test.c) simulates hardware. [The limits test](Tests/imu_acquisition/test_limits.c) sets distinct deadlines to catch a mix-up. For a failed CHECK, read the preceding simulated events and draw both slot states. Fix the first incorrect transition, then rerun. These tests cannot establish real hardware timing.

Passing tests demonstrates the cases they cover. For an **exact** rewrite, use the diff to correct remaining names, comments, formatting and line endings until cmp confirms identical bytes. For understanding, close the files and explain how an interrupt during decoding can prevent publication. The key is the second recovery check inside Publish.
