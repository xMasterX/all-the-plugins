#pragma once

#include "../nfc_magic_app_i.h"

#ifdef __cplusplus
extern "C" {
#endif

// What a write or wipe left as it was, for the Partial scene and its Details.
typedef struct {
    bool is_wipe;
    bool is_card_lost;
    bool is_pages; // of an Ultralight, and not the blocks of a MIFARE Classic
    uint16_t total;
    uint16_t failed; // should have been written, and were not
    uint16_t not_in_file; // the dump lacks them, so they were left alone
    // Of the failed ones, and only on a Gen2 or plain MIFARE Classic card:
    uint16_t no_key;
    uint16_t locked;
    uint16_t not_on_card; // the dump is of a larger card
    uint8_t sectors_no_key;
    bool is_uid_only; // block 0 is all that was refused, as an ordinary card does
} NfcMagicPartial;

void nfc_magic_partial_get(const NfcMagicApp* instance, NfcMagicPartial* partial);

// The main reason in one line.
void nfc_magic_partial_get_reason(const NfcMagicPartial* partial, char* out, size_t size);

// One line for each run of blocks in a sector, or of pages, that share a reason: "Sector 13: no key",
// "Blocks 20-22: not in file" for a part of one, "Pages 4-7: not written".
void nfc_magic_partial_cat_details(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    FuriString* out);

#ifdef __cplusplus
}
#endif
