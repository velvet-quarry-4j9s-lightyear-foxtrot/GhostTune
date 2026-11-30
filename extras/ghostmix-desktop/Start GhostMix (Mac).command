#!/bin/bash
# GhostMix launcher for macOS. Double-click to run.
cd "$(dirname "$0")" || exit 1
echo "=== GhostMix ==="

PY=""
for c in python3.12 python3.13 python3.11 python3.10 python3; do
  if command -v "$c" >/dev/null 2>&1; then
    if "$c" -c 'import sys; sys.exit(0 if (3,10) <= sys.version_info[:2] <= (3,13) else 1)' >/dev/null 2>&1; then
      PY="$c"; break
    fi
  fi
done

if [ -z "$PY" ]; then
  echo ""
  echo "Python 3.10 - 3.13 was not found."
  echo "Install Python 3.12 from https://www.python.org/downloads/macos/ then double-click this file again."
  open "https://www.python.org/downloads/macos/"
  read -r -p "Press Enter to close..."
  exit 1
fi

if [ ! -x ".venv/bin/python" ]; then
  echo "First run: setting up GhostMix. This takes a few minutes and only happens once."
  "$PY" -m venv .venv || { echo "Could not create the environment."; read -r -p "Press Enter..."; exit 1; }
fi

if [ ! -f ".venv/installed.txt" ] || [ requirements.txt -nt ".venv/installed.txt" ]; then
  ".venv/bin/python" -m pip install --upgrade pip
  ".venv/bin/python" -m pip install -r requirements.txt || { echo "Install failed - check your internet connection and try again."; read -r -p "Press Enter..."; exit 1; }
  date > ".venv/installed.txt"
fi

".venv/bin/python" -m ghostmix.app
