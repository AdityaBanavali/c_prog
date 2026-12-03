CC      = gcc
CFLAGS  = -Wall -Wextra -Werror -std=c11 -O2 -Iinclude
TARGET  = arms
SRCS    = src/main.c src/hash_table.c src/records.c src/storage.c src/utils.c
OBJS    = $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

src/%.o: src/%.c include/arms.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)
