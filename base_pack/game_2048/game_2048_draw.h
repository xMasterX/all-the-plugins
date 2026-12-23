#pragma once

#include <furi.h>
#include <gui/canvas.h>

#define CELLS_COUNT           4
#define CELL_VALUE_MAX        16 // 2 to the power of 16, the last one with a picture
#define MENU_ITEMS_COUNT      3 // Resume, New game, Save and exit
#define GAME_OVER_ITEMS_COUNT 2 // New game, Exit

typedef enum {
    GameStateMenu,
    GameStateInProgress,
    GameStateGameOver,
    GameStateNewGame, // asks before the current game is lost
} State;

// Saved to the SD card as it is: another layout or size loses the saved games
typedef struct {
    FuriMutex* mutex;
    State state;
    uint8_t table[CELLS_COUNT][CELLS_COUNT];
    uint32_t score;
    uint32_t moves;
    int8_t selected_menu_item;
    uint32_t top_score;
} GameState;

void game_2048_draw(Canvas* canvas, const GameState* game_state);
