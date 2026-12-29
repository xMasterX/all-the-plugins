#include "nfc_magic_partial.h"
#include "mfc_write_plan.h"

static bool nfc_magic_partial_is_set(const uint8_t* bitmap, uint16_t index) {
    return bitmap[index >> 3] & (1u << (index & 7u));
}

// Gen 1 and Gen 4 are written through a backdoor. No key search ran for them, so nothing but the gaps
// in the file can be left out.
static MfcBlockPlan nfc_magic_partial_get_block_plan(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    uint16_t block_num) {
    const MfClassicData* source =
        partial->is_wipe ? NULL : nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
    if(instance->protocol != NfcMagicProtocolGen2 &&
       instance->protocol != NfcMagicProtocolClassic) {
        return mf_classic_is_block_read(source, block_num) ? MfcBlockOk : MfcBlockNotInFile;
    }
    return mfc_write_plan_get_block(
        nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic), source, block_num);
}

void nfc_magic_partial_get(const NfcMagicApp* instance, NfcMagicPartial* partial) {
    furi_assert(instance);
    furi_assert(partial);

    memset(partial, 0, sizeof(NfcMagicPartial));
    partial->is_card_lost = instance->card_lost;

    if(instance->protocol == NfcMagicProtocolUscuidUl ||
       instance->protocol == NfcMagicProtocolUscuidUlNotDetected) {
        partial->is_wipe = instance->uscuid_ul_is_wipe_mode;
        partial->is_pages = true;
        partial->unit = "pages";
        partial->total = instance->write_progress_total;
        partial->failed = instance->write_failed_count;
        return;
    }

    partial->is_wipe = instance->gen2_poller_is_wipe_mode;
    partial->unit = "blocks";
    partial->total = instance->gen2_partial_blocks_total;
    partial->failed = instance->gen2_partial_failed_count;
    int32_t last_sector_no_key = -1;
    for(uint16_t i = 0; i < partial->total; i++) {
        const MfcBlockPlan plan = nfc_magic_partial_get_block_plan(instance, partial, i);
        if(plan == MfcBlockNotInFile) partial->not_in_file++;
        if(!nfc_magic_partial_is_set(instance->gen2_partial_failed_bitmap, i)) continue;
        if(plan == MfcBlockLocked) partial->locked++;
        if(plan == MfcBlockNoKey) {
            const uint8_t sector = mf_classic_get_sector_by_block(i);
            if(sector != last_sector_no_key) partial->sectors_no_key++;
            last_sector_no_key = sector;
            partial->no_key++;
        }
    }
    partial->is_uid_only = (partial->failed == 1) && (partial->no_key + partial->locked == 0) &&
                           nfc_magic_partial_is_set(instance->gen2_partial_failed_bitmap, 0);
}

void nfc_magic_partial_get_reason(const NfcMagicPartial* partial, char* out, size_t size) {
    furi_assert(partial);
    furi_assert(out);

    if(partial->is_card_lost) {
        strlcpy(out, "The card was removed", size);
    } else if(
        partial->not_in_file || (partial->no_key + partial->locked > 0 &&
                                 partial->no_key + partial->locked < partial->failed)) {
        strlcpy(out, "Details say why", size);
    } else if(partial->no_key && partial->locked) {
        strlcpy(out, "No key, or locked", size);
    } else if(partial->no_key) {
        snprintf(
            out,
            size,
            "No key for %u sector%s",
            partial->sectors_no_key,
            (partial->sectors_no_key == 1) ? "" : "s");
    } else if(partial->locked) {
        strlcpy(out, "Locked by access bits", size);
    } else if(partial->is_uid_only) {
        strlcpy(out, "Still the old UID", size);
    } else {
        strlcpy(
            out, (partial->failed == 1) ? "The card refused it" : "The card refused them", size);
    }
}

// Why a block of a MIFARE Classic was left as it was, or NULL when it was written
static const char* nfc_magic_partial_get_block_reason(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    uint16_t block_num) {
    const MfcBlockPlan plan = nfc_magic_partial_get_block_plan(instance, partial, block_num);
    if(plan == MfcBlockNotInFile) return "not in file";
    if(!nfc_magic_partial_is_set(instance->gen2_partial_failed_bitmap, block_num)) return NULL;
    if(plan == MfcBlockNoKey) return "no key";
    if(plan == MfcBlockLocked) return "locked";
    // With the card gone, the ones it refused can't be told from the ones that never got their turn
    return partial->is_card_lost ? "card gone" : "refused";
}

// "Block 0", "Blocks 20-22"
static void
    nfc_magic_partial_cat_range(FuriString* out, const char* what, uint16_t first, uint16_t last) {
    if(first == last) {
        furi_string_cat_printf(out, "%s %u", what, first);
    } else {
        furi_string_cat_printf(out, "%ss %u-%u", what, first, last);
    }
}

static void nfc_magic_partial_cat_blocks(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    FuriString* out) {
    const uint8_t sectors = mf_classic_get_sector_by_block(partial->total - 1) + 1;
    for(uint8_t sector = 0; sector < sectors; sector++) {
        const uint16_t sector_first = mf_classic_get_first_block_num_of_sector(sector);
        const uint16_t sector_last =
            sector_first + mf_classic_get_blocks_num_in_sector(sector) - 1;
        for(uint16_t first = sector_first; first <= sector_last; first++) {
            const char* reason = nfc_magic_partial_get_block_reason(instance, partial, first);
            if(!reason) continue;
            // The reasons are literals of one function, so the same reason is the same pointer
            uint16_t last = first;
            while(last < sector_last &&
                  nfc_magic_partial_get_block_reason(instance, partial, last + 1) == reason) {
                last++;
            }
            if(first == sector_first && last == sector_last) {
                furi_string_cat_printf(out, "Sector %u", sector);
            } else {
                nfc_magic_partial_cat_range(out, "Block", first, last);
            }
            furi_string_cat_printf(out, ": %s\n", reason);
            first = last;
        }
    }
}

static void nfc_magic_partial_cat_pages(const NfcMagicApp* instance, FuriString* out) {
    for(uint16_t first = 0; first < instance->write_progress_total; first++) {
        if(!nfc_magic_partial_is_set(instance->write_failed_bitmap, first)) continue;
        uint16_t last = first;
        while(last + 1 < instance->write_progress_total &&
              nfc_magic_partial_is_set(instance->write_failed_bitmap, last + 1)) {
            last++;
        }
        nfc_magic_partial_cat_range(out, "Page", first, last);
        furi_string_push_back(out, '\n');
        first = last;
    }
}

void nfc_magic_partial_cat_details(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    FuriString* out) {
    furi_assert(instance);
    furi_assert(partial);
    furi_assert(out);

    if(partial->is_pages) {
        nfc_magic_partial_cat_pages(instance, out);
    } else {
        nfc_magic_partial_cat_blocks(instance, partial, out);
    }
}
