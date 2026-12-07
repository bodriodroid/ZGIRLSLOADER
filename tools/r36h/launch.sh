#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# R36H uses SDL's direct DRM/KMS video backend, not Android or an X11 desktop.
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-kmsdrm}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa}"
export ZDROID_R36H=1
export ZDROID_FULLSCREEN=1
export ZDROID_DATA="${ZDROID_DATA:-$ROOT/data}"

mkdir -p "$ZDROID_DATA"
cd "$ROOT"
exec "$ROOT/zdroid_viewer" "$@"
