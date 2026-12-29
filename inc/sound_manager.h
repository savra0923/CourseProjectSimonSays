#ifndef SOUND_MANAGER_H
#define SOUND_MANAGER_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "simon_says.h"
#include <periphery/pwm.h>

#define PWM_CHIP 0
#define PWM_CHANNEL 0

#define COLOR_SOUND_MS 200

struct pwm_buzzer 
{
    pwm_t *pwm;
};

int sound_manager_init(struct pwm_buzzer *buzzer);
int play_color_sound(struct pwm_buzzer *buzzer, enum led_id color);
int start_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz);
int start_color_sound(struct pwm_buzzer *buzzer, enum led_id color);
int play_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz, unsigned int duration_ms);
int stop_tone(struct pwm_buzzer *buzzer);
void cleanup_buzzer(struct pwm_buzzer *buzzer);

#endif