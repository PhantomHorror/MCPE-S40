#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
sdk=$(cd "$app/../../.." && pwd)
source "$sdk/tools/env.sh"
jar_file=${1:-$sdk/homebrew/dist/mcpe/MCPES40.jar}
payload=${2:-$sdk/homebrew/build/mcpe/application.bin}
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
"$JAVA8_HOME/bin/javac" -cp "$jar_file:$SDK_CLASSES" -d "$build" "$app/tests/CheckPackagedGame.java"
"$JAVA8_HOME/bin/java" -cp "$jar_file:$build:$SDK_CLASSES" CheckPackagedGame "$payload"
