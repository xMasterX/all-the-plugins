#include "../subghz_wardriving_i.h"
#include <dolphin/dolphin.h>

// Asked when Read is left, and when the repeater is turned on, which keeps no signals. The state
// of the RX key tells which of the two it is

#define EVENT_SAVE_NEXT (SUBGHZ_PANEL_HELD + 1)

static bool subghz_scene_need_saving_is_exit(SubGhz* subghz) {
    return subghz_rx_key_state_get(subghz) == SubGhzRxKeyStateExit;
}

static void subghz_scene_need_saving_stay(SubGhz* subghz) {
    subghz_rx_key_state_set(subghz, SubGhzRxKeyStateBack);
    scene_manager_previous_scene(subghz->scene_manager);
}

static void subghz_scene_need_saving_go_on(SubGhz* subghz) {
    const bool leave = subghz_scene_need_saving_is_exit(subghz);
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_wardriving_history_reset(subghz->history);
    furi_mutex_release(subghz->history_mutex);

    subghz_rx_key_state_set(subghz, SubGhzRxKeyStateIDLE);
    if(leave) {
        subghz_wardriving_txrx_set_default_preset(subghz->txrx, subghz->last_settings->frequency);
        scene_manager_search_and_switch_to_previous_scene(subghz->scene_manager, SubGhzSceneStart);
    } else {
        scene_manager_previous_scene(subghz->scene_manager);
    }
}

// Called with history_mutex held
static void subghz_scene_need_saving_count(SubGhz* subghz, SubGhzPanelModel* model, bool saving) {
    model->count = subghz_wardriving_history_get_item(subghz->history);
    model->unsaved = subghz_wardriving_history_get_unsaved(subghz->history);
    model->saving = saving;
}

void subghz_scene_need_saving_on_enter(void* context) {
    SubGhz* subghz = context;
    const bool leave = subghz_scene_need_saving_is_exit(subghz);

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_lose);
    model->asks_to_hold = true;
    strlcpy(model->title, leave ? "Leave Read?" : "Clear list?", sizeof(model->title));
    strlcpy(
        model->text, leave ? "Hold Right to leave" : "Hold Right to clear", sizeof(model->text));
    strlcpy(model->info, leave ? "Exit" : "Clear", sizeof(model->info));
    subghz_scene_need_saving_count(subghz, model, false);
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);

    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving, false);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

// One signal per event, so that the screen counts down and Back still works
static void subghz_scene_need_saving_save_next(SubGhz* subghz) {
    bool found = false;
    bool saved = true;
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    const uint16_t count = subghz_wardriving_history_get_item(subghz->history);
    for(uint16_t i = 0; (i < count) && !found; i++) {
        found = subghz_wardriving_history_get_save_state(subghz->history, i) !=
                SubGhzSaveStateSaved;
        if(found) saved = subghz_save_history_item(subghz, i, SUBGHZ_WARDR_APP_FOLDER);
    }
    const bool saving = found && saved;
    subghz_scene_need_saving_count(subghz, subghz_panel_lock(subghz->panel), saving);
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);

    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving, saving);
    if(saving) {
        view_dispatcher_send_custom_event(subghz->view_dispatcher, EVENT_SAVE_NEXT);
    } else if(!saved) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nall signals");
    } else {
        dolphin_deed(DolphinDeedSubGhzSave);
        subghz_scene_need_saving_go_on(subghz);
    }
}

bool subghz_scene_need_saving_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeBack) {
        subghz_scene_need_saving_stay(subghz);
        return true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == EVENT_SAVE_NEXT) {
            subghz_scene_need_saving_save_next(subghz);
            return true;
        }
        // Only Back while they are being saved, the screen shows no keys then
        if(scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneNeedSaving)) {
            return true;
        }
        if(event.event == SUBGHZ_PANEL_HELD) {
            subghz_scene_need_saving_go_on(subghz);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort)) {
            subghz_scene_need_saving_stay(subghz);
            return true;
        } else if(event.event == SUBGHZ_PANEL_KEY(InputKeyOk, InputTypeShort)) {
            subghz_scene_need_saving_save_next(subghz);
            return true;
        }
    }
    return false;
}

void subghz_scene_need_saving_on_exit(void* context) {
    UNUSED(context);
}
