/*
 * SPDX-License-Identifier: MIT
 *
 * Recuperacion automatica del Cirque.
 *
 * El driver del Cirque tiene tres puntos debiles:
 *   1. Se inicia una sola vez al arrancar; si falla, queda sin funcionar.
 *   2. Reacciona al flanco de subida de DR. Si una lectura I2C falla, DR se
 *      queda en alto, no hay mas flancos y deja de responder.
 *   3. Si el chip se reinicia solo (por ejemplo, por una baja de voltaje), pierde
 *      su configuracion y deja de mandar datos hasta que alguien lo reinicie.
 *
 * Aqui se vigilan los tres casos. Todo corre en la misma cola de trabajo que usa
 * el driver, asi que nunca se accede al Cirque a la vez que el.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "input_pinnacle.h" // del modulo cirque-input-module

LOG_MODULE_REGISTER(cirque_recovery, CONFIG_INPUT_LOG_LEVEL);

#define CIRQUE_NODE DT_NODELABEL(glidepoint)

#define PINNACLE_ASIC_ID 0x07

#define CHECK_INTERVAL K_MSEC(500)
#define RETRY_INTERVAL K_SECONDS(2)
/* Revisar la configuracion del chip cada 4 vueltas (2 s) */
#define FEED_CHECK_EVERY 4

static const struct device *const cirque = DEVICE_DT_GET(CIRQUE_NODE);
static const struct i2c_dt_spec cirque_i2c = I2C_DT_SPEC_GET(CIRQUE_NODE);
static const struct gpio_dt_spec cirque_dr = GPIO_DT_SPEC_GET(CIRQUE_NODE, dr_gpios);

extern const struct init_entry __init_POST_KERNEL_start[];
extern const struct init_entry __init_APPLICATION_start[];

static bool dr_was_high;
static bool needs_init;
static uint8_t feed_ticks;
static uint8_t feed_off_count;

/* Vuelve a ejecutar la funcion de inicio del driver */
static bool retry_init(void) {
    uint8_t id = 0;

    /* Solo si el Cirque contesta: el driver podria quedarse esperandolo */
    if (i2c_reg_read_byte_dt(&cirque_i2c, PINNACLE_READ | PINNACLE_FW_ID, &id) < 0 ||
        id != PINNACLE_ASIC_ID) {
        return false;
    }

    /* El driver reinicia su k_work: que no este en cola ni pueda entrar mientras
     * tanto, o se corromperia la cola de trabajo de todo el teclado. */
    struct pinnacle_data *data = cirque->data;
    gpio_remove_callback(cirque_dr.port, &data->gpio_cb);
    k_work_cancel(&data->work);

    for (const struct init_entry *entry = __init_POST_KERNEL_start;
         entry < __init_APPLICATION_start; entry++) {
        if (entry->dev == cirque && entry->init_fn.dev != NULL) {
            int ret = entry->init_fn.dev(cirque);
            LOG_WRN("Cirque re-init: %d", ret);
            if (ret == 0) {
                cirque->state->init_res = 0;
            }
            return ret == 0;
        }
    }
    return false;
}

/* true si el chip contesta bien pero tiene apagado el envio de datos, dos veces
 * seguidas. Un error de lectura no cuenta: no dice nada sobre el chip. */
static bool feed_was_lost(void) {
    uint8_t feed = 0;

    if (i2c_reg_read_byte_dt(&cirque_i2c, PINNACLE_READ | PINNACLE_FEED_CFG1, &feed) < 0 ||
        feed == 0xFF) {
        return false;
    }

    feed_off_count = (feed & PINNACLE_FEED_CFG1_EN_FEED) ? 0 : feed_off_count + 1;
    return feed_off_count >= 2;
}

static void recovery_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);

    if (!device_is_ready(cirque) || needs_init) {
        needs_init = !retry_init();
        dr_was_high = false;
        feed_off_count = 0;
        k_work_reschedule(dwork, needs_init ? RETRY_INTERVAL : CHECK_INTERVAL);
        return;
    }

    if (++feed_ticks >= FEED_CHECK_EVERY) {
        feed_ticks = 0;
        if (feed_was_lost()) {
            LOG_WRN("Cirque perdio su configuracion");
            needs_init = true;
            k_work_reschedule(dwork, K_NO_WAIT);
            return;
        }
    }

    /* DR en alto en dos revisiones seguidas: se perdio un aviso. Limpiar el
     * estado baja DR y permite que vuelva a haber flancos. */
    bool dr_high = gpio_pin_get_dt(&cirque_dr) == 1;
    if (dr_high && dr_was_high) {
        i2c_reg_write_byte_dt(&cirque_i2c, PINNACLE_WRITE | PINNACLE_STATUS1, 0);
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
