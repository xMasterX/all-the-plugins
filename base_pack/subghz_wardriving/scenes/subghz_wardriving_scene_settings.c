#include "../settings/subghz_wardriving_settings.h"
#include "../helpers/subghz_wardriving_api.h"
#include "../helpers/subghz_wardriving_txrx_i.h"

#include <loader/firmware_api/firmware_api.h>

#define TAG "SubGhzWarDrivingSettings"

#define PLUGIN_PATH APP_ASSETS_PATH("plugins/" SUBGHZ_SETTINGS_PLUGIN_APP_ID ".fal")

// The plugin and the rows. An allocation that does not fit reboots the Flipper
#define PLUGIN_BLOCK (6 * 1024)
#define PLUGIN_HEAP  (10 * 1024)

static bool subghz_settings_has_room(void) {
    return (memmgr_heap_get_max_free_block() >= PLUGIN_BLOCK) &&
           (memmgr_get_free_heap() >= PLUGIN_HEAP);
}

static void subghz_settings_unload(SubGhz* subghz) {
    plugin_manager_free(subghz->settings_plugin);
    subghz->settings_plugin = NULL;
    composite_api_resolver_free(subghz->settings_api);
    subghz->settings_api = NULL;
}

static const SubGhzSettingsFill* subghz_settings_load(SubGhz* subghz) {
    subghz->settings_api = composite_api_resolver_alloc();
    composite_api_resolver_add(subghz->settings_api, firmware_api_interface);
    composite_api_resolver_add(subghz->settings_api, subghz_wardriving_api_interface);
    subghz->settings_plugin = plugin_manager_alloc(
        SUBGHZ_SETTINGS_PLUGIN_APP_ID,
        SUBGHZ_SETTINGS_PLUGIN_VERSION,
        composite_api_resolver_get(subghz->settings_api));

    const PluginManagerError error =
        plugin_manager_load_single(subghz->settings_plugin, PLUGIN_PATH);
    if(error == PluginManagerErrorNone) return plugin_manager_get_ep(subghz->settings_plugin, 0);

    FURI_LOG_E(TAG, "Cannot load the plugin: %d", error);
    subghz_settings_unload(subghz);
    return NULL;
}

static void subghz_settings_on_enter(SubGhz* subghz, SubGhzSettings screen) {
    // A signal that comes in now would take the memory that was just checked
    bool receives = subghz->txrx->txrx_state == SubGhzTxRxStateRx;
    if(receives) subghz_radio_stop(subghz);

    if(!subghz_settings_has_room()) {
        // The list is nearly full. Borrow what is held for the next send, and let RX wait for Read:
        // a new signal could sit in that memory for good
        subghz_wardriving_txrx_tx_block_drop();
        receives = false;
    }
    const bool room = subghz_settings_has_room();
    const SubGhzSettingsFill* fill = room ? subghz_settings_load(subghz) : NULL;
    if(!fill) {
        subghz_wardriving_txrx_tx_block_take_back();
        dialog_message_show_storage_error(
            subghz->dialogs,
            room ? "Cannot open\nsettings" : "Cannot open\nsettings:\nmemory full");
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingBack);
        return;
    }
    fill[screen](subghz);

    // Nor may this screen make a new signal cost more of the old ones than in Read
    if(subghz->last_settings->delete_old_signals &&
       subghz_wardriving_history_needs_heap(
           subghz->history,
           subghz_bin_raw_is_on(subghz) ? SubGhzProtocolTypeBinRAW : SubGhzProtocolTypeStatic)) {
        receives = false;
    }
    if(receives) subghz_rx_restart(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
}

static bool subghz_settings_on_event(SubGhz* subghz, SceneManagerEvent event) {
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case SubGhzCustomEventSceneSettingRepeater:
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNeedSaving);
        return true;
    case SubGhzCustomEventSceneSettingGps:
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGps);
        return true;
    case SubGhzCustomEventSceneSettingBack:
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    default:
        return false;
    }
}

static void subghz_settings_no_enter_callback(void* context, uint32_t index) {
    UNUSED(context);
    UNUSED(index);
}

static void subghz_settings_on_exit(SubGhz* subghz) {
    if(!subghz->settings_plugin) return;
    // The list keeps this one after a reset, and it is in the plugin
    variable_item_list_set_enter_callback(
        subghz->variable_item_list, subghz_settings_no_enter_callback, NULL);
    variable_item_list_set_selected_item(subghz->variable_item_list, 0);
    variable_item_list_reset(subghz->variable_item_list);
    subghz_settings_unload(subghz);
    subghz_wardriving_txrx_tx_block_take_back();
    subghz_settings_save(subghz);
}

void subghz_scene_receiver_config_on_enter(void* context) {
    subghz_settings_on_enter(context, SubGhzSettingsConfig);
}

bool subghz_scene_receiver_config_on_event(void* context, SceneManagerEvent event) {
    return subghz_settings_on_event(context, event);
}

void subghz_scene_receiver_config_on_exit(void* context) {
    subghz_settings_on_exit(context);
}

void subghz_scene_radio_settings_on_enter(void* context) {
    subghz_settings_on_enter(context, SubGhzSettingsRadio);
}

bool subghz_scene_radio_settings_on_event(void* context, SceneManagerEvent event) {
    return subghz_settings_on_event(context, event);
}

void subghz_scene_radio_settings_on_exit(void* context) {
    subghz_settings_on_exit(context);
}

void subghz_scene_gps_settings_on_enter(void* context) {
    subghz_settings_on_enter(context, SubGhzSettingsGps);
}

bool subghz_scene_gps_settings_on_event(void* context, SceneManagerEvent event) {
    return subghz_settings_on_event(context, event);
}

void subghz_scene_gps_settings_on_exit(void* context) {
    subghz_settings_on_exit(context);
    // Not before the plugin is gone: a source needs memory as well
    subghz_gps_reload(context);
}
