# Fine

Fine é o gerenciador de arquivos do Perspicio OS. A versão estável **0.2.2**
utiliza C++17, Qt 6/QML e Perspicio UI, com foco em simplicidade, responsividade
e privacidade. Licença [MIT](LICENSE).

## Plataforma e instalação

O alvo de distribuição é Debian 13 (Trixie), amd64, com Qt 6.8.2 e
Perspicio UI da série 0.1 (no mínimo 0.1.5~teste2, anterior a 0.2~).
Para instalar o pacote local, com o Perspicio UI disponível:

```sh
sudo apt install ./fine_0.2.2_amd64.deb
```

O Fine utiliza o UDisks2 do sistema para unidades externas e o libarchive-tools
para arquivos compactados. Não inicia serviços residentes, não contém
telemetria e não mantém miniaturas em disco.

Na linha de comando, `fine <pasta>` abre uma pasta e `fine --select=<arquivo>`
abre a pasta onde o item está, com ele selecionado. O `.desktop` declara
`X-Perspicio-SelectFile=true`, para outros aplicativos saberem que podem pedir.

## Compilação e testes

Em Debian 13, instale o pacote de desenvolvimento/execução do Perspicio UI
(`qml6-module-perspicio-ui`, versão compatível). Com o repositório de
dependências configurado, instale as dependências declaradas em
`debian/control`. Para gerar o pacote:

```sh
./build-deb.sh
```

Alternativamente, para compilar e executar os testes diretamente:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Os testes usam diretórios temporários, arquivos descartáveis e respostas
controladas do UDisks2. Há testes de regressão de permissões, lixeira,
arquivos especiais, links simbólicos, arquivos compactados, concorrência,
navegação, pesquisa, seleção, propriedades e miniaturas. Os testes QML usam
renderização software e plataforma offscreen; não substituem uma verificação
visual no Plasma/KWin nem um teste de remoção física de dispositivo.

## Arquitetura

- `src/filemodel.*`, `directoryreader.*` e `tabmanager.*`: leitura
  assíncrona de diretórios, cancelamento, pesquisa em memória, atualização
  incremental e navegação independente por abas.
- `src/safefiles.*`, `fileoperations.*` e `trashstore.*`: validação
  de caminhos, transferência segura, recuperação de substituições,
  preservação de metadados e lixeira FreeDesktop.
- `src/devices.*`: montagem e ejeção via D-Bus/UDisks2, com confirmação
  antes de anunciar remoção segura.
- `src/thumbnails.*`, `pngthumbnail.*`, `iconprovider.*`,
  `apps.*` e `fileproperties.*`: recursos locais, caches limitados,
  miniaturas assíncronas e cálculo de propriedades.
- `qml/`: interface do gerenciador, usando o módulo compartilhado
  Perspicio UI; `i18n/`: catálogo inglês (português é o idioma-fonte).
- `tests/`: Qt Test, CTest e utilitários de benchmark.

## Segurança e limites

Transferências entre volumes só removem a origem após a publicação bem-sucedida
do destino. Links simbólicos são transferidos como links, não como o conteúdo
apontado. Arquivos especiais incompatíveis não são lidos nem copiados como
arquivos normais; cópias podem ser incompletas quando o usuário decide
ignorar itens. A lixeira é validada por volume e permissões.
Os diretórios internos legítimos preexistentes podem ser ajustados para
0700 sem chmod recursivo. A disponibilidade de permissões e datas depende
do sistema de arquivos.

A resolução de miniaturas acompanha o tamanho do ícone; o cache de imagens
tem orçamento de 4 MiB (as texturas visíveis e buffers transitórios dos
decodificadores são contabilizados separadamente pelo sistema). A leitura de
propriedades de diretórios é assíncrona, não segue links simbólicos e não
atravessa outras montagens.

## Versão 0.2.0

A versão estável consolida as etapas de segurança, desempenho, usabilidade
e refinamento aprovadas até a 0.2.0~teste7, sem novos recursos.
Veja [debian/changelog](debian/changelog) e
[docs/validacao-0.2.0.md](docs/validacao-0.2.0.md) para detalhes.
