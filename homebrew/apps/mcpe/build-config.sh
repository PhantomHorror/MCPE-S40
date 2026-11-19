# SPDX-License-Identifier: MIT
# shellcheck shell=bash disable=SC2034
# Shared native build for Nokia 6300, 6303 classic and Asha 302.
ARTIFACT=MCPES40
APP_FLAGS=(-O3 -DMCPE_NATIVE "-I$S40_APP_DIR/native")
APP_SOURCES=(
  "$S40_APP_DIR/native/main.c"
  "$S40_APP_DIR/native/fx.c"
  "$S40_APP_DIR/native/vid.c"
  "$S40_APP_DIR/native/tiles.c"
  "$S40_APP_DIR/native/world.c"
  "$S40_APP_DIR/native/gen.c"
  "$S40_APP_DIR/native/ren.c"
  "$S40_APP_DIR/native/ent.c"
  "$S40_APP_DIR/native/game.c"
  "$S40_APP_DIR/native/ui.c"
  "$S40_APP_DIR/native/store.c"
  "$S40_APP_DIR/native/snd.c"
  "${MCPE_ASSETS_BUILD:-$PROJECT_DIR/build/mcpe-assets}/assets_data.c"
)
