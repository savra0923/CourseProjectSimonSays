CC = /home/student/rpi-buildroot-2026.08/output/host/bin/aarch64-linux-gcc
SYSROOT = /home/student/rpi-buildroot-2026.08/output/staging

TARGET = bin/game_engine
SRC = src/game_engine.c src/sound_manager.c src/input_manager.c
HEADER = inc/simon_says.h inc/sound_manager.h inc/input_manager.h

CFLAGS = --sysroot=$(SYSROOT) -Wall -Wextra -I.
LDFLAGS = -lgpiod

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRC) $(HEADER)
	mkdir -p bin
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)