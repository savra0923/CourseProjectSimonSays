# CourseProjectSimonSays
This will be the repo of the project


## Why does the game use threads?
After starting the project, I noticed that the game doesn't really need threads: one
thread could check the buttons and run the game. I kept them to show that I know how to
work with threads.

- **Input thread:** watches the buttons and puts every press in a queue.
- **Game thread:** takes the presses from the queue and runs the state machine.

They share the queue safely with a mutex and a condition variable. Each thread has a
watchdog and a cancellation handler, and is restarted if it fails or gets stuck.
