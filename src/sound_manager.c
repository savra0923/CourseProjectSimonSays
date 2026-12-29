#include <errno.h>
#include <string.h>

#include "inc/sound_manager.h"
#include "inc/logger.h"

int sound_manager_init(struct pwm_buzzer *buzzer)
{
    buzzer->pwm = pwm_new();
    if(buzzer->pwm == NULL) 
    {
        print_and_log(LOG_ERR, "pwm_new: %s", strerror(errno));
        return -1;
    }

    if(pwm_open(buzzer->pwm, PWM_CHIP, PWM_CHANNEL) < 0) 
    {
        print_and_log(LOG_ERR, "pwm_open(): %s", pwm_errmsg(buzzer->pwm));
        pwm_free(buzzer->pwm);
        buzzer->pwm = NULL;
        return -1;
    }

    /* If the game crashed during a tone, the buzzer is still on */
    (void)pwm_disable(buzzer->pwm);

    return 0;
}

int play_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz, unsigned int duration_ms)
{
    if(frequency_hz == 0 || buzzer->pwm == NULL)
    {
        print_and_log(LOG_ERR, "play_tone: invalid frequency or buzzer");
        return -1;
    }

    if(stop_requested)  /* every animation plays tones, so this ends them early */
        return -1;

    if(pwm_disable(buzzer->pwm) < 0) 
    {
        print_and_log(LOG_ERR, "Failed to disable PWM: %s", pwm_errmsg(buzzer->pwm));
        return -1;
    }

    if(pwm_set_frequency(buzzer->pwm, frequency_hz) < 0) 
    {
        print_and_log(LOG_ERR, "Failed to set PWM frequency: %s", pwm_errmsg(buzzer->pwm));
        return -1;
    }

    if (pwm_set_duty_cycle(buzzer->pwm, 0.50) < 0) 
    {
        print_and_log(LOG_ERR, "Failed to set PWM duty cycle: %s", pwm_errmsg(buzzer->pwm));
        return -1;
    }

    if(pwm_enable(buzzer->pwm) < 0) 
    {
        print_and_log(LOG_ERR, "Failed to enable PWM: %s", pwm_errmsg(buzzer->pwm));
        return -1;
    }

    usleep(duration_ms * 1000);

    if(pwm_disable(buzzer->pwm) < 0) 
    {
        print_and_log(LOG_ERR, "Failed to disable PWM: %s", pwm_errmsg(buzzer->pwm));
        return -1;
    }

    return 0;
}

int play_color_sound(struct pwm_buzzer *buzzer, enum led_id color)
{
    switch (color)
    {
        case LED_RED:
            return play_tone(buzzer, 440, 200);

        case LED_GREEN:
            return play_tone(buzzer, 523, 200);

        case LED_BLUE:
            return play_tone(buzzer, 659, 200);

        case LED_YELLOW:
            return play_tone(buzzer, 784, 200);

        default:
            print_and_log(LOG_ERR, "Unknown color");
            return -1;
    }
}


void stop_tone(struct pwm_buzzer *buzzer)
{
    if(buzzer->pwm != NULL)
        (void)pwm_disable(buzzer->pwm);
}

void cleanup_buzzer(struct pwm_buzzer *buzzer)
{
    if (buzzer->pwm == NULL)
        return;

    (void)pwm_disable(buzzer->pwm);
    pwm_close(buzzer->pwm);
    pwm_free(buzzer->pwm);
    buzzer->pwm = NULL;
}