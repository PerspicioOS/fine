#!/bin/sh
# Gera o pacote .deb do Fine (rodar dentro da pasta do projeto, no Debian 13).
set -e
cd "$(dirname "$0")"

# Evita erro de "relógio" quando o zip veio de outro computador
find . -type f -exec touch {} +

# O Fine usa o Perspicio UI: o pacote qml6-module-perspicio-ui precisa estar instalado
if ! dpkg -s qml6-module-perspicio-ui >/dev/null 2>&1; then
    echo "Falta o Perspicio UI. Gere e instale primeiro (na pasta do perspicio-ui):"
    echo "    ./build-deb.sh && sudo apt install ../qml6-module-perspicio-ui_*.deb"
    exit 1
fi

sudo apt install -y build-essential debhelper dpkg-dev fakeroot cmake ninja-build pkg-config \
    qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools qt6-tools-dev qt6-l10n-tools

dpkg-buildpackage -us -uc -b

echo
echo "Pronto! O pacote está na pasta acima:"
ls -1 ../fine_0.1.5_*.deb
echo "Instalar:  sudo apt install ../fine_0.1.5_amd64.deb"
