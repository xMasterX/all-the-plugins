#pragma once

#include <gui/view.h>
#include "../helpers/subghz_wardriving_types.h"
#include "../helpers/subghz_wardriving_custom_event.h"
#include "../subghz_wardriving_history.h"

typedef struct SubGhzViewReceiver SubGhzViewReceiver;

typedef void (*SubGhzViewReceiverCallback)(SubGhzCustomEvent event, void* context);

void subghz_view_receiver_set_mode(
    SubGhzViewReceiver* subghz_receiver,
    SubGhzViewReceiverMode mode);

void subghz_receiver_rssi(SubGhzViewReceiver* instance, float rssi);

void subghz_view_receiver_set_lock(SubGhzViewReceiver* subghz_receiver, bool keyboard);

void subghz_view_receiver_set_callback(
    SubGhzViewReceiver* subghz_receiver,
    SubGhzViewReceiverCallback callback,
    void* context);

SubGhzViewReceiver* subghz_view_receiver_alloc(void);

void subghz_view_receiver_free(SubGhzViewReceiver* subghz_receiver);

View* subghz_view_receiver_get_view(SubGhzViewReceiver* subghz_receiver);

void subghz_view_receiver_add_data_statusbar(
    SubGhzViewReceiver* subghz_receiver,
    const char* frequency_str,
    const char* preset_str,
    const char* history_stat_str,
    bool hopping_enabled,
    bool bin_raw_enabled,
    bool show_sats,
    SubGhzRepeaterState repeater_enabled);

void subghz_view_receiver_set_radio_device_type(
    SubGhzViewReceiver* subghz_receiver,
    SubGhzRadioDeviceType device_type);

void subghz_view_receiver_add_data_progress(
    SubGhzViewReceiver* subghz_receiver,
    const char* progress_str);

/** Show the signals of history. Call it after every change there, both under one lock */
void subghz_view_receiver_set_rows(SubGhzViewReceiver* subghz_receiver, SubGhzHistory* history);

/** Number of the signal under the cursor, see subghz_wardriving_history_get_id(). 0: empty list */
uint16_t subghz_view_receiver_get_selected(SubGhzViewReceiver* subghz_receiver);

void subghz_view_receiver_set_selected(SubGhzViewReceiver* subghz_receiver, uint16_t id);
