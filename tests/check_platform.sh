#!/usr/bin/env bash
# Checa a SINTAXE do código Android (JNI/EGL/GLES/MediaCodec) no PC, usando cabeçalhos stub.
set -e
cd "$(dirname "$0")"
P=../app/src/main/cpp
for f in jni_bridge gl_renderer media_export; do
  ${CXX:-g++} -std=c++20 -Wall -Wextra -fsyntax-only -Istubs -I$P/core -I$P/animbrush/include -I$P/platform $P/platform/$f.cpp
  echo "$f: sintaxe OK"
done
