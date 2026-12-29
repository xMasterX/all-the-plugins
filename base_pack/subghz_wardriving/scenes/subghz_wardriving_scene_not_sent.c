#include "../subghz_wardriving_i.h"

// The scene state is the SubGhzTxRxStartTxState
void subghz_scene_not_sent_on_enter(void* context) {
    SubGhz* subghz = context;
    const bool blocked =
        scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneNotSent) ==
        SubGhzTxRxStartTxStateErrorOnlyRx;
    const char* text = blocked ? "Receive only on\nthis frequency" :
                       (subghz_wardriving_history_get_count(subghz->history) > 1) ?
                                 "Delete others\nto send this" :
                                 "Restart the app\nand try again";
    // Still that of the signal, RX is off
    const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_not_sent);
    strlcpy(model->title, blocked ? "Blocked" : "Memory full", sizeof(model->title));
    strlcpy(model->text, text, sizeof(model->text));
    subghz_format_radio(&preset, model->info);
    subghz_panel_unlock(subghz->panel);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_not_sent_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if((event.type == SceneManagerEventTypeCustom) &&
       (event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort))) {
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    }
    return false;
}

void subghz_scene_not_sent_on_exit(void* context) {
    UNUSED(context);
}
