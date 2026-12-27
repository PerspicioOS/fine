# Validação da versão estável 0.2.0

Data: 27 de dezembro de 2026. Base: fontes da versão aprovada
`0.2.0~teste7` (SHA-256
`4b3569a1d7fa979b2516d6e5390851b5f3c2a1b1de1217431d8902eb91154e7f`).
Nenhuma publicação ou alteração remota foi realizada.

## Escopo e correções

A arquitetura modular C++17/Qt6/QML e a interface aprovada foram mantidas.
Foram feitas exclusivamente correções de estabilização e limpeza:

- Duplicação atômica de descritores com `F_DUPFD_CLOEXEC` ao percorrer
  caminhos e calcular tamanhos; evita a herança por processos externos.
- Liberação da lista temporária de URLs após operações de colar;
  desativação de miniaturas não agenda trabalho de liberação quando
  não houve recursos; remoção de uma verificação duplicada na decodificação.
- Respostas de montagem vazias ou não absolutas do UDisks2 são tratadas
  como falha, não como montagem bem-sucedida.
- Nomes de arquivos em grade/lista e textos de arquivos em diálogos próprios
  são mostrados como texto literal, não como marcação HTML.
- O seletor legado não usado e suas funções foram removidos. O seletor ativo
  continua sendo o da Perspicio UI. Também foram eliminadas as traduções
  obsoletas e a retenção de diagnósticos brutos de programas de compactação
  que não eram exibidos.
- As dependências de compilação agora contemplam libpng-dev, libarchive-tools
  para os testes e a faixa compatível da Perspicio UI; o pacote final conserva
  as dependências de execução da teste7. O código não adiciona serviços,
  telemetria ou dependências de execução.

## Testes de regressão

Ambiente de validação: Debian 13.7 (amd64), GCC 14.2.0, Qt 6.8.2 e
Perspicio UI 0.1.5~teste2. QML executado offscreen com backend software.
Todos os casos funcionais foram executados sem uso de dados pessoais.

| Suíte CTest | Qt Test: aprovações | Falhas | Ignorados |
|---|---:|---:|---:|
| fine.safety | 33 | 0 | 0 |
| fine.devices | 14 | 0 | 0 |
| fine.model | 12 | 0 | 0 |
| fine.view | 6 | 0 | 0 |
| fine.refinement | 10 | 0 | 0 |
| Total | 75 | 0 | 0 |

75 aprovações incluem 10 funções de inicialização/limpeza; são 65 casos
(incluindo linhas parametrizadas) e cinco suítes CTest aprovadas
em **36,07 segundos**.

Cobertura: caminhos recursivos, aliases, links simbólicos e hard links,
permissões e datas, transferência cancelada, substituição interrompida,
movimentação entre volumes, migração de lixeira 0700/0775/0775,
lixeiras inseguras, metadados .trashinfo, arquivos especiais e
diretórios inacessíveis, montagem/ejeção simulada, clipboard, renomeação
sem sobrescrita, compactação/extração ZIP com link e nome iniciado por hífen,
arquivo TAR com caminho de escape, concorrência, pesquisa, navegação por abas,
favoritos, ordenação, seleção, posição de rolagem, barra de endereço,
diálogos, atalhos, temas, propriedades, status e miniaturas.

O catálogo inglês foi revisado com lupdate/lrelease: 340 textos ativos,
todos traduzidos, 26 entradas obsoletas removidas. As mensagens de erro
foram verificadas em português e inglês com QTranslator. O binário final
foi iniciado com LC_ALL=pt_BR.UTF-8 e LC_ALL=en_US.UTF-8, sem falha de
carregamento QML; a advertência de plugin de janela do KDE é esperada em
um ambiente sem compositor.

## Memória e recursos

Uma compilação de desenvolvimento instrumentada com AddressSanitizer
e UndefinedBehaviorSanitizer executou novamente as cinco suítes; 75
aprovações, sem diagnóstico de acesso inválido ou comportamento indefinido
(43,94 s). LeakSanitizer não pôde concluir porque o ambiente restringe
o mecanismo de rastreamento; por isso a execução ASan/UBSan concluída
utilizou `ASAN_OPTIONS=detect_leaks=0`. Para complementar, foi usado
Valgrind Memcheck 3.24.0, com símbolos da glibc, QT_NO_GLIB=1 e
verificação de descritores.

| Suíte | Bytes definitivamente/indiretamente perdidos | Bytes possivelmente perdidos | FDs não padrão ao sair |
|---|---:|---:|---:|
| safety | 0 | 0 | 0 |
| devices | 0 | 0 | 0 |
| model | 0 | 0 | 0 |
| refinement | 0 | 0 | 0 |
| view (abas/endereço, seleção e miniaturas visíveis) | 0 | 1.520 | 2 |

A inspeção da suíte safety considerou o processo principal, pois a
interrupção de substituição proposital utiliza um processo filho que sai
sem executar os destrutores. Todos os casos passaram sob Memcheck quando
o código de saída desse filho não foi alterado pelo detector.

O Valgrind reportou avisos de waitid usados pelo QProcess, duas ocorrências
sem símbolos na suíte safety e avisos em QQuickMenuPrivate na suíte view.
Os 1.520 bytes classificados como *possibly lost* correspondem a
alocações TLS de threads Qt D-Bus e do seletor de arquivos compartilhado
da Perspicio UI; os dois descritores adicionais são eventfd de
QEventDispatcherUNIX, não arquivos de usuários abertos. Não há evidência
de perda definitiva de memória, mas esses achados não permitem certificar
ausência absoluta de vazamentos de todas as bibliotecas externas.
Nenhum aviso foi ocultado para declarar aprovação do Memcheck.
A mesma seleção de três testes QML foi recompilada a partir das fontes
originais da teste7 e executada sob o mesmo Memcheck: exatamente os mesmos
1.520 bytes possivelmente perdidos, dois eventfd e zero bytes definitivamente
ou indiretamente perdidos, com o mesmo aviso de QQuickMenuPrivate. Assim,
esses achados já existiam na base aprovada, não são uma regressão da estável.

A suíte offscreen fez oito ciclos de navegação/rolagem em pastas com
imagens: decodificações acumuladas chegaram a 114 no segundo ciclo e
permaneceram em 114 até o oitavo; o cache ficou próximo de 1.101 KiB.
Ao desativar as miniaturas, o cache ficou em 0 KiB. O teste de 120
miniaturas de 256 px consumiu 3.847 KiB de cache (limite de 4 MiB).
A medição PSS oscilou entre 65,88 e 74,70 MiB nesses ciclos, sem tendência
de crescimento contínuo, e retornou a 69,77 MiB após desativação.

## Desempenho

Medições informadas pelo usuário no seu computador com Pulse (PSS),
na versão aprovada 0.2.0~teste7: 57 MiB com miniaturas, mínimo de 49 MiB
sem miniaturas e 0% de CPU em repouso. Esses valores não são medições
do ambiente offscreen.

Comparação dos próprios binários dos pacotes em condições equivalentes
no ambiente de testes: 200 imagens sintéticas JPEG/PNG de 3000×2000,
grade, ícones de 60 px, escala 1; um processo por vez durante 8,5 s,
mediana PSS no intervalo final (aproximadamente 4 s):

| Configuração | 0.2.0~teste7 | 0.2.0 estável |
|---|---:|---:|
| PSS sem miniaturas | 67,82 MiB | 67,97 MiB |
| PSS com miniaturas | 70,26 MiB | 70,09 MiB |
| CPU em repouso, ambas as configurações | 0% | 0% |
| Descritores em repouso | 14 | 14 |
| Threads em repouso | 7 | 7 |

Diferenças inferiores a 0,2 MiB nesta amostragem curta não são
significativas. PSS depende do compartilhamento de páginas e do backend
gráfico. Escopo e dados brutos:
`tests/benchmark/stable_0.2.0_results.json`.

| Teste Release | Resultado |
|---|---:|
| 1.000 arquivos, chamada que inicia a leitura | 0,62 ms |
| 1.000 arquivos, leitura completa (polling do Qt Test) | 51 ms |
| 1.000 arquivos, três pesquisas em memória | 0,43 ms |
| 10.000 arquivos, chamada que inicia a leitura | 0,93 ms |
| 10.000 arquivos, leitura completa (polling do Qt Test) | 207 ms |
| 10.000 arquivos, três pesquisas em memória | 5,85 ms |
| 10.000 arquivos, chamada de propriedades / conclusão observada | 0,14 / 50 ms |
| 120 miniaturas 256 px | 656 ms |

A comparação dos binários é de repouso; os tempos de carregamento acima
são da suíte Release da estável, não um benchmark pareado entre versões.

## Empacotamento

O executável foi compilado em Release para Debian 13, instalado em uma
árvore temporária com CMake e empacotado com dpkg-deb, dpkg-gencontrol
e dpkg-shlibdeps usando os metadados shlibs dos pacotes Debian. O SDK
estava extraído em ambiente isolado, não instalado no banco dpkg do host;
portanto não se alega ter executado um dpkg-buildpackage completo aqui.
O script de compilação para Debian permanece disponível.

Verificações: `fine --version` retorna `Fine 0.2.0`; o
dpkg considera 0.2.0 superior a 0.2.0~teste7; todos os nove
arquivos do pacote foram validados por MD5; dependências idênticas
à teste7; binário sem dependências de sanitizadores.

- Pacote: `fine_0.2.0_amd64.deb`, 496.556 bytes (Installed-Size: 1.729 KiB).
- SHA-256: `9a3c3e93222b4215d203e6cd2499e7a4356ed28b088d9b640442ab32113c5ff0`.
- Licença MIT preservada.

## Validação final no computador real

O ambiente automatizado não inclui uma sessão Plasma/KWin com
renderização por GPU, o sistema Btrfs do usuário, os próprios pendrives e
discos externos nem todos os aplicativos associados instalados. A
ejeção/montagem foi testada por respostas D-Bus controladas e a lixeira
por diretórios descartáveis em sistemas disponíveis. Recomenda-se testar
no computador a montagem e remoção segura de um dispositivo descartável,
o ciclo de lixeira/restauração, as operações com arquivos descartáveis,
o tema claro/escuro e as medições PSS e CPU pelo Pulse. A auditoria
não constitui garantia formal de segurança contra todos os cenários de
concorrência adversarial, falhas de hardware ou bugs de bibliotecas.
