#include "../subghz_wardriving_i.h"

// Where the signal is in the list, which changes while it is open. Called with history_mutex held
static void
    subghz_scene_receiver_info_show_place(SubGhz* subghz, SubGhzPanelModel* model, uint16_t idx) {
    model->count = subghz_wardriving_history_get_item(subghz->history);
    model->list.selected = model->list.offset = idx;
}

static void subghz_scene_receiver_info_show(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_signal);
    uint16_t idx;
    if(subghz_signal_load(subghz, &idx)) {
        subghz_panel_set_signal(subghz, model);
        // Its own ones, Read goes on with those it is set to
        subghz_format_radio(
            subghz_wardriving_history_get_radio_preset(subghz->history, idx), model->info);
        model->can_save = subghz_wardriving_txrx_protocol_is_serializable(subghz->txrx);
        model->can_send = subghz_wardriving_txrx_protocol_is_transmittable(subghz->txrx, false);
        subghz_scene_receiver_info_show_place(subghz, model, idx);
    } else {
        strlcpy(model->title, "Can't show it", sizeof(model->title));
    }
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_scene_receiver_info_tick(SubGhz* subghz, bool sending) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzPanelModel* model = subghz_panel_lock(subghz->panel);
    model->sending = sending;
    uint16_t idx;
    if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
        subghz_scene_receiver_info_show_place(subghz, model, idx);
    }
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_scene_receiver_info_page(SubGhz* subghz, int32_t delta) {
    if(subghz->state_notifications == SubGhzNotificationStateTx) return;
    bool moved = false;
    uint16_t idx;
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
        const int32_t next = idx + delta;
        if((next >= 0) && (next < subghz_wardriving_history_get_item(subghz->history))) {
            subghz->open_id = subghz_wardriving_history_get_id(subghz->history, next);
            moved = true;
        }
    }
    furi_mutex_release(subghz->history_mutex);
    if(moved) subghz_scene_receiver_info_show(subghz);
}

static void subghz_scene_receiver_info_save(SubGhz* subghz) {
    //CC1101 Stop RX -> Save
    subghz_signal_stop(subghz);
    subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz->state_notifications = SubGhzNotificationStateIDLE;

    uint16_t idx;
    if(subghz_signal_load(subghz, &idx) &&
       subghz_wardriving_txrx_protocol_is_serializable(subghz->txrx)) {
        subghz_file_name_clear(subghz);

        subghz->save_datetime = subghz_wardriving_history_get_datetime(subghz->history, idx);
        subghz->save_datetime_set = true;
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSaveName);
    }
}

void subghz_scene_receiver_info_on_enter(void* context) {
    SubGhz* subghz = context;
    subghz_scene_receiver_info_show(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_receiver_info_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case SUBGHZ_PANEL_KEY(InputKeyOk, InputTypePress): {
            SubGhzPanelModel* model = subghz_panel_lock(subghz->panel);
            const bool can_send = model->can_send;
            subghz_panel_unlock(subghz->panel);
            if(can_send && subghz_signal_send(subghz)) {
                subghz_scene_receiver_info_tick(subghz, true);
            }
            return true;
        }
        case SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeRelease):
            subghz_signal_release(subghz);
            return true;
        case SUBGHZ_PANEL_KEY(InputKeyUp, InputTypeShort):
        case SUBGHZ_PANEL_KEY(InputKeyUp, InputTypeRepeat):
            subghz_scene_receiver_info_page(subghz, -1);
            return true;
        case SUBGHZ_PANEL_KEY(InputKeyDown, InputTypeShort):
        case SUBGHZ_PANEL_KEY(InputKeyDown, InputTypeRepeat):
            subghz_scene_receiver_info_page(subghz, 1);
            return true;
        case SUBGHZ_PANEL_KEY(InputKeyRight, InputTypeShort):
            subghz_scene_receiver_info_save(subghz);
            return true;
        case SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort):
            scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneGeo, false);
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGeo);
            return true;
        default:
            break;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        const bool sent = subghz->state_notifications == SubGhzNotificationStateTx;
        const bool sending = subghz_signal_sending(subghz);
        if(sent && !sending) {
            // The counter may have moved
            subghz_scene_receiver_info_show(subghz);
        } else {
            subghz_scene_receiver_info_tick(subghz, sending);
        }
        if(!sending) subghz_rx_tick(subghz);
    }
    return false;
}

void subghz_scene_receiver_info_on_exit(void* context) {
    SubGhz* subghz = context;

    subghz_signal_stop(subghz);
    subghz_wardriving_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
}
