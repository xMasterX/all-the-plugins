#include "../nfc_magic_app_i.h"

void nfc_magic_scene_wipe_on_enter(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_show_card_search(instance, true);

    nfc_magic_app_blink_start(instance);

    instance->write_progress_current = 0;
    instance->write_failed_count = 0;
    memset(instance->write_failed_bitmap, 0, sizeof(instance->write_failed_bitmap));
    instance->card_lost = false;
    instance->gen2_card_changed = false;

    if(nfc_magic_app_has_keys(instance)) {
        const MfClassicData* target =
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
        instance->write_progress_total = mf_classic_get_total_block_num(target->type);
    } else {
        instance->write_progress_total = (instance->protocol == NfcMagicProtocolGen4) ?
                                             GEN4_POLLER_BLOCKS_TOTAL :
                                             mf_classic_get_total_block_num(MfClassicType1k);
    }
    nfc_magic_app_start_work(instance, NfcMagicJobWipe);
}

bool nfc_magic_scene_wipe_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_app_show_progress(
                instance, "Wiping", nfc_magic_app_get_card_name(instance), false);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            nfc_magic_app_show_success(instance, NfcMagicSuccessWipe);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerPartial) {
            nfc_magic_app_show_partial(instance, true);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_app_show_fail(
                instance,
                instance->card_lost ? NfcMagicFailReasonWipeCardLost : NfcMagicFailReasonWipe);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_wipe_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_stop_work(instance);
    nfc_magic_app_blink_stop(instance);
}
