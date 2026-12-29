# CourseProjectSimonSays
This will be the repo of the project


## Why does the game use a thread?
At first, the game had an input thread and a game thread, with a queue between them.
After starting the project, I noticed that the game doesn't need them: one thread can
check the buttons and run the game. That version is in the `watchdog` branch.

Now the game uses one extra thread, the **watchdog thread**. It checks that the game is
not stuck, and ends the game process if it is. The main process then starts the game
again. The main process could do this check too, but I wanted to show that I know how to
work with threads.
