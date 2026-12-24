/*
 * SPDX-License-Identifier: MIT
 *
 * Giro lateral de la trackball -> una pulsacion (por ejemplo, cambiar pestana).
 *
 * Un gesto es todo el movimiento hasta que la bola para reset-ms. Cada gesto
 * dispara como mucho una vez, y solo si va claramente hacia un lado: asi los
 * desvios al hacer scroll vertical no cuentan.
 */

#define DT_DRV_COMPAT zmk_input_processor_swipe

#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>

#include <drivers/input_processor.h>
#include <zmk/behavior.h>
#include <zmk/behavior_queue.h>
#include <zmk/keymap.h>
#include <zmk/virtual_key_position.h>

/* Un salto asi en una sola lectura no es la bola: es una lectura corrupta */
#define MAX_STEP 60
/* El giro debe ser al menos el doble de lateral que de vertical */
#define SIDE_RATIO 2
#define TAP_MS 30

struct swipe_config {
    struct zmk_behavior_binding bindings[2]; /* izquierda, derecha */
    int32_t threshold;
    int32_t reset_ms;
};

struct swipe_data {
    int64_t last_move;
    int32_t x;
    int32_t y_abs;
    bool fired;
};

static void tap(const struct zmk_behavior_binding *binding, uint8_t listener) {
    struct zmk_behavior_binding_event event = {
        .position = ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(listener, 0),
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };

    zmk_behavior_queue_add(&event, *binding, true, TAP_MS);
    zmk_behavior_queue_add(&event, *binding, false, 0);
}

static int swipe_handle_event(const struct device *dev, struct input_event *event, uint32_t param1,
                              uint32_t param2, struct zmk_input_processor_state *state) {
    const struct swipe_config *cfg = dev->config;
    struct swipe_data *data = dev->data;

    if (event->type != INPUT_EV_REL ||
        (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    int32_t value = event->value;
    if (event->code == INPUT_REL_X) {
        /* El lateral nunca llega al scroll. El evento sigue, en cero, porque
         * puede ser el que cierra el reporte. */
        event->value = 0;
    }

    if (value == 0 || abs(value) > MAX_STEP) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    int64_t now = k_uptime_get();
    if (now - data->last_move > cfg->reset_ms) {
        data->x = 0;
        data->y_abs = 0;
        data->fired = false;
    }
    data->last_move = now;

    if (event->code == INPUT_REL_X) {
        data->x += value;
    } else {
        data->y_abs += abs(value);
    }

    if (!data->fired && abs(data->x) >= cfg->threshold &&
        abs(data->x) >= SIDE_RATIO * data->y_abs) {
        data->fired = true;
        tap(&cfg->bindings[data->x > 0 ? 1 : 0], state ? state->input_device_index : 0);
    }

    return ZMK_INPUT_PROC_CONTINUE;
}

static struct zmk_input_processor_driver_api swipe_driver_api = {
    .handle_event = swipe_handle_event,
};

#define SWIPE_INST(n)                                                                              \
    BUILD_ASSERT(DT_INST_PROP_LEN(n, bindings) == 2, "swipe: hacen falta 2 bindings");             \
    static const struct swipe_config swipe_config_##n = {                                          \
        .bindings = {ZMK_KEYMAP_EXTRACT_BINDING(0, DT_DRV_INST(n)),                                \
                     ZMK_KEYMAP_EXTRACT_BINDING(1, DT_DRV_INST(n))},                               \
        .threshold = DT_INST_PROP(n, threshold),                                                   \
        .reset_ms = DT_INST_PROP(n, reset_ms),                                                     \
    };                                                                                             \
    static struct swipe_data swipe_data_##n;                                                       \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, &swipe_data_##n, &swipe_config_##n, POST_KERNEL,          \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &swipe_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SWIPE_INST)
