#!/bin/sh
# Compile and run the tests of the hardware-independent logic on the PC.
# Call from the sketch folder: sh tests/host/run.sh   (needs g++, e.g. in WSL)
set -e
cd "$(dirname "$0")/../.."
mkdir -p build
g++ -std=c++17 -O1 -Wall -Wextra -Werror -Isrc \
    tests/host/test_host.cpp src/checksum.cpp \
    -o build/test_host
./build/test_host
