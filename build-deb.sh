#!/bin/sh
# Gera o pacote .deb do Fine (rodar dentro da pasta do projeto, no Debian 13).
set -e
cd "$(dirname "$0")"

# Evita erro de "relógio" quando o zip veio de outro computador
find . -type f -exec touch {} +

sudo apt install -y build-essential debhelper dpkg-dev fakeroot cmake ninja-build pkg-config \
    qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools libkf6windowsystem-dev

dpkg-buildpackage -us -uc -b

echo
echo "Pronto! O pacote está na pasta acima:"
ls -1 ../fine_*.deb
echo "Instalar:  sudo apt install ../fine_*.deb"
