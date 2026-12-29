CC = /home/student/rpi-buildroot-2026.08/output/host/bin/aarch64-linux-gcc
SYSROOT = /home/student/rpi-buildroot-2026.08/output/staging

TARGET = bin/game_engine


SRC = src/main.c \
	  src/watchdog.c \
	  src/thread_manager.c \
	  src/game_engine.c \
	  src/sound_manager.c \
      src/input_manager.c \
	  src/button_queue.c \
	  src/led_manager.c \
	  src/logger.c \
	  src/stats_manager.c

HEADER = inc/simon_says.h \
		 inc/game_engine.h \
		 inc/thread_manager.h \
		 inc/watchdog.h \
		 inc/sound_manager.h \
         inc/input_manager.h \
		 inc/button_queue.h \
		 inc/led_manager.h \
		 inc/logger.h \
		 inc/stats_manager.h

CFLAGS = --sysroot=$(SYSROOT) -Wall -Wextra
LDFLAGS = -L$(SYSROOT)/usr/lib
LDLIBS = -lgpiod -lperiphery

.PHONY: all install clean

all: $(TARGET)

$(TARGET): $(SRC) $(HEADER)
	mkdir -p bin
	$(CC) $(CFLAGS) -pthread -I. $(SRC) -o $@ $(LDFLAGS) $(LDLIBS)

# Buildroot calls this. DESTDIR is the folder that becomes the Pi's filesystem
install: $(TARGET)
	install -D -m 0755 $(TARGET) $(DESTDIR)/usr/bin/game_engine
	install -D -m 0644 system/simon_says.conf $(DESTDIR)/etc/rsyslog.d/simon_says.conf
	install -D -m 0600 system/monitrc $(DESTDIR)/etc/monitrc

clean:
	rm -f $(TARGET)
