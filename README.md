# Fine — gerenciador de arquivos do Perspicio OS  (v0.1.0)

C++ / Qt 6 (QML). Requer Qt >= 6.7 (o Debian 13 traz 6.8).

## Gerar o pacote .deb (Debian 13)
    ./build-deb.sh
    sudo apt install ../fine_0.1.0_amd64.deb

O script instala o necessário para compilar, gera o pacote na pasta acima e
corrige datas de arquivos (evita erro de relógio ao descompactar o zip).

## Compilar sem empacotar (para testar)
    sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev \
        qt6-declarative-dev-tools qml6-module-qtquick qml6-module-qtquick-controls \
        qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-templates \
        qml6-module-qtqml-workerscript breeze-icon-theme udisks2
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ./build/fine            # ou: ./build/fine /caminho/da/pasta

## Tornar o Fine o gerenciador de pastas padrão
Para um usuário:
    xdg-mime default fine.desktop inode/directory
Na ISO (para todos os usuários novos), crie /etc/skel/.config/mimeapps.list com:
    [Default Applications]
    inode/directory=fine.desktop;

## Atalhos
Alt+←/→ voltar/avançar · Alt+↑ ou Backspace subir · Enter abrir · Ctrl+F buscar
Ctrl+C copiar · Ctrl+X recortar · Ctrl+V colar · Delete lixeira · F2 renomear
Ctrl+Shift+N nova pasta · Ctrl+A selecionar tudo · Ctrl+H ocultos · F5 atualizar · Esc limpar
Seleção múltipla: Ctrl+clique (somar) e Shift+clique (intervalo). Clique direito abre o menu.

## Lixeira
Delete envia para a lixeira do sistema (~/.local/share/Trash). Na barra lateral, "Lixeira"
permite Restaurar, Excluir permanentemente (com confirmação) e Esvaziar lixeira.

## Pendrives e discos
Aparecem em "Dispositivos" (via UDisks2). Clique para abrir (monta se preciso); o botão de
ejetar desmonta e desliga com segurança.

## Licença
O arquivo debian/copyright indica GPL-3+ como ponto de partida; troque se quiser outra.
