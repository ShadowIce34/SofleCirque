/*
 * SPDX-License-Identifier: MIT
 *
 * Recuperacion automatica del Cirque.
 *
 * El driver del Cirque tiene dos puntos debiles:
 *   1. Se inicia una sola vez al arrancar; si falla, queda sin funcionar.
 *   2. Reacciona al flanco de subida de DR. Si una lectura I2C falla, DR se
 *      queda en alto, no hay mas flancos y deja de responder.
 *
 * Aqui se vigilan los dos casos. Todo corre en la misma cola de trabajo que usa
 * el driver, asi que nunca se accede al Cirque a la vez que el.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(cirque_recovery, CONFIG_INPUT_LOG_LEVEL);

#define CIRQUE_NODE DT_NODELABEL(glidepoint)

/* Protocolo del chip Pinnacle */
#define PINNACLE_READ 0xA0
#define PINNACLE_WRITE 0x80
#define PINNACLE_REG_FW_ID 0x00
#define PINNACLE_REG_STATUS1 0x02
#define PINNACLE_ASIC_ID 0x07

#define CHECK_INTERVAL K_MSEC(500)
#define RETRY_INTERVAL K_SECONDS(2)

static const struct device *const cirque = DEVICE_DT_GET(CIRQUE_NODE);
static const struct i2c_dt_spec cirque_i2c = I2C_DT_SPEC_GET(CIRQUE_NODE);
static const struct gpio_dt_spec cirque_dr = GPIO_DT_SPEC_GET(CIRQUE_NODE, dr_gpios);

extern const struct init_entry __init_POST_KERNEL_start[];
extern const struct init_entry __init_APPLICATION_start[];

static bool dr_was_high;

/* Vuelve a ejecutar la funcion de inicio del driver */
static void retry_init(void) {
    uint8_t id = 0;

    /* Solo si el Cirque contesta: el driver podria quedarse esperandolo */
    if (i2c_reg_read_byte_dt(&cirque_i2c, PINNACLE_READ | PINNACLE_REG_FW_ID, &id) < 0 ||
        id != PINNACLE_ASIC_ID) {
        return;
    }

    for (const struct init_entry *entry = __init_POST_KERNEL_start;
         entry < __init_APPLICATION_start; entry++) {
        if (entry->dev == cirque && entry->init_fn.dev != NULL) {
            int ret = entry->init_fn.dev(cirque);
            LOG_WRN("Cirque re-init: %d", ret);
            if (ret == 0) {
                cirque->state->init_res = 0;
            }
            return;
        }
    }
}

static void recovery_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);

    if (!device_is_ready(cirque)) {
        retry_init();
        dr_was_high = false;
        k_work_reschedule(dwork, device_is_ready(cirque) ? CHECK_INTERVAL : RETRY_INTERVAL);
        return;
    }

    /* DR en alto en dos revisiones seguidas: se perdio un aviso. Limpiar el
     * estado baja DR y permite que vuelva a haber flancos. */
    bool dr_high = gpio_pin_get_dt(&cirque_dr) == 1;
    if (dr_high && dr_was_high) {
        i2c_reg_write_byte_dt(&cirque_i2c, PINNACLE_WRITE | PINNACLE_REG_STATUS1, 0);
        dr_high = false;
    }
    dr_was_high = dr_high;

    k_work_reschedule(dwork, CHECK_INTERVAL);
}

static K_WORK_DELAYABLE_DEFINE(recovery_work, recovery_handler);

static int cirque_recovery_init(void) {
    k_work_schedule(&recovery_work, K_SECONDS(1));
    return 0;
}

SYS_INIT(cirque_recovery_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
