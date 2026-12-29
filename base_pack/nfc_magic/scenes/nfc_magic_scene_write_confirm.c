#include "../nfc_magic_app_i.h"
#include "../helpers/mfc_write_plan.h"

// The question before a file is written. With nothing to warn about OK writes. Blocks that will keep
// what the card has now turn that into a hold, with every reason for them on the screen.

static void nfc_magic_scene_write_confirm_set_row(
    MagicModel* model,
    uint8_t row,
    MagicFormRowType type,
    const char* text,
    const char* value) {
    model->form[row].type = type;
    strlcpy(model->form[row].text, text, MAGIC_TEXT_SIZE);
    strlcpy(model->form[row].value, value ? value : "", MAGIC_TEXT_SIZE);
}

static MfcWritePlan nfc_magic_scene_write_confirm_get_plan(const NfcMagicApp* instance) {
    MfcWritePlan plan = {};
    if(nfc_device_get_protocol(instance->source_dev) != NfcProtocolMfClassic) return plan;

    if(instance->protocol == NfcMagicProtocolGen2 ||
       instance->protocol == NfcMagicProtocolClassic) {
        plan = mfc_write_plan_make(
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic),
            nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic));
    } else {
        // Written through a backdoor: no keys, no access bits
        plan.blocks_not_in_file = nfc_magic_app_get_missing_blocks(instance, NULL);
    }
    return plan;
}

// The two rows under the file name. One reason has room for its own numbers, several share them.
static void nfc_magic_scene_write_confirm_set_warnings(
    const NfcMagicApp* instance,
    MagicModel* model,
    const MfcWritePlan* plan) {
    const uint16_t kept = plan->blocks_no_key + plan->blocks_locked + plan->blocks_not_in_file;
    const uint8_t reasons = (plan->blocks_no_key ? 1 : 0) + (plan->blocks_locked ? 1 : 0) +
                            (plan->blocks_not_in_file ? 1 : 0);
    // Whether block 0 can be written shows only afterwards, except on a card that proved to be Gen 2
    const bool uid_may_stay = (instance->protocol != NfcMagicProtocolGen2);
    const char* uid_note = "Some cards keep the old UID";
    char text[MAGIC_TEXT_SIZE];

    if(reasons == 1) {
        const char* note = uid_may_stay ? uid_note : "They stay as they are";
        char kept_note[MAGIC_TEXT_SIZE];
        if(plan->blocks_locked) {
            snprintf(text, sizeof(text), "Access bits lock %u blocks", kept);
        } else if(plan->blocks_not_in_file) {
            snprintf(text, sizeof(text), "%u blocks not in the file", kept);
        } else if(uid_may_stay) {
            snprintf(text, sizeof(text), "No key for %u blocks", kept);
        } else {
            snprintf(
                text,
                sizeof(text),
                "No key for %u sector%s",
                plan->sectors_no_key,
                (plan->sectors_no_key == 1) ? "" : "s");
            snprintf(kept_note, sizeof(kept_note), "%u blocks won't be written", kept);
            note = kept_note;
        }
        nfc_magic_scene_write_confirm_set_row(model, 1, MagicFormRowWarning, text, NULL);
        nfc_magic_scene_write_confirm_set_row(model, 2, MagicFormRowNote, note, NULL);
        return;
    }

    nfc_magic_scene_write_confirm_set_row(
        model,
        1,
        MagicFormRowWarning,
        plan->blocks_no_key ? "No key" : "Locked",
        (plan->blocks_no_key && plan->blocks_locked) ? "Locked" : "File gaps");
    if(reasons == 3) {
        snprintf(text, sizeof(text), "%u stay", kept);
        nfc_magic_scene_write_confirm_set_row(model, 2, MagicFormRowWarning, "File gaps", text);
    } else {
        snprintf(
            text,
            sizeof(text),
            uid_may_stay ? "%u blocks stay, the UID may" : "%u blocks won't be written",
            kept);
        nfc_magic_scene_write_confirm_set_row(model, 2, MagicFormRowNote, text, NULL);
    }
}

void nfc_magic_scene_write_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(instance->source_dev, &uid_len);
    char uid_text[NFC_MAGIC_TEXT_UID_SIZE];

    const MfcWritePlan plan = nfc_magic_scene_write_confirm_get_plan(instance);
    const bool has_warnings = plan.blocks_no_key || plan.blocks_locked || plan.blocks_not_in_file;

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenForm, "Write?", nfc_magic_app_get_card_name(instance));
    nfc_magic_scene_write_confirm_set_row(
        model, 0, MagicFormRowFile, furi_string_get_cstr(instance->file_name), NULL);
    if(has_warnings) {
        // The new UID takes the card's name's place
        nfc_magic_text_uid_end(uid_text, sizeof(uid_text), uid, uid_len);
        snprintf(model->info, sizeof(model->info), "UID %s", uid_text);
        nfc_magic_scene_write_confirm_set_warnings(instance, model, &plan);
        model->hold_key = InputKeyOk;
        model->hold_action = "Write";
    } else {
        nfc_magic_text_uid_short(uid_text, sizeof(uid_text), uid, uid_len);
        nfc_magic_scene_write_confirm_set_row(model, 1, MagicFormRowFact, "New UID", uid_text);
        nfc_magic_scene_write_confirm_set_row(
            model, 2, MagicFormRowNote, "Some cards keep the old UID", NULL);
        model->left = "Back";
        model->ok = "Write";
    }
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_write_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom &&
       (event.event == MagicViewEventOk || event.event == MagicViewEventHeld)) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
        consumed = true;
    } else if(
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventLeft)) {
        if(instance->protocol == NfcMagicProtocolGen2 ||
           instance->protocol == NfcMagicProtocolClassic) {
            // The scene below is the key search, which would start again
            nfc_magic_app_switch_to_card_menu(instance);
        } else {
            scene_manager_previous_scene(instance->scene_manager);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_write_confirm_on_exit(void* context) {
    UNUSED(context);
}
