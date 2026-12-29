#include "../subghz_wardriving_i.h"
#include <lib/toolbox/value_index.h>

#define NOT_USED "Not used in\nthis source"

enum {
    SubGhzGpsSettingSource,
    SubGhzGpsSettingBaudrate,
    SubGhzGpsSettingPins,
};

// index == SubGhzGpsProtocol
static const char* const source_text[] = {"OFF", "Phone", "NMEA", "Ubox"};

// index == SubGhzGpsPins
static const char* const pins_text[SubGhzGpsPinsCount] = {"13,14", "15,16"};

static void subghz_scene_gps_settings_lock_rows(SubGhz* subghz) {
    const bool wired = subghz->last_settings->gps_protocol >= SubGhzGpsProtocolNmea;
    variable_item_set_locked(
        variable_item_list_get(subghz->variable_item_list, SubGhzGpsSettingBaudrate),
        !wired,
        NOT_USED);
    variable_item_set_locked(
        variable_item_list_get(subghz->variable_item_list, SubGhzGpsSettingPins),
        !wired,
        NOT_USED);
}

static void subghz_scene_gps_settings_show_baudrate(VariableItem* item, uint8_t index) {
    char text[8];
    snprintf(text, sizeof(text), "%lu", subghz_gps_baudrates[index]);
    variable_item_set_current_value_text(item, text);
}

static void subghz_scene_gps_settings_set_source(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, source_text[index]);
    subghz->last_settings->gps_protocol = index;
    subghz_scene_gps_settings_lock_rows(subghz);
}

static void subghz_scene_gps_settings_set_baudrate(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    subghz_scene_gps_settings_show_baudrate(item, index);
    subghz->last_settings->gps_baudrate = subghz_gps_baudrates[index];
}

static void subghz_scene_gps_settings_set_pins(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, pins_text[index]);
    subghz->last_settings->gps_pins = index;
}

void subghz_scene_gps_settings_on_enter(void* context) {
    SubGhz* subghz = context;
    VariableItemList* list = subghz->variable_item_list;

    uint8_t index = subghz->last_settings->gps_protocol;
    if(index >= COUNT_OF(source_text)) index = SubGhzGpsProtocolOff;
    VariableItem* item = variable_item_list_add(
        list, "Source", COUNT_OF(source_text), subghz_scene_gps_settings_set_source, subghz);
    variable_item_set_current_value_index(item, index);
    variable_item_set_current_value_text(item, source_text[index]);

    index = value_index_uint32(
        subghz->last_settings->gps_baudrate, subghz_gps_baudrates, SUBGHZ_GPS_BAUDRATE_COUNT);
    item = variable_item_list_add(
        list,
        "Baud Rate",
        SUBGHZ_GPS_BAUDRATE_COUNT,
        subghz_scene_gps_settings_set_baudrate,
        subghz);
    variable_item_set_current_value_index(item, index);
    subghz_scene_gps_settings_show_baudrate(item, index);

    index = subghz->last_settings->gps_pins;
    if(index >= SubGhzGpsPinsCount) index = SubGhzGpsPinsUsart;
    item = variable_item_list_add(
        list, "Pins", SubGhzGpsPinsCount, subghz_scene_gps_settings_set_pins, subghz);
    variable_item_set_current_value_index(item, index);
    variable_item_set_current_value_text(item, pins_text[index]);

    subghz_scene_gps_settings_lock_rows(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
}

bool subghz_scene_gps_settings_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void subghz_scene_gps_settings_on_exit(void* context) {
    SubGhz* subghz = context;
    variable_item_list_set_selected_item(subghz->variable_item_list, 0);
    variable_item_list_reset(subghz->variable_item_list);
    subghz_wardriving_last_settings_save(subghz->last_settings);
    subghz_gps_reload(subghz);
}
