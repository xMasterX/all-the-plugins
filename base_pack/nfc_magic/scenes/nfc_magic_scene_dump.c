#include "../nfc_magic_app_i.h"

enum {
    NfcMagicSceneDumpStateCardSearch,
    NfcMagicSceneDumpStateCardFound,
};

NfcCommand nfc_magic_scene_dump_gen1_poller_callback(Gen1aPollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen1aPollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen1aPollerEventTypeRequestMode) {
        event.data->request_mode.mode = Gen1aPollerModeDump;
    } else if(event.type == Gen1aPollerEventTypeRequestDataToDump) {
        event.data->data_to_dump.mfc_data = instance->dump_data;
    } else if(event.type == Gen1aPollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen1aPollerEventTypeFail) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

void nfc_magic_scene_dump_on_enter(void* context) {
    NfcMagicApp* instance = context;

    scene_manager_set_scene_state(
        instance->scene_manager, NfcMagicSceneDump, NfcMagicSceneDumpStateCardSearch);
    nfc_magic_app_show_card_search(instance, true);

    nfc_magic_app_blink_start(instance);

    instance->write_progress_current = 0;
    instance->write_progress_total = mf_classic_get_total_block_num(MfClassicType1k);

    if(instance->protocol == NfcMagicProtocolGen1) {
        instance->gen1a_poller = gen1a_poller_alloc(instance->nfc);
        gen1a_poller_set_uid_len(instance->gen1a_poller, instance->gen1_uid_len);
        gen1a_poller_start(
            instance->gen1a_poller, nfc_magic_scene_dump_gen1_poller_callback, instance);
    }
}

bool nfc_magic_scene_dump_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneDump, NfcMagicSceneDumpStateCardFound);
            nfc_magic_app_show_progress(
                instance, "Reading", nfc_magic_app_get_card_name(instance), "blocks");
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen1SaveName);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_app_show_fail(instance, NfcMagicFailReasonDump);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        if(scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneDump) ==
           NfcMagicSceneDumpStateCardFound) {
            instance->write_progress_current = gen1a_poller_get_progress(instance->gen1a_poller);
            nfc_magic_app_update_progress(instance);
        }
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_dump_on_exit(void* context) {
    NfcMagicApp* instance = context;

    if(instance->protocol == NfcMagicProtocolGen1) {
        gen1a_poller_stop(instance->gen1a_poller);
        gen1a_poller_free(instance->gen1a_poller);
    }

    nfc_device_set_data(instance->source_dev, NfcProtocolMfClassic, instance->dump_data);

    scene_manager_set_scene_state(
        instance->scene_manager, NfcMagicSceneDump, NfcMagicSceneDumpStateCardSearch);

    nfc_magic_app_blink_stop(instance);
}
