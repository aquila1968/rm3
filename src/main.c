#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/sys/printk.h>
#include <errno.h>

#define IMU_NODE DT_ALIAS(imu0)

/* Helper to turn on the onboard PMIC power rail for the IMU */
static int enable_imu_power(void)
{
#if DT_NODE_EXISTS(DT_NODELABEL(imu_vdd))
    const struct device *imu_vdd_dev = DEVICE_DT_GET(DT_NODELABEL(imu_vdd));
    if (!device_is_ready(imu_vdd_dev)) {
        printk("Error: IMU power rail device not ready.\n");
        return -ENODEV;
    }
    int ret = regulator_enable(imu_vdd_dev);
    if (ret < 0) {
        printk("Failed to enable IMU power rail: %d\n", ret);
        return ret;
    }
    printk("IMU power rail enabled successfully.\n");
#endif
    return 0;
}

int main(void)
{
    printk("Starting XIAO nRF54LM20A IMU Reader...\n");

    /* 1. Turn on power to the sensor */
    int ret = enable_imu_power();
    if (ret < 0) {
        return ret;
    }
    k_sleep(K_MSEC(100)); // Allow the IMU power rail to settle and the sensor to boot. 

    /* 2. Bind to the IMU device */
    const struct device *const imu = DEVICE_DT_GET(IMU_NODE);

    ret = device_init(imu);
    if (ret < 0) {
        printk("Failed to initialize IMU after power-up: %d\n", ret);
        return ret;
    }

    if (!device_is_ready(imu)) {
        printk("Error: IMU device not ready! Check app.overlay configurations.\n");
        return 0;
    }

    /* The driver's default ODR is zero (power-down) until configured. */
    const struct sensor_value sampling_rate = { .val1 = 104, .val2 = 0 };
    ret = sensor_attr_set(imu, SENSOR_CHAN_ACCEL_XYZ,
                              SENSOR_ATTR_SAMPLING_FREQUENCY, &sampling_rate);
    if (ret < 0) {
        printk("Failed to start accelerometer: %d\n", ret);
        return ret;
    }
    ret = sensor_attr_set(imu, SENSOR_CHAN_GYRO_XYZ,
                          SENSOR_ATTR_SAMPLING_FREQUENCY, &sampling_rate);
    if (ret < 0) {
        printk("Failed to start gyroscope: %d\n", ret);
        return ret;
    }
    k_sleep(K_MSEC(100)); /* Allow the first samples to become available. */

    printk("IMU sampling at 104 Hz. Fetching data...\n");

    struct sensor_value accel_x, accel_y, accel_z;
    struct sensor_value gyro_x, gyro_y, gyro_z;

    while (1) {
        /* 3. Fetch samples from the sensor */
        if (sensor_sample_fetch(imu) < 0) {
            printk("Failed to fetch sample from IMU\n");
            k_sleep(K_MSEC(1000));
            continue;
        }

        /* 4. Extract Accelerometer and Gyroscope values */
        struct sensor_value accel[3], gyro[3];
        ret = sensor_channel_get(imu, SENSOR_CHAN_ACCEL_XYZ, accel);
        if (ret == 0) {
            ret = sensor_channel_get(imu, SENSOR_CHAN_GYRO_XYZ, gyro);
        }
        if (ret < 0) {
            printk("Failed to read IMU channels: %d\n", ret);
            k_sleep(K_MSEC(1000));
            continue;
        }
        accel_x = accel[0];
        accel_y = accel[1];
        accel_z = accel[2];
        gyro_x = gyro[0];
        gyro_y = gyro[1];
        gyro_z = gyro[2];

        printk("Accel (m/s^2) -> X: %d.%06d, Y: %d.%06d, Z: %d.%06d AKC\n",
               accel_x.val1, accel_x.val2,
               accel_y.val1, accel_y.val2,
               accel_z.val1, accel_z.val2);

        printk("Gyro (rad/s) -> X: %d.%06d, Y: %d.%06d, Z: %d.%06d\n",
               gyro_x.val1, gyro_x.val2,
               gyro_y.val1, gyro_y.val2,
               gyro_z.val1, gyro_z.val2);

        k_sleep(K_MSEC(200)); /* Poll every 200ms */
    }
}
