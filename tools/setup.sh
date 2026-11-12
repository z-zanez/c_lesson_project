#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p vendor
if [ ! -x vendor/root/usr/games/gnugo ]; then
    (cd vendor; apt download gnugo; for package in gnugo_*.deb; do dpkg-deb -x "$package" root; done)
fi
make
echo 'Ready: run ./arena from the project root.'
