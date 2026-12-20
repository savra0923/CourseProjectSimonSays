#include "inc/sound_manager.h"

static int write_pwm_value(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY);

    if(fd < 0) 
    {
        perror(path);
        return -1;
    }

    if(write(fd, value, strlen(value)) < 0) 
    {
        perror(path);
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

int sound_manager_init(struct pwm_buzzer *buzzer)
{
    char path[128];

    snprintf(path, sizeof(path), "%s/pwm%d", PWM_CHIP_PATH, PWM_CHANNEL);

    if(access(path, F_OK) != 0) 
    {
        snprintf(path, sizeof(path), "%s/export", PWM_CHIP_PATH);

        char channel[16];
        snprintf(channel, sizeof(channel), "%d", PWM_CHANNEL);

        if(write_pwm_value(path, channel) < 0)
            return -1;

        buzzer->exported = 1;
    }

    snprintf(buzzer->path, sizeof(buzzer->path), "%s/pwm%d", PWM_CHIP_PATH, PWM_CHANNEL);

    return 0;
}

int play_tone(struct pwm_buzzer *buzzer, unsigned int frequency_hz, unsigned int duration_ms)
{
    char path[160];
    char value[32];

    if(frequency_hz == 0)
        return -1;

    unsigned int period_ns = 1000000000U / frequency_hz;
    unsigned int duty_ns = period_ns / 2;

    /* Disable PWM before changing its configuration */
    snprintf(path, sizeof(path), "%s/enable", buzzer->path);

    if(write_pwm_value(path, "0") < 0)
        return -1;

    /* Set duty cycle to zero before changing period */
    snprintf(path, sizeof(path), "%s/duty_cycle", buzzer->path);

    if(write_pwm_value(path, "0") < 0)
        return -1;

    /* Set frequency */
    snprintf(path, sizeof(path), "%s/period", buzzer->path);
    snprintf(value, sizeof(value), "%u", period_ns);

    if(write_pwm_value(path, value) < 0)
        return -1;

    /* Set 50% duty cycle */
    snprintf(path, sizeof(path), "%s/duty_cycle", buzzer->path);
    snprintf(value, sizeof(value), "%u", duty_ns);

    if(write_pwm_value(path, value) < 0)
        return -1;

    /* Start sound */
    snprintf(path, sizeof(path), "%s/enable", buzzer->path);

    if(write_pwm_value(path, "1") < 0)
        return -1;

    usleep(duration_ms * 1000);

    /* Stop sound */
    return write_pwm_value(path, "0");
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
            fprintf(stderr, "Unknown color\n");
            return -1;
    }
}

void cleanup_buzzer(struct pwm_buzzer *buzzer)
{
    char path[160];

    snprintf(path, sizeof(path), "%s/enable", buzzer->path);
    (void)write_pwm_value(path, "0");

    if (buzzer->exported) {
        snprintf(path, sizeof(path), "%s/unexport", PWM_CHIP_PATH);
        (void)write_pwm_value(path, "0");
    }
}