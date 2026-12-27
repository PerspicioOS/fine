#!/bin/sh
# Gera o pacote .deb do Fine (rodar dentro da pasta do projeto, no Debian 13).
set -e
cd "$(dirname "$0")"

# Evita erro de "relógio" quando o zip veio de outro computador
find . -type f -exec touch {} +

# O Fine usa o Perspicio UI: o pacote qml6-module-perspicio-ui precisa estar instalado
ui_version=$(dpkg-query -W -f='${Version}' qml6-module-perspicio-ui 2>/dev/null || true)
if [ -z "$ui_version" ] || ! dpkg --compare-versions "$ui_version" ge "0.1.5~teste2" || ! dpkg --compare-versions "$ui_version" lt "0.2~"; then
    echo "É necessário Perspicio UI 0.1.5~teste2 ou superior da série 0.1. Gere e instale primeiro (na pasta do perspicio-ui):"
    echo "    ./build-deb.sh && sudo apt install ../qml6-module-perspicio-ui_*.deb"
    exit 1
fi

sudo apt install -y build-essential debhelper dpkg-dev fakeroot cmake ninja-build pkg-config \
    qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools qt6-tools-dev qt6-l10n-tools libpng-dev libarchive-tools

dpkg-buildpackage -us -uc -b

echo
echo "Pronto! O pacote está na pasta acima:"
version=$(dpkg-parsechangelog -S Version)
ls -1 ../fine_"${version}"_*.deb
echo "Instalar:  sudo apt install ../fine_${version}_$(dpkg --print-architecture).deb"
