#!/usr/bin/env bash
# Run inside an isolated Debian 13 build container as root.
set -Eeuo pipefail
export DEBIAN_FRONTEND=noninteractive
. /etc/os-release
[[ $ID == debian && $VERSION_ID == 13 ]]
[[ $(id -u) == 0 ]]
apt-get update
apt-get install -y --no-install-recommends \
  ca-certificates git build-essential cmake dpkg-dev pkgconf binutils gettext \
  qtbase5-dev qtbase5-private-dev libqt5svg5-dev libqt5x11extras5-dev \
  qt6-base-dev qt6-base-private-dev qt6-svg-dev qt6-tools-dev qt6-tools-dev-tools \
  libgtk2.0-dev libgtk-3-dev libgtk-4-dev libcairo2-dev libpango1.0-dev \
  libx11-dev libx11-xcb-dev libxcb1-dev libxrender-dev libarchive-dev \
  extra-cmake-modules libkf6archive-dev libkf6config-dev libkf6configwidgets-dev \
  libkf6style-dev libkf6i18n-dev libkf6guiaddons-dev libkf6kio-dev \
  libkf6iconthemes-dev libkf6widgetsaddons-dev libkf6windowsystem-dev \
  libkf6xmlgui-dev libkf6coreaddons-dev libkf6colorscheme-dev libkdecorations3-dev \
  python3 python3-gi gir1.2-gtk-3.0 gir1.2-gtk-4.0 gir1.2-graphene-1.0 \
  fonts-dejavu-core
