#!/bin/sh
# Build and run all host tests. Requires an activated ESP-IDF shell (IDF_PATH set).
# Usage: host_test/run.sh [extra cmake configure options, e.g. -DHOST_TEST_DEMO_FAIL=ON]
set -e
dir=$(cd "$(dirname "$0")" && pwd)
cmake -S "$dir" -B "$dir/build" "$@"
cmake --build "$dir/build"
ctest --test-dir "$dir/build" --output-on-failure
