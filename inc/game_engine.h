#ifndef GAME_ENGINE_H
#define GAME_ENGINE_H

#include "simon_says.h"
#include "led_manager.h"
#include "input_manager.h"
#include "sound_manager.h"
#include "stats_manager.h"

/* What the game is doing right now */
enum game_state {
    STATE_IDLE,            /* waiting for a player */
    STATE_START_GAME,      /* new log file and start animation */
    STATE_SHOW_SEQUENCE,   /* add one color and show the whole sequence */
    STATE_WAIT_FOR_INPUT,  /* waiting for the player to press a button */
    STATE_CHECK_INPUT,     /* was it the right button? */
    STATE_GAME_OVER,       /* animation, score and statistics */
    STATE_EXIT             /* stop request or error: leave the program */
};

/* Everything the states need to share */
struct simon_game {
    struct led_manager leds;
    struct input_manager inputs;
    struct pwm_buzzer buzzer;
    struct run_stats run;   /* statistics of the current game */
    int player_index;       /* which color of the sequence the player must press now */
    enum led_id pressed;    /* the last button pressed */
    long reaction_ms;       /* how long that press took */
    int has_next_press;     /* 1 = the player already pressed the next button */
    enum led_id next_press; /* which button that was */
};

/* The whole game, from opening the hardware to closing it. Runs in the child process.
   Returns the exit code */
int run_game(void);

#endif
