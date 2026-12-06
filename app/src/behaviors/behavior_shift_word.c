/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 *
 * shift_word is similar in spirit to caps_word, but its output rules are
 * intentionally narrower:
 * - plain alphabetic keys continue and get an implicit left shift
 * - plain numeric keys continue but are not shifted
 * - standalone modifiers continue
 * - non-alpha continuations must be listed explicitly and are not shifted
 * - explicitly modified alpha/numeric keys are never shifted
 * - with strict-modifiers, explicitly modified alpha/numeric keys only
 *   continue when present in continue-list
 */

#define DT_DRV_COMPAT zmk_behavior_shift_word

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zephyr/logging/log.h>
#include <zmk/behavior.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keys.h>

// backport zmk_key_param from #1742. Remove this once merged.
#ifndef ZMK_KEY_PARAM_DECODE
struct zmk_key_param {
    zmk_mod_flags_t modifiers;
    uint8_t page;
    uint16_t id;
};

#define ZMK_KEY_PARAM_DECODE(param)                                                                \
    (struct zmk_key_param) {                                                                       \
        .modifiers = SELECT_MODS(param), .page = ZMK_HID_USAGE_PAGE(param),                        \
        .id = ZMK_HID_USAGE_ID(param),                                                             \
    }
#endif // ZMK_KEY_PARAM_DECODE

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

struct key_list {
    size_t size;
    struct zmk_key_param keys[];
};

struct behavior_shift_word_config {
    const struct key_list *continue_keys;
    bool strict_modifiers;
};

struct behavior_shift_word_data {
    bool active;
};

static void activate_shift_word(const struct device *dev) {
    struct behavior_shift_word_data *data = dev->data;
    data->active = true;
}

static void deactivate_shift_word(const struct device *dev) {
    struct behavior_shift_word_data *data = dev->data;
    data->active = false;
}

static int on_shift_word_binding_pressed(struct zmk_behavior_binding *binding,
                                         struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    struct behavior_shift_word_data *data = dev->data;

    if (data->active) {
        deactivate_shift_word(dev);
    } else {
        activate_shift_word(dev);
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_shift_word_binding_released(struct zmk_behavior_binding *binding,
                                          struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_shift_word_driver_api = {
    .binding_pressed = on_shift_word_binding_pressed,
    .binding_released = on_shift_word_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

static int shift_word_keycode_state_changed_listener(const zmk_event_t *eh);

ZMK_LISTENER(behavior_shift_word, shift_word_keycode_state_changed_listener);
ZMK_SUBSCRIPTION(behavior_shift_word, zmk_keycode_state_changed);

#define GET_DEV(inst) DEVICE_DT_INST_GET(inst),
static const struct device *devs[] = {DT_INST_FOREACH_STATUS_OKAY(GET_DEV)};

static bool mod_pair_satisfied(zmk_mod_flags_t required, zmk_mod_flags_t actual,
                               zmk_mod_flags_t pair_mask) {
    if ((required & pair_mask) == 0) {
        return true;
    }
    return (actual & pair_mask) != 0;
}

static bool key_list_modifiers_match(zmk_mod_flags_t required, zmk_mod_flags_t actual,
                                     bool strict_modifiers) {
    /* Treat left/right variants of the same modifier symmetrically so keys
     * such as UNDERSCORE (encoded as LS(MINUS)) match right-Shift + MINUS. */
    if (!mod_pair_satisfied(required, actual, MOD_LSFT | MOD_RSFT) ||
        !mod_pair_satisfied(required, actual, MOD_LCTL | MOD_RCTL) ||
        !mod_pair_satisfied(required, actual, MOD_LALT | MOD_RALT) ||
        !mod_pair_satisfied(required, actual, MOD_LGUI | MOD_RGUI)) {
        return false;
    }
    if (strict_modifiers) {
        /* Reject unrequested non-Shift modifiers (e.g. Ctrl+- / Cmd+-) even
         * when the continue-list entry itself specifies no modifiers. */
        if ((required & (MOD_LCTL | MOD_RCTL)) == 0 && (actual & (MOD_LCTL | MOD_RCTL)) != 0) {
            return false;
        }
        if ((required & (MOD_LALT | MOD_RALT)) == 0 && (actual & (MOD_LALT | MOD_RALT)) != 0) {
            return false;
        }
        if ((required & (MOD_LGUI | MOD_RGUI)) == 0 && (actual & (MOD_LGUI | MOD_RGUI)) != 0) {
            return false;
        }
    }
    return true;
}

static bool key_list_contains(const struct key_list *list, uint16_t usage_page, zmk_key_t usage_id,
                              zmk_mod_flags_t modifiers, bool strict_modifiers) {
    for (int i = 0; i < list->size; i++) {
        const struct zmk_key_param *key = &list->keys[i];

        if (key->page == usage_page && key->id == usage_id &&
            key_list_modifiers_match(key->modifiers, modifiers, strict_modifiers)) {
            return true;
        }
    }

    return false;
}

static bool shift_word_is_alpha(uint16_t usage_page, zmk_key_t usage_id) {
    if (usage_page != HID_USAGE_KEY) {
        return false;
    }

    return usage_id >= HID_USAGE_KEY_KEYBOARD_A && usage_id <= HID_USAGE_KEY_KEYBOARD_Z;
}

static bool shift_word_is_numeric(uint16_t usage_page, zmk_key_t usage_id) {
    if (usage_page != HID_USAGE_KEY) {
        return false;
    }

    return ((usage_id >= HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION &&
             usage_id <= HID_USAGE_KEY_KEYBOARD_0_AND_RIGHT_PARENTHESIS) ||
            (usage_id >= HID_USAGE_KEY_KEYPAD_1_AND_END &&
             usage_id <= HID_USAGE_KEY_KEYPAD_0_AND_INSERT)) ||
           usage_id == HID_USAGE_KEY_KEYPAD_00 || usage_id == HID_USAGE_KEY_KEYPAD_000;
}

static bool shift_word_should_continue(const struct behavior_shift_word_config *config,
                                       struct zmk_keycode_state_changed *ev) {
    zmk_mod_flags_t explicit_mods = zmk_hid_get_explicit_mods();
    zmk_mod_flags_t modifiers = ev->implicit_modifiers | explicit_mods;
    bool bypass_builtin_continuation = config->strict_modifiers && explicit_mods;

    if (is_mod(ev->usage_page, ev->keycode)) {
        return true;
    }

    if (!bypass_builtin_continuation &&
        (shift_word_is_alpha(ev->usage_page, ev->keycode) ||
         shift_word_is_numeric(ev->usage_page, ev->keycode))) {
        return true;
    }

    return key_list_contains(config->continue_keys, ev->usage_page, ev->keycode, modifiers,
                             config->strict_modifiers);
}

static bool shift_word_should_apply_shift(struct zmk_keycode_state_changed *ev) {
    if (!shift_word_is_alpha(ev->usage_page, ev->keycode)) {
        return false;
    }

    return (ev->implicit_modifiers | zmk_hid_get_explicit_mods()) == 0;
}

static int shift_word_keycode_state_changed_listener(const zmk_event_t *eh) {
    struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    if (ev == NULL || !ev->state) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    for (int i = 0; i < ARRAY_SIZE(devs); i++) {
        const struct device *dev = devs[i];
        struct behavior_shift_word_data *data = dev->data;
        const struct behavior_shift_word_config *config = dev->config;

        if (!data->active) {
            continue;
        }

        bool should_continue = shift_word_should_continue(config, ev);

        if (shift_word_should_apply_shift(ev)) {
            LOG_DBG("Enhancing usage 0x%02X with modifiers: 0x%02X", ev->keycode, MOD_LSFT);
            ev->implicit_modifiers |= MOD_LSFT;
        }

        if (!should_continue) {
            LOG_DBG("Deactivating shift_word for 0x%02X - 0x%02X", ev->usage_page, ev->keycode);
            deactivate_shift_word(dev);
        }
    }

    return ZMK_EV_EVENT_BUBBLE;
}

#define KEY_LIST_ITEM(i, n, prop) ZMK_KEY_PARAM_DECODE(DT_INST_PROP_BY_IDX(n, prop, i))

#define PROP_KEY_LIST(n, prop)                                                                     \
    COND_CODE_1(DT_NODE_HAS_PROP(DT_DRV_INST(n), prop),                                            \
                ({                                                                                 \
                    .size = DT_INST_PROP_LEN(n, prop),                                             \
                    .keys = {LISTIFY(DT_INST_PROP_LEN(n, prop), KEY_LIST_ITEM, (, ), n, prop)},    \
                }),                                                                                \
                ({.size = 0}))

#define SW_INST(n)                                                                                 \
    static struct behavior_shift_word_data behavior_shift_word_data_##n = {.active = false};       \
    static const struct key_list shift_word_continue_list_##n = PROP_KEY_LIST(n, continue_list);   \
    static const struct behavior_shift_word_config behavior_shift_word_config_##n = {              \
        .continue_keys = &shift_word_continue_list_##n,                                            \
        .strict_modifiers = DT_INST_PROP(n, strict_modifiers),                                     \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, &behavior_shift_word_data_##n,                          \
                            &behavior_shift_word_config_##n, POST_KERNEL,                          \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_shift_word_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SW_INST)

#endif
