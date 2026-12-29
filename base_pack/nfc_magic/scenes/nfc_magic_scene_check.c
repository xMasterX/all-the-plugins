#include "../nfc_magic_app_i.h"

void nfc_magic_scene_check_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // Fresh scan: drop any password / wipe mode armed for a previously scanned tag.
    instance->uscuid_ul_password_set = false;
    instance->uscuid_ul_is_wipe_mode = false;
    // And the last ISO15693 Info read, which would start Write UID from another card's UID.
    iso15693_3_reset(instance->iso15693_data);
    // The MFC dict attack caches the keys it finds in target_dev. Clear it so this scan re-reads the
    // card in front of us instead of replaying the previous tag's keys -- stale keys would auth nothing
    // yet still report a clean wipe.
    nfc_device_clear(instance->target_dev);

    // First, so that the load, which takes a moment, does not hold it up
    nfc_magic_app_show_card_search(instance, false);
    if(!nfc_magic_app_load_plugin(instance, NfcMagicPluginIdScan)) return;

    nfc_magic_app_blink_start(instance);
    nfc_magic_app_start_work(instance, NfcMagicJobScan);
}

bool nfc_magic_scene_check_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventWorkerSuccess) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneMagicInfo);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneNotMagic);
            consumed = true;
        }
    }

    return consumed;
}

void nfc_magic_scene_check_on_exit(void* context) {
    NfcMagicApp* instance = context;

    if(!instance->scanner) return; // it never started

    nfc_magic_app_stop_work(instance);
    nfc_magic_app_blink_stop(instance);
}
