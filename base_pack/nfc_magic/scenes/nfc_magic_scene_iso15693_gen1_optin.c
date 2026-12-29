#include "../nfc_magic_app_i.h"
#include "../magic/protocols/iso15693/iso15693_poller.h"

// Shown mid-write when the gen2 backdoor left the UID unchanged (not a gen2 magic card, or not magic
// at all). Offers the destructive gen1 fallback as an explicit opt-in. Nothing
// has been written to the card yet, so declining leaves it untouched; accepting re-runs the write in
// gen1 mode (NfcMagicSceneWrite reads iso15693_force_gen1 and iso15693_mode on enter).
//
// gen1 sets the UID by writing blocks 56/57/62/63 with an ordinary write, which any writable tag
// accepts, so on one that isn't magic those four are gone. That is what the user consents to here. The
// screen does not say how well gen1 is validated: that is nothing to act on at this moment, and on a
// consent screen a reassurance can only change whether they say yes.
void nfc_magic_scene_iso15693_gen1_optin_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, "Not a gen2 card", nfc_magic_app_get_card_name(instance));
    magic_model_set_message(
        model, InkGlyphUnknown, "Try it as gen1?", "Can overwrite blocks", "56, 57, 62 and 63");
    // gen1 can't reproduce what the file holds in those blocks, so say so before it is too late. A
    // Write UID has no file.
    if(instance->iso15693_mode == NfcMagicIso15693ModeClone &&
       iso15693_poller_source_uses_gen1_blocks(
           nfc_device_get_data(instance->source_dev, NfcProtocolIso15693_3))) {
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            "Try it as gen1?",
            "Blocks 56, 57, 62, 63",
            "go, the file's data too");
    }
    model->hold_key = InputKeyRight;
    model->hold_action = "Try gen1";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_iso15693_gen1_optin_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventHeld) {
        // Opt in: re-run the write in gen1 mode. The gen2 attempt wrote nothing, so this is the
        // first thing to touch the card.
        instance->iso15693_force_gen1 = true;
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
        consumed = true;
    } else if(
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventLeft)) {
        // Decline: leave the card untouched.
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_iso15693_gen1_optin_on_exit(void* context) {
    UNUSED(context);
}
