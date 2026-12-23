#ifndef STATS_MANAGER_H
#define STATS_MANAGER_H

#define STATS_FOLDER "/root/simon_says"
#define TOTALS_FILE STATS_FOLDER "/stats.txt"
#define LAST_RUNS_FILE STATS_FOLDER "/last_runs.txt"

#define MAX_SAVED_RUNS 15
#define MAX_RUN_LENGTH 160      /* longest line in last_runs.txt */
#define MIN_REACTION_MS 100     /* faster than this = pressed before the turn started */

/* Statistics of the game being played now */
struct run_stats {
    int score;
    const char *end_reason;
    long total_reaction_ms;
    int reaction_count;
    long fastest_reaction_ms;   /* 0 = none measured yet */
};

/* Statistics of all the games ever played */
struct total_stats {
    int games_played;
    int high_score;
    int total_score;
    long fastest_reaction_ms;   /* 0 = none measured yet */
};

void add_reaction_time(struct run_stats *run, long reaction_ms);
long average_reaction_ms(const struct run_stats *run);
int save_stats(const struct run_stats *run);

#endif
