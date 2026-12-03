CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -O2
LDFLAGS = -lm

EMCC = emcc
EMFLAGS = -std=c11 -Wall -Wextra -O2 \
	-s WASM=1 \
	-s ALLOW_MEMORY_GROWTH=1 \
	-s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","UTF8ToString"]'

TARGET = movie_server
SRCS = server.c movie_engine.c
OBJS = $(SRCS:.c=.o)
WASM_TARGET = public/movie_engine.js

.PHONY: all wasm clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c movie_engine.h
	$(CC) $(CFLAGS) -c $< -o $@

wasm: $(WASM_TARGET)

$(WASM_TARGET): movie_engine.c movie_engine.h
	mkdir -p public
	$(EMCC) $(EMFLAGS) movie_engine.c -o $(WASM_TARGET)

clean:
	rm -f $(OBJS) $(TARGET) public/movie_engine.js public/movie_engine.wasm
