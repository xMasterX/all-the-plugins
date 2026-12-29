#include "../subghz_wardriving_i.h"
#include <lib/toolbox/value_index.h>

#define TAG "SubGhzWarDrivingSceneReceiverConfig"

enum SubGhzSettingIndex {
    SubGhzSettingIndexFrequency,
    SubGhzSettingIndexModulation,
    SubGhzSettingIndexHopping,

    SubGhzSettingIndexBinRAW,
    SubGhzSettingIndexRAWRSSIThreshold = SubGhzSettingIndexBinRAW,
    SubGhzSettingIndexRepeater,
    SubGhzSettingIndexRemoveDuplicates,
    SubGhzSettingIndexDeleteOldSignals,
    SubGhzSettingIndexAutosave,
    SubGhzSettingIndexIgnoreList,
    SubGhzSettingIndexGps,

    SubGhzSettingIndexSound,
    SubGhzSettingIndexResetToDefault,
    SubGhzSettingIndexLock,
};

#define RAW_THRESHOLD_RSSI_COUNT 11
const char* const raw_threshold_rssi_text[RAW_THRESHOLD_RSSI_COUNT] = {
    "-----",
    "-85.0",
    "-80.0",
    "-75.0",
    "-70.0",
    "-65.0",
    "-60.0",
    "-55.0",
    "-50.0",
    "-45.0",
    "-40.0",

};
const float raw_threshold_rssi_value[RAW_THRESHOLD_RSSI_COUNT] = {
    -90.0f,
    -85.0f,
    -80.0f,
    -75.0f,
    -70.0f,
    -65.0f,
    -60.0f,
    -55.0f,
    -50.0f,
    -45.0f,
    -40.0f,
};

#define HOPPING_MODE_COUNT 12
const char* const hopping_mode_text[HOPPING_MODE_COUNT] = {
    "OFF",
    "-90dBm",
    "-85dBm",
    "-80dBm",
    "-75dBm",
    "-70dBm",
    "-65dBm",
    "-60dBm",
    "-55dBm",
    "-50dBm",
    "-45dBm",
    "-40dBm",

};
const float hopping_mode_value[HOPPING_MODE_COUNT] = {
    NAN,
    -90.0f,
    -85.0f,
    -80.0f,
    -75.0f,
    -70.0f,
    -65.0f,
    -60.0f,
    -55.0f,
    -50.0f,
    -45.0f,
    -40.0f,
};

#define COMBO_BOX_COUNT 2

const uint32_t hopping_value[COMBO_BOX_COUNT] = {
    SubGhzHopperStateOFF,
    SubGhzHopperStateRunning,
};

const uint32_t speaker_value[COMBO_BOX_COUNT] = {
    SubGhzSpeakerStateShutdown,
    SubGhzSpeakerStateEnable,
};

const uint32_t bin_raw_value[COMBO_BOX_COUNT] = {
    SubGhzProtocolFlag_Decodable,
    SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_BinRAW,
};

const char* const combobox_text[COMBO_BOX_COUNT] = {
    "OFF",
    "ON",
};

#define REPEATER_COUNT 4
const char* const repeater_text[REPEATER_COUNT] = {
    "OFF",
    "Normal",
    "Long",
    "Short",
};
const uint32_t repeater_value[REPEATER_COUNT] = {
    SubGhzRepeaterStateOff,
    SubGhzRepeaterStateOn,
    SubGhzRepeaterStateOnLong,
    SubGhzRepeaterStateOnShort,
};

uint8_t subghz_scene_receiver_config_next_frequency(const uint32_t value, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    uint8_t index = 0;
    for(size_t i = 0; i < subghz_setting_get_frequency_count(setting); i++) {
        if(value == subghz_setting_get_frequency(setting, i)) {
            index = i;
            break;
        } else {
            index = subghz_setting_get_frequency_default_index(setting);
        }
    }
    return index;
}

uint8_t subghz_scene_receiver_config_next_preset(const char* preset_name, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    uint8_t index = 0;
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    for(size_t i = 0; i < subghz_setting_get_preset_count(setting); i++) {
        if(!strcmp(subghz_setting_get_preset_name(setting, i), preset_name)) {
            index = i;
            break;
        } else {
            //  index = subghz_setting_get_frequency_default_index(setting);
        }
    }
    return index;
}

uint8_t subghz_scene_receiver_config_hopper_value_index(void* context) {
    furi_assert(context);
    SubGhz* subghz = context;

    if(subghz_wardriving_txrx_hopper_get_state(subghz->txrx) == SubGhzHopperStateOFF) {
        return 0;
    } else {
        variable_item_set_current_value_text(
            variable_item_list_get(subghz->variable_item_list, SubGhzSettingIndexFrequency),
            " -----");
        return value_index_float(
            subghz->last_settings->hopping_threshold, hopping_mode_value, HOPPING_MODE_COUNT);
        ;
    }
}

static void subghz_scene_receiver_config_show_frequency(VariableItem* item, uint32_t frequency) {
    char text_buf[10];
    subghz_format_frequency(frequency, text_buf, sizeof(text_buf));
    variable_item_set_current_value_text(item, text_buf);
}

// RX goes on behind this screen: restart it, or the next signal is stored with settings that the
// radio does not use yet

static void subghz_scene_receiver_config_set_frequency(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    if(subghz_wardriving_txrx_hopper_get_state(subghz->txrx) == SubGhzHopperStateOFF) {
        subghz->last_settings->frequency = subghz_setting_get_frequency(setting, index);
        subghz_scene_receiver_config_show_frequency(item, subghz->last_settings->frequency);
        subghz_rx_restart(subghz);
    } else {
        variable_item_set_current_value_index(
            item, subghz_setting_get_frequency_default_index(setting));
    }
}

static void subghz_scene_receiver_config_set_preset(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    variable_item_set_current_value_text(item, subghz_setting_get_preset_name(setting, index));
    subghz->last_settings->preset_index = index;
    subghz_rx_restart(subghz);
}

static void subghz_scene_receiver_config_set_hopping(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);
    VariableItem* frequency_item =
        variable_item_list_get(subghz->variable_item_list, SubGhzSettingIndexFrequency);

    subghz->last_settings->enable_hopping = index != 0;
    subghz->last_settings->hopping_threshold = hopping_mode_value[index];
    subghz_wardriving_txrx_hopper_set_state(
        subghz->txrx, index != 0 ? SubGhzHopperStateRunning : SubGhzHopperStateOFF);
    subghz_rx_restart(subghz);

    variable_item_set_current_value_text(item, hopping_mode_text[index]);
    variable_item_set_current_value_index(
        frequency_item, subghz_setting_get_frequency_default_index(setting));
    if(index == 0) {
        subghz_scene_receiver_config_show_frequency(
            frequency_item, subghz->last_settings->frequency);
        variable_item_set_item_label(item, "Hopping");
    } else {
        variable_item_set_current_value_text(frequency_item, " -----");
        variable_item_set_item_label(item, "Hopping RSSI");
    }
}

static void subghz_scene_receiver_config_set_speaker(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);
    subghz_wardriving_txrx_speaker_set_state(subghz->txrx, speaker_value[index]);
    subghz->last_settings->enable_sound = (speaker_value[index] == SubGhzSpeakerStateEnable);
}

static void subghz_scene_receiver_config_set_bin_raw(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);
    subghz->last_settings->filter = bin_raw_value[index];
    subghz_filter_apply(subghz);
}

// The repeater needs it on
static void subghz_scene_receiver_config_show_bin_raw(SubGhz* subghz, VariableItem* item) {
    const bool on = subghz_bin_raw_is_on(subghz);
    variable_item_set_current_value_index(item, on);
    variable_item_set_current_value_text(item, combobox_text[on]);
    variable_item_set_locked(
        item,
        subghz->last_settings->repeater_state != SubGhzRepeaterStateOff,
        "Turn off\nRepeater\nto do that!");
}

static void subghz_scene_receiver_config_set_repeater(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    if(subghz->last_settings->repeater_state == SubGhzRepeaterStateOff) {
        // The repeater keeps no signals. Only ask if that loses any
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        const bool unsaved = subghz_wardriving_history_get_unsaved(subghz->history) > 0;
        if(!unsaved) subghz_wardriving_history_reset(subghz->history);
        furi_mutex_release(subghz->history_mutex);
        if(unsaved) {
            scene_manager_set_scene_state(
                subghz->scene_manager, SubGhzSceneReceiverConfig, SubGhzSettingIndexRepeater);
            view_dispatcher_send_custom_event(
                subghz->view_dispatcher, SubGhzCustomEventSceneSettingRepeater);
            return;
        }
    }

    variable_item_set_current_value_text(item, repeater_text[index]);
    subghz->last_settings->repeater_state = repeater_value[index];
    subghz_filter_apply(subghz);
    subghz_scene_receiver_config_show_bin_raw(
        subghz, variable_item_list_get(subghz->variable_item_list, SubGhzSettingIndexBinRAW));
}

static void subghz_scene_receiver_config_set_raw_threshold_rssi(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, raw_threshold_rssi_text[index]);
    subghz->last_settings->rssi = raw_threshold_rssi_value[index];
}

static void subghz_scene_receiver_config_remove_duplicates(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_wardriving_history_remove_duplicates(subghz->history);
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_scene_receiver_config_set_duplicates(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);

    subghz->last_settings->remove_duplicates = index;
    if(index) subghz_scene_receiver_config_remove_duplicates(subghz);
}

static void subghz_scene_receiver_config_set_delete_old_signals(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);

    subghz->last_settings->delete_old_signals = index == 1;
    if(index) subghz->history_full = false; // for the LED, until Read looks again
}

static void subghz_scene_receiver_config_var_list_enter_callback(void* context, uint32_t index) {
    furi_assert(context);
    SubGhz* subghz = context;
    if(index == SubGhzSettingIndexRemoveDuplicates) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingRemoveDuplicates);
    } else if(index == SubGhzSettingIndexGps) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingGps);
    } else if(index == SubGhzSettingIndexLock) {
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingLock);
    } else if(index == SubGhzSettingIndexResetToDefault) {
        // Reset all values to default state!
        const int default_index = 0;
        subghz->last_settings->frequency = SUBGHZ_LAST_SETTING_DEFAULT_FREQUENCY;
        subghz->last_settings->preset_index = SUBGHZ_LAST_SETTING_DEFAULT_PRESET;

        subghz->last_settings->rssi = raw_threshold_rssi_value[default_index];
        subghz->last_settings->remove_duplicates = false;
        subghz->last_settings->ignore_list_on = false;
        subghz->last_settings->filter = bin_raw_value[0];
        subghz->last_settings->repeater_state = SubGhzRepeaterStateOff;
        subghz_filter_apply(subghz);
        subghz->last_settings->delete_old_signals = false;
        subghz->last_settings->autosave = false;
        subghz->last_settings->tx_power = 0;

        subghz_wardriving_txrx_speaker_set_state(subghz->txrx, speaker_value[default_index]);
        subghz->last_settings->enable_sound = false;

        subghz_wardriving_txrx_hopper_set_state(subghz->txrx, hopping_value[default_index]);
        subghz->last_settings->enable_hopping = hopping_value[default_index];
        subghz_rx_restart(subghz);

        variable_item_list_set_selected_item(subghz->variable_item_list, default_index);
        variable_item_list_reset(subghz->variable_item_list);

        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventSceneSettingResetToDefault);
    }
}

void subghz_scene_receiver_config_on_enter(void* context) {
    SubGhz* subghz = context;
    VariableItem* item;
    uint8_t value_index;
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);
    SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    item = variable_item_list_add(
        subghz->variable_item_list,
        "Frequency",
        subghz_setting_get_frequency_count(setting),
        subghz_scene_receiver_config_set_frequency,
        subghz);
    value_index = subghz_scene_receiver_config_next_frequency(preset.frequency, subghz);
    variable_item_set_current_value_index(item, value_index);
    subghz_scene_receiver_config_show_frequency(
        item, subghz_setting_get_frequency(setting, value_index));

    value_index =
        subghz_scene_receiver_config_next_preset(furi_string_get_cstr(preset.name), subghz);
    item = subghz_row_add(
        subghz,
        "Modulation",
        subghz_setting_get_preset_count(setting),
        subghz_scene_receiver_config_set_preset,
        value_index,
        NULL);
    variable_item_set_current_value_text(
        item, subghz_setting_get_preset_name(setting, value_index));

    // Hopping
    value_index = subghz_scene_receiver_config_hopper_value_index(subghz);
    subghz_row_add(
        subghz,
        value_index ? "Hopping RSSI" : "Hopping",
        HOPPING_MODE_COUNT,
        subghz_scene_receiver_config_set_hopping,
        value_index,
        hopping_mode_text);

    subghz_scene_receiver_config_show_bin_raw(
        subghz,
        subghz_row_add(
            subghz,
            "Bin RAW",
            COMBO_BOX_COUNT,
            subghz_scene_receiver_config_set_bin_raw,
            0,
            combobox_text));

    subghz_row_add(
        subghz,
        "Repeater",
        REPEATER_COUNT,
        subghz_scene_receiver_config_set_repeater,
        value_index_uint32(subghz->last_settings->repeater_state, repeater_value, REPEATER_COUNT),
        repeater_text);

    subghz_row_add(
        subghz,
        "Remove Duplicates",
        COMBO_BOX_COUNT,
        subghz_scene_receiver_config_set_duplicates,
        subghz->last_settings->remove_duplicates,
        combobox_text);

    subghz_row_add(
        subghz,
        "Delete Old Signals on Full Memory",
        COMBO_BOX_COUNT,
        subghz_scene_receiver_config_set_delete_old_signals,
        subghz->last_settings->delete_old_signals,
        combobox_text);

    subghz_row_add_switch(subghz, "Autosave", &subghz->last_settings->autosave);

    item = subghz_row_add_switch(subghz, "Ignore List", &subghz->last_settings->ignore_list_on);
    variable_item_set_locked(
        item,
        subghz_ignore_list_is_empty(subghz->ignore_list),
        "List is empty.\nFill it in the\nSub-GHz app.");

    variable_item_list_add(subghz->variable_item_list, "GPS", 1, NULL, NULL);

    // Enable speaker, will send all incoming noises and signals to speaker so you can listen how your remote sounds like :)
    subghz_row_add(
        subghz,
        "Sound",
        COMBO_BOX_COUNT,
        subghz_scene_receiver_config_set_speaker,
        value_index_uint32(
            subghz_wardriving_txrx_speaker_get_state(subghz->txrx), speaker_value, COMBO_BOX_COUNT),
        combobox_text);

    // Reset to default
    variable_item_list_add(subghz->variable_item_list, "Reset to Default", 1, NULL, NULL);

    // Lock keyboard
    variable_item_list_add(subghz->variable_item_list, "Lock Keyboard", 1, NULL, NULL);
    variable_item_list_set_enter_callback(
        subghz->variable_item_list, subghz_scene_receiver_config_var_list_enter_callback, subghz);

    subghz_row_add(
        subghz,
        "RSSI Threshold:",
        RAW_THRESHOLD_RSSI_COUNT,
        subghz_scene_receiver_config_set_raw_threshold_rssi,
        value_index_float(
            subghz->last_settings->rssi, raw_threshold_rssi_value, RAW_THRESHOLD_RSSI_COUNT),
        raw_threshold_rssi_text);

    variable_item_list_set_selected_item(
        subghz->variable_item_list,
        scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneReceiverConfig));
    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneReceiverConfig, 0);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
}

bool subghz_scene_receiver_config_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventSceneSettingRepeater) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNeedSaving);
            consumed = true;
        } else if(event.event == SubGhzCustomEventSceneSettingRemoveDuplicates) {
            subghz_scene_receiver_config_remove_duplicates(subghz);
            scene_manager_previous_scene(subghz->scene_manager);
            consumed = true;
        } else if(event.event == SubGhzCustomEventSceneSettingGps) {
            scene_manager_set_scene_state(
                subghz->scene_manager, SubGhzSceneReceiverConfig, SubGhzSettingIndexGps);
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneGps);
            consumed = true;
        } else if(event.event == SubGhzCustomEventSceneSettingLock) {
            subghz_lock(subghz);
            scene_manager_previous_scene(subghz->scene_manager);
            consumed = true;
        } else if(event.event == SubGhzCustomEventSceneSettingResetToDefault) {
            scene_manager_previous_scene(subghz->scene_manager);
            consumed = true;
        }
    }
    return consumed;
}

void subghz_scene_receiver_config_on_exit(void* context) {
    SubGhz* subghz = context;

    variable_item_list_set_selected_item(subghz->variable_item_list, 0);
    variable_item_list_reset(subghz->variable_item_list);

    subghz_settings_save(subghz);
}
