#include "../nfc_magic_app_i.h"
#include "../helpers/mfc_write_plan.h"

// The question before every wipe. What goes is gone, so the answer is always a hold.

static void nfc_magic_scene_wipe_confirm_set_mf_classic(NfcMagicApp* instance, MagicModel* model) {
    const MfClassicData* target = nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
    const MfcWritePlan plan = mfc_write_plan_make(target, NULL);
    const uint16_t kept = plan.blocks_no_key + plan.blocks_locked;
    // Whether block 0 can be written shows only afterwards, except on a card that proved to be Gen 2
    const bool wipes_uid = (instance->protocol == NfcMagicProtocolGen2) &&
                           (mfc_write_plan_get_block(target, NULL, 0) == MfcBlockOk);

    magic_model_set_message(
        model,
        InkGlyphUnknown,
        NULL,
        wipes_uid ? "Data, keys and UID go." : "Data and keys go.",
        wipes_uid ? "The UID becomes zeros" : "The UID may stay");
    if(kept == 0) {
        snprintf(model->message.head, MAGIC_TEXT_SIZE, "All %u blocks", plan.blocks_total);
        return;
    }
    snprintf(
        model->message.head,
        MAGIC_TEXT_SIZE,
        "%u of %u blocks",
        plan.blocks_total - kept,
        plan.blocks_total);
    if(plan.blocks_no_key && plan.blocks_locked) {
        strlcpy(model->message.line2, "Rest: no key, or locked", MAGIC_TEXT_SIZE);
    } else if(plan.blocks_locked) {
        strlcpy(model->message.line2, "Rest: access bits lock it", MAGIC_TEXT_SIZE);
    } else {
        snprintf(
            model->message.line2,
            MAGIC_TEXT_SIZE,
            "Rest: no key, %u sector%s",
            plan.sectors_no_key,
            (plan.sectors_no_key == 1) ? "" : "s");
    }
}

void nfc_magic_scene_wipe_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, "Wipe?", nfc_magic_app_get_card_name(instance));
    model->hold_key = InputKeyRight;
    model->hold_action = "Wipe";

    switch(instance->protocol) {
    case NfcMagicProtocolGen1:
        magic_model_set_message(
            model, InkGlyphUnknown, "All 64 blocks", "Data and keys go.", "The UID becomes zeros");
        break;
    case NfcMagicProtocolGen2:
    case NfcMagicProtocolClassic:
        nfc_magic_scene_wipe_confirm_set_mf_classic(instance, model);
        break;
    case NfcMagicProtocolGen4:
        magic_model_set_message(
            model, InkGlyphUnknown, "Everything", "Data, UID, settings,", "and the password");
        break;
    case NfcMagicProtocolIso15693:
        // The app can't tell a gen3 card, which a wipe is reported to destroy for good: the wipe
        // does no detection of its own, so this can only be said of the ones it may meet. #255 is
        // about a check. 56, 57, 62 and 63 are ordinary data on gen2, and the UID's registers on
        // gen1: the wipe reads the UID again afterwards and reports it when it moved.
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            "Can kill a gen3 card",
            "All blocks go to zero,",
            "56, 57, 62, 63 too");
        break;
    default:
        magic_model_set_message(
            model, InkGlyphUnknown, "Everything", "Data and password go.", "The UID becomes zeros");
        break;
    }
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_wipe_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventHeld) {
        // The Ultralight and NfcV wipes are a write of blanks, which the write scene runs
        const bool is_write = (instance->protocol == NfcMagicProtocolUscuidUl) ||
                              (instance->protocol == NfcMagicProtocolIso15693);
        scene_manager_next_scene(
            instance->scene_manager, is_write ? NfcMagicSceneWrite : NfcMagicSceneWipe);
        consumed = true;
    } else if(
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventLeft)) {
        // Not the scene below: on MIFARE Classic that is the key search, which would start again
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_wipe_confirm_on_exit(void* context) {
    UNUSED(context);
}
