#include "../subghz_wardriving_i.h"
#include "../helpers/subghz_wardriving_custom_event.h"
#include <gui/modules/validators.h>
#include <dolphin/dolphin.h>
#include <toolbox/name_generator.h>

void subghz_scene_save_name_text_input_callback(void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventSceneSaveName);
}

// Or it saves the open signal of the list
static bool subghz_scene_save_name_renames(SubGhz* subghz) {
    return scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneSavedMenu);
}

void subghz_scene_save_name_on_enter(void* context) {
    SubGhz* subghz = context;
    TextInput* text_input = subghz->text_input;
    const bool renames = subghz_scene_save_name_renames(subghz);

    // file_path is the folder while the name is typed
    if(renames) {
        furi_string_set(subghz->file_path_tmp, subghz->file_path);
        FuriString* name = furi_string_alloc();
        path_extract_filename(subghz->file_path, name, true);
        strlcpy(subghz->file_name_tmp, furi_string_get_cstr(name), SUBGHZ_MAX_LEN_NAME);
        furi_string_free(name);
        path_extract_dirname(furi_string_get_cstr(subghz->file_path_tmp), subghz->file_path);
    } else {
        subghz_file_name_clear(subghz);
        uint16_t idx;
        if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
            DateTime heard = subghz_wardriving_history_get_datetime(subghz->history, idx);
            name_generator_make_auto_datetime(
                subghz->file_name_tmp,
                SUBGHZ_MAX_LEN_NAME,
                subghz_file_name_prefix(subghz, idx),
                &heard);
            subghz_file_name_clean(subghz->file_name_tmp);
        }
    }

    text_input_set_header_text(text_input, "Name signal");
    text_input_set_result_callback(
        text_input,
        subghz_scene_save_name_text_input_callback,
        subghz,
        subghz->file_name_tmp,
        SUBGHZ_MAX_LEN_NAME,
        !renames); // the first key replaces a made up name

    ValidatorIsFile* validator_is_file = validator_is_file_alloc_init(
        furi_string_get_cstr(subghz->file_path), SUBGHZ_APP_FILENAME_EXTENSION, "");
    text_input_set_validator(text_input, validator_is_file_callback, validator_is_file);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdTextInput);
}

// The list only changes while RX is running, and Save has stopped it
static bool subghz_scene_save_name_save(SubGhz* subghz) {
    uint16_t idx;
    if(!subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx) ||
       !subghz_save_protocol_to_file(
           subghz_wardriving_history_get_raw_data(subghz->history, idx),
           subghz_wardriving_history_get_point(subghz->history, idx),
           furi_string_get_cstr(subghz->file_path))) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nfile");
        return false;
    }
    subghz_wardriving_history_set_save_state(subghz->history, idx, SubGhzSaveStateSaved);
    return true;
}

bool subghz_scene_save_name_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    const bool renames = subghz_scene_save_name_renames(subghz);
    if(event.type == SceneManagerEventTypeBack) {
        if(renames) {
            // The menu behind it is still about this file
            furi_string_set(subghz->file_path, subghz->file_path_tmp);
        } else {
            subghz_rx_restart(subghz);
        }
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    }
    if((event.type != SceneManagerEventTypeCustom) ||
       (event.event != SubGhzCustomEventSceneSaveName)) {
        return false;
    }
    furi_string_cat_printf(
        subghz->file_path, "/%s%s", subghz->file_name_tmp, SUBGHZ_APP_FILENAME_EXTENSION);
    const bool done = renames ? subghz_rename_file(subghz) : subghz_scene_save_name_save(subghz);
    if(!done) {
        // Another try starts from the folder again
        furi_string_left(subghz->file_path, furi_string_search_rchar(subghz->file_path, '/'));
        return true;
    }

    subghz_file_name_clear(subghz);
    scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSaveSuccess);
    // Do not count editing as saving
    if(!renames) dolphin_deed(DolphinDeedSubGhzSave);
    return true;
}

void subghz_scene_save_name_on_exit(void* context) {
    SubGhz* subghz = context;

    // Clear validator
    void* validator_context = text_input_get_validator_callback_context(subghz->text_input);
    text_input_set_validator(subghz->text_input, NULL, NULL);
    validator_is_file_free(validator_context);

    // Clear view
    text_input_reset(subghz->text_input);
}
