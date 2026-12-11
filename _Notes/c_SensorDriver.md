prompt:
Add all required configurations, settings and code to add add the driver(s) for the sensor LSM6DSK320X to this project. 
Use pin connection information from b_wiring.md. As there is no Zephyr device driver use the diriver provided by ST: https://github.com/STMicroelectronics/lsm6dsk320x-pid benefit from all (new) capabilities in the sensor. Follow Zephyr and nRF Connect best practices.

 8 MHz is the highest hardware-supported SPI (SPIM23) clock on the standard XIAO headers. Configure acordingly.

Sensor-Side Register Settings to Maximize Throughput
While the SPI clock speed itself is controlled solely by the MCU, three register settings on the LSM6DSK320X are essential to prevent SPI bus bottlenecks when reading fast data:
1. Auto-Increment Register Addresses (CTRL3 (0x12), bit IF_INC = 1):
• Enabled by default (1), this allows you to read all accelerometer, gyroscope, and high-g output registers (or the entire FIFO) in a single continuous SPI transaction instead of toggling CS for every byte.
2. Disable I²C & I3C State Machines (IF_CFG (0x03), bit I2C_I3C_DIS = 1):
• Setting I2C_I3C_DIS = 1 disables the internal I²C/I3C protocol decoders on SDA/SCL, preventing any accidental bus-state glitches during fast SPI clock bursts.
3. Use FIFO Batching + Watermark Interrupt (FIFO_CTRL1–FIFO_CTRL4):
• At 8 MHz SPI, a 7-byte FIFO word takes only ~7 µs to clock out. Batching samples into the 4.5 KB hardware FIFO and reading them in a single burst on an INT1 watermark interrupt eliminates per-sample SPI transaction overhead.

Create a small application in main.c to test the functionalities of the sensor with output of all aquired data to the serial console (USB) of the XIA baord with printk.

Add lot's of comments to the configuration, settings and code so I it makes it easier for me to undestand the working of all.

If I was not complete in the information provide then ask me.
