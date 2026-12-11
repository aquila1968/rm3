#include <errno.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#include "lsm6dsk320x_reg.h"

#define IMU_NODE       DT_NODELABEL(imu)
#define FIFO_WATERMARK 16
#define SPI_READ_BIT   0x80U

/* Four wires, MSB first, eight bits per word, SPI mode 0. */
static const struct spi_dt_spec imu_spi =
	SPI_DT_SPEC_GET(IMU_NODE, SPI_WORD_SET(8) | SPI_TRANSFER_MSB);
static const struct gpio_dt_spec imu_int = GPIO_DT_SPEC_GET(IMU_NODE, int1_gpios);

static struct gpio_callback int1_callback;
static K_SEM_DEFINE(fifo_ready, 0, 1);

/* A single SPI call keeps CS low across the command and its payload. The
 * first received byte coincides with the address byte and is discarded.
 */
static int32_t imu_read(void *handle, uint8_t reg, uint8_t *data, uint16_t len)
{
	uint8_t command = reg | SPI_READ_BIT;
	const struct spi_buf tx[] = {{.buf = &command, .len = 1}};
	const struct spi_buf rx[] = {{.buf = NULL, .len = 1}, {.buf = data, .len = len}};
	const struct spi_buf_set transmit = {.buffers = tx, .count = ARRAY_SIZE(tx)};
	const struct spi_buf_set receive = {.buffers = rx, .count = ARRAY_SIZE(rx)};

	return spi_transceive_dt(handle, &transmit, &receive);
}

static int32_t imu_write(void *handle, uint8_t reg, const uint8_t *data, uint16_t len)
{
	uint8_t command = reg & ~SPI_READ_BIT;
	const struct spi_buf tx[] = {{.buf = &command, .len = 1},
				     {.buf = (void *)data, .len = len}};
	const struct spi_buf_set transmit = {.buffers = tx, .count = ARRAY_SIZE(tx)};

	return spi_write_dt(handle, &transmit);
}

static void imu_delay(uint32_t ms)
{
	k_sleep(K_MSEC(ms));
}

static const stmdev_ctx_t imu = {
	.read_reg = imu_read,
	.write_reg = imu_write,
	.mdelay = imu_delay,
	.handle = (void *)&imu_spi,
};

static void on_watermark(const struct device *port, struct gpio_callback *callback, uint32_t pins)
{
	/* SPI and console I/O run in the main thread. The ISR only wakes it. */
	k_sem_give(&fifo_ready);
}

/* Report which startup operation failed, including the ST or Zephyr status. */
#define CHECK(operation)                                                                           \
	do {                                                                                       \
		int err = (operation);                                                             \
		if (err != 0) {                                                                    \
			printk("%s failed (%d)\n", #operation, err);                               \
			return err;                                                                \
		}                                                                                  \
	} while (0)

static int imu_start(void)
{
	uint8_t id;
	lsm6dsk320x_pin_int_route_t route = {.fifo_th = 1};

	if (!spi_is_ready_dt(&imu_spi) || !gpio_is_ready_dt(&imu_int)) {
		return -ENODEV;
	}

	/* Allow the sensor to power up before testing the SPI wiring. */
	k_sleep(K_MSEC(25));
	CHECK(lsm6dsk320x_get_device_id(&imu, &id));
	if (id != LSM6DSK320X_ID) {
		printk("WHO_AM_I=0x%02x, expected 0x%02x\n", id, LSM6DSK320X_ID);
		return -ENODEV;
	}

	/* Use the same power-on reset sequence as ST's FIFO example. */
	CHECK(lsm6dsk320x_sw_por(&imu));
	/* Apply interface settings after reset. BDU keeps direct reads coherent. */
	CHECK(lsm6dsk320x_set_auto_increment(&imu, 1));
	CHECK(lsm6dsk320x_set_ui_i2c_i3c_mode(&imu, LSM6DSK320X_I2C_I3C_DISABLE));
	CHECK(lsm6dsk320x_set_block_data_update(&imu, 1));

	CHECK(lsm6dsk320x_set_xl_full_scale(&imu, LSM6DSK320X_2g));
	CHECK(lsm6dsk320x_set_gy_full_scale(&imu, LSM6DSK320X_250dps));
	CHECK(lsm6dsk320x_set_hg_xl_full_scale(&imu, LSM6DSK320X_32g));

	/* Keep the serial output readable at 115200 baud. High-g has a minimum
	 * ODR of 480 Hz, so this demo reads one high-g snapshot per FIFO batch.
	 */
	CHECK(lsm6dsk320x_xl_setup(&imu, LSM6DSK320X_ODR_AT_15Hz,
				   LSM6DSK320X_XL_HIGH_PERFORMANCE_MD));
	CHECK(lsm6dsk320x_gy_setup(&imu, LSM6DSK320X_ODR_AT_15Hz,
				   LSM6DSK320X_GY_HIGH_PERFORMANCE_MD));
	CHECK(lsm6dsk320x_set_hg_xl_data_rate(&imu, LSM6DSK320X_HG_XL_ODR_AT_480Hz, 1));

	/* Set up FIFO batching while in reset-default bypass mode. The threshold
	 * counts tagged words, so gyro and accel each contribute one word.
	 */
	CHECK(lsm6dsk320x_set_fifo_watermark(&imu, FIFO_WATERMARK));
	CHECK(lsm6dsk320x_set_fifo_xl_batch(&imu, LSM6DSK320X_XL_BATCHED_AT_15Hz));
	CHECK(lsm6dsk320x_set_fifo_gy_batch(&imu, LSM6DSK320X_GY_BATCHED_AT_15Hz));
	CHECK(lsm6dsk320x_set_fifo_temp_batch(&imu, LSM6DSK320X_TEMP_BATCHED_AT_1Hz875));

	/* The sensor defaults to active-high push-pull. Arm the GPIO before
	 * enabling streaming so the first watermark cannot race setup.
	 */
	CHECK(gpio_pin_configure_dt(&imu_int, GPIO_INPUT));
	gpio_init_callback(&int1_callback, on_watermark, BIT(imu_int.pin));
	CHECK(gpio_add_callback(imu_int.port, &int1_callback));
	CHECK(gpio_pin_interrupt_configure_dt(&imu_int, GPIO_INT_EDGE_TO_ACTIVE));
	CHECK(lsm6dsk320x_set_pin_int1_route(&imu, &route));
	CHECK(lsm6dsk320x_set_fifo_mode(&imu, LSM6DSK320X_STREAM_MODE));

	printk("LSM6DSK320X WHO_AM_I=0x%02x, SPI %u Hz, INT1 watermark %u words\n", id,
	       imu_spi.config.frequency, FIFO_WATERMARK);
	printk("Raw counts: XL +/-2 g, GY +/-250 dps, HG +/-32 g, T 256 counts/degC above 25 C\n");
	return 0;
}

static void print_fifo_word(const lsm6dsk320x_fifo_out_raw_t *word)
{
	const uint8_t *data = word->data;

	switch (word->tag) {
	case LSM6DSK320X_XL_NC_TAG:
	case LSM6DSK320X_GY_NC_TAG:
		printk("%s %d %d %d\n", word->tag == LSM6DSK320X_XL_NC_TAG ? "XL" : "GY",
		       (int16_t)sys_get_le16(&data[0]), (int16_t)sys_get_le16(&data[2]),
		       (int16_t)sys_get_le16(&data[4]));
		break;
	case LSM6DSK320X_TEMPERATURE_TAG:
		printk("T %d\n", (int16_t)sys_get_le16(data));
		break;
	default:
		printk("FIFO tag %02x: %02x %02x %02x %02x %02x %02x\n", word->tag, data[0],
		       data[1], data[2], data[3], data[4], data[5]);
		break;
	}
}

static int drain_fifo(void)
{
	/* Read a block of words before printing so the console never holds up
	 * SPI inside a block. ST's FIFO accessor reads one complete 7-byte word
	 * per CS assertion, starting with the tag register on every word.
	 */
	lsm6dsk320x_fifo_out_raw_t words[FIFO_WATERMARK];
	lsm6dsk320x_fifo_status_t status;
	int16_t high_g[3];

	CHECK(lsm6dsk320x_get_hg_acceleration_raw(&imu, high_g));
	do {
		CHECK(lsm6dsk320x_get_fifo_status(&imu, &status));
		if (status.fifo_ovr) {
			printk("FIFO overrun: samples lost\n");
		}

		unsigned int count = MIN(status.fifo_level, ARRAY_SIZE(words));

		for (unsigned int i = 0; i < count; i++) {
			CHECK(lsm6dsk320x_get_fifo_out_raw(&imu, &words[i]));
		}
		for (unsigned int i = 0; i < count; i++) {
			print_fifo_word(&words[i]);
		}
		/* If INT1 stayed high there will be no new rising edge. Recheck
		 * after full blocks and only sleep once there is room again.
		 */
	} while (status.fifo_level >= ARRAY_SIZE(words));

	printk("HG %d %d %d\n", high_g[0], high_g[1], high_g[2]);
	return 0;
}

int main(void)
{
	//akc
	k_sleep(K_MSEC(2000));
	printk("starting LSM6DSK320X SPI demo\n");    
	CHECK(imu_start());

	while (true) {
		/* Normally INT1 wakes us within about half a second. A timeout
		 * diagnoses a missing interrupt wire and still drains the FIFO.
		 */
		if (k_sem_take(&fifo_ready, K_SECONDS(2)) != 0) {
			printk("INT1 timeout: check JP2 pin 14 to XIAO D0\n");
		}
		CHECK(drain_fifo());
	}
	return 0;
}
