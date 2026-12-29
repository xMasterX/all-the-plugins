#include "gen2.h"

#include <furi/furi.h>

const char* gen2_type_get_detail(Gen2Type type) {
    switch(type) {
    case Gen2TypeCuid:
        return "CUID";
    case Gen2TypeCuidStaticNonce:
        return "CUID. Static nonce";
    case Gen2TypeAts:
        return "CUID. ATS";
    case Gen2TypeUnknown:
    default:
        return NULL;
    }
}

static bool gen2_is_allowed_access_sector_trailer(
    const MfClassicData* data,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicAction action) {
    uint8_t sector_num = mf_classic_get_sector_by_block(block_num);
    MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(data, sector_num);
    uint8_t* access_bits_arr = sec_tr->access_bits.data;
    uint8_t AC = ((access_bits_arr[1] >> 5) & 0x04) | ((access_bits_arr[2] >> 2) & 0x02) |
                 ((access_bits_arr[2] >> 7) & 0x01);
    FURI_LOG_T("NFC", "AC: %02X", AC);

    switch(action) {
    case MfClassicActionKeyARead: {
        return false;
    }
    case MfClassicActionKeyAWrite:
    case MfClassicActionKeyBWrite: {
        return (
            (key_type == MfClassicKeyTypeA && (AC == 0x00 || AC == 0x01)) ||
            (key_type == MfClassicKeyTypeB &&
             (AC == 0x00 || AC == 0x04 || AC == 0x03 || AC == 0x01)));
    }
    case MfClassicActionKeyBRead: {
        return (key_type == MfClassicKeyTypeA && (AC == 0x00 || AC == 0x02 || AC == 0x01)) ||
               (key_type == MfClassicKeyTypeB && (AC == 0x00 || AC == 0x02 || AC == 0x01));
    }
    case MfClassicActionACRead: {
        return ((key_type == MfClassicKeyTypeA) || (key_type == MfClassicKeyTypeB));
    }
    case MfClassicActionACWrite: {
        return (
            (key_type == MfClassicKeyTypeA && (AC == 0x01)) ||
            (key_type == MfClassicKeyTypeB && (AC == 0x01 || AC == 0x03 || AC == 0x05)));
    }
    default:
        return false;
    }
    return true;
}

static bool gen2_is_allowed_access_data_block(
    MfClassicSectorTrailer* sec_tr,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicAction action) {
    // Same as mf_classic_is_allowed_access_data_block but with sector 0 allowed
    furi_assert(sec_tr);

    uint8_t* access_bits_arr = sec_tr->access_bits.data;

    uint8_t sector_block = 0;
    if(block_num <= 128) {
        sector_block = block_num & 0x03;
    } else {
        sector_block = (block_num & 0x0f) / 5;
    }

    uint8_t AC;
    switch(sector_block) {
    case 0x00: {
        AC = ((access_bits_arr[1] >> 2) & 0x04) | ((access_bits_arr[2] << 1) & 0x02) |
             ((access_bits_arr[2] >> 4) & 0x01);
        break;
    }
    case 0x01: {
        AC = ((access_bits_arr[1] >> 3) & 0x04) | ((access_bits_arr[2] >> 0) & 0x02) |
             ((access_bits_arr[2] >> 5) & 0x01);
        break;
    }
    case 0x02: {
        AC = ((access_bits_arr[1] >> 4) & 0x04) | ((access_bits_arr[2] >> 1) & 0x02) |
             ((access_bits_arr[2] >> 6) & 0x01);
        break;
    }
    default:
        return false;
    }

    switch(action) {
    case MfClassicActionDataRead: {
        return (
            (key_type == MfClassicKeyTypeA && !(AC == 0x03 || AC == 0x05 || AC == 0x07)) ||
            (key_type == MfClassicKeyTypeB && !(AC == 0x07)));
    }
    case MfClassicActionDataWrite: {
        return (
            (key_type == MfClassicKeyTypeA && (AC == 0x00)) ||
            (key_type == MfClassicKeyTypeB &&
             (AC == 0x00 || AC == 0x04 || AC == 0x06 || AC == 0x03)));
    }
    case MfClassicActionDataInc: {
        return (
            (key_type == MfClassicKeyTypeA && (AC == 0x00)) ||
            (key_type == MfClassicKeyTypeB && (AC == 0x00 || AC == 0x06)));
    }
    case MfClassicActionDataDec: {
        return (
            (key_type == MfClassicKeyTypeA && (AC == 0x00 || AC == 0x06 || AC == 0x01)) ||
            (key_type == MfClassicKeyTypeB && (AC == 0x00 || AC == 0x06 || AC == 0x01)));
    }
    default:
        return false;
    }

    return false;
}

static bool gen2_is_allowed_access(
    const MfClassicData* data,
    uint8_t block_num,
    MfClassicKeyType key_type,
    MfClassicAction action) {
    // Same as mf_classic_is_allowed_access but with sector 0 allowed
    furi_assert(data);

    bool access_allowed = false;
    if(mf_classic_is_sector_trailer(block_num)) {
        access_allowed = gen2_is_allowed_access_sector_trailer(data, block_num, key_type, action);
    } else {
        uint8_t sector_num = mf_classic_get_sector_by_block(block_num);
        MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(data, sector_num);
        access_allowed = gen2_is_allowed_access_data_block(sec_tr, block_num, key_type, action);
    }

    return access_allowed;
}

// Whether a key of key_type was found for block_num's sector and its access bits let that key
// write the block as a whole: the data for a data block, both keys and the access bits for a
// trailer.
static bool gen2_key_may_write(
    const MfClassicData* target_data,
    uint8_t block_num,
    MfClassicKeyType key_type) {
    const uint8_t sector_num = mf_classic_get_sector_by_block(block_num);
    if(!mf_classic_is_key_found(target_data, sector_num, key_type)) return false;

    if(mf_classic_is_sector_trailer(block_num)) {
        return gen2_is_allowed_access(
                   target_data, block_num, key_type, MfClassicActionKeyAWrite) &&
               gen2_is_allowed_access(target_data, block_num, key_type, MfClassicActionACWrite) &&
               gen2_is_allowed_access(target_data, block_num, key_type, MfClassicActionKeyBWrite);
    }
    return gen2_is_allowed_access(target_data, block_num, key_type, MfClassicActionDataWrite);
}

bool gen2_find_write_key(
    const MfClassicData* target_data,
    uint8_t block_num,
    MfClassicKeyType* key_type) {
    furi_assert(target_data);
    furi_assert(key_type);

    // The sector trailer holds the access bits, so without it nothing can be judged.
    if(!mf_classic_is_block_read(
           target_data, mf_classic_get_sector_trailer_num_by_block(block_num))) {
        return false;
    }

    static const MfClassicKeyType key_types[] = {MfClassicKeyTypeA, MfClassicKeyTypeB};
    for(size_t i = 0; i < COUNT_OF(key_types); i++) {
        if(gen2_key_may_write(target_data, block_num, key_types[i])) {
            *key_type = key_types[i];
            return true;
        }
    }

    return false;
}

bool gen2_find_reset_key(
    const MfClassicData* target_data,
    uint8_t block_num,
    MfClassicKeyType* key_type) {
    furi_assert(target_data);

    const uint8_t sector_num = mf_classic_get_sector_by_block(block_num);
    // The access bits are judged on the trailer itself: asked about a data block, the access check
    // reads that block's own bits, which never grant an access bit write.
    const uint8_t trailer_num = mf_classic_get_sector_trailer_num_by_block(block_num);

    if(!mf_classic_is_block_read(target_data, trailer_num)) return false;

    // A reset rewrites the whole trailer, keys included, so both must be known for it to keep
    // them. A trailer read stores only the access bits and GPB, and a key lands there only when
    // found, so an unfound key is zeros and would be written over the real one.
    if(!mf_classic_is_key_found(target_data, sector_num, MfClassicKeyTypeA) ||
       !mf_classic_is_key_found(target_data, sector_num, MfClassicKeyTypeB)) {
        return false;
    }

    MfClassicKeyType reset_key_type;
    if(gen2_is_allowed_access(
           target_data, trailer_num, MfClassicKeyTypeA, MfClassicActionACWrite)) {
        reset_key_type = MfClassicKeyTypeA;
    } else if(gen2_is_allowed_access(
                  target_data, trailer_num, MfClassicKeyTypeB, MfClassicActionACWrite)) {
        reset_key_type = MfClassicKeyTypeB;
    } else {
        return false;
    }

    if(key_type) *key_type = reset_key_type;
    return true;
}

Gen2UidWriteStatus gen2_check_uid_write(const MfClassicData* target_data, uint8_t uid_len) {
    furi_assert(target_data);

    // No card seen yet (Skip before one was found): nothing was read, so nothing is wrong yet.
    const uint8_t card_uid_len = target_data->iso14443_3a_data->uid_len;
    if(card_uid_len == 0) return Gen2UidWriteNotRead;
    // The new UID's length comes from the scan. A card of the other length, swapped in since,
    // keeps SAK and ATQA where the patch would put UID bytes or a BCC.
    if(card_uid_len != uid_len) return Gen2UidWriteWrongCard;

    // The trailer holds the access bits that decide the write key. The write reads block 0 itself.
    if(!mf_classic_is_block_read(target_data, mf_classic_get_sector_trailer_num_by_block(0))) {
        return Gen2UidWriteNotRead;
    }

    MfClassicKeyType key_type;
    if(!gen2_find_write_key(target_data, 0, &key_type)) {
        return Gen2UidWriteLocked;
    }

    return Gen2UidWriteReady;
}

Gen2BlockAccess gen2_check_block(const MfClassicData* target_data, uint8_t block_num) {
    furi_assert(target_data);

    if(!mf_classic_is_block_read(
           target_data, mf_classic_get_sector_trailer_num_by_block(block_num))) {
        return Gen2BlockAccessNoKey;
    }

    MfClassicKeyType key_type;
    if(gen2_find_write_key(target_data, block_num, &key_type) ||
       gen2_find_reset_key(target_data, block_num, NULL)) {
        return Gen2BlockAccessOk;
    }
    return Gen2BlockAccessLocked;
}
