#include "subghz_wardriving_i.h"
#include "assets_icons.h"
#include "subghz/types.h"
#include <furi.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/file_stream.h>
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/protocols/bin_raw.h>
#include <toolbox/name_generator.h>
#include "helpers/subghz_wardriving_txrx_i.h"

#define TAG "SubGhzWarDriving_i"

void subghz_blink_start(SubGhz* subghz) {
    furi_assert(subghz);
    notification_message(subghz->notifications, &sequence_blink_stop);
    notification_message(subghz->notifications, &sequence_blink_start_magenta);
}

void subghz_blink_stop(SubGhz* subghz) {
    furi_assert(subghz);
    notification_message(subghz->notifications, &sequence_blink_stop);
}

// Deleting old signals makes room for a send as well as for a reception: the list is what
// is holding the heap, so the oldest record goes and the send tries again. Only records
// older than the one being sent are dropped. RX is stopped here, so nothing else changes the list
static bool subghz_tx_make_room(SubGhz* subghz) {
    uint16_t idx;
    if(!subghz->last_settings->delete_old_signals ||
       !subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx) || (idx == 0)) {
        return false;
    }

    subghz_wardriving_history_delete_item(subghz->history, 0);
    subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
    return true;
}

bool subghz_tx_start(SubGhz* subghz, FlipperFormat* flipper_format) {
    SubGhzTxRxStartTxState state;
    do {
        state = subghz_wardriving_txrx_tx_start(subghz->txrx, flipper_format);
    } while((state == SubGhzTxRxStartTxStateErrorNoMemory) && subghz_tx_make_room(subghz));
    if(state == SubGhzTxRxStartTxStateOk) return true;

    notification_message(subghz->notifications, &sequence_error);
    if(state == SubGhzTxRxStartTxStateErrorParserOthers) {
        dialog_message_show_storage_error(
            subghz->dialogs, "Error in protocol\nparameters\ndescription");
    } else {
        const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);
        subghz->not_sent = state;
        subghz_format_radio(&preset, subghz->not_sent_radio);
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNotSent);
    }
    return false;
}

void subghz_panel_callback(void* context, uint32_t event) {
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

void subghz_format_radio(const SubGhzRadioPreset* preset, char* out) {
    snprintf(
        out,
        SUBGHZ_RADIO_TEXT_SIZE,
        "%03lu.%02lu %.2s",
        preset->frequency / 1000000 % 1000,
        preset->frequency / 10000 % 100,
        furi_string_get_cstr(preset->name));
}

void subghz_panel_set_signal(SubGhz* subghz, SubGhzPanelModel* model) {
    FuriString* text = furi_string_alloc();
    subghz_protocol_decoder_base_get_string(
        subghz_wardriving_txrx_get_decoder(subghz->txrx), text);

    const char* line = furi_string_get_cstr(text);
    const size_t length = strcspn(line, "\r\n");
    strlcpy(model->title, line, MIN(length + 1, sizeof(model->title)));
    line += length;
    line += strspn(line, "\r\n");
    strlcpy(model->text, line, sizeof(model->text));
    furi_string_free(text);
}

void subghz_panel_set_gps(SubGhz* subghz, SubGhzPanelModel* model) {
    model->gps = subghz_gps_get_report(subghz);
    model->source.protocol = subghz->last_settings->gps_protocol;
    model->source.baudrate = subghz->last_settings->gps_baudrate;
    model->source.pins = subghz->last_settings->gps_pins;
}

bool subghz_signal_load(SubGhz* subghz, uint16_t* idx) {
    furi_assert(subghz);
    // The protocols keep the button and the maker of the last signal in globals
    subghz_wardriving_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
    if(!subghz_wardriving_history_find(subghz->history, subghz->open_id, idx) ||
       !subghz_wardriving_txrx_load_decoder_by_name_protocol(
           subghz->txrx, subghz_wardriving_history_get_protocol_name(subghz->history, *idx))) {
        return false;
    }
    // Not checked: it was serialized by the same decoder
    subghz_protocol_decoder_base_deserialize(
        subghz_wardriving_txrx_get_decoder(subghz->txrx),
        subghz_wardriving_history_get_raw_data(subghz->history, *idx));
    return true;
}

bool subghz_signal_send(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_wardriving_txrx_hopper_pause(subghz->txrx);
    subghz_wardriving_txrx_stop(subghz->txrx);

    uint16_t idx;
    if(subghz_signal_load(subghz, &idx)) {
        const SubGhzRadioPreset* preset =
            subghz_wardriving_history_get_radio_preset(subghz->history, idx);
        subghz_wardriving_txrx_set_tx_power(preset->data, preset->data_size, subghz->tx_power);
        subghz_wardriving_txrx_set_preset(
            subghz->txrx,
            furi_string_get_cstr(preset->name),
            preset->frequency,
            NAN,
            NAN,
            preset->data,
            preset->data_size);

        // The protocols repeat for as long as this is set, and finish the packet after that. So
        // even a short press sends all that the receiver needs
        subghz_block_generic_global.endless_tx = true;
        if(subghz_tx_start(subghz, subghz_wardriving_history_get_raw_data(subghz->history, idx))) {
            subghz->state_notifications = SubGhzNotificationStateTx;
            return true;
        }
    }
    subghz_rx_restart(subghz);
    return false;
}

void subghz_signal_release(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_block_generic_global.endless_tx = false;
}

bool subghz_signal_sending(SubGhz* subghz) {
    furi_assert(subghz);
    if(subghz->state_notifications != SubGhzNotificationStateTx) return false;
    if(!subghz_devices_is_async_complete_tx(subghz->txrx->radio_device)) {
        notification_message(subghz->notifications, &sequence_blink_magenta_10);
        return true;
    }
    subghz_rx_restart(subghz);
    return false;
}

void subghz_signal_stop(SubGhz* subghz) {
    furi_assert(subghz);
    if(subghz->state_notifications == SubGhzNotificationStateTx) subghz_rx_restart(subghz);
}

void subghz_rx_restart(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_block_generic_global.endless_tx = false;
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz_wardriving_txrx_set_preset_internal(
        subghz->txrx,
        subghz->last_settings->frequency,
        subghz->last_settings->preset_index,
        subghz->tx_power);

    // The tick of Read feeds the signal level to this one, a sent signal has loaded another
    furi_check(subghz_wardriving_txrx_load_decoder_by_name_protocol(
        subghz->txrx, SUBGHZ_PROTOCOL_BIN_RAW_NAME));
    // What they were in the middle of is gone
    subghz_receiver_reset(subghz_wardriving_txrx_get_receiver(subghz->txrx));
    subghz_wardriving_txrx_rx_start(subghz->txrx);
    subghz_wardriving_txrx_hopper_unpause(subghz->txrx);
    subghz->state_notifications = subghz->history_full ? SubGhzNotificationStateIDLE :
                                                         SubGhzNotificationStateRx;
}

void subghz_rx_tick(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_wardriving_txrx_hopper_update(subghz->txrx, subghz->last_settings->hopping_threshold);
    if(subghz->state_notifications == SubGhzNotificationStateRx) {
        subghz_rx_blink(subghz);
    } else if(subghz->state_notifications == SubGhzNotificationStateRxDone) {
        notification_message(subghz->notifications, &sequence_blink_green_100);
        subghz->state_notifications = SubGhzNotificationStateRx;
    }
}

void subghz_rx_blink(SubGhz* subghz) {
    furi_assert(subghz);
    const SubGhzGpsState state = subghz_gps_get_report(subghz).state;
    notification_message(
        subghz->notifications,
        (state == SubGhzGpsStateReady) ? &sequence_blink_green_10 :
        (state == SubGhzGpsStateOff)   ? &sequence_blink_cyan_10 :
                                         &sequence_blink_red_10);
}

SubGhzGpsReport subghz_gps_get_report(SubGhz* subghz) {
    furi_assert(subghz);
    return subghz_gps_report(subghz->gps, subghz->last_settings->gps_protocol);
}

void subghz_gps_reload(SubGhz* subghz) {
    furi_assert(subghz);
    // Taken away first: a signal that comes in while the source restarts must not ask it, and
    // starting one reads the SD card, which is too long to hold the lock
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzGPS* gps = subghz->gps;
    subghz->gps = NULL;
    furi_mutex_release(subghz->history_mutex);

    gps = subghz_gps_apply(
        gps,
        subghz->last_settings->gps_protocol,
        subghz->last_settings->gps_baudrate,
        subghz->last_settings->gps_pins);

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz->gps = gps;
    furi_mutex_release(subghz->history_mutex);
}

void subghz_dialog_message_freq_error(SubGhz* subghz, bool only_rx) {
    DialogsApp* dialogs = subghz->dialogs;
    DialogMessage* message = dialog_message_alloc();
    const char* header_text = "Frequency not supported";
    const char* message_text = "Frequency\nis outside of\nsupported range.";

    if(only_rx) {
        header_text = "Transmission is blocked";
        message_text = "Frequency\nis outside of\ndefault range.\nCheck docs.";
    }

    dialog_message_set_header(message, header_text, 64, 3, AlignCenter, AlignTop);
    dialog_message_set_text(message, message_text, 3, 20, AlignLeft, AlignTop);

    dialog_message_set_icon(message, &I_WarningDolphinFlip_45x42, 83, 22);

    dialog_message_show(dialogs, message);
    dialog_message_free(message);
}

bool subghz_key_load(SubGhz* subghz, const char* file_path, bool show_dialog) {
    furi_assert(subghz);
    furi_assert(file_path);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* fff_data_file = flipper_format_file_alloc(storage);
    Stream* fff_data_stream =
        flipper_format_get_raw_stream(subghz_wardriving_txrx_get_fff_data(subghz->txrx));

    SubGhzLoadKeyState load_key_state = SubGhzLoadKeyStateParseErr;
    FuriString* temp_str = furi_string_alloc();
    uint32_t temp_data32;
    //Using NAN in order to avoid the null island problem
    float temp_lat = NAN;
    float temp_lon = NAN;
    //SubGhzTx can_tx = SubGhzTxUnsupported;

    do {
        stream_clean(fff_data_stream);
        if(!flipper_format_file_open_existing(fff_data_file, file_path)) {
            FURI_LOG_E(TAG, "Error open file %s", file_path);
            break;
        }

        if(!flipper_format_read_header(fff_data_file, temp_str, &temp_data32)) {
            FURI_LOG_E(TAG, "Missing or incorrect header");
            break;
        }

        if(((!strcmp(furi_string_get_cstr(temp_str), SUBGHZ_KEY_FILE_TYPE)) ||
            (!strcmp(furi_string_get_cstr(temp_str), SUBGHZ_RAW_FILE_TYPE))) &&
           temp_data32 == SUBGHZ_KEY_FILE_VERSION) {
        } else {
            FURI_LOG_E(TAG, "Type or version mismatch");
            break;
        }

        //Load frequency
        if(!flipper_format_read_uint32(fff_data_file, "Frequency", &temp_data32, 1)) {
            FURI_LOG_E(TAG, "Missing Frequency");
            break;
        }

        if(!subghz_wardriving_txrx_radio_device_is_frequency_valid(subghz->txrx, temp_data32)) {
            FURI_LOG_E(TAG, "Frequency not supported on chosen radio module");
            load_key_state = SubGhzLoadKeyStateUnsuportedFreq;
            break;
        }

        // TODO: use different frequency allowed lists for differnet modules (non cc1101)
        if(!furi_hal_subghz_is_tx_allowed(temp_data32)) {
            FURI_LOG_E(TAG, "This frequency can only be used for RX");

            load_key_state = SubGhzLoadKeyStateOnlyRx;
            break;
        }

        //Load preset
        if(!flipper_format_read_string(fff_data_file, "Preset", temp_str)) {
            FURI_LOG_E(TAG, "Missing Preset");
            break;
        }

        furi_string_set_str(
            temp_str,
            subghz_wardriving_txrx_get_preset_name(subghz->txrx, furi_string_get_cstr(temp_str)));
        if(!strcmp(furi_string_get_cstr(temp_str), "")) {
            break;
        }
        SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

        if(!strcmp(furi_string_get_cstr(temp_str), "CUSTOM")) {
            //TODO FL-3551: add Custom_preset_module
            //delete preset if it already exists
            subghz_setting_delete_custom_preset(setting, furi_string_get_cstr(temp_str));
            //load custom preset from file
            if(!subghz_setting_load_custom_preset(
                   setting, furi_string_get_cstr(temp_str), fff_data_file)) {
                FURI_LOG_E(TAG, "Missing Custom preset");
                break;
            }
        }

        //Load latitude and longitude if present
        //Strict mode to fail if next key doesn't match, instead of reading whole file
        flipper_format_set_strict_mode(fff_data_file, true);
        //Save position and seek instead of rewinding whole file when keys aren't found
        Stream* fff_raw_stream = flipper_format_get_raw_stream(fff_data_file);
        size_t pos_before_lat_lon = stream_tell(fff_raw_stream);
        if(!flipper_format_read_float(fff_data_file, "Lat", (float*)&temp_lat, 1) ||
           !flipper_format_read_float(fff_data_file, "Lon", (float*)&temp_lon, 1)) {
            stream_seek(fff_raw_stream, pos_before_lat_lon, StreamOffsetFromStart);
            //Fallback to older keys "Latitute", "Longitude"
            if(!flipper_format_read_float(fff_data_file, "Latitute", (float*)&temp_lat, 1) ||
               !flipper_format_read_float(fff_data_file, "Longitude", (float*)&temp_lon, 1)) {
                FURI_LOG_W(TAG, "Missing Lat and Lon (optional)");
                stream_seek(fff_raw_stream, pos_before_lat_lon, StreamOffsetFromStart);
            }
        }
        flipper_format_set_strict_mode(fff_data_file, false);

        //Avoid null island when reading
        if(temp_lat == (float)0.0 && temp_lon == (float)0.0) {
            temp_lat = NAN;
            temp_lon = NAN;
        }

        size_t preset_index =
            subghz_setting_get_inx_preset_by_name(setting, furi_string_get_cstr(temp_str));

        //Edit TX power, if necessary.
        uint8_t* preset_data = subghz_setting_get_preset_data(setting, preset_index);
        size_t preset_data_size = subghz_setting_get_preset_data_size(setting, preset_index);
        subghz_wardriving_txrx_set_tx_power(preset_data, preset_data_size, subghz->tx_power);

        //Set the Updated Preset.
        subghz_wardriving_txrx_set_preset(
            subghz->txrx,
            furi_string_get_cstr(temp_str),
            temp_data32,
            temp_lat,
            temp_lon,
            preset_data,
            preset_data_size);

        //Load protocol
        if(!flipper_format_read_string(fff_data_file, "Protocol", temp_str)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }

        FlipperFormat* fff_data = subghz_wardriving_txrx_get_fff_data(subghz->txrx);
        if(!strcmp(furi_string_get_cstr(temp_str), "RAW")) {
            //if RAW
            subghz->load_type_file = SubGhzLoadTypeFileRaw;
            subghz_protocol_raw_gen_fff_data(
                fff_data, file_path, subghz_wardriving_txrx_radio_device_get_name(subghz->txrx));
        } else {
            subghz->load_type_file = SubGhzLoadTypeFileKey;
            stream_copy_full(
                flipper_format_get_raw_stream(fff_data_file),
                flipper_format_get_raw_stream(fff_data));
        }

        if(subghz_wardriving_txrx_load_decoder_by_name_protocol(
               subghz->txrx, furi_string_get_cstr(temp_str))) {
            SubGhzProtocolStatus status = subghz_protocol_decoder_base_deserialize(
                subghz_wardriving_txrx_get_decoder(subghz->txrx), fff_data);
            if(status != SubGhzProtocolStatusOk) {
                load_key_state = SubGhzLoadKeyStateProtocolDescriptionErr;
                break;
            }
        } else {
            FURI_LOG_E(TAG, "Protocol not found");
            break;
        }

        load_key_state = SubGhzLoadKeyStateOK;
    } while(0);

    furi_string_free(temp_str);
    flipper_format_free(fff_data_file);
    furi_record_close(RECORD_STORAGE);

    switch(load_key_state) {
    case SubGhzLoadKeyStateParseErr:
        if(show_dialog) {
            dialog_message_show_storage_error(subghz->dialogs, "Cannot parse\nfile");
        }
        return false;
    case SubGhzLoadKeyStateProtocolDescriptionErr:
        if(show_dialog) {
            dialog_message_show_storage_error(
                subghz->dialogs, "Error in protocol\nparameters\ndescription");
        }
        return false;

    case SubGhzLoadKeyStateUnsuportedFreq:
        if(show_dialog) {
            subghz_dialog_message_freq_error(subghz, false);
        }
        return false;

    case SubGhzLoadKeyStateOnlyRx:
        if(show_dialog) {
            subghz_dialog_message_freq_error(subghz, true);
        }
        return false;

    case SubGhzLoadKeyStateOK:
        return true;

    default:
        furi_crash("SubGhz: Unknown load_key_state.");
        return false;
    }
}

SubGhzLoadTypeFile subghz_get_load_type_file(SubGhz* subghz) {
    furi_assert(subghz);
    return subghz->load_type_file;
}

bool subghz_get_next_name_file(SubGhz* subghz, uint8_t max_len) {
    furi_assert(subghz);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FuriString* temp_str = furi_string_alloc();
    FuriString* file_name = furi_string_alloc();
    FuriString* file_path = furi_string_alloc();

    bool res = false;

    if(subghz_path_is_file(subghz->file_path)) {
        //get the name of the next free file
        path_extract_filename(subghz->file_path, file_name, true);
        path_extract_dirname(furi_string_get_cstr(subghz->file_path), file_path);

        storage_get_next_filename(
            storage,
            furi_string_get_cstr(file_path),
            furi_string_get_cstr(file_name),
            SUBGHZ_APP_FILENAME_EXTENSION,
            file_name,
            max_len);

        furi_string_printf(
            temp_str,
            "%s/%s%s",
            furi_string_get_cstr(file_path),
            furi_string_get_cstr(file_name),
            SUBGHZ_APP_FILENAME_EXTENSION);
        furi_string_set(subghz->file_path, temp_str);
        res = true;
    }

    furi_string_free(temp_str);
    furi_string_free(file_path);
    furi_string_free(file_name);
    furi_record_close(RECORD_STORAGE);

    return res;
}

// Everything up to the protocol, the position if there is one, and the rest. The loader of this
// app expects it in that place, other apps skip the lines they do not know
static bool subghz_write_signal(
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    Storage* storage,
    const char* path) {
    Stream* signal = flipper_format_get_raw_stream(flipper_format);
    FuriString* position = furi_string_alloc();
    size_t head = 0;

    if(subghz_geo_is_known(point) && flipper_format_rewind(flipper_format) &&
       flipper_format_read_string(flipper_format, "Protocol", position) &&
       stream_seek_to_char(signal, '\n', StreamDirectionBackward)) {
        head = stream_tell(signal) + 1;
        furi_string_printf(
            position, "Lat: %f\nLon: %f\n", (double)point.latitude, (double)point.longitude);
    } else {
        furi_string_reset(position);
    }
    const size_t tail = stream_size(signal) - head;

    Stream* file = file_stream_alloc(storage);
    bool written = file_stream_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                   stream_rewind(signal) && (stream_copy(signal, file, head) == head) &&
                   (stream_write_string(file, position) == furi_string_size(position)) &&
                   (stream_copy(signal, file, tail) == tail);
    // Closing writes what is left, so a full card can show only here
    written = file_stream_close(file) && written;
    stream_free(file);
    furi_string_free(position);
    return written;
}

bool subghz_save_protocol_to_file(
    SubGhz* subghz,
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    const char* dev_file_name) {
    furi_assert(subghz);
    furi_assert(flipper_format);
    furi_assert(dev_file_name);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FuriString* file_dir = furi_string_alloc();
    path_extract_dirname(dev_file_name, file_dir);

    //removing additional fields
    flipper_format_delete_key(flipper_format, "Repeat");
    //flipper_format_delete_key(flipper_format, "Manufacture");

    bool saved = false;
    // Create subghz folder directory if necessary
    if(storage_simply_mkdir(storage, furi_string_get_cstr(file_dir))) {
        saved = subghz_write_signal(flipper_format, point, storage, dev_file_name);
        // Half a signal is worse than none: it looks saved
        if(!saved) storage_simply_remove(storage, dev_file_name);
    }

    furi_string_free(file_dir);
    furi_record_close(RECORD_STORAGE);
    return saved;
}

bool subghz_save_history_item(SubGhz* subghz, uint16_t idx, const char* folder) {
    furi_assert(subghz);
    char file[SUBGHZ_MAX_LEN_NAME] = {0};
    const char* prefix = subghz->last_settings->protocol_file_names ?
                             subghz_wardriving_history_get_protocol_name(subghz->history, idx) :
                             SUBGHZ_APP_FILENAME_PREFIX;
    DateTime time = subghz_wardriving_history_get_datetime(subghz->history, idx);
    name_generator_make_detailed_datetime(file, sizeof(file), prefix, &time);

    // One that is not taken
    const char* extension = SUBGHZ_APP_FILENAME_EXTENSION;
    FuriString* path = furi_string_alloc();
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_get_next_filename(storage, folder, file, extension, path, sizeof(file));
    furi_record_close(RECORD_STORAGE);
    strlcpy(file, furi_string_get_cstr(path), sizeof(file));
    furi_string_printf(path, "%s/%s%s", folder, file, extension);

    const bool saved = subghz_save_protocol_to_file(
        subghz,
        subghz_wardriving_history_get_raw_data(subghz->history, idx),
        subghz_wardriving_history_get_point(subghz->history, idx),
        furi_string_get_cstr(path));
    furi_string_free(path);
    subghz_wardriving_history_set_save_state(
        subghz->history, idx, saved ? SubGhzSaveStateSaved : SubGhzSaveStateFailed);
    return saved;
}

void subghz_save_to_file(void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    // The loaded file has its position in the text
    if(subghz_path_is_file(subghz->file_path) &&
       !subghz_save_protocol_to_file(
           subghz,
           subghz_wardriving_txrx_get_fff_data(subghz->txrx),
           SUBGHZ_GEO_NONE,
           furi_string_get_cstr(subghz->file_path))) {
        notification_message(subghz->notifications, &sequence_error);
    }
}

bool subghz_load_protocol_from_file(SubGhz* subghz) {
    furi_assert(subghz);

    FuriString* file_path = furi_string_alloc();

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(
        &browser_options, SUBGHZ_APP_FILENAME_EXTENSION, &I_sub1_10px);
    browser_options.base_path = SUBGHZ_WARDR_APP_FOLDER;

    // The browser walks the whole folder and spins up its own worker thread, so
    // give it the RX pipeline's heap for the duration. subghz_key_load() below
    // brings the pipeline back up on its own.
    subghz_wardriving_txrx_rx_pipeline_release(subghz->txrx);

    // Input events and views are managed by file_select
    bool res = dialog_file_browser_show(
        subghz->dialogs, subghz->file_path, subghz->file_path, &browser_options);

    if(res) {
        res = subghz_key_load(subghz, furi_string_get_cstr(subghz->file_path), true);
    }

    furi_string_free(file_path);

    return res;
}

bool subghz_rename_file(SubGhz* subghz) {
    furi_assert(subghz);
    bool ret = true;

    Storage* storage = furi_record_open(RECORD_STORAGE);

    if(furi_string_cmp(subghz->file_path_tmp, subghz->file_path)) {
        FS_Error fs_result = storage_common_rename(
            storage,
            furi_string_get_cstr(subghz->file_path_tmp),
            furi_string_get_cstr(subghz->file_path));

        if(fs_result != FSE_OK) {
            dialog_message_show_storage_error(subghz->dialogs, "Cannot rename\n file/directory");
            ret = false;
        }
    }
    furi_record_close(RECORD_STORAGE);

    return ret;
}

bool subghz_file_available(SubGhz* subghz) {
    furi_assert(subghz);
    bool ret = true;
    Storage* storage = furi_record_open(RECORD_STORAGE);

    FS_Error fs_result =
        storage_common_stat(storage, furi_string_get_cstr(subghz->file_path), NULL);

    if(fs_result != FSE_OK) {
        dialog_message_show_storage_error(subghz->dialogs, "File not available\n file/directory");
        ret = false;
    }

    furi_record_close(RECORD_STORAGE);
    return ret;
}

bool subghz_delete_file(SubGhz* subghz) {
    furi_assert(subghz);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool result = storage_simply_remove(storage, furi_string_get_cstr(subghz->file_path_tmp));
    furi_record_close(RECORD_STORAGE);

    subghz_file_name_clear(subghz);

    return result;
}

void subghz_file_name_clear(SubGhz* subghz) {
    furi_assert(subghz);
    furi_string_set(subghz->file_path, SUBGHZ_WARDR_APP_FOLDER);
    furi_string_reset(subghz->file_path_tmp);
}

bool subghz_path_is_file(FuriString* path) {
    return furi_string_end_with(path, SUBGHZ_APP_FILENAME_EXTENSION);
}

void subghz_lock(SubGhz* subghz) {
    furi_assert(subghz);
    subghz->lock = SubGhzLockOn;
}

void subghz_unlock(SubGhz* subghz) {
    furi_assert(subghz);
    subghz->lock = SubGhzLockOff;
}

bool subghz_is_locked(SubGhz* subghz) {
    furi_assert(subghz);
    return subghz->lock == SubGhzLockOn;
}

void subghz_rx_key_state_set(SubGhz* subghz, SubGhzRxKeyState state) {
    furi_assert(subghz);
    subghz->rx_key_state = state;
}

SubGhzRxKeyState subghz_rx_key_state_get(SubGhz* subghz) {
    furi_assert(subghz);
    return subghz->rx_key_state;
}
