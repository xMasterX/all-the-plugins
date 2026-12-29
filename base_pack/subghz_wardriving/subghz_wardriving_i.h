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

#include "helpers/subghz_wardriving_txrx.h"
#include "helpers/subghz_wardriving_gps.h"

#define SUBGHZ_MAX_LEN_NAME    64
#define SUBGHZ_MEASURE_LOADING false

#define SUBGHZ_RAW_THRESHOLD_MIN (-90.0f)

#define SUBGHZ_WARDR_APP_FOLDER EXT_PATH("subghz/wardriving")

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

    SubGhzLastSettings* last_settings;
    // The list of the Sub-GHz app, with a switch of our own in last_settings
    SubGhzIgnoreList* ignore_list;

    SubGhzLock lock;

    SubGhzRxKeyState rx_key_state;

    // A decoded signal arrives on the radio worker thread, while the app's own thread shows,
    // sends, saves and deletes from the same list. Hold it around every use of the history and
    // around replacing gps, or stop RX first. Never while RX is started or stopped: that waits
    // for the worker
    FuriMutex* history_mutex;
    SubGhzHistory* history;
    // The signal that is open or being sent, 0 for none. New ones never push it out
    uint16_t open_id;

    // No room at the last status update. The answer moves with the heap, so asking again for the
    // LED could contradict the screen
    bool history_full;
    SubGhzGPS* gps;

    // Of the opened file
    SubGhzGeoPoint file_point;

    FuriTimer* timer;
};

/** Send a signal with the preset that is set, until subghz_signal_release(). If that fails, the scene
 * NotSent opens and says why */
bool subghz_tx_start(SubGhz* subghz, FlipperFormat* flipper_format);

/** Is the radio still sending? Blinks for as long as it does. Call it on every tick */
bool subghz_tx_is_running(SubGhz* subghz);

/** Why a signal was not sent, a word or two */
const char* subghz_tx_error_text(SubGhzTxRxStartTxState state);

/** Custom events of the shared view */
void subghz_panel_callback(void* context, uint32_t event);

/** "433.92" */
void subghz_format_frequency(uint32_t frequency, char* out, size_t size);

/** The frequency and the modulation as the info of the screen, "433.92 AM" */
void subghz_panel_set_radio(SubGhzPanelModel* model, const SubGhzRadioPreset* preset);

/** Title and text of a signal, from the decoder it is loaded into */
void subghz_panel_set_signal(SubGhz* subghz, SubGhzPanelModel* model);

void subghz_panel_set_gps(SubGhz* subghz, SubGhzPanelModel* model);

/** Load the open signal into its decoder. Called with history_mutex held or RX stopped
 *
 * @param idx  set to its place in the history
 */
bool subghz_signal_load(SubGhz* subghz, uint16_t* idx);

/** Set the radio to what a signal of the list was received with. Called with RX stopped */
void subghz_signal_tune(SubGhz* subghz, uint16_t idx);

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

/** Go on with the radio inside if the module is gone while it receives: that reads back as a steady
 * signal level, so nothing else would tell. Called on every tick */
void subghz_radio_tick(SubGhz* subghz);

/** The LED and the next frequency. Receiving goes on behind the screens that are opened from Read.
 * Called on every tick, does nothing while the radio is off or sends */
void subghz_rx_tick(SubGhz* subghz);

SubGhzGpsReport subghz_gps_get_report(SubGhz* subghz);

/** Restart GPS if its settings changed */
void subghz_gps_reload(SubGhz* subghz);

/** Set by the user, or needed by the repeater: it repeats what no decoder knows as well */
bool subghz_bin_raw_is_on(SubGhz* subghz);

/** Decode what is set. Call it after a change of Bin RAW or of the repeater */
void subghz_filter_apply(SubGhz* subghz);

/** A row of settings that shows texts[index]. NULL if the caller sets the text */
VariableItem* subghz_row_add(
    SubGhz* subghz,
    const char* label,
    uint8_t count,
    VariableItemChangeCallback callback,
    uint8_t index,
    const char* const* texts);

/** A row for one bool, OFF or ON */
VariableItem* subghz_row_add_switch(SubGhz* subghz, const char* label, bool* value);

/** Write the settings, and say so if that fails */
void subghz_settings_save(SubGhz* subghz);

bool subghz_key_load(SubGhz* subghz, const char* file_path);
bool subghz_save_protocol_to_file(
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    const char* dev_file_name);

/** What the name of a new file starts with. Called with history_mutex held or RX stopped */
const char* subghz_file_name_prefix(SubGhz* subghz, uint16_t idx);

/** "Telcoma/Cardin EDGE" would be a file in another folder */
void subghz_file_name_clean(char* name);

/** Save a signal of the list under a name made from its time. Called with history_mutex held */
bool subghz_save_history_item(SubGhz* subghz, uint16_t idx, const char* folder);

/** Write the signals that wait for it. Called on every tick */
void subghz_autosave(SubGhz* subghz);
bool subghz_load_protocol_from_file(SubGhz* subghz);
bool subghz_rename_file(SubGhz* subghz);
bool subghz_delete_file(SubGhz* subghz);
void subghz_file_name_clear(SubGhz* subghz);
bool subghz_path_is_file(FuriString* path);

void subghz_lock(SubGhz* subghz);
void subghz_unlock(SubGhz* subghz);
bool subghz_is_locked(SubGhz* subghz);

void subghz_rx_key_state_set(SubGhz* subghz, SubGhzRxKeyState state);
SubGhzRxKeyState subghz_rx_key_state_get(SubGhz* subghz);

extern const NotificationSequence subghz_sequence_rx;
extern const NotificationSequence subghz_sequence_rx_locked;
