#include "../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexWrite, // clone a saved .nfc onto the card (like the other magic types)
    ItemIndexWriteUid, // enter a UID by hand
    ItemIndexWipe, // zero every data block, 56/57/62/63 included
    ItemIndexInfo, // read + show the card in front of you
};

// Start the UID editor from the card's own UID if "Info" has read it since the scan, otherwise from a
// valid E0-prefixed template.
static void nfc_magic_scene_iso15693_seed_target_uid(NfcMagicApp* app) {
    memcpy(app->iso15693_target_uid, app->iso15693_data->uid, ISO15693_3_UID_SIZE);
    if(app->iso15693_target_uid[0] != 0xE0) {
        memset(app->iso15693_target_uid, 0, ISO15693_3_UID_SIZE);
        app->iso15693_target_uid[0] = 0xE0;
    }
}

void nfc_magic_scene_iso15693_on_enter(void* context) {
    NfcMagicApp* app = context;
    app->write_uid_mode = false; // the other families' Write UID; this menu's is iso15693_mode

    MagicModel* model = nfc_magic_app_open_card_menu(app);
    magic_model_add_item(model, ItemIndexWrite, "Write", NULL);
    magic_model_add_item(model, ItemIndexWriteUid, "Write UID", NULL);
    magic_model_add_item(model, ItemIndexWipe, "Wipe", NULL);
    magic_model_add_item(model, ItemIndexInfo, "Info", NULL);
    magic_model_select_item(
        model, scene_manager_get_scene_state(app->scene_manager, NfcMagicSceneIso15693));
    nfc_magic_app_show_screen(app);
}

bool nfc_magic_scene_iso15693_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= ItemIndexInfo) {
            scene_manager_set_scene_state(app->scene_manager, NfcMagicSceneIso15693, event.event);
            consumed = true;
        }
        if(event.event == ItemIndexWrite) {
            // Clone a saved ISO15693 .nfc onto the magic card, via the shared file-select + write
            // flow (same as Gen1/Gen2/USCUID-UL).
            app->iso15693_mode = NfcMagicIso15693ModeClone;
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneFileSelect);
        } else if(event.event == ItemIndexWriteUid) {
            app->iso15693_mode = NfcMagicIso15693ModeWriteUid;
            nfc_magic_scene_iso15693_seed_target_uid(app);
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneIso15693WriteInput);
        } else if(event.event == ItemIndexWipe) {
            // Zero every data block, 56/57/62/63 included (no source file).
            app->iso15693_mode = NfcMagicIso15693ModeWipe;
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneWipeConfirm);
        } else if(event.event == ItemIndexInfo) {
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneIso15693GetInfo);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(app);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_iso15693_on_exit(void* context) {
    UNUSED(context);
}
