# Wiring reference · XIAO nRF54LM20A → STEVAL-MKI257A

- **Sensor** — LSM6DSK320X
- **Interface** — Primary 4-wire SPI via SPIM23 with EasyDMA
- **Power** — The XIAO’s regulated 3.3 V output feeds both VDD and VDDIO.

## Required wiring

Locate **JP1 pin 1** on the physical adapter before wiring. Use the [adapter header map](#adapter-header-map) to check connector orientation.

| Function                | XIAO connection | STEVAL-MKI257A connection |
| ----------------------- | --------------- | ------------------------- |
| Sensor power            | `3V3`           | JP1 pin 1 · VDD           |
| I/O power               | `3V3`           | JP1 pin 2 · VDDIO         |
| Common ground           | `GND`           | JP2 pin 13 · GND          |
| SPI clock               | `D8` / `P1.04`  | JP2 pin 20 · SCL / SPC    |
| MOSI, XIAO → sensor     | `D10` / `P1.06` | JP2 pin 21 · SDA / SDI    |
| MISO, sensor → XIAO     | `D9` / `P1.05`  | JP2 pin 22 · SDO / TA0    |
| Active-low chip select  | `D2` / `P1.30`  | JP2 pin 19 · CS           |
| Unused sensor-hub clock | Common `GND`    | JP1 pin 4 · SCX           |
| Unused sensor-hub data  | Common `GND`    | JP1 pin 5 · SDX           |

> **Power** Use the XIAO’s 3V3 output for both sensor rails. Keep VBUS (5 V) and BAT disconnected from VDD and VDDIO.

ST specifies **1.71–3.6 V** for VDD and **1.08–3.6 V** for SPI VDDIO. The adapter schematic shows 100 nF on each supply and an additional 10 µF on VDD.

## Optional interrupt wiring

| Signal | STEVAL-MKI257A connection | XIAO input     | Use                                          |
| ------ | ------------------------- | -------------- | -------------------------------------------- |
| INT1   | JP2 pin 14                | `D0` / `P1.00` | Recommended for FIFO watermark or data ready |
| INT2   | JP2 pin 15                | `D1` / `P1.31` | Optional second interrupt                    |

D2, D0, and D1 are the project’s proposed assignments. Configure the connected interrupt pins as inputs and match their polarity to the sensor configuration. Active-high push-pull is a starting configuration. Leave both interrupts open if polling. [ST sensor driver](https://github.com/STMicroelectronics/lsm6dsk320x-pid)

## Pins to leave open

| Header position          | Signal         | Primary SPI wiring                 |
| ------------------------ | -------------- | ---------------------------------- |
| JP1 pin 3                | OCS / OCS_aux  | Leave open. ST also permits VDDIO. |
| JP1 pin 6                | OSDO / SDO_aux | Leave open. ST also permits VDDIO. |
| JP1 pins 7–12            | NC             | Leave open.                        |
| JP2 pins 16–18 and 23–24 | NC             | Leave open.                        |

This wiring uses the sensor’s **Mode 1 pin configuration**. ST also permits tying SCX and SDX to VDDIO in Mode 1. For a future sensor-hub I²C or auxiliary SPI connection, remove the SCX/SDX straps before repurposing the pins. Auxiliary SPI can also use OCS for chip select and OSDO for data out. The adapter has no dedicated reset or EasyDMA pin. [ST sensor pin and mode table](https://www.st.com/resource/en/data_brief/lsm6dsk320x.pdf#page=6)

## Adapter header map

Read both headers from the **JP1 pin 1** end. The numbers are DIL24 connector positions.

```text
      JP1                        JP2
 1  VDD                         NC   24
 2  VDDIO                       NC   23
 3  OCS             SDO / SPI MISO   22
 4  SCX             SDA / SPI MOSI   21
 5  SDX              SCL / SPI SCK   20
 6  OSDO            CS, active-low   19
 7  NC                          NC   18
 8  NC                          NC   17
 9  NC                          NC   16
10  NC                        INT2   15
11  NC                        INT1   14
12  NC                         GND   13
```

ST’s schematic cover and footer say MKI256A. Figure 1 identifies MKI257A and shows the LSM6DSK320XTR. The header map follows Figure 1. [ST adapter schematic](https://www.st.com/resource/en/schematic_pack/steval-mki257a-schematic.pdf#page=1)

## First power-up

1. **Check the wiring.** Confirm the connector orientation, common ground, and both 3V3 connections before applying power. Keep SPI jumpers short.
2. **Check chip select.** Keep CS high between transfers. An optional 10 kΩ pull-up from CS to VDDIO keeps the sensor deselected during XIAO reset. The SPI clock and data lines need no I²C pull-ups.
3. **Connect INT1.** The demo uses JP2 pin 14 to D0 for the 16-word FIFO watermark. If the wire is missing, the demo reports a timeout and drains the FIFO periodically.
4. **Open the USB serial console.** Use 115200 baud on board revision 1.0, which uses the onboard USB-UART bridge. Select board revision 2.0 in the build for native USB CDC ACM. Reset the board after opening the terminal if you want to see the startup message.
5. **Verify communication.** The demo uses SPIM23 at 8 MHz and expects `WHO_AM_I = 0x75`. A successful startup is followed by raw `XL`, `GY`, `T`, and `HG` readings. `XL`, `GY`, and `HG` each print X, Y, and Z. Low-g, gyroscope, and temperature readings come from the FIFO. High-g is sampled once per drain so the console can keep up.

## References

- [Seeed XIAO pin map](https://wiki.seeedstudio.com/xiao_nrf54lm20a_getting_started/#pin-map)
- [Nordic board definition](https://nrfconnectdocs.nordicsemi.com/ncs/latest/zephyr/boards/seeed/xiao_nrf54lm20a/doc/index.html)
- [ST VDD specifications](https://www.st.com/en/mems-and-sensors/inemo-inertial-modules/products.html)
- [ST sensor data brief](https://www.st.com/resource/en/data_brief/lsm6dsk320x.pdf)
