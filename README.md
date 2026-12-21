# Fine — gerenciador de arquivos do Perspicio OS  (v0.1.5)

C++ / Qt 6 (QML). Requer Qt >= 6.7 (o Debian 13 traz 6.8).

A aparência (tema claro e escuro, janela Liquid Glass com desfoque, menus, botões, diálogos,
barra lateral) vem do **Perspicio UI** (`import Perspicio.UI`), a biblioteca compartilhada do
Perspicio OS: https://github.com/PerspicioOS/perspicio-ui. O Fine guarda só o que é de
gerenciador de arquivos (modelos de pastas, operações, dispositivos, locais, navegação).

## Antes de compilar: instale o Perspicio UI
    cd perspicio-ui && ./build-deb.sh
    sudo apt install ../qml6-module-perspicio-ui_*.deb

## Gerar o pacote .deb (Debian 13)
    ./build-deb.sh
    sudo apt install ../fine_0.1.5_amd64.deb

O script instala o necessário para compilar, gera o pacote na pasta acima e
corrige datas de arquivos (evita erro de relógio ao descompactar o zip).

## Compilar sem empacotar (para testar)
    sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev \
        qt6-declarative-dev-tools qml6-module-qtquick qml6-module-qtquick-controls \
        qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-templates \
        qml6-module-qtqml-workerscript qt6-tools-dev qt6-l10n-tools breeze-icon-theme udisks2
    # e o pacote qml6-module-perspicio-ui (veja acima)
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
Zoom: Ctrl + roda do mouse · Ctrl + / Ctrl - · Ctrl 0 (tamanho padrão) · controle na barra de cima

## Seleção
Clique seleciona; Ctrl+clique soma ou tira um item; Shift+clique seleciona um intervalo;
arrastar no espaço vazio desenha um retângulo que seleciona o que ele tocar (com Ctrl, soma).
Clique direito abre o menu.

## Mover e copiar
- Arrastar e soltar: arraste arquivos para uma pasta da janela ou para um lugar da barra lateral
  (Início, Downloads, pendrive...). No mesmo disco move; para outro disco (ex.: pendrive) copia.
  Ctrl ao soltar força copiar; Shift força mover. Soltar na Lixeira envia para a lixeira.
- Arrastar para fora da janela: o Fine passa a usar o arrasto do sistema e dá para soltar em outra
  janela do Fine ou em outros programas (quem recebe decide se copia ou move).
- Menu de clique direito: "Mover para…" e "Copiar para…" (escolhe o destino numa lista).
- Recortar (Ctrl+X) + Colar (Ctrl+V) também move.

## Abrir no terminal
Botão direito numa pasta, ou no espaço vazio (abre na pasta atual) > **Abrir no terminal**.
O Fine usa o terminal padrão do usuário, nesta ordem: o escolhido nas configurações do KDE,
`xdg-terminal-exec`, `vox` (terminal nativo do Perspicio OS), `x-terminal-emulator` (Debian; se apontar
para o Vox ou outro, vale o que o usuário escolheu) e uma lista de emuladores conhecidos (Vox, Konsole, GNOME Terminal, Xfce Terminal, Kitty, Alacritty, Foot, WezTerm,
Tilix, Terminator, xterm…). Nenhum é obrigatório; sem terminal instalado o Fine mostra um aviso.
O terminal é iniciado sem shell intermediário (o caminho é passado como argumento), em qualquer pasta
local, com espaços, acentos ou caracteres especiais no nome.

## Novo arquivo, Abrir com e Extrair
- Botão direito no espaço vazio > **Novo arquivo**: nota, documento, planilha e apresentação
  (formatos abertos do LibreOffice, que o Word e o Excel também abrem). O arquivo já nasce selecionado
  para você dar o nome.
- Botão direito num arquivo > **Abrir com**: aplicativos recomendados para aquele tipo e "Outro aplicativo…"
  (lista completa, com busca e a opção "Sempre usar este aplicativo para este tipo de arquivo").
- Botão direito num arquivo compactado (zip, tar, tar.gz, tar.xz, 7z, rar, iso…) > **Extrair aqui** ou
  **Extrair para…**. Os arquivos vão para uma pasta nova com o nome do arquivo compactado.
- **Compactar** para um ou vários itens selecionados.
- **Aplicativos nativos do Perspicio OS** (PImage, PText, PMedia, PPDF, PZip, Vox): o Fine não os exige nem
  os força. Duplo clique e "Abrir com" seguem as associações de tipo (MIME) e o aplicativo padrão de cada
  usuário (padrão XDG, `xdg-mime`/`mimeapps.list`); se um deles estiver instalado, aparece sozinho na lista.
  Só o **PZip** tem tratamento próprio: se ele estiver instalado **e** for o aplicativo padrão do usuário para
  aquele tipo de arquivo, **Extrair aqui**, **Extrair para…** e **Compactar** chamam o `pzip --gui` (senhas,
  RAR, 7Z). Caso contrário o Fine usa o próprio motor (bsdtar/zip/7z), como antes.
- Precisa de `libarchive-tools` (bsdtar); `zip`, `unzip` e `p7zip-full` são recomendados.

## Destino e nomes repetidos
- "Mover para…", "Copiar para…" e "Extrair para…" abrem um seletor onde você entra nas pastas até achar
  a certa e confirma com o botão azul.
- Se já existir um item com o mesmo nome no destino, o Fine pergunta: Substituir, Manter os dois (cria
  "nome (2)"), Ignorar ou Cancelar. Ao extrair para uma pasta que já existe, "Substituir" extrai por cima
  e troca só os arquivos de mesmo nome.

## Lixeira
Delete envia para a lixeira. Em discos externos (HD, pendrive) o Linux guarda a lixeira no próprio
disco (pasta oculta .Trash-UID); a "Lixeira" do Fine mostra os itens do computador e dos discos
conectados juntos. Permite Restaurar, Excluir permanentemente (com confirmação) e Esvaziar lixeira.

## Pendrives e discos
Aparecem em "Dispositivos" (via UDisks2). Clique para abrir (monta se preciso); o botão de
ejetar desmonta e desliga com segurança.

## Licença
**MIT** — veja [LICENSE](LICENSE). Copyright (c) 2026 Perspicio OS. Antes da 0.1.4 o código do Fine
usava GPL-3+ como ponto de partida; a mudança para MIT vale para todo o código original do projeto
(todo ele é de autoria do Perspicio OS; o Fine não contém código de terceiros). Qt e as demais
bibliotecas continuam com as suas próprias licenças.

## Fundo desfocado
No KDE/KWin o Fine pede o efeito de desfoque ("vidro fosco") atrás da janela. Se o efeito estiver
desligado em Configurações > Efeitos da área de trabalho > Desfoque, o Fine usa um fundo mais
firme automaticamente. O desfoque é feito pela janela do Perspicio UI (a opção `PERSPICIO_UI_BLUR`
fica na compilação da biblioteca, não do Fine).
