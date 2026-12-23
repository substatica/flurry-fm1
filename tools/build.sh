#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 substatica
# Build Flurry: app/build/FLURRY.fwsc (and firmware.json), or with --host the host simulator. Any of fm1-base's
# tools/build.py options pass through:
#   tools/build.sh [--host | --web | --release X.Y]
# Needs Linux x86-64 (WSL on Windows), Python 3 with Pillow, JieLi's toolchain and three files of the AC79 SDK:
#   JIELI_TOOLCHAIN   default ~/.jieli/toolchain
#   AC79_SDK          default ~/fw-AC79_AIoT_SDK
# The platform (fm1-base + felucca-bsp at pinned commits, with patches/) is fetched first if it is missing.
set -e
cd "$(dirname "$0")/.."
[ -f platform/fm1-base/.pinned ] || sh tools/fetch_platform.sh
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
exec python3 platform/fm1-base/tools/build.py app "$@"
