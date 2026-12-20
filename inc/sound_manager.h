#ifndef SOUND_MANAGER_H
#define SOUND_MANAGER_H

#include <stdio.h>   // snprintf, perror, fprintf
#include <string.h>  // strlen
#include <unistd.h>  // access, write, close, usleep
#include <fcntl.h>   // open, O_WRONLY

#include "simon_says.h"

#define PWM_CHIP_PATH "/sys/class/pwm/pwmchip0"
#define PWM_CHANNEL 0

struct pwm_buzzer 
{
    char path[128];
    int exported;
};

int sound_manager_init(struct pwm_buzzer *buzzer);
int play_color_sound(struct pwm_buzzer *buzzer, enum led_id color);
int play_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz, unsigned int duration_ms);
void cleanup_buzzer(struct pwm_buzzer *buzzer);

#endif