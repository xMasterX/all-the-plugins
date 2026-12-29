#include "../subghz_wardriving_i.h"

// The scene state tells whether the signal is from a file, and not from the list
static void subghz_scene_geo_update(SubGhz* subghz, SubGhzPanelModel* model) {
    if(scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneGeo)) {
        model->heard.latitude = subghz_wardriving_txrx_get_latitude(subghz->txrx);
        model->heard.longitude = subghz_wardriving_txrx_get_longitude(subghz->txrx);
    } else {
        uint16_t idx;
        // It moves when the signal is heard again
        if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
            const DateTime at = subghz_wardriving_history_get_datetime(subghz->history, idx);
            model->heard = subghz_wardriving_history_get_point(subghz->history, idx);
            snprintf(
                model->info,
                sizeof(model->info),
                "heard %02u:%02u:%02u",
                at.hour,
                at.minute,
                at.second);
        }
    }
    subghz_panel_set_gps(subghz, model);
}

void subghz_scene_geo_on_enter(void* context) {
    SubGhz* subghz = context;
    // Always before the lock of a view, a new signal takes them in the same order
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_scene_geo_update(subghz, subghz_panel_open(subghz->panel, subghz_screen_geo));
    subghz_panel_unlock(subghz->panel);
    furi_mutex_release(subghz->history_mutex);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_geo_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeTick) {
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        subghz_scene_geo_update(subghz, subghz_panel_lock(subghz->panel));
        subghz_panel_unlock(subghz->panel);
        furi_mutex_release(subghz->history_mutex);

        if(!scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneGeo)) {
            subghz_rx_tick(subghz);
        }
    }
    return false;
}

void subghz_scene_geo_on_exit(void* context) {
    UNUSED(context);
}
