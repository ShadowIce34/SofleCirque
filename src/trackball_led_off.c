/*
 * SPDX-License-Identifier: MIT
 *
 * El driver de la trackball PIM447 enciende su LED verde al arrancar y lo deja
 * asi. Lo dejamos 2 s como senal de que la trackball responde y luego lo
 * apagamos para ahorrar bateria.
 */

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <drivers/input/pim447.h>

#define LED_ON_TIME K_SECONDS(2)
#define RETRY_DELAY K_SECONDS(1)
#define MAX_RETRIES 10

static const struct device *const trackball = DEVICE_DT_GET(DT_NODELABEL(trackball));
static int retries;

static void led_off_handler(struct k_work *work) {
    /* Si la escritura I2C falla, reintentar para no dejar el LED encendido */
    if (pim447_set_led(trackball, 0, 0, 0, 0) < 0 && retries++ < MAX_RETRIES) {
        k_work_reschedule(k_work_delayable_from_work(work), RETRY_DELAY);
    }
}

static K_WORK_DELAYABLE_DEFINE(led_off_work, led_off_handler);

static int trackball_led_off_init(void) {
    if (device_is_ready(trackball)) {
        k_work_schedule(&led_off_work, LED_ON_TIME);
    }
    return 0;
}

SYS_INIT(trackball_led_off_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
