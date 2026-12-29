#include "../nfc_magic_app_i.h"

static void nfc_magic_scene_write_uid_confirm_set_uid(
    MagicModel* model,
    uint8_t row,
    const char* label,
    const uint8_t* uid,
    uint8_t uid_len) {
    model->form[row].type = MagicFormRowFact;
    strlcpy(model->form[row].text, label, MAGIC_TEXT_SIZE);
    nfc_magic_text_uid(model->form[row].value, MAGIC_TEXT_SIZE, uid, uid_len);
}

// One line for what the write brings with it. NULL when that is just the new UID.
static const char* nfc_magic_scene_write_uid_confirm_get_note(const NfcMagicApp* instance) {
    if(instance->protocol == NfcMagicProtocolIso15693) return "Works on magic cards only";

    // Some readers take an 88 at the start of a cascade level for a cascade tag
    const bool is_misread =
        nfc_magic_uid_has_cascade_tag_clash(instance->new_uid, instance->new_uid_len);
    switch(instance->protocol) {
    case NfcMagicProtocolGen4:
        // The poller checks the live config; what the scan saw may be out of date by now.
        return is_misread ? "Shadow mode off, 88 may misread" : "Turns shadow mode off";
    case NfcMagicProtocolGen2:
    case NfcMagicProtocolClassic:
        // FUID tags answer like Gen 2 until their block 0 is written once.
        return is_misread ? "Locks FUID, 88 may misread" : "FUID cards lock after this";
    default:
        return is_misread ? "Some readers misread the 88" : NULL;
    }
}

void nfc_magic_scene_write_uid_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const bool is_iso15693 = (instance->protocol == NfcMagicProtocolIso15693);
    // A tag that only answered its backdoor gave no UID, and the scan never reads that of an NfcV
    // card: only Info does.
    const bool is_uid_known = is_iso15693 ? (instance->iso15693_data->uid[0] == 0xE0) :
                                            (instance->card_uid_len == instance->new_uid_len);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenForm, "Write UID?", nfc_magic_app_get_card_name(instance));
    if(is_iso15693) {
        nfc_magic_scene_write_uid_confirm_set_uid(
            model, 0, "Now", instance->iso15693_data->uid, ISO15693_3_UID_SIZE);
        nfc_magic_scene_write_uid_confirm_set_uid(
            model, 1, "New", instance->iso15693_target_uid, ISO15693_3_UID_SIZE);
    } else {
        nfc_magic_scene_write_uid_confirm_set_uid(
            model, 0, "Now", instance->card_uid, instance->new_uid_len);
        nfc_magic_scene_write_uid_confirm_set_uid(
            model, 1, "New", instance->new_uid, instance->new_uid_len);
    }
    if(!is_uid_known) {
        strlcpy(model->form[0].value, is_iso15693 ? "not read yet" : "unknown", MAGIC_TEXT_SIZE);
    }

    const char* note = nfc_magic_scene_write_uid_confirm_get_note(instance);
    if(note) {
        model->form[2].type = MagicFormRowNote;
        strlcpy(model->form[2].text, note, MAGIC_TEXT_SIZE);
    }
    model->left = "Back";
    model->ok = "Write";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_write_uid_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MagicViewEventLeft) {
            consumed = scene_manager_previous_scene(instance->scene_manager);
        } else if(event.event == MagicViewEventOk) {
            if(instance->protocol == NfcMagicProtocolGen2 ||
               instance->protocol == NfcMagicProtocolClassic) {
                // Block 0 is behind sector 0's keys: the dict attack finds them and reads it.
                scene_manager_next_scene(
                    instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
            } else {
                scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
            }
            consumed = true;
        }
    }
    return consumed;
}

void nfc_magic_scene_write_uid_confirm_on_exit(void* context) {
    UNUSED(context);
}
