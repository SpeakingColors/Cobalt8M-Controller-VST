#!/bin/sh
# Pure C++ checks (no JUCE, no synth): documents against the map, encoding, value names, patch layout and the link to a simulated Cobalt8.
set -e; cd "$(dirname "$0")/.."; t=$(mktemp -d); f="-std=c++17 -O1 -g -Wall -Wextra -Werror -Wno-misleading-indentation ${SAN:--fsanitize=address,undefined}"
python3 tests/check_docs.py
c++ $f tests/test_core.cpp -o "$t/core" && "$t/core" map/params.csv
c++ $f tests/test_link.cpp -o "$t/link" && "$t/link" map/params.csv
rm -rf "$t"
