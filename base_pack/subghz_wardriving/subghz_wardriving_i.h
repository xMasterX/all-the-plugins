#pragma once

#include "helpers/subghz_wardriving_types.h"
#include <lib/subghz/types.h>
#include "subghz_wardriving.h"
#include "views/receiver.h"
#include "views/panel.h"
#include "views/screens.h"

#include <gui/gui.h>
#include <assets_icons.h>
#include <dialogs/dialogs.h>
#include <gui/scene_manager.h>
#include <notification/notification_messages.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/popup.h>
#include <gui/modules/text_input.h>

#include "scenes/subghz_wardriving_scene.h"
#include <lib/subghz/subghz_worker.h>
#include <lib/subghz/subghz_file_encoder_worker.h>
#include <lib/subghz/subghz_ignore_list.h>
#include <lib/subghz/subghz_setting.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/transmitter.h>

#include "subghz_wardriving_history.h"
#include "subghz_wardriving_last_settings.h"

#include <gui/modules/variable_item_list.h>
#include <lib/toolbox/path.h>

#include <power/power_service/power.h>

#include "helpers/subghz_wardriving_threshold_rssi.h"

#include "helpers/subghz_wardriving_txrx.h"
#include "helpers/subghz_wardriving_gps.h"

#define SUBGHZ_MAX_LEN_NAME    64
#define SUBGHZ_MEASURE_LOADING false

#define SUBGHZ_RAW_THRESHOLD_MIN (-90.0f)

#define SUBGHZ_WARDR_APP_FOLDER EXT_PATH("subghz/wardriving")

#define SUBGHZ_RADIO_TEXT_SIZE 24

struct SubGhz {
    Gui* gui;
    NotificationApp* notifications;

    SubGhzWarDrivingTxRx* txrx;

    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;

    Popup* popup;
    TextInput* text_input;
    DialogsApp* dialogs;
    FuriString* file_path;
    FuriString* file_path_tmp;
    char file_name_tmp[SUBGHZ_MAX_LEN_NAME];
    SubGhzNotificationState state_notifications;

    SubGhzViewReceiver* subghz_receiver;
    SubGhzPanel* panel;
    VariableItemList* variable_item_list;
    bool save_datetime_set;
    DateTime save_datetime;

    SubGhzLastSettings* last_settings;
    // The list of the Sub-GHz app, with a switch of our own in last_settings
    SubGhzIgnoreList* ignore_list;

    SubGhzProtocolFlag filter;
    bool remove_duplicates;
    FuriString* error_str;
    // What the last send failed on, for the scene that says so
    SubGhzTxRxStartTxState not_sent;
    char not_sent_radio[SUBGHZ_RADIO_TEXT_SIZE];
    SubGhzLock lock;

    SubGhzThresholdRssi* threshold_rssi;
    SubGhzRxKeyState rx_key_state;

    // A decoded signal arrives on the radio worker thread, while the app's own thread shows,
    // sends, saves and deletes from the same list. Hold it around every use of the history and
    // around replacing gps. Never while RX is started or stopped: that waits for the worker
    FuriMutex* history_mutex;
    SubGhzHistory* history;
    // The signal that is open or being sent, 0 for none. New ones never push it out
    uint16_t open_id;

    // Whether the history had room, as of the last time the status bar was drawn. The
    // answer moves with the heap, so re-asking it somewhere else gives a different one and
    // the LED ends up saying the opposite of the bar. Decided once, read everywhere
    bool history_full;
    SubGhzGPS* gps;
    SubGhzRepeaterState repeater;
    bool repeater_bin_raw_was_off;

    SubGhzLoadTypeFile load_type_file;

    FuriTimer* timer;

    uint8_t tx_power;
};

void subghz_blink_start(SubGhz* subghz);
void subghz_blink_stop(SubGhz* subghz);

/** Send a signal with the preset that is set. If that fails, the scene that says why opens */
bool subghz_tx_start(SubGhz* subghz, FlipperFormat* flipper_format);

/** Custom events of the shared view */
void subghz_panel_callback(void* context, uint32_t event);

/** "433.92 AM" */
void subghz_format_radio(const SubGhzRadioPreset* preset, char* out);

/** Title and text of a signal, from the decoder it is loaded into */
void subghz_panel_set_signal(SubGhz* subghz, SubGhzPanelModel* model);

void subghz_panel_set_gps(SubGhz* subghz, SubGhzPanelModel* model);

/** Load the open signal into its decoder. Called with history_mutex held or RX stopped
 *
 * @param idx  set to its place in the history
 */
bool subghz_signal_load(SubGhz* subghz, uint16_t* idx);

/** Send the open signal until subghz_signal_release(), on its own frequency and modulation.
 * Receives again if that fails */
bool subghz_signal_send(SubGhz* subghz);

/** OK was let go: the signal is sent to its end, subghz_signal_sending() tells when that is */
void subghz_signal_release(SubGhz* subghz);

/** Call on every tick. Receives again once everything is sent
 *
 * @return true for as long as the radio sends
 */
bool subghz_signal_sending(SubGhz* subghz);

/** Stop at once, wherever the signal is, and receive again */
void subghz_signal_stop(SubGhz* subghz);

/** Receive on the frequency and modulation set for Read, not those of the last opened signal */
void subghz_rx_restart(SubGhz* subghz);

/** What receiving needs on every tick while a signal is open: the LED and the next frequency */
void subghz_rx_tick(SubGhz* subghz);

/** The LED while receiving. Green: signals get a position, red: they do not, cyan: GPS is off */
void subghz_rx_blink(SubGhz* subghz);

SubGhzGpsReport subghz_gps_get_report(SubGhz* subghz);

/** Restart GPS if its settings changed */
void subghz_gps_reload(SubGhz* subghz);
void subghz_dialog_message_freq_error(SubGhz* subghz, bool only_rx);

bool subghz_key_load(SubGhz* subghz, const char* file_path, bool show_dialog);
bool subghz_get_next_name_file(SubGhz* subghz, uint8_t max_len);
bool subghz_save_protocol_to_file(
    SubGhz* subghz,
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    const char* dev_file_name);
/** Save a signal of the list under a name made from its time. Called with history_mutex held */
bool subghz_save_history_item(SubGhz* subghz, uint16_t idx, const char* folder);
void subghz_save_to_file(void* context);
bool subghz_load_protocol_from_file(SubGhz* subghz);
bool subghz_rename_file(SubGhz* subghz);
bool subghz_file_available(SubGhz* subghz);
bool subghz_delete_file(SubGhz* subghz);
void subghz_file_name_clear(SubGhz* subghz);
bool subghz_path_is_file(FuriString* path);
SubGhzLoadTypeFile subghz_get_load_type_file(SubGhz* subghz);

void subghz_lock(SubGhz* subghz);
void subghz_unlock(SubGhz* subghz);
bool subghz_is_locked(SubGhz* subghz);

void subghz_rx_key_state_set(SubGhz* subghz, SubGhzRxKeyState state);
SubGhzRxKeyState subghz_rx_key_state_get(SubGhz* subghz);

extern const NotificationSequence subghz_sequence_rx;
extern const NotificationSequence subghz_sequence_rx_locked;
