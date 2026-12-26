#!/bin/bash
# Runs the test next to this file. Double-click, or: bash vtprobe.command
cd "$(dirname "$0")" || exit 1
./vtprobe
echo
echo "You can close this window now."
