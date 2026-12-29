#include "../subghz_wardriving_i.h"
#include <dolphin/dolphin.h>
#include <lib/subghz/protocols/bin_raw.h>
#include <toolbox/name_generator.h>

#define TAG "SubGhzWarDrivingSceneReceiver"

const NotificationSequence subghz_sequence_rx = {
    &message_green_255,

    &message_display_backlight_on,

    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,

    &message_delay_50,
    NULL,
};

const NotificationSequence subghz_sequence_rx_locked = {
    &message_green_255,

    &message_display_backlight_on,

    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,

    &message_delay_500,

    &message_display_backlight_off,
    NULL,
};

const NotificationSequence subghz_sequence_tx_beep = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_50,
    NULL,
};

// Called with history_mutex held
static void subghz_scene_receiver_update_statusbar(void* context) {
    SubGhz* subghz = context;
    FuriString* history_stat_str = furi_string_alloc();
    const bool show_sats = subghz->gps && furi_hal_rtc_get_timestamp() % 2;
    // The oldest signal makes room, so with that setting on the list never reads as full
    const SubGhzHistoryRoom room = subghz->last_settings->delete_old_signals ?
                                       SubGhzHistoryRoomLeft :
                                       subghz_wardriving_history_get_room(subghz->history);
    subghz->history_full = room != SubGhzHistoryRoomLeft;
    if(subghz->history_full) {
        furi_string_set(
            history_stat_str,
            (room == SubGhzHistoryRoomNoRow) ? "History is FULL" : "Memory is FULL");
    } else if(show_sats) {
        furi_string_printf(
            history_stat_str, "%d", MAX(subghz_gps_get_report(subghz).satellites, 0));
    } else {
        furi_string_printf(
            history_stat_str, "%02u", subghz_wardriving_history_get_last_index(subghz->history));
    }
    if(!subghz->history_full) {
        FuriString* frequency_str = furi_string_alloc();
        FuriString* modulation_str = furi_string_alloc();

#ifdef SUBGHZ_EXT_PRESET_NAME
        if(subghz_wardriving_history_get_last_index(subghz->history) > 0) {
            subghz_wardriving_txrx_get_frequency_and_modulation(
                subghz->txrx, frequency_str, modulation_str, false);
        } else {
            FuriString* temp_str = furi_string_alloc();

            subghz_wardriving_txrx_get_frequency_and_modulation(
                subghz->txrx, frequency_str, temp_str, true);
            furi_string_printf(
                modulation_str,
                "%s        Mod: %s",
                (subghz_wardriving_txrx_radio_device_get(subghz->txrx) ==
                 SubGhzRadioDeviceTypeInternal) ?
                    "Int" :
                    "Ext",
                furi_string_get_cstr(temp_str));
            furi_string_free(temp_str);
        }
#else
        subghz_wardriving_txrx_get_frequency_and_modulation(
            subghz->txrx, frequency_str, modulation_str, false);
#endif

        subghz_view_receiver_add_data_statusbar(
            subghz->subghz_receiver,
            furi_string_get_cstr(frequency_str),
            furi_string_get_cstr(modulation_str),
            furi_string_get_cstr(history_stat_str),
            subghz_wardriving_txrx_hopper_get_state(subghz->txrx) != SubGhzHopperStateOFF,
            READ_BIT(subghz->filter, SubGhzProtocolFlag_BinRAW) > 0,
            show_sats,
            subghz->repeater);

        furi_string_free(frequency_str);
        furi_string_free(modulation_str);
    } else {
        subghz_view_receiver_add_data_statusbar(
            subghz->subghz_receiver,
            "",
            "",
            furi_string_get_cstr(history_stat_str),
            subghz_wardriving_txrx_hopper_get_state(subghz->txrx) != SubGhzHopperStateOFF,
            READ_BIT(subghz->filter, SubGhzProtocolFlag_BinRAW) > 0,
            show_sats,
            subghz->repeater);
    }
    furi_string_free(history_stat_str);

    subghz_view_receiver_set_radio_device_type(
        subghz->subghz_receiver, subghz_wardriving_txrx_radio_device_get(subghz->txrx));
}

void subghz_scene_receiver_callback(SubGhzCustomEvent event, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

void repeater_stop_callback(void* context) {
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventViewRepeaterStop);
}

// Drop the oldest signals until the incoming one fits, one at a time for as long as that gets
// closer to room. While plain heap is what is short it always does. Once a wide enough block is
// what is missing it only does when freed records merge, and a run of small ones never will, so
// the loop stops there rather than empty the list for nothing.
// Called with history_mutex held
static void subghz_scene_receiver_delete_old_signals(SubGhz* subghz, uint8_t type) {
    size_t widest = 0;
    bool deleted = false;
    while(subghz_wardriving_history_full(subghz->history, type)) {
        // The open signal is the one that Send and Save act on, so the next one goes instead
        const uint16_t count = subghz_wardriving_history_get_last_index(subghz->history);
        const uint16_t drop =
            (count && (subghz_wardriving_history_get_id(subghz->history, 0) == subghz->open_id)) ?
                1 :
                0;
        if(drop >= count) break;

        const size_t free_block = memmgr_heap_get_max_free_block();
        if(deleted && (free_block <= widest) &&
           !subghz_wardriving_history_needs_heap(subghz->history, type)) {
            break;
        }
        widest = free_block;
        subghz_wardriving_history_delete_item(subghz->history, drop);
        deleted = true;
    }
}

// Called with history_mutex held
static void subghz_scene_receiver_store(SubGhz* subghz, SubGhzProtocolDecoderBase* decoder_base) {
    SubGhzHistory* history = subghz->history;
    // Before anything is deleted for it: all the frames of one press get here
    if(subghz_wardriving_history_is_echo(history, decoder_base)) return;

    const bool ring = subghz->last_settings->delete_old_signals;
    const bool repeater = subghz->repeater != SubGhzRepeaterStateOff;
    const uint8_t type = decoder_base->protocol->type;
    const SubGhzGeoPoint here = subghz_gps_get_report(subghz).here;
    SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    bool stored = subghz->remove_duplicates && !repeater &&
                  subghz_wardriving_history_merge(history, decoder_base, &preset, here);
    if(!stored) {
        if(ring) subghz_scene_receiver_delete_old_signals(subghz, type);
        stored = subghz_wardriving_history_add_to_history(history, decoder_base, &preset, here);
    }

    if(stored && repeater) {
        // Not shown, only sent once more
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventViewRepeaterStart);
        return;
    }

    if(stored && subghz->last_settings->autosave &&
       (decoder_base->protocol->flag & SubGhzProtocolFlag_Save)) {
        // Queued, not written: the card would hold the decoder thread
        subghz_wardriving_history_set_save_state(
            history, subghz_wardriving_history_get_last_index(history) - 1, SubGhzSaveStateQueued);
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventViewReceiverAutosave);
    }

    subghz_view_receiver_set_rows(subghz->subghz_receiver, history);
    subghz_scene_receiver_update_statusbar(subghz);

    // Every signal that is lost buzzes, and so does the one that takes the last room. While
    // nothing more fits, the LED must not look like receiving. With old signals being deleted
    // the next one may well fit
    const bool full = subghz->history_full;
    if(!stored || full) notification_message(subghz->notifications, &sequence_error);
    if(full) {
        subghz->state_notifications = SubGhzNotificationStateIDLE;
    } else if(stored) {
        subghz->state_notifications = SubGhzNotificationStateRxDone;
    }
}

static void subghz_scene_add_to_history_callback(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    furi_assert(context);
    SubGhz* subghz = context;

    // The check can be moved to /lib/subghz/receiver.c, but may result in false positives
    if(subghz->last_settings->ignore_list_on &&
       subghz_ignore_list_get(subghz->ignore_list, decoder_base->protocol)) {
        FURI_LOG_D(TAG, "%s protocol ignored", decoder_base->protocol->name);
        // Bin RAW is recording the same signal and would list it, or repeat it. Only that
        // decoder is reset, the others may be halfway through a signal that is not ignored
        SubGhzProtocolDecoderBase* bin_raw =
            subghz_receiver_search_decoder_base_by_name(receiver, SUBGHZ_PROTOCOL_BIN_RAW_NAME);
        if(bin_raw) bin_raw->protocol->decoder->reset(bin_raw);
        return;
    }

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_scene_receiver_store(subghz, decoder_base);
    furi_mutex_release(subghz->history_mutex);
    subghz_receiver_reset(receiver);
}

void subghz_scene_receiver_on_enter(void* context) {
    SubGhz* subghz = context;

    if(subghz_rx_key_state_get(subghz) == SubGhzRxKeyStateIDLE) {
        subghz_gps_reload(subghz);

        subghz->filter = subghz->last_settings->filter;
        subghz_wardriving_txrx_receiver_set_filter(subghz->txrx, subghz->filter);
        subghz->tx_power = subghz->last_settings->tx_power;

        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        subghz_wardriving_history_reset(subghz->history);
        furi_mutex_release(subghz->history_mutex);
        subghz_rx_key_state_set(subghz, SubGhzRxKeyStateStart);
    }

    subghz_view_receiver_set_mode(subghz->subghz_receiver, SubGhzViewReceiverModeLive);

    // RX can still be running here, when this scene is returned to from a signal or from Config
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
    if(subghz->open_id) {
        subghz_view_receiver_set_selected(subghz->subghz_receiver, subghz->open_id);
        subghz->open_id = 0;
    }
    furi_mutex_release(subghz->history_mutex);

    subghz_view_receiver_set_callback(
        subghz->subghz_receiver, subghz_scene_receiver_callback, subghz);
    subghz_wardriving_txrx_set_rx_callback(
        subghz->txrx, subghz_scene_add_to_history_callback, subghz);

    // Check if hopping was enabled
    if(subghz->last_settings->enable_hopping) {
        subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateRunning);
    } else {
        subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
    }

    // Check if Sound was enabled, and restart the Speaker.
    subghz_wardriving_txrx_speaker_set_state(
        subghz->txrx,
        subghz->last_settings->enable_sound ? SubGhzSpeakerStateEnable :
                                              SubGhzSpeakerStateShutdown);

    //Set up a timer for the repeater (recycled favorites timeout TX timer!).
    if(!subghz->timer)
        subghz->timer = furi_timer_alloc(repeater_stop_callback, FuriTimerTypeOnce, subghz);

    //Remember if the repeater was loaded, and do cleanups we need.
    subghz->repeater = subghz->last_settings->repeater_state;

    //Did the user set BinRAW or me?
    if(subghz->repeater != SubGhzRepeaterStateOff) {
        //User had BinRAW on if the last settings had BinRAW on, if not, repeater is on, and BinRAW goes on, but State CHanged is false!
        subghz->repeater_bin_raw_was_off =
            (subghz->last_settings->filter & SubGhzProtocolFlag_BinRAW) == 0;
        if((subghz->filter & SubGhzProtocolFlag_BinRAW) == 0) {
            subghz->filter = SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_BinRAW;
            subghz_wardriving_txrx_receiver_set_filter(subghz->txrx, subghz->filter);
        }
    } else {
        subghz->repeater_bin_raw_was_off = false;
    }

    subghz_rx_restart(subghz);

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    // Measures the list, and only then is it known to be full
    subghz_scene_receiver_update_statusbar(subghz);
    subghz->state_notifications = subghz->history_full ? SubGhzNotificationStateIDLE :
                                                         SubGhzNotificationStateRx;
    furi_mutex_release(subghz->history_mutex);

    // Signals that came in while another screen was open are still waiting
    view_dispatcher_send_custom_event(
        subghz->view_dispatcher, SubGhzCustomEventViewReceiverAutosave);

    subghz_view_receiver_set_lock(subghz->subghz_receiver, subghz_is_locked(subghz));

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdReceiver);
}

static bool subghz_scene_receiver_autosave_item(SubGhz* subghz, uint16_t idx) {
    const SubGhzProtocol* protocol = subghz_wardriving_history_get_protocol(subghz->history, idx);
    // File name
    char file[SUBGHZ_MAX_LEN_NAME] = {0};
    const char* suf = subghz->last_settings->protocol_file_names ? protocol->name :
                                                                   SUBGHZ_APP_FILENAME_PREFIX;
    DateTime time = subghz_wardriving_history_get_datetime(subghz->history, idx);
    name_generator_make_detailed_datetime(file, sizeof(file), suf, &time);
    // Find non-existent path
    const char* dir = SUBGHZ_WARDR_APP_FOLDER "/autosaved";
    const char* ext = SUBGHZ_APP_FILENAME_EXTENSION;
    FuriString* path = furi_string_alloc();
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_get_next_filename(storage, dir, file, ext, path, sizeof(file));
    furi_record_close(RECORD_STORAGE);
    strlcpy(file, furi_string_get_cstr(path), sizeof(file));
    furi_string_printf(path, "%s/%s%s", dir, file, ext);
    // Save
    const bool saved = subghz_save_protocol_to_file(
        subghz,
        subghz_wardriving_history_get_raw_data(subghz->history, idx),
        subghz_wardriving_history_get_point(subghz->history, idx),
        furi_string_get_cstr(path));
    furi_string_free(path);
    return saved;
}

// Each signal is tried once, so a failing card cannot spin here
static void subghz_scene_receiver_autosave(SubGhz* subghz) {
    bool failed = false;
    bool found = true;
    while(found) {
        found = false;
        // Taken for one signal at a time, so that a new one gets in between
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        const uint16_t count = subghz_wardriving_history_get_last_index(subghz->history);
        for(uint16_t i = 0; (i < count) && !found; i++) {
            if(subghz_wardriving_history_get_save_state(subghz->history, i) !=
               SubGhzSaveStateQueued) {
                continue;
            }
            found = true;
            const bool saved = subghz_scene_receiver_autosave_item(subghz, i);
            subghz_wardriving_history_set_save_state(
                subghz->history, i, saved ? SubGhzSaveStateSaved : SubGhzSaveStateFailed);
            if(!saved) failed = true;
        }
        furi_mutex_release(subghz->history_mutex);
    }
    if(failed) notification_message(subghz->notifications, &sequence_error);
}

static void subghz_scene_receiver_repeater_stop(SubGhz* subghz) {
    if(subghz_rx_key_state_get(subghz) != SubGhzRxKeyStateTX) return;
    furi_timer_stop(subghz->timer);
    subghz_wardriving_txrx_stop(subghz->txrx);
    // The repeater keeps no signals
    subghz_wardriving_history_reset(subghz->history);
    subghz_rx_key_state_set(subghz, SubGhzRxKeyStateStart);
    subghz_rx_restart(subghz);
}

static void subghz_scene_receiver_leave(SubGhz* subghz) {
    // Stop CC1101 Rx
    subghz_scene_receiver_repeater_stop(subghz);
    subghz_signal_stop(subghz);
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz->state_notifications = SubGhzNotificationStateIDLE;
    subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
    subghz_wardriving_txrx_set_rx_callback(subghz->txrx, NULL, subghz);
    // The event of the last one may still be on its way, and nobody takes it after this
    subghz_scene_receiver_autosave(subghz);

    if(subghz_wardriving_history_get_last_index(subghz->history)) {
        subghz_rx_key_state_set(subghz, SubGhzRxKeyStateExit);
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNeedSaving);
    } else {
        subghz_rx_key_state_set(subghz, SubGhzRxKeyStateIDLE);
        subghz_wardriving_txrx_set_default_preset(subghz->txrx, subghz->last_settings->frequency);
        scene_manager_search_and_switch_to_previous_scene(subghz->scene_manager, SubGhzSceneStart);
    }
}

static void subghz_scene_receiver_repeater_start(SubGhz* subghz) {
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz_wardriving_txrx_hopper_pause(subghz->txrx);
    subghz_rx_key_state_set(subghz, SubGhzRxKeyStateTX);

    const uint16_t count = subghz_wardriving_history_get_last_index(subghz->history);
    if(count == 0) {
        // Two signals in a row, and the first has cleared the list
        subghz_scene_receiver_repeater_stop(subghz);
        return;
    }
    FlipperFormat* key_repeat_data =
        subghz_wardriving_history_get_raw_data(subghz->history, count - 1);

    uint32_t tmpTe = 300;
    if(!flipper_format_rewind(key_repeat_data)) {
        FURI_LOG_E(TAG, "Rewind error");
    } else if(!flipper_format_read_uint32(key_repeat_data, "TE", (uint32_t*)&tmpTe, 1)) {
        FURI_LOG_E(TAG, "Missing TE");
    }

    if(subghz_wardriving_txrx_tx_start(subghz->txrx, key_repeat_data) !=
       SubGhzTxRxStartTxStateOk) {
        notification_message(subghz->notifications, &sequence_error);
        subghz_scene_receiver_repeater_stop(subghz);
        return;
    }
    subghz->state_notifications = SubGhzNotificationStateTx;
    notification_message(subghz->notifications, &subghz_sequence_tx_beep);

    uint32_t repeatnormal = (tmpTe > 1000) ? 1 : 3;
    uint32_t repeat_time =
        ((subghz->repeater & SubGhzRepeaterStateOnLong) != 0)  ? 2 * repeatnormal * tmpTe :
        ((subghz->repeater & SubGhzRepeaterStateOnShort) != 0) ? 1 * tmpTe :
                                                                 repeatnormal * tmpTe;
    furi_timer_start(subghz->timer, repeat_time);
}

// From here on new signals can neither replace it nor push it out
static void subghz_scene_receiver_open_selected(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz->open_id = subghz_view_receiver_get_selected(subghz->subghz_receiver);
    furi_mutex_release(subghz->history_mutex);
}

bool subghz_scene_receiver_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeBack) {
        // A long Back is not taken by the view
        subghz_scene_receiver_leave(subghz);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case SubGhzCustomEventViewReceiverBack:
            subghz_scene_receiver_leave(subghz);
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverOK:
            // Show file info, scene: receiver_info
            subghz_scene_receiver_open_selected(subghz);
            if(subghz->open_id) {
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneReceiverInfo);
                dolphin_deed(DolphinDeedSubGhzReceiverInfo);
            }
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverAutosave:
            subghz_scene_receiver_autosave(subghz);
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverDeleteItem:
            consumed = true;
            // OK is held as well, and the signal under the cursor is the one being sent
            if(subghz->state_notifications == SubGhzNotificationStateTx) break;
            furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
            uint16_t idx;
            if(subghz_wardriving_history_find(
                   subghz->history,
                   subghz_view_receiver_get_selected(subghz->subghz_receiver),
                   &idx)) {
                subghz_wardriving_history_delete_item(subghz->history, idx);
                subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
                subghz_scene_receiver_update_statusbar(subghz);
                subghz->state_notifications = subghz->history_full ? SubGhzNotificationStateIDLE :
                                                                     SubGhzNotificationStateRx;
            }
            furi_mutex_release(subghz->history_mutex);
            break;
        case SubGhzCustomEventViewReceiverConfig:
            // Actually signals are received but SubGhzNotificationStateRx is not working inside Config Scene
            scene_manager_set_scene_state(
                subghz->scene_manager, SubGhzViewIdReceiver, SubGhzCustomEventManagerSet);
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneReceiverConfig);
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverOffDisplay:
            notification_message(subghz->notifications, &sequence_display_backlight_off);
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverUnlock:
            subghz_unlock(subghz);
            consumed = true;
            break;
        case SubGhzCustomEventViewRepeaterStart:
            subghz_scene_receiver_repeater_start(subghz);
            consumed = true;
            break;
        case SubGhzCustomEventViewRepeaterStop:
            subghz_scene_receiver_repeater_stop(subghz);
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverOKLong:
            subghz_scene_receiver_open_selected(subghz);
            if(subghz_signal_send(subghz)) {
                notification_message(subghz->notifications, &subghz_sequence_tx_beep);
            } else {
                subghz->open_id = 0;
            }
            consumed = true;
            break;
        case SubGhzCustomEventViewReceiverOKRelease:
            subghz_signal_release(subghz);
            consumed = true;
            break;
        default:
            break;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        if(subghz_rx_key_state_get(subghz) == SubGhzRxKeyStateTX) {
            notification_message(subghz->notifications, &sequence_blink_magenta_10);
            return consumed;
        }
        if(subghz_signal_sending(subghz)) return consumed;
        subghz->open_id = 0;

        subghz_wardriving_txrx_hopper_update(
            subghz->txrx, subghz->last_settings->hopping_threshold);
        // Taken after the hop above, never around it: a hop restarts RX
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        subghz_scene_receiver_update_statusbar(subghz);
        furi_mutex_release(subghz->history_mutex);

        SubGhzThresholdRssiData ret_rssi = subghz_threshold_get_rssi_data(
            subghz->threshold_rssi, subghz_wardriving_txrx_radio_device_get_rssi(subghz->txrx));
        subghz_receiver_rssi(subghz->subghz_receiver, ret_rssi.rssi);
        // Feeding it is what makes it take its 10k of capture buffers
        if(READ_BIT(subghz->filter, SubGhzProtocolFlag_BinRAW)) {
            subghz_protocol_decoder_bin_raw_data_input_rssi(
                (SubGhzProtocolDecoderBinRAW*)subghz_wardriving_txrx_get_decoder(subghz->txrx),
                ret_rssi.rssi);
        }

        switch(subghz->state_notifications) {
        case SubGhzNotificationStateRx:
            subghz_rx_blink(subghz);
            break;
        case SubGhzNotificationStateRxDone:
            if(!subghz_is_locked(subghz)) {
                notification_message(subghz->notifications, &subghz_sequence_rx);
            } else {
                notification_message(subghz->notifications, &subghz_sequence_rx_locked);
            }
            subghz->state_notifications = SubGhzNotificationStateRx;
            break;
        default:
            break;
        }
    }
    return consumed;
}

void subghz_scene_receiver_on_exit(void* context) {
    SubGhz* subghz = context;
    // Their end is only noticed in this scene. RX goes on behind the next one
    subghz_scene_receiver_repeater_stop(subghz);
    subghz_signal_stop(subghz);
}
