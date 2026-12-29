#include "../subghz_wardriving_i.h"
#include "../helpers/subghz_wardriving_custom_event.h"

static void subghz_scene_show_gps_draw(SubGhz* subghz) {
    SubGhzGeoPoint heard = SUBGHZ_GEO_NONE;
    // Get from saved file or from history
    if(scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneShowGps)) {
        heard.latitude = subghz_wardriving_txrx_get_latitude(subghz->txrx);
        heard.longitude = subghz_wardriving_txrx_get_longitude(subghz->txrx);
    } else {
        uint16_t idx;
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
            heard = subghz_wardriving_history_get_point(subghz->history, idx);
        }
        furi_mutex_release(subghz->history_mutex);
    }

    FuriString* text = furi_string_alloc();
    if(subghz_geo_is_known(heard)) {
        furi_string_printf(
            text, "Captured at: %f,\n%f\n\n", (double)heard.latitude, (double)heard.longitude);
    } else {
        furi_string_set(text, "Captured without a position\n\n");
    }

    const SubGhzGpsReport gps = subghz_gps_get_report(subghz);
    if(gps.state == SubGhzGpsStateReady) {
        furi_string_cat_printf(
            text,
            "Realtime: %f,\n%f\nSats: %d\n",
            (double)gps.here.latitude,
            (double)gps.here.longitude,
            MAX(gps.satellites, 0));
        if(subghz_geo_is_known(heard)) {
            char distance[8];
            const SubGhzGeoWay way = subghz_geo_way(gps.here, heard);
            const char* unit = subghz_geo_format_distance(distance, sizeof(distance), way.meters);
            furi_string_cat_printf(
                text,
                "Distance: %s%s %s",
                distance,
                unit,
                subghz_geo_direction_name(way.direction));
        }
    } else {
        furi_string_cat(text, "No GPS position now");
    }

    widget_reset(subghz->widget);
    widget_add_text_scroll_element(subghz->widget, 0, 0, 128, 64, furi_string_get_cstr(text));
    furi_string_free(text);
}

void subghz_scene_show_gps_on_enter(void* context) {
    SubGhz* subghz = context;
    subghz_scene_show_gps_draw(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdWidget);
}

bool subghz_scene_show_gps_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeTick) {
        if(furi_get_tick() % furi_ms_to_ticks(1000) < furi_ms_to_ticks(100)) {
            subghz_scene_show_gps_draw(subghz);
        }
        // No rx blink if opened from saved file
        if(!scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneShowGps) &&
           (subghz->state_notifications == SubGhzNotificationStateRx)) {
            subghz_rx_blink(subghz);
        }
    }
    return false;
}

void subghz_scene_show_gps_on_exit(void* context) {
    SubGhz* subghz = context;
    widget_reset(subghz->widget);
}
