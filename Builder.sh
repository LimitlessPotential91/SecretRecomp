#!/bin/sh
if ! command -v python3 >/dev/null; then
    echo "Missing Python 3.10+ with Tkinter. Install python3 or use SecretRecompLauncher.AppImage." >&2
    exit 1
fi
exec python3 "$(dirname "$0")/builder.py" "$@"
