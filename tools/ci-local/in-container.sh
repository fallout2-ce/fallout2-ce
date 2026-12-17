#!/bin/bash
# Copies tracked and untracked (not ignored) files to a clean tree, then runs "$1".
set -e
mkdir -p /work
cd /src
git config --global --add safe.directory '*'
git ls-files -z -co --exclude-standard | while IFS= read -r -d '' f; do [ -e "$f" ] && printf '%s\0' "$f"; done \
    | tar --null -T - -cf - | tar -xf - -C /work
cp -r .git /work/
cd /work
eval "$1"
