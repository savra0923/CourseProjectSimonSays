#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "inc/stats_manager.h"
#include "inc/logger.h"

/* Add one correct press to the current run */
void add_reaction_time(struct run_stats *run, long reaction_ms)
{
    if(reaction_ms < MIN_REACTION_MS)
        return;

    run->total_reaction_ms += reaction_ms;
    run->reaction_count++;

    if(run->fastest_reaction_ms == 0 || reaction_ms < run->fastest_reaction_ms)
        run->fastest_reaction_ms = reaction_ms;
}

long average_reaction_ms(const struct run_stats *run)
{
    if(run->reaction_count == 0)
        return 0;

    return run->total_reaction_ms / run->reaction_count;
}

/* Read stats.txt. If it does not exist yet, everything stays 0. */
static int load_totals(struct total_stats *totals)
{
    FILE *file = fopen(TOTALS_FILE, "r");

    if(file == NULL)
    {
        if(errno == ENOENT)
            return 0;

        print_and_log(LOG_ERR, "Failed to open %s: %s", TOTALS_FILE, strerror(errno));
        return -1;
    }

    int values_read = fscanf(file,
                             "games_played=%d high_score=%d total_score=%d fastest_reaction_ms=%ld",
                             &totals->games_played, &totals->high_score,
                             &totals->total_score, &totals->fastest_reaction_ms);
    fclose(file);

    if(values_read != 4)
    {
        print_and_log(LOG_ERR, "%s is damaged, starting from 0", TOTALS_FILE);
        memset(totals, 0, sizeof(*totals));
    }

    return 0;
}

static int save_totals(const struct total_stats *totals)
{
    FILE *file = fopen(TOTALS_FILE, "w");

    if(file == NULL)
    {
        print_and_log(LOG_ERR, "Failed to write %s: %s", TOTALS_FILE, strerror(errno));
        return -1;
    }

    fprintf(file, "games_played=%d\nhigh_score=%d\ntotal_score=%d\nfastest_reaction_ms=%ld\n",
            totals->games_played, totals->high_score,
            totals->total_score, totals->fastest_reaction_ms);

    if(fclose(file) != 0)
    {
        print_and_log(LOG_ERR, "Failed to write %s: %s", TOTALS_FILE, strerror(errno));
        return -1;
    }

    return 0;
}

/* Add this run to last_runs.txt and keep only the newest MAX_SAVED_RUNS */
static int save_run(const struct run_stats *run)
{
    char runs[MAX_SAVED_RUNS][MAX_RUN_LENGTH];
    char date[32];
    int run_count = 0;
    time_t now = time(NULL);

    /* 1. Read the runs that are already saved */
    FILE *file = fopen(LAST_RUNS_FILE, "r");

    if(file != NULL)
    {
        while(run_count < MAX_SAVED_RUNS && fgets(runs[run_count], MAX_RUN_LENGTH, file) != NULL)
            run_count++;
            
        fclose(file);
    }
    else if(errno != ENOENT)
    {
        print_and_log(LOG_ERR, "Failed to open %s: %s", LAST_RUNS_FILE, strerror(errno));
        return -1;
    }

    /* 2. If the list is full, drop the oldest run by moving the others up */
    if(run_count == MAX_SAVED_RUNS)
    {
        memmove(runs[0], runs[1], (MAX_SAVED_RUNS - 1) * MAX_RUN_LENGTH);
        run_count--;
    }

    /* 3. Add the new run at the end */
    strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&now));
    snprintf(runs[run_count], MAX_RUN_LENGTH,
             "%s score=%d reason=%s average_reaction_ms=%ld fastest_reaction_ms=%ld\n",
             date, run->score, run->end_reason,
             average_reaction_ms(run), run->fastest_reaction_ms);
    run_count++;

    /* 4. Write the whole list back */
    file = fopen(LAST_RUNS_FILE, "w");
    if(file == NULL)
    {
        print_and_log(LOG_ERR, "Failed to write %s: %s", LAST_RUNS_FILE, strerror(errno));
        return -1;
    }

    for(int i = 0; i < run_count; i++)
        fputs(runs[i], file);

    if(fclose(file) != 0)
    {
        print_and_log(LOG_ERR, "Failed to write %s: %s", LAST_RUNS_FILE, strerror(errno));
        return -1;
    }

    return 0;
}

/* Called once at the end of every game */
int save_stats(const struct run_stats *run)
{
    struct total_stats totals = {0};

    if(mkdir(STATS_FOLDER, 0755) < 0 && errno != EEXIST)
    {
        print_and_log(LOG_ERR, "Failed to create %s: %s", STATS_FOLDER, strerror(errno));
        return -1;
    }

    if(save_run(run) < 0)
        return -1;

    if(load_totals(&totals) < 0)
        return -1;

    totals.games_played++;
    totals.total_score += run->score;

    if(run->score > totals.high_score)
    {
        totals.high_score = run->score;
        print_and_log(LOG_INFO, "New high score: %d!", run->score);
    }

    if(run->fastest_reaction_ms > 0 &&
       (totals.fastest_reaction_ms == 0 || run->fastest_reaction_ms < totals.fastest_reaction_ms))
        totals.fastest_reaction_ms = run->fastest_reaction_ms;

    return save_totals(&totals);
}
