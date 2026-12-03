#!/usr/bin/env bash
set -euo pipefail

mkdir -p public

emcc -std=c11 -Wall -Wextra -O2 \
  movie_engine.c \
  -o public/movie_engine.js \
  -s WASM=1 \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","UTF8ToString"]'
