# FIFO batching and watermark interrupts on the LSM6DSK320X

The LSM6DSK320X can collect measurements while the XIAO nRF54L15 sleeps or works on other tasks. When enough measurements have accumulated, the sensor signals the MCU through INT1.

**The current demo wakes roughly twice per second and reads each FIFO word in a separate SPI transaction.** Batching reduces wake-ups. Reading multiple words in one SPI transaction would be a separate optimization that still needs verification on this sensor.

## 1. What is the FIFO?

FIFO stands for **First In, First Out**. The sensor has up to 4.5 KB of internal FIFO memory, according to [ST’s LSM6DSK320X product brief](https://www.st.com/resource/en/data_brief/lsm6dsk320x.pdf).

```text
              LSM6DSK320X
┌─────────────────────────────────────┐
│                   FIFO              │
│                   ┌────────┐        │
│ Accelerometer ─┐  │ ACC  1 │ oldest │
│ Gyroscope ─────┼─►│ GYR  1 │        │
│ Temperature ───┘  │ ACC  2 │        │
│                   │ GYR  2 │        │
│                   │ TEMP 1 │        │
│                   │ ACC  3 │        │
│                   │ GYR  3 │ newest │
│                   └────────┘        │
└───────────────────┬─────────────────┘
                    │ SPI
                    ▼
              XIAO nRF54L15
```

The sensor adds measurements to the queue automatically. The MCU reads the oldest unread measurement first. This gives the MCU time to retrieve a measurement even after the sensor has produced the next one.

## 2. What is a 7-byte FIFO word?

An uncompressed three-axis accelerometer or gyroscope measurement consists of three signed 16-bit values and a one-byte tag.

| Byte | Content |
|---:|---|
| 0 | TAG identifying the record type |
| 1 | X-axis low byte |
| 2 | X-axis high byte |
| 3 | Y-axis low byte |
| 4 | Y-axis high byte |
| 5 | Z-axis low byte |
| 6 | Z-axis high byte |

```text
┌─────┬─────┬─────┬─────┬─────┬─────┬─────┐
│ TAG │ X_L │ X_H │ Y_L │ Y_H │ Z_L │ Z_H │
└─────┴─────┴─────┴─────┴─────┴─────┴─────┘
  1 B       2 B         2 B         2 B
```

Multiple sources share the FIFO. The tag tells the MCU how to interpret the following six bytes. Temperature and timestamp records have their own payload formats. Always check the tag before decoding a word.

**One accelerometer measurement and one gyroscope measurement occupy two uncompressed FIFO words, or 14 bytes.** A watermark of 32 words therefore corresponds to 16 pairs when the two sensors contribute equally and no other records are present.

## 3. Why does one word take 7 µs at 8 MHz?

At 8 MHz, SPI clocks 8,000,000 bits per second in each direction.

- One bit takes 1 / 8,000,000 seconds, or 125 ns.
- One byte takes 8 × 125 ns = 1 µs.
- One FIFO word takes 7 × 1 µs = 7 µs of payload clocking.

| Data | Payload bytes | Payload time |
|---|---:|---:|
| One accelerometer measurement | 7 | 7 µs |
| One gyroscope measurement | 7 | 7 µs |
| Accelerometer + gyroscope | 14 | 14 µs |
| 16 FIFO words | 112 | 112 µs |
| 32 FIFO words | 224 | 224 µs |
| 64 FIFO words | 448 | 448 µs |
| 128 FIFO words | 896 | 896 µs |

An individual read also needs a one-byte SPI read command containing the register address. That brings the minimum clocking time to **8 µs per individual word**. Chip-select handling, DMA setup and software execution add more time.

## 4. What happens without FIFO batching?

Suppose both sensors have an output data rate (ODR) of 960 Hz. Each produces a new measurement approximately every 1.042 ms. If one data-ready interrupt triggers a read of both sensors each cycle, the MCU services 960 interrupts per second.

```text
Time ───────────────────────────────────────────►
Sensor    ●       ●       ●       ●       ●
INT1      ↑       ↑       ↑       ↑       ↑
MCU       READ    READ    READ    READ    READ
          Sleep   Sleep   Sleep   Sleep   Sleep
```

Each cycle can involve waking the MCU, handling a GPIO interrupt, scheduling the acquisition thread, configuring SPI and EasyDMA, asserting chip select, sending a register address, receiving data, releasing chip select and processing the measurements.

At high sampling rates, the overhead of repeating these steps can become significant.

## 5. What does batching change?

Consider the following example with only accelerometer and gyroscope records.

| Setting | Value |
|---|---:|
| Accelerometer ODR and FIFO batching rate | 960 Hz |
| Gyroscope ODR and FIFO batching rate | 960 Hz |
| FIFO watermark | 32 words |
| SPI clock | 8 MHz |

The FIFO receives 960 + 960 = **1,920 words per second**. Accumulating 32 words takes 32 / 1,920 seconds, or **16.67 ms**.

```text
Time ───────────────────────────────────────────►
FIFO level    ▁▂▃▄▅▆▇█  ▁▂▃▄▅▆▇█  ▁▂▃▄▅▆▇█
INT1                 ↑         ↑         ↑
MCU           SLEEP  READ      READ      READ
```

If the MCU empties the FIFO promptly each time, it wakes about **60 times per second**. Both sensors still produce 960 measurements per second each.

## 6. What is a watermark interrupt?

The watermark is a programmable threshold for the number of unread FIFO words.

```text
      ┌───────────────┐
      │   Free space  │
      │               │
      ├───────────────┤ ◄── Watermark = 32 words
      │ █████████████ │     INT1 asserted
      │ █████████████ │
      │ █████████████ │
      └───────────────┘
```

With the [project wiring](b_Wiring.md), the sensor’s INT1 output connects to D1 / P1.31 on the XIAO. The demo configures this GPIO as an active-high interrupt input.

In Stream mode with stop-on-watermark disabled, the sensor continues collecting data while the MCU responds. For example, INT1 may go high at 32 words and the FIFO may already hold 34 words by the time the acquisition thread runs.

Read the FIFO status to determine how many words are waiting. The watermark condition clears when the level drops below the threshold. If INT1 stays high, a rising-edge GPIO interrupt cannot signal another crossing. Recheck the level before going back to sleep.

## 7. What is a single SPI burst?

**FIFO batching** groups measurements for the MCU to service together. **SPI burst reading** transfers multiple bytes under one chip-select assertion.

The current driver reads four words like this, where A represents the read command and register address.

```text
CS    ─┐          ┌─┐          ┌─┐          ┌─┐          ┌─
       └──────────┘ └──────────┘ └──────────┘ └──────────┘
SPI    [A][WORD 1]  [A][WORD 2]  [A][WORD 3]  [A][WORD 4]
```

If the sensor supports automatic wrapping of its FIFO output registers, a multi-word burst could look like this.

```text
CS    ─┐                                    ┌─
       └────────────────────────────────────┘
SPI    [A][WORD 1][WORD 2][WORD 3][WORD 4]
```

EasyDMA could then transfer the block directly into RAM in one SPI operation.

| Operation for 32 words | Individual reads | Hypothetical single burst |
|---|---:|---:|
| Payload bytes | 224 | 224 |
| Address bytes | 32 | 1 |
| Total SPI bytes | 256 | 225 |
| CS assertions | 32 | 1 |
| SPI transactions | 32 | 1 |
| Minimum clocking time | 256 µs | 225 µs |

A burst would save 31 µs of clocking plus any time saved by avoiding repeated driver and DMA setup.

### What the LSM6DSK320X driver actually does

The [local ST driver](../drivers/lsm6dsk320x/lsm6dsk320x_reg.c) implements `lsm6dsk320x_get_fifo_out_raw()` with a seven-byte read.

```c
lsm6dsk320x_read_reg(ctx, LSM6DSK320X_FIFO_DATA_OUT_TAG, buff, 7);
```

| Address | Register |
|---|---|
| `0x78` | FIFO_DATA_OUT_TAG |
| `0x79` | FIFO_DATA_OUT_X_L |
| `0x7A` | FIFO_DATA_OUT_X_H |
| `0x7B` | FIFO_DATA_OUT_Y_L |
| `0x7C` | FIFO_DATA_OUT_Y_H |
| `0x7D` | FIFO_DATA_OUT_Z_L |
| `0x7E` | FIFO_DATA_OUT_Z_H |

For a continuous multi-word burst, the sensor must return from `0x7E` to `0x78` and supply the next word while CS remains asserted. Enabling `IF_INC` alone does not establish that behavior. Multi-word wrapping remains unverified for this specific sensor. The [upstream ST driver](https://github.com/STMicroelectronics/lsm6dsk320x-pid) is also available for reference.

## 8. Which registers control the FIFO?

See the [local register definitions](../drivers/lsm6dsk320x/lsm6dsk320x_reg.h).

| Register | Address | Purpose |
|---|---|---|
| `FIFO_CTRL1` | `0x07` | Watermark threshold |
| `FIFO_CTRL2` | `0x08` | Compression and stop-on-watermark settings |
| `FIFO_CTRL3` | `0x09` | Accelerometer and gyroscope batching rates |
| `FIFO_CTRL4` | `0x0A` | FIFO mode, temperature and timestamp batching |
| `INT1_CTRL` | `0x0D` | Route FIFO events to INT1 |
| `FIFO_STATUS1` | `0x1B` | Unread FIFO level |
| `FIFO_STATUS2` | `0x1C` | FIFO level and status flags |
| `FIFO_DATA_OUT_TAG` | `0x78` | Start of FIFO data output |

### FIFO_CTRL1 and FIFO_CTRL2

Set the threshold in words. For continuous acquisition, leave stop-on-watermark disabled so that the sensor can keep collecting measurements while the MCU responds.

```c
lsm6dsk320x_set_fifo_watermark(&imu, 32);
```

### FIFO_CTRL3

The output data rate (ODR) determines how frequently a sensor produces measurements. The batching data rate (BDR) determines how frequently measurements enter the FIFO.

At 960 Hz ODR and 240 Hz BDR, the FIFO stores approximately one in four measurements. To retain every measurement, set BDR equal to ODR where supported.

### FIFO_CTRL4

| Mode | Behavior |
|---|---|
| Bypass | FIFO disabled |
| FIFO | Collect measurements until full, then stop |
| Stream | Continue collecting and overwrite the oldest unread data when full |

The demo uses Stream mode for continuous acquisition.

```c
lsm6dsk320x_set_fifo_mode(&imu, LSM6DSK320X_STREAM_MODE);
```

## 9. How does the current Zephyr demo work?

The relevant settings in [src/main.c](../src/main.c) are shown below with error handling omitted for clarity.

```c
#define FIFO_WATERMARK 16

lsm6dsk320x_set_fifo_watermark(&imu, FIFO_WATERMARK);
lsm6dsk320x_set_fifo_xl_batch(&imu, LSM6DSK320X_XL_BATCHED_AT_15Hz);
lsm6dsk320x_set_fifo_gy_batch(&imu, LSM6DSK320X_GY_BATCHED_AT_15Hz);
lsm6dsk320x_set_fifo_temp_batch(&imu, LSM6DSK320X_TEMP_BATCHED_AT_1Hz875);
```

| Source | FIFO words per second |
|---|---:|
| Accelerometer | 15 |
| Gyroscope | 15 |
| Temperature | 1.875 |
| **Total** | **31.875** |

The estimated batch interval is 16 / 31.875 ≈ **0.502 seconds**, or roughly two watermark interrupts per second. Actual intervals can vary because the sources produce records at different times.

The demo reads the high-g accelerometer separately as one snapshot per FIFO service. Those readings do not enter the calculation.

```text
Sensor collects 16 FIFO words
            │
            ▼
INT1 goes high on D1 / P1.31
            │
            ▼
GPIO handler calls k_sem_give(&fifo_ready)
            │
            ▼
Main thread wakes and calls drain_fifo()
            │
            ├── Read high-g snapshot
            ├── Read FIFO status and check for overrun
            ├── Read up to 16 words into RAM, one transaction each
            ├── Print measurements
            └── Recheck FIFO after a full block
            │
            ▼
Wait for the semaphore again
```

The interrupt handler only signals the thread. SPI transfers and console output run in thread context.

## 10. How do you choose a watermark?

For an accelerometer and gyroscope each batched at 960 Hz, with no other FIFO sources, the expected rates are as follows.

| Watermark in words | Interrupts/s | Batch interval | Payload |
|---:|---:|---:|---:|
| 2 | 960 | 1.04 ms | 14 B |
| 8 | 240 | 4.17 ms | 56 B |
| 16 | 120 | 8.33 ms | 112 B |
| 32 | 60 | 16.67 ms | 224 B |
| 64 | 30 | 33.33 ms | 448 B |
| 128 | 15 | 66.67 ms | 896 B |

A **small watermark** reduces measurement latency and leaves more FIFO space to absorb processing delays. It also wakes the MCU more frequently.

A **large watermark** gives the MCU longer sleep periods and may reduce power consumption. It increases latency and leaves less free space when the interrupt occurs.

At 32 words, the oldest measurement can already be about 16 ms old before processing begins. For precise timing, consider batching sensor timestamps and include their records in the FIFO production rate.

## 11. What happens if the MCU is too slow?

```text
       Normal              Watermark             Overrun
    ┌─────────┐           ┌─────────┐          ┌─────────┐
    │         │           │         │          │█████████│
    │         │           │         │          │█████████│
    ├─────────┤           ├─────────┤          ├─────────┤
    │         │           │█████████│          │█████████│
    │█████████│           │█████████│          │█████████│
    │█████████│           │█████████│          │█████████│
    └─────────┘           └─────────┘          └─────────┘
                            INT1 ↑              Data lost
```

In Stream mode, new measurements overwrite the oldest unread words once the FIFO fills. The demo checks the overrun flag.

```c
if (status.fifo_ovr) {
    printk("FIFO overrun: samples lost\n");
}
```

At 960 Hz for each sensor, printing every measurement produces about 1,920 lines per second. Formatting and transmitting that much text through the USB console can delay FIFO servicing even when SPI has ample bandwidth.

## 12. Recommended starting points for the XIAO

| Parameter | Initial testing | High-speed testing |
|---|---:|---:|
| SPI frequency | 8 MHz | 8 MHz |
| Accelerometer ODR | 15 Hz | 960 Hz |
| Gyroscope ODR | 15 Hz | 960 Hz |
| FIFO batching | Enabled | Enabled |
| FIFO mode | Stream | Stream |
| Watermark | 16 words | 32 words |
| INT1 watermark | Enabled | Enabled |
| EasyDMA | Enabled | Enabled |
| Overrun detection | Enabled | Enabled |
| Timestamp batching | Optional | Recommended |
| Console output | All samples | Buffered or fewer samples |

For higher rates, separate acquisition from processing with a RAM ring buffer.

```text
┌─────────────────────────────┐
│ LSM6DSK320X hardware FIFO   │
└──────────────┬──────────────┘
               │ INT1 + SPI
               ▼
┌─────────────────────────────┐
│ High-priority acquisition   │
│ thread using SPI + EasyDMA  │
└──────────────┬──────────────┘
               ▼
┌─────────────────────────────┐
│ RAM ring buffer             │
└──────────────┬──────────────┘
               ▼
┌─────────────────────────────┐
│ Lower-priority processing   │
│ • Unit conversion           │
│ • Filtering and fusion      │
│ • USB output and logging    │
└─────────────────────────────┘
```

This lets the acquisition thread drain the hardware FIFO promptly while the processing thread handles slower work. The RAM buffer absorbs temporary delays. For sustained acquisition, processing must still keep up with the average incoming data rate.
