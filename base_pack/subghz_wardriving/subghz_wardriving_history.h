
#pragma once

#include <math.h>
#include <furi.h>
#include <furi_hal.h>
#include <lib/flipper_format/flipper_format.h>
#include <lib/subghz/types.h>
#include "helpers/subghz_wardriving_geo.h"

#define SUBGHZ_HISTORY_MAX 15

typedef struct SubGhzHistory SubGhzHistory;

typedef enum {
    SubGhzSaveStateNone, // only in the list
    SubGhzSaveStateQueued,
    SubGhzSaveStateSaved,
    SubGhzSaveStateFailed,
} SubGhzSaveState;

typedef enum {
    SubGhzHistoryRoomLeft,
    SubGhzHistoryRoomNoRow, // SUBGHZ_HISTORY_MAX signals
    SubGhzHistoryRoomNoMemory,
} SubGhzHistoryRoom;

/** Allocate SubGhzHistory
 * 
 * @return SubGhzHistory* 
 */
SubGhzHistory* subghz_wardriving_history_alloc(void);

/** Free SubGhzHistory
 * 
 * @param instance - SubGhzHistory instance
 */
void subghz_wardriving_history_free(SubGhzHistory* instance);

/** Clear history
 * 
 * @param instance - SubGhzHistory instance
 */
void subghz_wardriving_history_reset(SubGhzHistory* instance);

void subghz_wardriving_history_delete_item(SubGhzHistory* instance, uint16_t idx);

/** Number of history[idx] that stays the same while the list changes around it, never 0
 *
 * @param instance - SubGhzHistory instance
 * @param idx      - record index
 */
uint16_t subghz_wardriving_history_get_id(SubGhzHistory* instance, uint16_t idx);

/** Find the record with this number
 *
 * @param instance - SubGhzHistory instance
 * @param id       - from subghz_wardriving_history_get_id()
 * @param idx      - set to its index if it is still there
 * @return false if it was deleted
 */
bool subghz_wardriving_history_find(SubGhzHistory* instance, uint16_t id, uint16_t* idx);

/** Get protocol pointer to history[idx]
 * 
 * @param instance - SubGhzHistory instance
 * @param idx      - record index
 * @return proto   - protocol pointer
 */
const SubGhzProtocol*
    subghz_wardriving_history_get_protocol(SubGhzHistory* instance, uint16_t idx);

/** Get repeat count to history[idx]
 * 
 * @param instance  - SubGhzHistory instance
 * @param idx       - Record index
 * @return repeats  - uint16_t repeat count
*/
uint16_t subghz_wardriving_history_get_repeats(SubGhzHistory* instance, uint16_t idx);

SubGhzRadioPreset*
    subghz_wardriving_history_get_radio_preset(SubGhzHistory* instance, uint16_t idx);

/** Get history index write 
 * 
 * @param instance  - SubGhzHistory instance
 * @return idx      - current record index  
 */
uint16_t subghz_wardriving_history_get_item(SubGhzHistory* instance);

/** Get type protocol to history[idx]
 * 
 * @param instance  - SubGhzHistory instance
 * @param idx       - record index  
 * @return type      - type protocol  
 */
uint8_t subghz_wardriving_history_get_type_protocol(SubGhzHistory* instance, uint16_t idx);

/** Get name protocol to history[idx]
 * 
 * @param instance  - SubGhzHistory instance
 * @param idx       - record index  
 * @return name      - const char* name protocol  
 */
const char* subghz_wardriving_history_get_protocol_name(SubGhzHistory* instance, uint16_t idx);

/** Get datetime from history[idx]
 * 
 * @param instance  - SubGhzHistory instance
 * @param idx       - record index  
 * @return datetime - DateTime received timestamp  
 */
DateTime subghz_wardriving_history_get_datetime(SubGhzHistory* instance, uint16_t idx);

/** Get string item menu to history[idx]
 * 
 * @param instance  - SubGhzHistory instance
 * @param output    - FuriString* output
 * @param idx       - record index
 */
void subghz_wardriving_history_get_text_item_menu(
    SubGhzHistory* instance,
    FuriString* output,
    uint16_t idx);

/** Is there room for one more decoded signal
 *
 * @param instance - SubGhzHistory instance
 */
SubGhzHistoryRoom subghz_wardriving_history_get_room(SubGhzHistory* instance);

/** Return last index
 *
 * @param instance - SubGhzHistory instance
 * @return
 */
uint16_t subghz_wardriving_history_get_last_index(SubGhzHistory* instance);

/** Is this only the next frame of the signal that came last? Ask once per frame, before the calls
 * below
 *
 * @param instance - SubGhzHistory instance
 * @param context  - SubGhzProtocolCommon context
 */
bool subghz_wardriving_history_is_echo(SubGhzHistory* instance, void* context);

/** Instead of adding a signal that is in the list already, count it there, move it to the end and
 * set its time and position. Takes no memory
 *
 * @param instance - SubGhzHistory instance
 * @param context  - SubGhzProtocolCommon context
 * @param preset   - SubGhzRadioPreset preset
 * @param point    - where it was heard now
 * @return false if it is not in the list
 */
bool subghz_wardriving_history_merge(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point);

/** Add protocol to history
 *
 * @param instance - SubGhzHistory instance
 * @param context  - SubGhzProtocolCommon context
 * @param preset   - SubGhzRadioPreset preset
 * @param point    - where it was heard
 * @return false if there is no room
 */
bool subghz_wardriving_history_add_to_history(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point);

/** Get SubGhzProtocolCommonLoad to load into the protocol decoder bin data
 * 
 * @param instance  - SubGhzHistory instance
 * @param idx       - record index
 * @return SubGhzProtocolCommonLoad*
 */
FlipperFormat* subghz_wardriving_history_get_raw_data(SubGhzHistory* instance, uint16_t idx);

/** Get where history[idx] was heard
 *
 * @param instance - SubGhzHistory instance
 * @param idx      - record index
 */
SubGhzGeoPoint subghz_wardriving_history_get_point(SubGhzHistory* instance, uint16_t idx);

// Consolidate history removing existing duplicates
void subghz_wardriving_history_remove_duplicates(SubGhzHistory* instance);

// Check if memory/history is full
bool subghz_wardriving_history_full(SubGhzHistory* instance, uint8_t type);

// Is what the history is short of plain heap, which dropping a record always returns, or a
// block wide enough for a big signal, which dropping small ones never gives?
bool subghz_wardriving_history_needs_heap(SubGhzHistory* instance, uint8_t type);

/** Extra room a full history has to get back before it counts as not full again. At the
 * point it fills up the margin is a few hundred bytes, and anything else that runs - a
 * signal opened and closed, a send - moves the heap by more than that, so a bare recheck
 * flips the answer back and forth. Once it reads full it stays full until there is real
 * room again, or until a record is deleted */
#define SUBGHZ_HISTORY_FULL_CLEAR_SLACK 2048

/** Is history[idx] written to the SD card
 *
 * @param instance - SubGhzHistory instance
 * @param idx      - record index
 */
SubGhzSaveState subghz_wardriving_history_get_save_state(SubGhzHistory* instance, uint16_t idx);

void subghz_wardriving_history_set_save_state(
    SubGhzHistory* instance,
    uint16_t idx,
    SubGhzSaveState state);
