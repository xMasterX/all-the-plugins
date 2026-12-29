#pragma once

#include "../nfc_magic_app_i.h"

#ifdef __cplusplus
extern "C" {
#endif

// What a write or wipe left as it was, for the Partial scene and its Details. Of a MIFARE Classic, or
// of a USCUID-UL, whose pages come without a reason.
typedef struct {
    bool is_wipe;
    bool is_card_lost;
    bool is_pages; // of a USCUID-UL, and not the blocks of a MIFARE Classic
    const char* unit; // "blocks" or "pages"
    uint16_t total;
    uint16_t failed; // should have been written, and were not
    uint16_t not_in_file; // the dump lacks them, so they were left alone
    // Of the failed ones, and only for a MIFARE Classic:
    uint16_t no_key;
    uint16_t locked;
    uint8_t sectors_no_key;
    bool is_uid_only; // block 0 is all that was refused, as an ordinary card does
} NfcMagicPartial;

void nfc_magic_partial_get(const NfcMagicApp* instance, NfcMagicPartial* partial);

// The main reason in one line.
void nfc_magic_partial_get_reason(const NfcMagicPartial* partial, char* out, size_t size);

// One line for each run of blocks in a sector that share a reason: "Sector 13: no key", or
// "Blocks 20-22: not in file" for a part of one.
void nfc_magic_partial_cat_details(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    FuriString* out);

#ifdef __cplusplus
}
#endif
