# Reference: https://makefiletutorial.com/#getting-started
CC ?= gcc
CFLAGS ?= -Wall -Werror
LDFLAGS ?= -pthread

all: aesdsocket

aesdsocket: aesdsocket.c queue.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
clean:
	rm -f aesdsocket *.o

