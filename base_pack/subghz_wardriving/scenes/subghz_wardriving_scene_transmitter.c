#include "../subghz_wardriving_i.h"
#include <dolphin/dolphin.h>

#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/blocks/generic.h>

#include "../helpers/subghz_wardriving_txrx_i.h"

static bool subghz_scene_transmitter_show(SubGhz* subghz) {
    SubGhzProtocolDecoderBase* decoder = subghz_wardriving_txrx_get_decoder(subghz->txrx);
    if(!decoder || (subghz_protocol_decoder_base_deserialize(
                        decoder, subghz_wardriving_txrx_get_fff_data(subghz->txrx)) !=
                    SubGhzProtocolStatusOk)) {
        return false;
    }

    const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);
    SubGhzPanelModel* model = subghz_panel_lock(subghz->panel);
    subghz_panel_set_signal(subghz, model);
    subghz_format_radio(&preset, model->info);
    model->can_send = subghz_wardriving_txrx_protocol_is_transmittable(subghz->txrx, false);
    model->external = subghz_wardriving_txrx_radio_device_get(subghz->txrx) !=
                      SubGhzRadioDeviceTypeInternal;
    model->sending = subghz->state_notifications == SubGhzNotificationStateTx;
    subghz_panel_unlock(subghz->panel);
    return true;
}

void subghz_scene_transmitter_on_enter(void* context) {
    SubGhz* subghz = context;

    subghz_custom_btns_reset();
    subghz->state_notifications = SubGhzNotificationStateIDLE;

    subghz_panel_open(subghz->panel, subghz_screen_emulate);
    subghz_panel_unlock(subghz->panel);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
    if(!subghz_scene_transmitter_show(subghz)) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot parse\nfile");
        scene_manager_search_and_switch_to_previous_scene(subghz->scene_manager, SubGhzSceneStart);
    }
}

// key concept: we start endless TX until user release OK button, and after this we send last
// protocols repeats - this guarantee that one press OK will
// be guarantee send the required minimum protocol data packets
// for all of this we use subghz_block_generic_global.endless_tx in protocols _yield function.
static void subghz_scene_transmitter_start(SubGhz* subghz) {
    subghz->state_notifications = SubGhzNotificationStateIDLE;
    subghz_block_generic_global.endless_tx = true;
    if(subghz_tx_start(subghz, subghz_wardriving_txrx_get_fff_data(subghz->txrx))) {
        subghz->state_notifications = SubGhzNotificationStateTx;
        subghz_scene_transmitter_show(subghz);
        dolphin_deed(DolphinDeedSubGhzSend);
    } else {
        subghz_block_generic_global.endless_tx = false;
    }
}

static void subghz_scene_transmitter_stop(SubGhz* subghz) {
    if(subghz->state_notifications != SubGhzNotificationStateTx) return;
    subghz->state_notifications = SubGhzNotificationStateIDLE;
    subghz_block_generic_global.endless_tx = false;
    subghz_wardriving_txrx_stop(subghz->txrx);
    if(subghz_custom_btn_get() != SUBGHZ_CUSTOM_BTN_OK) {
        subghz_custom_btn_set(SUBGHZ_CUSTOM_BTN_OK);
        int32_t tmp_counter = furi_hal_subghz_get_rolling_counter_mult();
        furi_hal_subghz_set_rolling_counter_mult(0);
        // Calling restore! And a 2nd time special for FAAC SLH!
        // TODO: Find better way to restore after custom button is used!!!
        for(size_t i = 0; i < 2; i++) {
            subghz_wardriving_txrx_tx_start(
                subghz->txrx, subghz_wardriving_txrx_get_fff_data(subghz->txrx));
            subghz_wardriving_txrx_stop(subghz->txrx);
        }
        furi_hal_subghz_set_rolling_counter_mult(tmp_counter);
    }
    if(subghz->counter_lost) {
        subghz->counter_lost = false;
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nnew counter");
    }
}

static bool subghz_scene_transmitter_key(SubGhz* subghz, uint32_t event) {
    // The arrows are the other buttons of the remote, for the protocols that know them
    static const struct {
        InputKey key;
        uint8_t button;
    } keys[] = {
        {InputKeyOk, SUBGHZ_CUSTOM_BTN_OK},
        {InputKeyUp, SUBGHZ_CUSTOM_BTN_UP},
        {InputKeyDown, SUBGHZ_CUSTOM_BTN_DOWN},
        {InputKeyLeft, SUBGHZ_CUSTOM_BTN_LEFT},
        {InputKeyRight, SUBGHZ_CUSTOM_BTN_RIGHT},
    };
    if(!subghz_wardriving_txrx_protocol_is_transmittable(subghz->txrx, false)) return false;

    for(size_t i = 0; i < COUNT_OF(keys); i++) {
        const bool ok = keys[i].key == InputKeyOk;
        if(!ok && !subghz_custom_btn_is_allowed()) break;
        if(event == SUBGHZ_PANEL_KEY(keys[i].key, InputTypePress)) {
            if(ok || subghz_custom_btn_get_original()) subghz_custom_btn_set(keys[i].button);
            subghz_scene_transmitter_start(subghz);
            return true;
        } else if(event == SUBGHZ_PANEL_KEY(keys[i].key, InputTypeRelease)) {
            // The rest of the packet and its repeats still go out, the tick notices the end
            subghz_block_generic_global.endless_tx = false;
            return true;
        }
    }
    return false;
}

bool subghz_scene_transmitter_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        return subghz_scene_transmitter_key(subghz, event.event);
    } else if(event.type == SceneManagerEventTypeTick) {
        if(subghz->state_notifications == SubGhzNotificationStateTx) {
            if(subghz_devices_is_async_complete_tx(subghz->txrx->radio_device)) {
                subghz_scene_transmitter_stop(subghz);
            } else {
                notification_message(subghz->notifications, &sequence_blink_magenta_10);
            }
            SubGhzPanelModel* model = subghz_panel_lock(subghz->panel);
            model->sending = subghz->state_notifications == SubGhzNotificationStateTx;
            subghz_panel_unlock(subghz->panel);
        }
        return true;
    }
    return false;
}

void subghz_scene_transmitter_on_exit(void* context) {
    SubGhz* subghz = context;
    // Back while OK is still held
    subghz_scene_transmitter_stop(subghz);

    subghz_wardriving_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
}
