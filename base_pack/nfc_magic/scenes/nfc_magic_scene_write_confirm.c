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

static bool nfc_magic_scene_write_confirm_has_keys(const NfcMagicApp* instance) {
    return instance->protocol == NfcMagicProtocolGen2 ||
           instance->protocol == NfcMagicProtocolClassic;
}

static MfcWritePlan nfc_magic_scene_write_confirm_get_plan(const NfcMagicApp* instance) {
    if(nfc_magic_scene_write_confirm_has_keys(instance)) {
        return mfc_write_plan_make(
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic),
            nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic));
    }
    // No keys, no access bits: nothing but the file's own gaps
    MfcWritePlan plan = {};
    if(!nfc_magic_app_is_only_password_missing(instance)) {
        plan.blocks_not_in_file = nfc_magic_app_get_source_gaps(instance);
    }
    return plan;
}

// Block 0, or the first pages, hold the UID
static bool nfc_magic_scene_write_confirm_is_uid_written(const NfcMagicApp* instance) {
    if(!nfc_magic_scene_write_confirm_has_keys(instance)) {
        return nfc_magic_app_is_in_source(instance, 0);
    }
    return mfc_write_plan_get_block(
               nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic),
               nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic),
               0) == MfcBlockOk;
}

// The two rows under the file name. One reason has room for its own numbers, several share them.
static void nfc_magic_scene_write_confirm_set_warnings(
    const NfcMagicApp* instance,
    MagicModel* model,
    const MfcWritePlan* plan,
    bool uid_may_stay) {
    const uint16_t kept = mfc_write_plan_get_kept(plan);
    const char* unit = nfc_magic_text_unit(nfc_magic_app_is_source_in_pages(instance), kept);
    char text[MAGIC_TEXT_SIZE];

    const char* reasons[4];
    uint8_t count = 0;
    if(plan->blocks_no_key) reasons[count++] = "No key";
    if(plan->blocks_locked) reasons[count++] = "Locked";
    if(plan->blocks_not_in_file) reasons[count++] = "File gaps";
    if(plan->blocks_not_on_card) reasons[count++] = "Too small";

    if(count == 1) {
        char note[MAGIC_TEXT_SIZE] = "The old data stays there";
        if(plan->blocks_locked) {
            snprintf(text, sizeof(text), "Access bits lock %u %s", kept, unit);
        } else if(plan->blocks_not_in_file) {
            snprintf(text, sizeof(text), "%u %s not in the file", kept, unit);
        } else if(plan->blocks_not_on_card) {
            snprintf(text, sizeof(text), "%u %s don't fit", kept, unit);
            strlcpy(note, "The card is too small", sizeof(note));
        } else if(uid_may_stay) {
            snprintf(text, sizeof(text), "No key for %u %s", kept, unit);
        } else {
            snprintf(
                text,
                sizeof(text),
                "No key for %u sector%s",
                plan->sectors_no_key,
                (plan->sectors_no_key == 1) ? "" : "s");
            snprintf(note, sizeof(note), "%u %s won't be written", kept, unit);
        }
        if(uid_may_stay) strlcpy(note, "Some cards keep the old UID", sizeof(note));
        nfc_magic_scene_write_confirm_set_row(model, 1, MagicFormRowWarning, text, NULL);
        nfc_magic_scene_write_confirm_set_row(model, 2, MagicFormRowNote, note, NULL);
        return;
    }

    nfc_magic_scene_write_confirm_set_row(model, 1, MagicFormRowWarning, reasons[0], reasons[1]);
    if(count == 2) {
        snprintf(
            text,
            sizeof(text),
            uid_may_stay ? "%u old %s, UID may stay" : "%u %s won't be written",
            kept,
            unit);
        nfc_magic_scene_write_confirm_set_row(model, 2, MagicFormRowNote, text, NULL);
        return;
    }
    snprintf(text, sizeof(text), "%u stay", kept);
    nfc_magic_scene_write_confirm_set_row(
        model, 2, MagicFormRowWarning, reasons[2], (count == 3) ? text : reasons[3]);
}

void nfc_magic_scene_write_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(instance->source_dev, &uid_len);
    char uid_text[NFC_MAGIC_TEXT_UID_SIZE];

    const MfcWritePlan plan = nfc_magic_scene_write_confirm_get_plan(instance);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenForm, "Write?", nfc_magic_app_get_card_name(instance));
    nfc_magic_scene_write_confirm_set_row(
        model, 0, MagicFormRowFile, furi_string_get_cstr(instance->file_name), NULL);
    if(mfc_write_plan_get_kept(&plan)) {
        // The new UID takes the card's name's place
        const bool is_uid_written = nfc_magic_scene_write_confirm_is_uid_written(instance);
        nfc_magic_text_uid_end(uid_text, sizeof(uid_text), uid, uid_len);
        snprintf(model->info, sizeof(model->info), "UID %s", is_uid_written ? uid_text : "stays");
        // Whether block 0 can be written shows only afterwards, except on a card that proved to be
        // Gen 2
        nfc_magic_scene_write_confirm_set_warnings(
            instance, model, &plan, is_uid_written && instance->protocol != NfcMagicProtocolGen2);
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
        if(nfc_magic_scene_write_confirm_has_keys(instance)) {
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
