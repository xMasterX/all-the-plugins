#include "subghz_wardriving_history.h"
#include "helpers/subghz_wardriving_txrx.h"
#include <lib/subghz/receiver.h>
#include <flipper_format/flipper_format.h>

#include <furi.h>

_Static_assert(
    SUBGHZ_HISTORY_MAX <= 16,
    "The list has to grow then, count that in subghz_wardriving_history_has_block_for()");

// Room a decoded signal needs. The repeater builds an encoder per received signal, so
// the send block is reserved on top. Every allocation the record makes happens at this
// margin, so it has to hold the largest of them
#define SUBGHZ_HISTORY_RESERVE_ITEM 6144

// A BinRAW capture prints up to 512 bytes as about 2100 characters of text, which grows by
// realloc, so the old and the new copy are live at once
#define SUBGHZ_HISTORY_RESERVE_RAW 14336

// What the largest allocation of one record needs in one block. For a
// decoded signal that is the string the protocol serializes itself into, a few hundred
// bytes. Asking for more than it needs makes a delete free nothing until several freed
// records happen to merge, which is what made one signal drop a whole run of them. The
// string grows by half of its size, so the last steps have the old and the new one live at
// once, next to holes too small for either: up to 7300 bytes for a BinRAW text. 1024
// covers about 330 characters. Longer ones take up to 1800, but asking for that would make
// "Delete old signals" drop more
#define SUBGHZ_HISTORY_BLOCK_ITEM 1024
#define SUBGHZ_HISTORY_BLOCK_RAW  10240

#define TAG "SubGhzWarDrivingHistory"

typedef struct {
    FuriString* item_str;
    FlipperFormat* flipper_string;
    uint8_t type;
    SubGhzRadioPreset* preset;
    DateTime datetime;
    uint64_t key; // 0 for a signal without one
    const SubGhzProtocol* protocol;
    SubGhzGeoPoint point;
    uint16_t id;
    uint16_t repeats;
    uint8_t hash_data;
    SubGhzSaveState save_state;
} SubGhzHistoryItem;

ARRAY_DEF(SubGhzHistoryItemArray, SubGhzHistoryItem, M_POD_OPLIST) //-V658

#define M_OPL_SubGhzHistoryItemArray_t() ARRAY_OPLIST(SubGhzHistoryItemArray, M_POD_OPLIST)

typedef struct {
    SubGhzHistoryItemArray_t data;
} SubGhzHistoryStruct;

struct SubGhzHistory {
    uint32_t last_update_timestamp;
    uint16_t last_index_write;
    uint16_t last_id;
    uint8_t code_last_hash_data;
    bool code_last_hash_data_set;
    bool full;
    FuriString* tmp_string;
    SubGhzHistoryStruct* history;
};

SubGhzHistory* subghz_wardriving_history_alloc(void) {
    SubGhzHistory* instance = malloc(sizeof(SubGhzHistory));
    instance->tmp_string = furi_string_alloc();
    instance->history = malloc(sizeof(SubGhzHistoryStruct));
    SubGhzHistoryItemArray_init(instance->history->data);
    instance->full = false;
    return instance;
}

static void subghz_wardriving_history_item_free(SubGhzHistoryItem* item) {
    furi_string_free(item->item_str);
    furi_string_free(item->preset->name);
    free(item->preset);
    flipper_format_free(item->flipper_string);
}

void subghz_wardriving_history_free(SubGhzHistory* instance) {
    furi_assert(instance);
    furi_string_free(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            subghz_wardriving_history_item_free(item);
        }
    SubGhzHistoryItemArray_clear(instance->history->data);
    free(instance->history);
    free(instance);
}

uint16_t subghz_wardriving_history_get_id(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->history->data, idx)->id;
}

bool subghz_wardriving_history_find(SubGhzHistory* instance, uint16_t id, uint16_t* idx) {
    furi_assert(instance);
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->history->data); i++) {
        if(SubGhzHistoryItemArray_get(instance->history->data, i)->id == id) {
            *idx = (uint16_t)i;
            return true;
        }
    }
    return false;
}

const SubGhzProtocol*
    subghz_wardriving_history_get_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->protocol;
}

uint16_t subghz_wardriving_history_get_repeats(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->repeats;
}

SubGhzRadioPreset*
    subghz_wardriving_history_get_radio_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->preset;
}

SubGhzGeoPoint subghz_wardriving_history_get_point(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->history->data, idx)->point;
}

void subghz_wardriving_history_reset(SubGhzHistory* instance) {
    furi_assert(instance);
    furi_string_reset(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            subghz_wardriving_history_item_free(item);
        }
    SubGhzHistoryItemArray_reset(instance->history->data);
    subghz_wardriving_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->full = false;
    instance->last_index_write = 0;
    instance->code_last_hash_data_set = false;
}

// The held send block only has to cover the widest protocol still in the list
static size_t subghz_wardriving_history_tx_block_need(SubGhzHistory* instance) {
    size_t need = SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->history->data); i++) {
        const size_t item_need = subghz_wardriving_txrx_tx_block_need(
            SubGhzHistoryItemArray_get(instance->history->data, i)->protocol->name);
        if(item_need > need) need = item_need;
    }
    return need;
}

void subghz_wardriving_history_delete_item(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);

    if(idx < SubGhzHistoryItemArray_size(instance->history->data)) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
        subghz_wardriving_history_item_free(item);
        SubGhzHistoryItemArray_remove_v(instance->history->data, idx, idx + 1);
        instance->last_index_write--;
        // Something real changed, so the next check measures the heap as it is now
        instance->full = false;
        subghz_wardriving_txrx_tx_block_shrink(subghz_wardriving_history_tx_block_need(instance));
    }
}

uint16_t subghz_wardriving_history_get_item(SubGhzHistory* instance) {
    furi_assert(instance);
    return instance->last_index_write;
}

uint8_t subghz_wardriving_history_get_type_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->type;
}

const char* subghz_wardriving_history_get_protocol_name(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(!item || !item->flipper_string) {
        FURI_LOG_E(TAG, "Missing Item");
        furi_string_reset(instance->tmp_string);
        return furi_string_get_cstr(instance->tmp_string);
    }
    flipper_format_rewind(item->flipper_string);
    if(!flipper_format_read_string(item->flipper_string, "Protocol", instance->tmp_string)) {
        FURI_LOG_E(TAG, "Missing Protocol get_protocol_name");
        furi_string_reset(instance->tmp_string);
    }
    return furi_string_get_cstr(instance->tmp_string);
}

DateTime subghz_wardriving_history_get_datetime(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item) {
        return item->datetime;
    } else {
        return (DateTime){};
    }
}

FlipperFormat* subghz_wardriving_history_get_raw_data(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item->flipper_string) {
        return item->flipper_string;
    } else {
        return NULL;
    }
}

// Is there a free block for the largest allocation one more signal of this type makes
static bool subghz_wardriving_history_has_block_for(uint8_t type, size_t slack) {
    size_t block = (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_BLOCK_RAW :
                                                        SUBGHZ_HISTORY_BLOCK_ITEM;
    // Only what the record itself asks for is measured here. Whether a send is still
    // possible is the send block's business and the popup's: a receiver that stops
    // receiving because a send might not fit is the wrong way round, and the block it
    // would be waiting for is one that dropping records cannot produce
    return subghz_wardriving_txrx_tx_memory_available(block + slack);
}

static size_t subghz_wardriving_history_reserve_for(uint8_t type) {
    return (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_RESERVE_RAW :
                                                SUBGHZ_HISTORY_RESERVE_ITEM;
}

// Is there heap left for one more signal of this type. The slack is what a history that
// already reads full has to get back before it reads otherwise
static bool subghz_wardriving_history_has_room_for(uint8_t type, size_t slack) {
    return (memmgr_get_free_heap() >= subghz_wardriving_history_reserve_for(type) + slack) &&
           subghz_wardriving_history_has_block_for(type, slack);
}

// Widen the send block, unless the list would then read full before this signal is stored, or
// a signal of this type would no longer fit
static void subghz_wardriving_history_tx_block_widen(size_t need, uint8_t type) {
    const size_t held = subghz_wardriving_txrx_tx_block_size();
    if((need > held) && subghz_wardriving_txrx_tx_block_reserve(need) &&
       ((memmgr_get_free_heap() < SUBGHZ_HISTORY_RESERVE_ITEM) ||
        !subghz_wardriving_history_has_block_for(type, 0))) {
        if(held != 0) {
            subghz_wardriving_txrx_tx_block_reserve(held);
        } else {
            // The next RX start tries again and does not check that a signal still fits next to
            // it, so only for the default
            subghz_wardriving_txrx_tx_block_drop();
            subghz_wardriving_txrx_tx_block_shrink(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
        }
    }
}

// Is what the history is short of plain heap? Dropping a record always returns some, so
// while this is true dropping another one gets closer to room. A block wide enough for a
// big signal is the other case: that only appears if freed records happen to sit next to
// each other, and a run of small ones never will, so a reception that is making room has to
// stop there instead of emptying the list for a signal that gets turned away anyway
bool subghz_wardriving_history_needs_heap(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    return memmgr_get_free_heap() < subghz_wardriving_history_reserve_for(type);
}

bool subghz_wardriving_history_full(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    if(instance->last_index_write >= SUBGHZ_HISTORY_MAX) return true;
    instance->full = !subghz_wardriving_history_has_room_for(
        type, instance->full ? SUBGHZ_HISTORY_FULL_CLEAR_SLACK : 0);
    return instance->full;
}

SubGhzHistoryRoom subghz_wardriving_history_get_room(SubGhzHistory* instance) {
    furi_assert(instance);
    if(instance->last_index_write >= SUBGHZ_HISTORY_MAX) return SubGhzHistoryRoomNoRow;
    return subghz_wardriving_history_full(instance, SubGhzProtocolTypeStatic) ?
               SubGhzHistoryRoomNoMemory :
               SubGhzHistoryRoomLeft;
}

uint16_t subghz_wardriving_history_get_last_index(SubGhzHistory* instance) {
    return instance->last_index_write;
}
void subghz_wardriving_history_get_text_item_menu(
    SubGhzHistory* instance,
    FuriString* output,
    uint16_t idx) {
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    furi_string_set(output, item->item_str);
}

bool subghz_wardriving_history_is_echo(SubGhzHistory* instance, void* context) {
    furi_assert(instance);
    furi_assert(context);

    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(context);
    const uint32_t now = furi_get_tick();
    const bool echo = instance->code_last_hash_data_set &&
                      (instance->code_last_hash_data == hash_data) &&
                      ((now - instance->last_update_timestamp) < 600);
    instance->code_last_hash_data = hash_data;
    instance->code_last_hash_data_set = true;
    instance->last_update_timestamp = now;
    return echo;
}

static uint64_t subghz_wardriving_history_read_key(FlipperFormat* flipper_format) {
    uint8_t data[sizeof(uint64_t)];
    uint64_t key = 0;
    if(flipper_format_rewind(flipper_format) &&
       flipper_format_read_hex(flipper_format, "Key", data, sizeof(data))) {
        for(size_t i = 0; i < sizeof(data); i++) {
            key = (key << 8) | data[i];
        }
    }
    return key;
}

// The newest record of the same signal, or NULL. The hash is 8 bits, so it only says what is
// worth comparing: with 15 signals of one protocol two of them share it in one list out of three
static SubGhzHistoryItem* subghz_wardriving_history_find_same(
    SubGhzHistory* instance,
    const SubGhzProtocol* protocol,
    uint8_t hash_data,
    uint64_t key) {
    for(size_t i = SubGhzHistoryItemArray_size(instance->history->data); i > 0; i--) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, i - 1);
        if((item->protocol == protocol) && (item->hash_data == hash_data) && (item->key == key)) {
            return item;
        }
    }
    return NULL;
}

bool subghz_wardriving_history_merge(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point) {
    furi_assert(instance);
    furi_assert(context);

    SubGhzProtocolDecoderBase* decoder_base = context;
    const SubGhzProtocol* protocol = decoder_base->protocol;
    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);

    bool worth_reading = false;
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            if((item->protocol == protocol) && (item->hash_data == hash_data)) {
                worth_reading = true;
                break;
            }
        }
    if(!worth_reading) return false;

    uint64_t key = 0;
    if(protocol->type != SubGhzProtocolTypeBinRAW) {
        // Read from the text, as only that is the same for all protocols
        if(!subghz_wardriving_txrx_tx_memory_available(SUBGHZ_HISTORY_BLOCK_ITEM)) return false;
        FlipperFormat* text = flipper_format_string_alloc();
        subghz_protocol_decoder_base_serialize(decoder_base, text, preset);
        key = subghz_wardriving_history_read_key(text);
        flipper_format_free(text);
    }
    SubGhzHistoryItem* item =
        subghz_wardriving_history_find_same(instance, protocol, hash_data, key);
    if(!item) return false;

    furi_hal_rtc_get_datetime(&item->datetime);
    item->repeats++;
    // Heard again without a position: the last known one still says more than none
    if(subghz_geo_is_known(point)) item->point = point;

    const SubGhzHistoryItem moved = *item;
    const size_t last = SubGhzHistoryItemArray_size(instance->history->data) - 1;
    for(size_t i = item - SubGhzHistoryItemArray_get(instance->history->data, 0); i < last; i++) {
        *SubGhzHistoryItemArray_get(instance->history->data, i) =
            *SubGhzHistoryItemArray_get(instance->history->data, i + 1);
    }
    *SubGhzHistoryItemArray_get(instance->history->data, last) = moved;
    return true;
}

bool subghz_wardriving_history_add_to_history(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point) {
    furi_assert(instance);
    furi_assert(context);

    SubGhzProtocolDecoderBase* decoder_base = context;
    if(subghz_wardriving_history_full(instance, decoder_base->protocol->type)) return false;

    // Widen the held block so this signal stays sendable. A repeat that was just suppressed
    // never gets here, so it cannot widen it for a record nobody keeps. Failing is allowed:
    // the record is kept either way and the send says so if it comes to that, which beats
    // turning away signals over a block no amount of deleting can produce. The next signal
    // tries again
    subghz_wardriving_history_tx_block_widen(
        subghz_wardriving_history_tx_block_need(instance), decoder_base->protocol->type);
    subghz_wardriving_history_tx_block_widen(
        subghz_wardriving_txrx_tx_block_need(decoder_base->protocol->name),
        decoder_base->protocol->type);

    FlipperFormat* flipper_string = flipper_format_string_alloc();
    subghz_protocol_decoder_base_serialize(decoder_base, flipper_string, preset);
    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);
    const uint64_t key = subghz_wardriving_history_read_key(flipper_string);
    const SubGhzHistoryItem* same =
        subghz_wardriving_history_find_same(instance, decoder_base->protocol, hash_data, key);
    const uint16_t repeats = same ? same->repeats + 1 : 0;

    SubGhzHistoryItem* item = SubGhzHistoryItemArray_push_raw(instance->history->data);
    item->flipper_string = flipper_string;
    item->preset = malloc(sizeof(SubGhzRadioPreset));
    item->type = decoder_base->protocol->type;
    // if(decoder_base->protocol->filter & SubGhzProtocolFilter_Weather) {
    //     // Other code uses protocol type to check if signal is usable
    //     // so we can't change the actual protocol type, we fake it here
    //     item->type = SubGhzProtocolWeatherStation;
    // }
    item->preset->frequency = preset->frequency;
    item->preset->name = furi_string_alloc();
    furi_string_set(item->preset->name, preset->name);
    item->preset->data = preset->data;
    item->preset->data_size = preset->data_size;
    furi_hal_rtc_get_datetime(&item->datetime);
    item->hash_data = hash_data;
    item->key = key;
    item->protocol = decoder_base->protocol;
    item->repeats = repeats;
    item->point = point;
    item->save_state = SubGhzSaveStateNone;
    // 0 stands for no signal
    if(++instance->last_id == 0) instance->last_id = 1;
    item->id = instance->last_id;

    item->item_str = furi_string_alloc();
    furi_check(
        decoder_base->protocol && decoder_base->protocol->decoder &&
        decoder_base->protocol->decoder->get_string);
    decoder_base->protocol->decoder->get_string(decoder_base, item->item_str);
    instance->last_index_write++;
    return true;
}

void subghz_wardriving_history_remove_duplicates(SubGhzHistory* instance) {
    furi_assert(instance);

    // Keep the newest record of every signal. m-lib shifts down only what sits above the
    // removed slot, so deleting below the cursor keeps the lower indexes valid - but the kept
    // item slides down with it, hence the i--
    size_t i = SubGhzHistoryItemArray_size(instance->history->data);
    while(i > 0) {
        i--;
        size_t j = i;
        while(j > 0) {
            j--;
            SubGhzHistoryItem* keep = SubGhzHistoryItemArray_get(instance->history->data, i);
            const SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, j);
            if((item->hash_data == keep->hash_data) && (item->protocol == keep->protocol) &&
               (item->key == keep->key)) {
                if(!subghz_geo_is_known(keep->point)) keep->point = item->point;
                subghz_wardriving_history_delete_item(instance, (uint16_t)j);
                i--;
            }
        }
    }
}

SubGhzSaveState subghz_wardriving_history_get_save_state(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->history->data, idx)->save_state;
}

void subghz_wardriving_history_set_save_state(
    SubGhzHistory* instance,
    uint16_t idx,
    SubGhzSaveState state) {
    furi_assert(instance);
    SubGhzHistoryItemArray_get(instance->history->data, idx)->save_state = state;
}
