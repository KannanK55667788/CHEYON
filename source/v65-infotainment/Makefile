CC ?= gcc
CFLAGS ?= -O2 -g
CPPFLAGS += $(shell pkg-config --cflags egl glesv2 libcurl libjpeg)
LDLIBS += $(shell pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
.PHONY: all clean
all: horizon_debian cheyon_audio
horizon_debian: src/debian_main.c src/main.c $(wildcard src/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -pthread -o $@ src/debian_main.c $(LDLIBS)
cheyon_audio: cheyon_audio.c
	$(CC) $(CFLAGS) -std=c11 -Wall -Wextra -o $@ $< -lm
clean:
	rm -f horizon_debian cheyon_audio
