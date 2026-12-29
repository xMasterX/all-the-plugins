#include "../subghz_wardriving_i.h"

void subghz_scene_not_sent_on_enter(void* context) {
    SubGhz* subghz = context;
    const bool blocked = subghz->not_sent == SubGhzTxRxStartTxStateErrorOnlyRx;

    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_not_sent);
    strlcpy(model->title, blocked ? "Blocked" : "Memory full", sizeof(model->title));
    strlcpy(
        model->text,
        blocked ? "Receive only on\nthis frequency" : "Delete others\nto send this",
        sizeof(model->text));
    strlcpy(model->info, subghz->not_sent_radio, sizeof(model->info));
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
