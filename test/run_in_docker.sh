#!/bin/sh
# Runs the unit tests without g++ on the PC. Needs Docker, and any image that has g++.
set -e
cd "$(dirname "$0")/.."
[ -d .pio/libdeps/native/Unity ] || pio pkg install -e native
docker run --rm -v "$PWD:/p:ro" -w /p "${IMAGE:-rust:1-bookworm}" bash -ec '
  unity=.pio/libdeps/native/Unity/src
  gcc -c $unity/unity.c -o /tmp/unity.o
  run() {
    g++ -std=gnu++17 -Wall -Wextra -Werror -I$unity -Ilib/$1/src test/test_$1/test_main.cpp \
      $(find lib/$1/src -name "*.cpp") /tmp/unity.o -o /tmp/$1 && /tmp/$1
  }
  jobs=""
  for t in brightness firmware_image http_request led_effects time_check; do run $t & jobs="$jobs $!"; done
  for job in $jobs; do wait $job; done'
