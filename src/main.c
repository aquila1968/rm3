#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

int main(void)
{
    while (1) {
        printk("hello world\n");
        k_sleep(K_SECONDS(5));
    }
}
