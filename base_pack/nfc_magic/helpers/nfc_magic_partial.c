#include "nfc_magic_partial.h"
#include "mfc_write_plan.h"

static bool nfc_magic_partial_is_failed(const NfcMagicApp* instance, uint16_t index) {
    return instance->write_failed_bitmap[index >> 3] & (1u << (index & 7u));
}

// Only Gen 2 and plain MIFARE Classic cards are written with keys. The others leave out nothing but the
// gaps in the file.
static MfcBlockPlan nfc_magic_partial_get_plan(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    uint16_t index) {
    if(!partial->is_wipe && !nfc_magic_app_is_in_source(instance, index)) return MfcBlockNotInFile;
    if(instance->protocol != NfcMagicProtocolGen2 &&
       instance->protocol != NfcMagicProtocolClassic) {
        return MfcBlockOk;
    }
    return mfc_write_plan_get_block(
        nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic),
        partial->is_wipe ? NULL : nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic),
        index);
}

void nfc_magic_partial_get(const NfcMagicApp* instance, NfcMagicPartial* partial) {
    furi_assert(instance);
    furi_assert(partial);

    const bool is_uscuid_ul = (instance->protocol == NfcMagicProtocolUscuidUl) ||
                              (instance->protocol == NfcMagicProtocolUscuidUlNotDetected);

    memset(partial, 0, sizeof(NfcMagicPartial));
    partial->is_card_lost = instance->card_lost;
    partial->is_wipe = is_uscuid_ul ? instance->uscuid_ul_is_wipe_mode :
                                      instance->gen2_poller_is_wipe_mode;
    // A wipe has no source, so what is loaded there is an earlier one's
    partial->is_pages = partial->is_wipe ? is_uscuid_ul :
                                           nfc_magic_app_is_source_in_pages(instance);
    partial->total = partial->is_wipe ? instance->write_progress_total :
                                        nfc_magic_app_get_source_size(instance);
    partial->failed = instance->write_failed_count;

    int32_t last_sector_no_key = -1;
    for(uint16_t i = 0; i < partial->total; i++) {
        const MfcBlockPlan plan = nfc_magic_partial_get_plan(instance, partial, i);
        if(plan == MfcBlockNotInFile) partial->not_in_file++;
        if(!nfc_magic_partial_is_failed(instance, i)) continue;
        if(plan == MfcBlockLocked) partial->locked++;
        if(plan == MfcBlockNotOnCard) partial->not_on_card++;
        if(plan == MfcBlockNoKey) {
            const uint8_t sector = mf_classic_get_sector_by_block(i);
            if(sector != last_sector_no_key) partial->sectors_no_key++;
            last_sector_no_key = sector;
            partial->no_key++;
        }
    }
    const uint16_t refused =
        partial->failed - partial->no_key - partial->locked - partial->not_on_card;
    partial->is_uid_only = !partial->is_pages && (partial->failed == 1) && (refused == 1) &&
                           nfc_magic_partial_is_failed(instance, 0);
}

void nfc_magic_partial_get_reason(const NfcMagicPartial* partial, char* out, size_t size) {
    furi_assert(partial);
    furi_assert(out);

    const uint16_t foreseen = partial->no_key + partial->locked + partial->not_on_card;
    if(partial->is_card_lost) {
        strlcpy(out, "The card was removed", size);
    } else if(
        partial->not_in_file || (foreseen && foreseen < partial->failed) ||
        (partial->not_on_card && partial->not_on_card < foreseen)) {
        strlcpy(out, "Details say why", size);
    } else if(partial->not_on_card) {
        strlcpy(out, "The card is too small", size);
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
    } else if(partial->is_pages) {
        // A USCUID-UL that is written through its backdoor can't be asked whether it is still there
        strlcpy(out, "Refused, or card gone", size);
    } else {
        strlcpy(
            out, (partial->failed == 1) ? "The card refused it" : "The card refused them", size);
    }
}

// Why a block or page was left as it was, or NULL when it was written
static const char* nfc_magic_partial_get_index_reason(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    uint16_t index) {
    const MfcBlockPlan plan = nfc_magic_partial_get_plan(instance, partial, index);
    if(plan == MfcBlockNotInFile) return "not in file";
    if(!nfc_magic_partial_is_failed(instance, index)) return NULL;
    if(plan == MfcBlockNoKey) return "no key";
    if(plan == MfcBlockLocked) return "locked";
    if(plan == MfcBlockNotOnCard) return "not on card";
    // With the card gone, the ones it refused can't be told from the ones that never got their turn
    if(partial->is_card_lost) return "card gone";
    return partial->is_pages ? "not written" : "refused";
}

// The runs between first and last. sector names one that takes up all of it, unless it is negative.
static void nfc_magic_partial_cat_runs(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    uint16_t first,
    uint16_t last,
    int32_t sector,
    FuriString* out) {
    for(uint16_t from = first; from <= last; from++) {
        const char* reason = nfc_magic_partial_get_index_reason(instance, partial, from);
        if(!reason) continue;
        // The reasons are literals of one function, so the same reason is the same pointer
        uint16_t to = from;
        while(to < last &&
              nfc_magic_partial_get_index_reason(instance, partial, to + 1) == reason) {
            to++;
        }
        const char* unit = partial->is_pages ? "Page" : "Block";
        if(sector >= 0 && from == first && to == last) {
            furi_string_cat_printf(out, "Sector %ld", sector);
        } else if(from == to) {
            furi_string_cat_printf(out, "%s %u", unit, from);
        } else {
            furi_string_cat_printf(out, "%ss %u-%u", unit, from, to);
        }
        furi_string_cat_printf(out, ": %s\n", reason);
        from = to;
    }
}

void nfc_magic_partial_cat_details(
    const NfcMagicApp* instance,
    const NfcMagicPartial* partial,
    FuriString* out) {
    furi_assert(instance);
    furi_assert(partial);
    furi_assert(out);

    if(partial->total == 0) return;
    if(partial->is_pages) {
        nfc_magic_partial_cat_runs(instance, partial, 0, partial->total - 1, -1, out);
        return;
    }
    const uint8_t sectors = mf_classic_get_sector_by_block(partial->total - 1) + 1;
    for(uint8_t sector = 0; sector < sectors; sector++) {
        const uint16_t first = mf_classic_get_first_block_num_of_sector(sector);
        const uint16_t last = first + mf_classic_get_blocks_num_in_sector(sector) - 1;
        nfc_magic_partial_cat_runs(instance, partial, first, last, sector, out);
    }
}
