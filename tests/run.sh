#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -O2 \
  -Ilib/RemoteCore/src -Ilib/TinyXML2/src \
  lib/RemoteCore/src/*.cpp lib/TinyXML2/src/tinyxml2.cpp tests/test_core.cpp -o build/test_core
./build/test_core
