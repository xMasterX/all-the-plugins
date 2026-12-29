#include "panel.h"

#include <furi.h>

#define HOLD_FRAME_MS 50

struct SubGhzPanel {
    View* view;
    FuriTimer* timer;
    SubGhzPanelCallback callback;
    void* context;
};

static void subghz_panel_draw(Canvas* canvas, void* model) {
    const SubGhzPanelModel* panel = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(panel->draw) panel->draw(canvas, panel);
}

static void subghz_panel_hold(SubGhzPanel* panel, bool down) {
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        { ink_hold_set(&model->hold, down, furi_get_tick()); },
        true);
    if(down) {
        furi_timer_start(panel->timer, HOLD_FRAME_MS);
    } else {
        furi_timer_stop(panel->timer);
    }
}

static void subghz_panel_timer(void* context) {
    SubGhzPanel* panel = context;
    bool full = false;
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        {
            full = ink_hold_progress(&model->hold, furi_get_tick()) >= 1.0f;
            if(full) ink_hold_set(&model->hold, false, 0);
        },
        true);
    if(full) panel->callback(panel->context, SUBGHZ_PANEL_HELD);
}

static bool subghz_panel_input(InputEvent* event, void* context) {
    SubGhzPanel* panel = context;
    if((event->key == InputKeyBack) || (event->type == InputTypeLong)) return false;

    bool holds = false;
    bool moved = false;
    const bool step = (event->type == InputTypeShort) || (event->type == InputTypeRepeat);
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        {
            holds = model->asks_to_hold;
            if(model->rows && step &&
               ((event->key == InputKeyUp) || (event->key == InputKeyDown))) {
                ink_list_move(
                    &model->list, (event->key == InputKeyUp) ? -1 : 1, model->count, model->rows);
                moved = true;
            }
        },
        moved);
    if(moved) return true;

    // Any other key lets go as well
    if(holds && ((event->type == InputTypePress) || (event->type == InputTypeRelease))) {
        subghz_panel_hold(panel, (event->key == InputKeyRight) && (event->type == InputTypePress));
    }
    panel->callback(panel->context, SUBGHZ_PANEL_KEY(event->key, event->type));
    return true;
}

static void subghz_panel_exit(void* context) {
    subghz_panel_hold(context, false);
}

SubGhzPanel* subghz_panel_alloc(SubGhzPanelCallback callback, void* context) {
    SubGhzPanel* panel = malloc(sizeof(SubGhzPanel));
    panel->callback = callback;
    panel->context = context;
    panel->timer = furi_timer_alloc(subghz_panel_timer, FuriTimerTypePeriodic, panel);
    panel->view = view_alloc();
    view_allocate_model(panel->view, ViewModelTypeLocking, sizeof(SubGhzPanelModel));
    view_set_context(panel->view, panel);
    view_set_draw_callback(panel->view, subghz_panel_draw);
    view_set_input_callback(panel->view, subghz_panel_input);
    view_set_exit_callback(panel->view, subghz_panel_exit);
    return panel;
}

void subghz_panel_free(SubGhzPanel* panel) {
    furi_assert(panel);
    furi_timer_free(panel->timer);
    view_free(panel->view);
    free(panel);
}

View* subghz_panel_get_view(SubGhzPanel* panel) {
    furi_assert(panel);
    return panel->view;
}

SubGhzPanelModel* subghz_panel_open(SubGhzPanel* panel, SubGhzPanelDraw draw) {
    // The next screen uses the same view, so nobody calls its exit callback
    subghz_panel_hold(panel, false);
    SubGhzPanelModel* model = subghz_panel_lock(panel);
    memset(model, 0, sizeof(SubGhzPanelModel));
    model->draw = draw;
    model->heard = SUBGHZ_GEO_NONE;
    return model;
}

SubGhzPanelModel* subghz_panel_lock(SubGhzPanel* panel) {
    furi_assert(panel);
    return view_get_model(panel->view);
}

void subghz_panel_unlock(SubGhzPanel* panel) {
    furi_assert(panel);
    view_commit_model(panel->view, true);
}

uint16_t subghz_panel_get_selected(SubGhzPanel* panel) {
    uint16_t selected;
    with_view_model(
        panel->view, SubGhzPanelModel * model, { selected = model->list.selected; }, false);
    return selected;
}
