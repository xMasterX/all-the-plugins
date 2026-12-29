#include "../subghz_wardriving_i.h"

#include "subghz_wardriving_scene.h"
#include <lib/subghz/blocks/custom_btn.h>

void subghz_scene_receiver_info_callback(GuiButtonType result, InputType type, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;

    if((result == GuiButtonTypeCenter) && (type == InputTypePress)) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneReceiverInfoTxStart);
    } else if((result == GuiButtonTypeCenter) && (type == InputTypeRelease)) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneReceiverInfoTxStop);
    } else if((result == GuiButtonTypeRight) && (type == InputTypeShort)) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneReceiverInfoSave);
    } else if((result == GuiButtonTypeLeft) && (type == InputTypeShort) && subghz->gps) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneReceiverInfoSats);
    }
}

void subghz_scene_receiver_info_draw_widget(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    uint16_t idx;
    if(subghz_signal_load(subghz, &idx)) {
        FuriString* frequency_str = furi_string_alloc();
        FuriString* modulation_str = furi_string_alloc();
        FuriString* text = furi_string_alloc();

        // Its own ones, Read goes on with those it is set to
        const SubGhzRadioPreset* preset =
            subghz_wardriving_history_get_radio_preset(subghz->history, idx);
        furi_string_printf(
            frequency_str,
            "%03lu.%02lu",
            preset->frequency / 1000000 % 1000,
            preset->frequency / 10000 % 100);
        furi_string_printf(modulation_str, "%.2s", furi_string_get_cstr(preset->name));
        widget_add_string_element(
            subghz->widget,
            78,
            0,
            AlignLeft,
            AlignTop,
            FontSecondary,
            furi_string_get_cstr(frequency_str));

        widget_add_string_element(
            subghz->widget,
            113,
            0,
            AlignLeft,
            AlignTop,
            FontSecondary,
            furi_string_get_cstr(modulation_str));
        subghz_protocol_decoder_base_get_string(
            subghz_wardriving_txrx_get_decoder(subghz->txrx), text);
        widget_add_string_multiline_element(
            subghz->widget, 0, 0, AlignLeft, AlignTop, FontSecondary, furi_string_get_cstr(text));

        if(subghz->gps) {
            widget_add_button_element(
                subghz->widget,
                GuiButtonTypeLeft,
                "Geo",
                subghz_scene_receiver_info_callback,
                subghz);
        }

        furi_string_free(frequency_str);
        furi_string_free(modulation_str);
        furi_string_free(text);

        if(subghz_wardriving_txrx_protocol_is_serializable(subghz->txrx)) {
            widget_add_button_element(
                subghz->widget,
                GuiButtonTypeRight,
                "Save",
                subghz_scene_receiver_info_callback,
                subghz);
        }
        // Removed static check
        if(subghz_wardriving_txrx_protocol_is_transmittable(subghz->txrx, false)) {
            widget_add_button_element(
                subghz->widget,
                GuiButtonTypeCenter,
                "Send",
                subghz_scene_receiver_info_callback,
                subghz);
        }
    } else {
        widget_add_icon_element(subghz->widget, 83, 22, &I_WarningDolphinFlip_45x42);
        widget_add_string_element(
            subghz->widget, 13, 8, AlignLeft, AlignBottom, FontSecondary, "Error history parse.");
    }
    furi_mutex_release(subghz->history_mutex);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdWidget);
}

void subghz_scene_receiver_info_on_enter(void* context) {
    SubGhz* subghz = context;

    subghz_custom_btns_reset();

    subghz_scene_receiver_info_draw_widget(subghz);
}

bool subghz_scene_receiver_info_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventSceneReceiverInfoTxStart) {
            subghz_signal_send(subghz);
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoTxStop) {
            subghz_signal_release(subghz);
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoSave) {
            //CC1101 Stop RX -> Save
            subghz_signal_stop(subghz);
            subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
            subghz_wardriving_txrx_stop(subghz->txrx);
            subghz->state_notifications = SubGhzNotificationStateIDLE;

            uint16_t idx;
            if(subghz_signal_load(subghz, &idx) &&
               subghz_wardriving_txrx_protocol_is_serializable(subghz->txrx)) {
                subghz_file_name_clear(subghz);

                subghz->save_datetime =
                    subghz_wardriving_history_get_datetime(subghz->history, idx);
                subghz->save_datetime_set = true;
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSaveName);
            }
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoSats) {
            if(subghz->gps) {
                scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneShowGps, false);
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneShowGps);
                return true;
            } else {
                return false;
            }
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        const bool sent = subghz->state_notifications == SubGhzNotificationStateTx;
        if(subghz_signal_sending(subghz)) return false;
        if(sent) {
            // The counter may have moved
            widget_reset(subghz->widget);
            subghz_scene_receiver_info_draw_widget(subghz);
        }

        subghz_wardriving_txrx_hopper_update(
            subghz->txrx, subghz->last_settings->hopping_threshold);
        switch(subghz->state_notifications) {
        case SubGhzNotificationStateRx:
            subghz_rx_blink(subghz);
            break;
        case SubGhzNotificationStateRxDone:
            notification_message(subghz->notifications, &sequence_blink_green_100);
            subghz->state_notifications = SubGhzNotificationStateRx;
            break;
        default:
            break;
        }
    }
    return false;
}

void subghz_scene_receiver_info_on_exit(void* context) {
    SubGhz* subghz = context;

    subghz_signal_stop(subghz);
    widget_reset(subghz->widget);
    subghz_wardriving_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
}
