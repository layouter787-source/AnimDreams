#!/usr/bin/env bash
# Compila e roda os testes do núcleo C++20 no PC (g++ ou clang++).
set -e
cd "$(dirname "$0")"
CORE=../app/src/main/cpp/core
AB=../app/src/main/cpp/animbrush
${CXX:-g++} -std=c++20 -Wall -Wextra -O1 -g -fsanitize=address,undefined -I"$CORE" -I"$AB/include" core_tests.cpp "$CORE"/*.cpp "$AB"/src/*.cpp "$AB"/src/brushes/*.cpp -o /tmp/pd_tests -pthread
/tmp/pd_tests
