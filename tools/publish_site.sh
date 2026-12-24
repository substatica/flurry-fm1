#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 substatica
# Flurry's site (GitHub Pages: https://substatica.github.io/flurry-fm1/), in two steps:
#   tools/publish_site.sh build VERSION   (in WSL) fm1-base's tools/make_site.py into app/build/site, from the release
#                                         package app/build/flurry-VERSION.fwsc and the emulator, which it builds if
#                                         they are missing; then the demo video on the install page (fm1-base's
#                                         installer has no place for one)
#   tools/publish_site.sh push            (where git can push to GitHub) app/build/site to the gh-pages branch,
#                                         replacing what was there, and a GitHub Pages build
# The package on the site must be the release's: the one attached to the GitHub release vVERSION.
set -e
cd "$(dirname "$0")/.."
DEMO="https://youtu.be/042SNccFRSY"
case "${1:-}" in
build)
    V="${2:?usage: tools/publish_site.sh build VERSION}"
    [ -f "app/build/flurry-$V.fwsc" ] || sh tools/build.sh --release "$V"
    [ -f app/build/emu/app.wasm ] || sh tools/build.sh --web --release "$V"
    rm -rf app/build/site
    python3 platform/fm1-base/tools/make_site.py app "app/build/flurry-$V.fwsc" "$V" app/build/site
    python3 - "app/build/site/install/index.html" "$DEMO" <<'PY'
import re, sys
path, url = sys.argv[1], sys.argv[2]
html = open(path, encoding="utf-8").read()
mark = re.search(r'^\s*<p data-t="warn">.*?</p>\n', html, re.M)
if not mark:
    raise SystemExit(f"{path}: no warn paragraph to put the demo after (fm1-base's installer changed)")
demo = (f'  <p>&#9654; <a href="{url}" target="_blank" rel="noopener">Watch the demo on YouTube'
        '<span class="sr" data-t="newtab"> (opens in a new tab)</span></a></p>\n')
open(path, "w", encoding="utf-8").write(html[:mark.end()] + demo + html[mark.end():])
print(f"demo: {url} on the install page")
PY
    ;;
push)
    [ -f app/build/site/index.html ] || { echo "publish_site.sh: no app/build/site: run build first"; exit 1; }
    SHA="$(git rev-parse --short HEAD)"
    cd app/build/site
    rm -rf .git
    git init -q -b gh-pages
    git -c core.autocrlf=false add -A
    git -c core.autocrlf=false commit -q -m "Site for flurry (from $SHA)"
    git push -q -f https://github.com/substatica/flurry-fm1.git gh-pages
    rm -rf .git
    gh api -X POST repos/substatica/flurry-fm1/pages/builds >/dev/null 2>&1 || echo "(could not ask GitHub Pages to build)"
    echo "pushed the site to gh-pages"
    ;;
*)
    echo "usage: tools/publish_site.sh build VERSION | push"; exit 2 ;;
esac
