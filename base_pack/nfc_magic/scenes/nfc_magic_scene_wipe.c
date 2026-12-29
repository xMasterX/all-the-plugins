#include "../nfc_magic_app_i.h"

NfcCommand nfc_magic_scene_wipe_gen1_poller_callback(Gen1aPollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen1aPollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen1aPollerEventTypeRequestMode) {
        event.data->request_mode.mode = Gen1aPollerModeWipe;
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

NfcCommand nfc_magic_scene_wipe_gen2_poller_callback(Gen2PollerEvent event, void* context) {
    NfcMagicApp* instance = context;

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen2PollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen2PollerEventTypeRequestMode) {
        event.data->poller_mode.mode = Gen2PollerModeWipe;
    } else if(event.type == Gen2PollerEventTypeRequestTargetData) {
        const MfClassicData* mfc_data =
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
        event.data->target_data.mfc_data = mfc_data;

    } else if(event.type == Gen2PollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen2PollerEventTypePartial) {
        instance->write_failed_count = event.data->partial.failed_count;
        instance->card_lost = event.data->partial.card_lost;
        memcpy(
            instance->write_failed_bitmap,
            event.data->partial.failed_bitmap,
            sizeof(event.data->partial.failed_bitmap));
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerPartial);
        command = NfcCommandStop;
    } else if(event.type == Gen2PollerEventTypeFail) {
        instance->card_lost = event.data->fail.card_lost;
        instance->gen2_card_changed = event.data->fail.card_changed;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

NfcCommand nfc_magic_scene_wipe_gen4_poller_callback(Gen4PollerEvent event, void* context) {
    NfcMagicApp* instance = context;

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen4PollerEventTypeCardDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen4PollerEventTypeRequestMode) {
        event.data->request_mode.mode = Gen4PollerModeWipe;
    } else if(event.type == Gen4PollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen4PollerEventTypeFail) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

void nfc_magic_scene_wipe_on_enter(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_show_card_search(instance, true);

    nfc_magic_app_blink_start(instance);

    instance->write_progress_current = 0;
    instance->write_failed_count = 0;
    memset(instance->write_failed_bitmap, 0, sizeof(instance->write_failed_bitmap));
    instance->card_lost = false;
    instance->gen2_card_changed = false;

    if(instance->protocol == NfcMagicProtocolGen1) {
        instance->write_progress_total = mf_classic_get_total_block_num(MfClassicType1k);
        instance->gen1a_poller = gen1a_poller_alloc(instance->nfc);
        gen1a_poller_set_uid_len(instance->gen1a_poller, instance->gen1_uid_len);
        gen1a_poller_start(
            instance->gen1a_poller, nfc_magic_scene_wipe_gen1_poller_callback, instance);
    } else if(nfc_magic_app_has_keys(instance)) {
        const MfClassicData* target =
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
        instance->write_progress_total = mf_classic_get_total_block_num(target->type);
        instance->gen2_poller = gen2_poller_alloc(instance->nfc);
        gen2_poller_start(
            instance->gen2_poller, nfc_magic_scene_wipe_gen2_poller_callback, instance);
    } else if(instance->protocol == NfcMagicProtocolGen4) {
        instance->write_progress_total = GEN4_POLLER_BLOCKS_TOTAL;
        instance->gen4_poller = gen4_poller_alloc(instance->nfc);
        gen4_poller_set_password(instance->gen4_poller, instance->gen4_password);
        gen4_poller_start(
            instance->gen4_poller, nfc_magic_scene_wipe_gen4_poller_callback, instance);
    }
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

    if(instance->protocol == NfcMagicProtocolGen1) {
        gen1a_poller_stop(instance->gen1a_poller);
        gen1a_poller_free(instance->gen1a_poller);
    } else if(nfc_magic_app_has_keys(instance)) {
        gen2_poller_stop(instance->gen2_poller);
        gen2_poller_free(instance->gen2_poller);
    } else if(instance->protocol == NfcMagicProtocolGen4) {
        nfc_magic_app_free_gen4_poller(instance);
    }
    nfc_magic_app_blink_stop(instance);
}
