#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p vendor
if [ ! -x vendor/root/usr/games/gnugo ]; then
    (cd vendor; apt download gnugo; for package in gnugo_*.deb; do dpkg-deb -x "$package" root; done)
fi
if [ ! -f vendor/root/usr/include/X11/Xft/Xft.h ] || [ ! -f vendor/root/usr/include/freetype2/ft2build.h ] || [ ! -f vendor/root/usr/include/fontconfig/fontconfig.h ] || [ ! -f vendor/root/usr/include/X11/extensions/Xrender.h ]; then
    (cd vendor; apt download libxft-dev libfreetype-dev libfontconfig-dev libxrender-dev; for package in libxft-dev_*.deb libfreetype-dev_*.deb libfontconfig-dev_*.deb libxrender-dev_*.deb; do dpkg-deb -x "$package" root; done)
fi
if [ ! -f vendor/fonts/wqy-microhei.ttc ]; then
    (cd vendor; apt download fonts-wqy-microhei; for package in fonts-wqy-microhei_*.deb; do dpkg-deb -x "$package" root; done)
    mkdir -p vendor/fonts
    cp vendor/root/usr/share/fonts/truetype/wqy/wqy-microhei.ttc vendor/fonts/
    cp vendor/root/usr/share/doc/fonts-wqy-microhei/copyright vendor/fonts/COPYING
fi
if [ ! -f vendor/fonts/ukai.ttc ]; then
    (cd vendor; apt download fonts-arphic-ukai; for package in fonts-arphic-ukai_*.deb; do dpkg-deb -x "$package" root; done)
    mkdir -p vendor/fonts
    cp vendor/root/usr/share/fonts/truetype/arphic/ukai.ttc vendor/fonts/
    cp vendor/root/usr/share/doc/fonts-arphic-ukai/copyright vendor/fonts/UKAI-COPYING
fi
if [ ! -f vendor/root/usr/include/httplib.h ] || [ ! -f vendor/root/usr/include/nlohmann/json.hpp ]; then
    (cd vendor; apt download libcpp-httplib-dev libcpp-httplib0 nlohmann-json3-dev; for package in libcpp-httplib-dev_*.deb libcpp-httplib0_*.deb nlohmann-json3-dev_*.deb; do dpkg-deb -x "$package" root; done)
fi
mkdir -p web/fonts data/replays
cp vendor/fonts/ukai.ttc vendor/fonts/wqy-microhei.ttc web/fonts/
make
echo '准备完成，请运行 ./arena_server 8788，并用浏览器打开服务器的 8788 端口。'
