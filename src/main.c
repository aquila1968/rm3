#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define GREEN_LED_NODE DT_ALIAS(pwm_led2)

static const struct pwm_dt_spec green_led = PWM_DT_SPEC_GET(GREEN_LED_NODE);

int main(void)
{
    bool led_on = true;

    if (!pwm_is_ready_dt(&green_led)) {
        printk("Green LED PWM device is not ready\n");
        return 0;
    }

    while (1) {
        int err = pwm_set_pulse_dt(&green_led, led_on ? green_led.period : 0);

        if (err < 0) {
            printk("Failed to set green LED PWM: %d\n", err);
            return 0;
        }

        printk("hello world\n");
        led_on = !led_on;
        k_sleep(K_SECONDS(5));
    }
}
