CC = gcc
CFLAGS = -Wall -Wextra -std=c99

SRCS = smallsh.c
OBJS = $(SRCS:.c=.o)
EXEC = smallsh

.PHONY: all clean

all: $(EXEC)

$(EXEC): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(EXEC)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(EXEC)
	
	f
