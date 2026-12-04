# Memória do projeto KOF Combos

Notas de desenvolvimento: o estado do projeto, as decisões, as descobertas da pesquisa e o histórico das etapas. O mod foi desenvolvido com a ajuda de um assistente de IA (Claude Code), e este arquivo é o ponto de retomada entre as conversas: quem continuar o trabalho deve ler inteiro antes. **Atualize ao terminar cada etapa.**

Última atualização: 2026-12-04 (versão 1.0.1).

## O que é

Overlay de combos para o **The King of Fighters XV**, feito como **addon do ReShade 6.8.0** (C++ com Dear ImGui). Ele desenha por dentro do jogo, então funciona igual no Windows e no Linux (Proton), inclusive em tela cheia. Mostra combos com setas e botões coloridos (A vermelho, B amarelo, C verde, D azul, iguais ao guia do KOF 2002), marca os passos executados, tem editor de combos e os combos do guia `kof-xv-guia`.

- Repositório (público): https://github.com/GamosiDEV/kofxv-combo-overlay-mod, branch `main`.
- Versão publicada: **v1.0.1** (veja "Versões publicadas" e o `CHANGELOG.md`).
- Projetos irmãos: `../FGTAICA-project` (base de conhecimento de jogos de luta, foco SF6) e os repositórios `GamosiDEV/kof2002-arcade-easy-data` (guia do KOF 2002) e `GamosiDEV/kof-xv-guia` (guia do KOF XV, origem do `kof-guia.txt`).

## Usuário e preferências

- Escreve em português do Brasil e quer tudo em PT-BR: interface, textos, commits e documentação.
- Joga KOF XV no Windows, mas quer suporte ao Linux (Proton). O notebook de testes é Ubuntu com GNOME 50 em Wayland, RTX 5050, e Steam pelo **Snap**.
- **Não inventar dados.** Combos, nomes e frame data só de fontes reais ou conferidos no jogo. Exemplos precisam estar marcados como exemplos.
- Interface simples, para quem entende pouco de computador e de mods.
- Outros mods (ReShade, UE4SS) são baixados da página oficial de cada um, nunca empacotados junto.
- Aprova publicar e criar releases quando pede. Antes de publicar, avisar quando algo não foi testado no jogo.
- Testa no jogo e manda capturas (F10 no ReShade). Prefere respostas diretas.

## Como compilar e testar

- `scripts/build.sh` faz tudo:
  - testes em C++ no Linux, com AddressSanitizer (`build/linux/kofc_tests`, hoje 224 verificações);
  - testes do editor em Node (`tests/editor_test.mjs`, 89 verificações);
  - a DLL do Windows com clang-cl e lld-link;
  - copia o resultado para `dist/`.
- `scripts/package.sh` monta o `dist/KOF-Combos-vX.Y.Z.zip`. A versão vem do `project(... VERSION)` no `CMakeLists.txt` e também vai para dentro da DLL, pelo `cmake/version.rc.in`.
- `scripts/fetch_deps.sh` baixa os cabeçalhos do ReShade v6.8.0 e do ImGui 1.92.5 (commit `3912b3d9...`) em `third_party/`, que fica fora do git.
- Compilação cruzada:
  - toolchain em `cmake/clang-cl-xwin.cmake`;
  - SDK da Microsoft em `~/.local/share/xwin-sdk` (baixado pelo xwin 0.10.0 em `~/.local/opt/xwin`; o usuário aceitou a licença);
  - o formato de DLL do MSVC é obrigatório, porque a API do ReShade usa vtables C++ (por isso o mingw foi descartado);
  - as ferramentas do LLVM têm sufixo `-21`.
- Os testes compartilhados de notação ficam em `tests/notation_cases.tsv`: o mesmo arquivo para o C++ e para o JavaScript.
- Para testar o HTML no navegador há um Playwright em cache: `~/.npm/_npx/9b9809298fe40d2c/node_modules/playwright-core`, com o Chromium em `~/.cache/ms-playwright/chromium-1254/chrome-linux64/chrome`. Precisa passar `executablePath`, porque as revisões não batem.

## Jogo instalado (teste)

- Pasta: `~/snap/steam/common/.local/share/Steam/steamapps/common/THE KING OF FIGHTERS XV/KOFXV/Binaries/Win64`, onde fica o `KOFXV-Win64-Shipping.exe` (90 MB, versão **2.52.0**, DirectX 11, appid 1498570, Proton Experimental).
- Arquivos do mod ali: `dxgi.dll` (é o `ReShade64.dll` 6.8.0 com add-ons), `ReShade.ini`, `kof_combos.addon64`, `kof-combos.txt` e `kof-guia.txt`.
- Opção de inicialização normal: `WINEDLLOVERRIDES="dxgi=n,b" %command%`. Durante a pesquisa foi `PROTON_LOG=1 WINEDLLOVERRIDES="dwmapi=n,b;dxgi=n,b" %command%`, e o usuário precisa voltar para a normal.
- No `ReShade.ini`: tecla de captura **F10** (`KeyScreenshot=121,0,0,0`, porque o GNOME pega o Print Screen) e `SaveOverlayShot=1`. As capturas `... Overlay.png` (só com o menu do ReShade aberto) mostram o overlay. O `ReShade.log` registra o carregamento do addon.
- Não sobrescrever o addon com o jogo aberto. Para saber se está aberto: `ps -eo comm | grep -qi "[k]ofxv"` (o `pgrep -f` acha o próprio shell).
- O UE4SS foi **removido** depois da pesquisa. A cópia dos logs e do despejo está em `research/local-ue4ss-20261202/`, fora do git.

## Arquitetura do código (`src/`)

| Arquivo | O que faz |
|---|---|
| `notation.*` | Quebra a notação em tokens: numérica (`236A`), SuperCombo (`qcf + A`) e escrita da Dream Cancel (`jC`, `clD`, `farB`, `j.X`, `[P]`, `*5`, `or`, `Quick Max`...). Também tem o teclado clicável (`append_piece`, `remove_last_piece`). |
| `combofile.*` | Lê o `kof-combos.txt`: `[Personagem]`, `Nome: notação \| nota` e linhas `@chave: valor` (barras, posição, dano, tipo, grupo, passo, dica, nota, variação/opção com `$1`, `$2`). Edição: `add_combo`, `replace_combo` e `remove_combo`, que leva junto as linhas `@`. Aceita UTF-8 e CP1252. |
| `library.*` | Junta os seus combos com os do guia por personagem (sem diferenciar maiúsculas). Monta as categorias de barras ("Sem barra", "½ barra", "1 barra"..., "Inícios", "Finais", "Custo não informado") e o "como executar" automático (`how_to_steps`). |
| `inputs.*` | Histórico de comandos e mapeamento de botões. Formato no `.ini`: `65548:1 65549:2`, separado por espaço. |
| `tracker.*` | Marcação dos passos: `build_steps` (combo → passos) e `ComboTracker` (folgas aproximadas em `TrackerTiming`). |
| `hotkeys.*` | 14 ações com atalho configurável (`Key...` no `.ini`, formato "vk ctrl shift alt"). |
| `gamestate.*` | Leitura da luta direto da memória (veja "Pesquisa"). Windows apenas. |
| `characters.*` | Código do jogo (`ECharacterID`) → nome do guia. `CharaMap`: elenco base e DLCs prontos na tabela `kBase` (todos conferidos; D14 e os `_BOSS` sem nome); correções aprendidas pelo menu (`CharacterMap=D07:Nome\|KYO:Nome` no `.ini`) valem mais que a tabela. |
| `addon.cpp` | O addon: desenho em linhas (`Row`, `draw_rows`), a caixa presa pelo canto superior esquerdo (`PanelLeft`/`PanelTop`), o menu na aba Add-ons, o editor dentro do jogo, a calibração dos botões (Shift+F9), o modo memória, os atalhos e o diagnóstico `GameDiagnostics=1`. |

Fora do `src/`:
- `tools/editor-de-combos.html`: editor offline (um a um ou vários de uma vez). O leitor dele, em `<script id="kofc-core">`, é um port do C++ e precisa ficar igual.
- `tools/importar-guia.mjs`: gera `combos/kof-guia.txt` rodando a lógica do próprio `kof-xv-guia` no Chromium. São 61 lutadores e 5.381 combos. Nunca editar o arquivo gerado à mão.
- `docs/como-instalar.html`: guia de instalação para leigos, que vai no zip como "COMO INSTALAR.html". Também há `docs/LEIA-ME.txt` e `docs/compilar.md`.

## Atalhos padrão

| Tecla | Ação |
|---|---|
| F5 | mostrar / esconder |
| Shift+F5 | modo memória |
| F6 / F7 | combo |
| Ctrl+F6 / F7 | categoria de barras |
| Shift+F6 / F7 | personagem |
| F3 / Shift+F3 | opção de início |
| F4 | como executar |
| F8 | lado |
| F9 | histórico de comandos |
| Shift+F9 | configurar botões |
| Home | menu do ReShade |

O mapeamento de teclado do usuário é U, J, I, K para A, B, C, D, e Espaço, S, A, D para as direções.

## Pesquisa: dados da luta (concluída, veja `research/NOTAS.md`)

Executável 2.52.0: `TimeDateStamp` 0x6a7dc969, `SizeOfImage` 0x58f4000, base 0x140000000. Unreal Engine 4.26; a lógica de luta da SNK fica fora dos objetos da Unreal.

- Gerente da luta = `*(base + 0x51997d0)`. Fica nulo fora da luta.
- Personagem[i] = `*(gerente + 0x18 + 8*i)`, com i = 0 (P1) ou 1 (P2).
- Número interno = `*(int32*)(personagem + 0x148)`. A conversão para `ECharacterID` imita o switch da função 0x140fe3960 (índices em base+0xfe3b88, saltos em base+0xfe3a84; os alvos são `mov al, N; ret`). Isso já está em `gamestate.cpp`.
- Posição X = `*(float*)(personagem + 0xa0)`. A Unreal multiplica por 10. Quem tiver o X menor está à esquerda.
- Hits dados pelo jogador i = `*(int32*)(*(personagem + 0x90) + 0x7ac)`. Antes de ler, confere que vtable[0x13c0] == base+0x10adde0 e vtable[0xc20] == base+0xe65cd0; a vtable dos personagens é base+0x3dd7170. Visível no jogo quando hits > 1.
- **Conferido no jogo:**
  - personagens Shun'ei (interno 39 → SHU=2), Isla (61 → ISR=5), Terry (6 → TRY=28) e Leona (9 → LEO=25);
  - pelo UE4SS: MTK = Meitenkun, HDR = Heidern, BEN = Benimaru, DLR = Dolores;
  - a posição;
  - os hits, iguais ao contador do jogo até o combo de 5.
- `ECharacterID` (0..67):

  ```
  NONE, BEN, SHU, MTK, HDR, ISR, DLR, KYO, IOR, CZR, KKR, ASH, ERZ, CLN, KLA,
  AGL, YSR, SRM, CRS, KDS, MXI, WHP, RMN, KOD, ANT, LEO, RLF, CLK, TRY, ADY,
  JOE, RYO, RBT, KNG, YRI, MAI, ATN, LUO, MRY, VNS, MBS, LBS, CMM,
  D01..D12, D15, D15_BOSS, D13, D14, D16..D20, D21, D21_BOSS, D22, D23
  ```

  Os nomes dos DLCs **não foram confirmados**: `GetCharaNameString` devolve vazio no jogo final.
- Funções da Unreal úteis, se um dia voltar ao UE4SS: `UBattleHudValueGetter` (GetCombo, GetCharacterID, IsDuringCombo, GetGuard, GetGaugeHP...) e `AGameModeBattle::GetPlayerActorLocation`. Em Lua, um parâmetro de saída é uma tabela vazia, e depois da chamada ela tem um campo com o nome do parâmetro.
- Ainda em aberto: como saber pela memória que o golpe foi defendido (pelo UE4SS, a guarda cai), e se contra-ataque, punição e quebra de guarda funcionam.

## Dados da luta no overlay (publicado na v0.2.0)

Implementado em 2026-12-02, compilado, com os testes passando (258 C++ e 89 JS), e instalado na pasta do jogo:
1. `src/characters.*`: código → nome. Base 1..39 na ordem dos times (grupos de 3 batem 1 a 1 com o guia: ERZ = Elisabeth, KKR = Kukri, CLN = Krohnen, KOD = King of Dinosaurs, AGL = Ángel, MRY = Blue Mary, KDS = K’). Teste garante que os 39 nomes existem no `kof-guia.txt`.
2. `tracker.*`: `update(dir, held, now, hits)`. `confirmed()` ≤ `current()`; `DropReason` {Stopped, Restarted, NoHit, Broke}; `hit_wait_ms` 1000. Com hits > 0 e tudo confirmado, o tempo de 1,5 s não derruba. `step_needs_hit` é falso para passo só de direção, AB e BC. Uma subida de hits confirma todos os passos apertados até ali (um golpe de vários hits pode confirmar o seguinte antes da hora; aceito).
3. `addon.cpp`: `update_game()` lê a memória a cada quadro. Lado automático com folga de 1 unidade. F8 ou a caixa do lado desligam o automático. A lista troca quando o personagem detectado muda (`detected_id` volta a 0 fora da luta, então cada luta aplica de novo). Passo amarelo = apertado sem acerto (`kTokPressed`). Seção "Dados da luta" no menu. Chaves novas no `.ini`: `UseGameData`, `Player` (1/2), `AutoSide`, `AutoCharacter`, `CharacterMap`. O cabeçalho da caixa mostra "lado esquerdo/direito" em vez de P1/P2.

Primeiro teste no jogo (2026-12-02): tudo certo, menos falsos vermelhos ao repetir botões (ex.: final do 1º combo do Shun'ei). Causa: o hit que chegava atualizava `last_match_`, que também serve de "comando novo depois do último passo"; o hit do golpe anterior no meio da meia-lua invalidava o especial, o jogo soltava o golpe e o overlay só reconhecia um botão repetido depois, que não acertava nada (vermelho "não acertou"). Correção: o acerto atualiza `last_progress_` (só para o tempo de "parou"); botão até 4 quadros antes de completar o comando de um especial vale (`button_early`); hit que chega sem golpe esperando fica de reserva (`reserve_`) para o golpe apertado até 12 quadros depois (`hit_early`): só vale se o hit do próprio golpe não chegar em 1 s ou se os hits voltarem a 0 no último passo (antes completava na hora do botão e o log mostrava "saiu" com hits 3 num combo de 4). Cada combo que sai ou cai vai para o ReShade.log ("Marcação: ...").

Segundo teste (2026-12-02): lado automático e troca de personagem funcionando; Ash (ASH) conferido. A correção da reserva (`ce1d328`) ainda não foi exercitada no jogo, mas está instalada.

Antigo próximo passo: o usuário testa no Treino (acerto, defesa, combo que cai, troca de lado, troca de personagem, um DLC). Depois, ajustar o que aparecer, e só então lançar a v0.2.0 (`package.sh`, `gh release create`).

## Versões publicadas

- v0.1.0 (2026-12-02): overlay, guia, editor, marcação pelos comandos, modo memória, atalhos.
- v0.2.0 (2026-12-02, commit `3268299`): dados da luta (acerto, lado e personagem automáticos). Publicada a pedido do usuário ("Publica agora") antes de testar no jogo a correção da reserva (`ce1d328`). Zip público conferido.

Teste da reserva (2026-12-02, build `ce1d328`): 8 de 11 e 1 de 3 no 1º combo do Shun'ei; a maioria dos "saiu" com 4 hits, alguns com 3 (repetindo o A, o overlay fica um passo à frente e completa no 3º hit, poucos quadros antes do 4º; aceito, porque segurar o passo seguinte até o hit do anterior criaria vermelhos falsos quando o jogo guarda o botão). Quedas registradas pareciam reais (passo 1 "não acertou", passo 4 "hits voltaram a 0").

- v0.3.0-teste (2026-12-02, pré-lançamento, a pedido do usuário para instalar em casa no Windows): fase 1 partes 1 a 3 (caixa nova, cartões, menu em abas, busca, favoritos, arrastar, letra Lato automática). O usuário NÃO quer executável nem .bat de instalação: só o guia de como pôr os arquivos na pasta. Ainda não testado no Windows nem as partes 3 (menu/busca/favoritos/arrastar).

- **Teste no Windows (2026-12-03):** o usuário instalou a v0.3.0-teste no Windows pelo guia: "funcionando muito bem" e "o guia é bem bom". Fase 1 partes 1 a 3 aprovadas.

- **v0.3.0 (2026-12-03), oficial:** publicada pela etiqueta `v0.3.0` (o GitHub Actions monta e publica). Antes, o addon compilado pelo GitHub (Visual Studio) foi instalado no jogo daqui e conferido pelo usuário: carregou como v0.3.0, sem erros, e marcou combos da Mai (MAI conferida: 10 personagens confirmados). Fase 1 concluída.

- v0.4.0 (2026-12-03, oficial, etiqueta `v0.4.0` publicada pelo GitHub Actions): fases 2 a 5 + atalhos Ctrl+F4 (favoritar) e Ctrl+F5 (rotina). Zip público conferido. Ainda sem teste: atalhos pelo controle (sem controle aqui) e os atalhos Ctrl+F4/Ctrl+F5 no jogo.

- v0.5.0 (2026-12-03, oficial): fase 6 (pontos achados pelo formato do código, sem trava de versão; 3 personagens a mais). Publicada pela etiqueta `v0.5.0`.

- v0.6.0 (2026-12-03, oficial): fase 7 (gravar um combo, Ctrl+F9). Publicada pela etiqueta `v0.6.0`. Com ela, as 7 fases do roteiro estão publicadas.

Pendências (2026-12-03): **o usuário vai testar os atalhos pelo controle depois** (segurar Back + direcional/LB/RB/Y/X/B/A/L3/R3; conferir se o KOF XV usa o Back no treino; se usar, trocar o botão de segurar na aba Controle) — lembrar de pedir o resultado e o ReShade.log. Personagens: resolvido na v1.0.1.

## Roteiro (combinado com o usuário em 2026-12-02)

Prioridades do usuário: qualidade de vida para leigos ("quero muito"; hoje acha o mod "feio, ruim e difícil"); 4 e 5 "excelentes"; 6 importante mas pode esperar pela dificuldade; 3 legal, não essencial; 2 para o final; 1 por último e talvez nem entre; 7 (barra e vida) descartado, porque o mod é só para o Treino.

1. **Qualidade de vida (v0.3.0) — concluída.** Antes de mexer, o usuário aponta o que incomoda (prints) e aprova um esboço do visual novo.
   - caixa na tela mais limpa e legível;
   - menu reorganizado em abas, com linguagem simples e explicações curtas;
   - busca e favoritos entre os 5.381 combos;
   - posicionar a caixa arrastando com o mouse;
   - assistente de primeiro uso (botões → personagem → pronto);
   - instalação mais simples (script que monta o ReShade no Linux; passo a passo mais curto no Windows).
   - **Modelo visual escolhido pelo usuário** (feito no ChatGPT): um protótipo interativo em HTML e duas imagens de referência, guardados fora do repositório. Paleta: fundo #181a1e/#15161b, borda #33353d/#4b4a51, texto #f8f6f2, apagado #b7b6bc, dourado #ffce6e, ok #a5edbe, erro #ffaaa5; botões A #ff8797, B #ffce6e, C #87e6ae, D #9cbfff. Caixa: barra dourada à esquerda; topo com personagem (maiúsculas, dourado claro) e lado ("Esquerda →"), botão "Guia F4"; título grande; linha de dados (categoria · dano ref. · "Início 1/2 F3"); chips por passo (✓ verde feito, dourado atual com sublinhado, cinza pendente, vermelho com "!" na falha; número do passo e etiqueta "Perto"/"No ar"); linha "Agora <passo>" + "Passo X de N" e "Completos X de Y". Mensagens: "! O primeiro golpe não acertou. Confira a distância e a guarda." / "! O combo caiu no passo N. Confira o tempo desse comando." / "✓ Combo concluído." Modos Guiado / Compacto / Memória. Painel "Como executar" (lista numerada comando + texto, notas). Calibração em cartão ("Passo 2 de 4", botão colorido + nome do golpe). Histórico em células com a duração em quadros.
   - **Limites do ReShade:** a tabela de funções do ImGui para add-ons não tem `AddFont*`, então o addon não carrega fonte própria. Saída: levar a Lato (licença OFL) no zip e um botão que grava `[STYLE] Font=` no ReShade.ini (vale ao reiniciar o jogo); negrito simulado desenhando o texto duas vezes. Abas (`BeginTabBar`), busca (`InputTextWithHint`) e mouse existem.
   - **Adaptações propostas:** todos os chips visíveis, quebrando linha (o protótipo mostra só 3 nos combos longos; ler o combo inteiro é o objetivo); "Agora" usa o `@passo` do guia quando existe, senão a instrução genérica (Comece com / Cancele em / Ligue com) com o comando, sem inventar nome de golpe; painel F4 só com "Como executar" (histórico continua no F9; botões e atalhos vão para abas do menu).
   - Ordem: 1a caixa nova + modos + fonte; 1b painel F4, calibração e histórico; 1c menu em abas, busca, favoritos, arrastar; 1d primeiro uso guiado; 1e instalação simplificada. Teste no jogo a cada parte.
   - **1a feito (2026-12-02), falta o teste no jogo:** cartão com faixa dourada (`draw_rows`), cabeçalho (personagem em maiúsculas + lado com seta desenhada + etiqueta "Guia F4"), título em negrito simulado (`draw_bold`), linha de dados com etiquetas de variação, blocos por passo (`Chip`, `build_chips`, `flow_chips`, `draw_chips`; repetições "x3" viram blocos copiados; conectores somem e viram a instrução do "Agora"), linha de situação ("Agora" + texto do `@passo` ou instrução + comando; mensagens de falha do modelo; "Passo X de N" e "Completos"). O resultado fica na tela até a próxima tentativa (`result_shown`). Caixa compacta (`Compact`). Cores novas dos botões (letra escura). Transparência padrão 0.90. Fonte: `assets/fontes/Lato-Medium.ttf` + `OFL-Lato.txt` (copiados do pacote fonts-lato do sistema) vão no zip; o menu (Aparência) copia o caminho para a pessoa colar em Settings > Font, porque o ReShade regrava `[STYLE] Font` ao fechar (`runtime::~runtime` chama `save_config`) e apagaria o que o addon escrevesse.
   - **Teste da 1a (2026-12-02):** usuário aprovou ("ficou bom") e disse que a fonte é indispensável (a padrão fica feia). Agora é automática: `setup_font()` na 1ª execução (`FontAutoSet`) grava `[STYLE] Font` se estiver vazio; `finish_font()` no `DLL_PROCESS_DETACH` corrige o ReShade.ini no disco depois do ReShade (que regrava ao sair; os add-ons são descarregados depois do runtime). `src/inifile.*` com testes. Vale a partir da 2ª abertura do jogo. Testado no jogo com Font vazio: na 1ª abertura gravou a Lato (log "Letra Lato configurada"), e ela ficou no ReShade.ini depois de fechar. Nesse teste o ReShade não regravou o arquivo ao sair (horário do .ini anterior ao fechamento), então a correção do `finish_font()` não precisou agir; ela continua como proteção. Atenção: `pgrep -f KOFXV-Win64` dentro de `bash -c` acha o próprio comando; use `ps -eo comm | grep -i -c kofxv`. O ReShade.ini do jogo usa CRLF.
   - **1b feito (2026-12-02), falta o teste no jogo:** a tela virou cartões empilhados (`Card`, `draw_cards`): o principal (faixa dourada), o "Como executar" (F4, `add_guide_rows`: título + "F4 fecha", linha de dados, lista número | comando | texto do `@passo` ou instrução curta "Comece/Cancele/Ligue", notação completa, explicação de Cancele/Ligue, "Notas do combo") e o do controle (configuração dos botões em cartão: "Passo k de N", bolinha + nome do golpe, ajuda, Esc; resultado com ✓; histórico em caixinhas com a duração em quadros). Cartão que não cabe embaixo vai para uma coluna ao lado.
   - **1b aprovado no jogo ("tudo ok"). 1c feito (2026-12-02), falta o teste:** menu em abas (`on_settings` → `tab_combos`, `tab_training`, Controle = `draw_controls_settings`, Dados da luta, `tab_my_combos`, `tab_appearance`, `tab_shortcuts`), cada aba com uma frase do que tem e "(?)" com explicação (`help`). Busca em todos os personagens (`fold` tira acento; até 80 resultados). Favoritos (`Favorites=Personagem:Nome|...` no .ini) viram a categoria "Favoritos", a primeira das barras. Arrastar a caixa: `handle_drag` com o menu do mod aberto (`settings_seen` < 500 ms), clique fora das janelas do ImGui dentro do cartão principal.
   - **1d feito (2026-12-03), falta o teste no jogo:** primeiro uso guiado. Cartão "Primeiros passos" (borda dourada, `Card::highlight`) com 3 passos que avançam sozinhos (`update_first_use`): 1 botões (até ter mapeamento e a calibração acabar), 2 escolher o combo (atalho de navegação `nav_used` ou tentativa nova), 3 pronto (some em 25 s). Só aparece em instalação nova (sem botões configurados; `FirstUseDone`). Aba Treino: pular / ver de novo (`start_first_use`, começa no passo 2 se já tem botões).
   - **1e (instalação simplificada):** o usuário recusou executável e .bat; o guia COMO INSTALAR é o caminho e ele o aprovou no Windows. Dá a fase 1 por concluída depois do teste da 1d.
2. **Atalhos pelo controle (item 5).** Junto ou logo depois da fase 1, porque mexe no rodapé de atalhos.
   - **Feito (2026-12-03), falta o teste com controle:** `src/padshortcuts.*` (com testes): segurar `hold` (padrão Back = kPadBase+5) e apertar outro dispara `PadAction` (direcional ←→ combo, ↑↓ barras, LB/RB personagem, Y como executar, X memória, B opção de início, A esconder). `apply_pad_action` no addon; enquanto segura, a marcação ignora o controle (`holding()`). Aba Controle: liga/desliga (`PadShortcuts`), trocar o botão de segurar (`PadHold`, captura do próximo botão que não seja o direcional). Rodapé e primeiros passos mostram a dica quando há controle. O jogo também recebe os botões (o addon não bloqueia a entrada); não sabemos se o KOF XV usa o Back no treino, por isso dá para trocar.
3. **Tempo dos links (item 4):** quadros medidos entre o hit e o botão seguinte. Só o medido; a janela certa de cada link não é publicada, não inventar.
   - **Testado e aprovado no jogo (2026-12-03):** `ComboTracker::times()` (quadros do acerto do passo anterior — `hit_ms_`, gravado quando os hits sobem — até o botão; sem acerto conhecido, de botão a botão, `times_from_hit()` falso), `good_times()` (faixa min–max das tentativas que saíram, gravada em `finish()`). Na caixa: número "+9" embaixo de cada bloco (verde dentro da faixa, dourado fora; `ChipTimes`), linha "Desta vez... Quando saiu..." quando cai (`timing_line`), lista na aba Treino e os tempos no log ("Marcação: ... | tempos 2:9 3:12b").
4. **Defendeu ou errou, contra-ataque e punição (item 6):** pesquisa na memória do jogo.
   - **Em andamento (2026-12-03):** pesquisa em `research/NOTAS.md` ("Fase 4"). Guarda confirmada no jogo e já usada: `Snapshot::guard`/`guard_max`, `opp_guard_drop` (a guarda do adversário caiu), `flash_guard` → mensagens "foi defendido" / "não encostou" (e "o adversário se recuperou e defendeu" quando o combo cai). Sinais de contra-ataque/punição (`Snapshot::flags`, bits em gerente+0x6B4E0+8*i+4) ficaram em 0 mesmo com "COUNTER"/"PUNISH" aparecendo na tela; hipótese: pulso curto. A vigia rápida (`start_watch`/`stop_watch` em gamestate.cpp, `AddonUninit` exportado, `flags_seen`) confirmou no jogo, com prints: contra-ataque (bit 0) e punição (bit 8) ligam no lado de **quem acertou**. Na caixa: `attempt_flags` da tentativa → "Contra-ataque"/"Punição" embaixo do 1º bloco e no resultado ("Começou com contra-ataque."); combo com o token "contra-ataque" que cai sem ele → "Este combo começa com contra-ataque, e o primeiro golpe não foi." `GameDiagnostics` desligado de novo no jogo daqui. Testado e aprovado no jogo (2026-12-03); fase 4 concluída. O usuário achou pequenos os textos embaixo dos blocos (tempo e contra-ataque/punição): aumentados para cs*0.5 em negrito. `GameDiagnostics=1` está ligado no ReShade.ini do jogo daqui (desligar depois da pesquisa).
5. **Estatísticas guardadas e rotina de treino (item 3).**
   - **Testado e aprovado no jogo (2026-12-03):** `src/stats.*` (com testes): `StatsBook`, arquivo `kof-estatisticas.txt` (TAB: chave, tentativas, completos, quedas, tempos "k=min..maxxN", dias "AAAA-MM-DD=t/c", 60 dias). Chave = personagem:nome (+ "#opções" se tiver variações). Grava a cada tentativa (`record` em Completed/Dropped), salva a cada 5 s, no `AddonUninit` e no DLL detach (arquivo .tmp + MoveFileEx). Ao trocar de combo, `ComboTracker::set_good_times` traz os tempos guardados. Caixa: "Completos X de Y · total P% de N". Aba Treino: números guardados, onde mais caiu, por dia (7 dias), zerar. Rotina (`Routine`, `RoutineStreak` 1–20): `streak` de acertos seguidos; ao chegar no N, `advance_routine` vai para a categoria Favoritos e o próximo combo; cabeçalho "Rotina s/N"; mensagem dourada por 5 s.
   - **Descoberta (pedido do usuário, 2026-12-03):** sem a explicação ele nunca saberia da rotina. Entraram `Action::ToggleFavorite` (Ctrl+F4) e `Action::ToggleRoutine` (Ctrl+F5), no controle Back+L3/R3 (`PadAction::ToggleFavorite/ToggleRoutine`), `toggle_favorite`/`toggle_routine` com aviso dourado (`notice`), etiqueta "Favorito" no cabeçalho, rodapé e passo 3 dos primeiros passos explicando favoritos + rotina. Lição: toda função nova precisa de atalho ou aviso visível, não só item no menu.
6. **Resistir a patches do jogo (item 2):** procurar os endereços por padrão de código. Se sair um patch antes, isto passa na frente.
   - **Testado e aprovado no jogo (2026-12-03; log: "Leitura da luta: pontos achados pelo formato do código (gerente +51997d0, ...)"):** `src/gamescan.*` (com testes, inclusive contra o executável real quando ele existe) e `gamestate.cpp` reescrito em cima dele: a varredura roda na thread da vigia rápida ao abrir o jogo, publica `g_off` e `g_scan` (0/1/2); `scan_status()` vai uma vez para o ReShade.log e aparece no menu Dados da luta. Virtuais decodificadas por tabela virtual (`vtable_info`, com cache) e conversão de personagem pelo interpretador (`convert_character`, com cache). Sem trava de versão. Ver research/NOTAS.md "Fase 6".
7. **Gravar o combo pelo controle (item 1).**
   - **Testado e aprovado no jogo (2026-12-03, no teclado):** gravou "C > 623C > 236236C" (4 hits) com o Shun'ei, confirmado pelo usuário, e o editor salvou no kof-combos.txt. `src/recorder.*` (com testes): `ComboRecorder` grava comandos relativos ao lado + botões + hits; começa no 1º botão, termina quando os hits voltam a 0 (sem dados do jogo: 1,5 s sem botão; máximo 15 s). Botões em até 4 quadros = um golpe. Com hits, só entram os golpes que acertaram (cada subida conta para o último golpe apertado). Especial reconhecido refazendo a marcação (`ComboTracker`) com os quadros gravados, com o golpe anterior como 1º passo (o comando dele não vale de novo). Conectores: `>` antes de especial, `,` no resto (rascunho). Addon: `Action::RecordCombo` (Ctrl+F9), cartão "Gravando..." / "Combo gravado" (borda dourada) por 30 s, `fill_editor_with_recording` preenche o editor; botão na aba Meus combos; a marcação para enquanto grava.

## Continuação na nuvem (combinado em 2026-12-02)

O usuário não pode deixar este Linux ligado e vai continuar a sessão pela nuvem ("Continuar na nuvem"), testando no PC de casa (Windows).
- A máquina da nuvem começa vazia: para compilar, refazer o ambiente de `docs/compilar.md` (clang/lld/cmake/ninja + SDK pelo xwin em `~/.local/share/xwin-sdk`; aqui as ferramentas LLVM tinham sufixo `-21`) e rodar `scripts/fetch_deps.sh` (a pasta `third_party/` não vai no git).
- O jogo não é alcançável da nuvem: o usuário instala pelo guia a partir de um pacote publicado e manda prints e o `ReShade.log` da pasta do jogo (no Windows: `...\steamapps\common\THE KING OF FIGHTERS XV\KOFXV\Binaries\Win64`).
- Se o `gh` não funcionar na nuvem, passar ao usuário o que ele precisa fazer na página do GitHub (ele se ofereceu).
- **Compilação automática (GitHub Actions, `.github/workflows/compilar.yml`):** cada push na `main` compila no Windows (Visual Studio, `cmake -A x64`), roda os testes no Windows e no Linux (com ASan/UBSan e o teste do editor em Node) e guarda o pacote em Actions > Artifacts (30 dias). Etiqueta `v*` publica a versão em Releases (com `-` = pré-lançamento; notas em `docs/notas/<etiqueta>.md`). Assim a nuvem não precisa do toolchain nem do `gh` para entregar o pacote: o usuário baixa pela aba Actions. Publicar (enviar etiqueta) continua precisando do ok do usuário.
- Ficaram só neste Linux (fora do git): `research/local-ue4ss-20261202/` (backup do UE4SS e logs; os resultados estão em `research/NOTAS.md`), `build/`, `dist/`, `third_party/`.

## Depois do roteiro (2026-12-03)

O usuário pediu: (1) confirmar cancelamentos, (3) listar combos do guia com texto solto, (4) no final apagar o pré-lançamento v0.3.0-teste (confirmar antes: é permanente). Ler a barra (2) foi descartado de novo.
- **Cancelamentos (testado e aprovado no jogo, 2026-12-03, junto com as correções da marcação abaixo; `GameDiagnostics` desligado de novo):** `scan_game` acha os bits de IsSuperCancel/IsAdvancedCancel/IsClimaxCancel (4/5/6; opcionais, 32 = não achado); `normalize` → `kSuperCancel/kAdvancedCancel/kClimaxCancel`. Addon: `step_flags` por passo (cancelamento atribuído ao golpe apertado por último, ou ao último se o combo acabou de sair), rótulo dourado embaixo do bloco ("+9  Super cancel"), resultado "Com Super cancel.", log "| super cancel". Aviso "o jogo não registrou o cancelamento (>>)" só vale para `>>`, que quase não aparece no guia (3 vezes): o guia escreve todo cancelamento com `>`.
- **Teste dos cancelamentos (2026-12-03):** rótulos funcionando (super/climax cancel vistos no log; advanced cancel não apareceu porque o combo do usuário não tinha). Achados do registro de comandos (`GameDiagnostics=1` grava "Comandos lidos antes da queda" a cada queda): (1) super/climax davam "não acertou" porque a animação passa de 1 s → `hit_wait_super_ms` 3000 para comandos de 6+ direções (`pending_deadline_`); (2) BC (MAX) no começo + pausa dava "parou" em 1,5 s → `setup_wait_ms` 10000 enquanto só houver passos de preparo; (3) janela de "defendeu" ampliada para 3,5 s. (4) Segundo teste: "caiu no passo 5 (parou)" com o super ainda sem acertar — o 1º hit do super chega ~1,6 s depois do botão e a regra de "parou" (1,5 s) disparava antes; agora ela não age enquanto há golpe esperando o acerto (`waiting_hit`). O usuário fazia o climax só no fim do super e sentia o combo cair ali. O 236236BD era reconhecido; a falha vista era o jogo também não soltando o super (13 quadros parado entre os comandos). O usuário não sabia dos atalhos de vários botões (aba Controle) — agora a caixa sugere quando um golpe de 2 botões nem é visto; ele gravou L=CD, O=AB, P=BC.

- **Combos do guia com texto solto (feito):** `tools/relatorio-guia.mjs` (usa o leitor JS do editor) gera `docs/guia-texto-solto.md`: 91 combos, agrupados por personagem, com os textos que mais aparecem ("=", "*", "Full Corner Series", "dmg"...). A correção é no projeto kof-xv-guia; depois regenerar o kof-guia.txt.

- **Pré-lançamento v0.3.0-teste apagado (2026-12-03)**, com a etiqueta, a pedido do usuário. Esses itens (cancelamentos, correções da marcação, aviso de atalho do jogo) saíram na **v0.7.0** (2026-12-03, etiqueta `v0.7.0`).

## Versão 1.0.0 e organização do repositório (2026-12-03)

O usuário pediu para fechar tudo numa 1.0.0 e deixar o git "bonitinho e organizado" para publicar o mod. Decisões dele: **licença MIT** (LICENSE na raiz, também no zip como LICENÇA.txt; a Lato segue OFL e o kof-guia.txt segue com os créditos do kof-xv-guia e das wikis); **notas de trabalho mantidas, sem dados pessoais**: este arquivo foi movido da raiz para `docs/desenvolvimento/MEMORIA.md` (o CLAUDE.md aponta para cá) e os caminhos do computador dele saíram; **imagens no README**: os prints do ReShade (F12) saem sem a caixa do mod, então foram usados dois prints que ele mandou na conversa (`docs/imagens/combo-concluido.png` e `combo-caiu.png`); **descrição e tópicos do GitHub**: preencher, mostrando o texto antes. Também: README reorganizado (o que faz, imagens, como funciona, desenvolvimento, licença e créditos), `CHANGELOG.md`, modelos de issue em `.github/ISSUE_TEMPLATE/`.

- **v1.0.0 publicada (2026-12-03)**, etiqueta `v1.0.0`, pelo GitHub Actions. Zip conferido (11 itens, com LICENÇA.txt = MIT + AVISOS.md). Página do GitHub: descrição, site (releases/latest) e tópicos preenchidos; licença reconhecida como MIT (LICENSE só com o texto MIT; terceiros em AVISOS.md).

## Versão 1.0.1: todos os personagens (2026-12-04)

O usuário (agora no Windows nativo, GTX 1050 Ti, jogo em `A:\SteamLibrary`) passou por todos os personagens no Treino e mandou o `ReShade.ini` e o `ReShade.log`. O `CharacterMap` trouxe os 22 DLCs (tabela em `research/NOTAS.md`, "Nomes dos DLCs"); o log confirma cada um (combos marcados logo depois, a maioria com hits). Elenco base: passou pelos 29 não conferidos sem corrigir nenhum → marcados como conferidos; Blue Mary não deixou combo no log, mas o usuário confirmou que passou por ela → conferida também (os 39). Leitura da luta funcionou no Windows nativo (pontos achados pelo formato do código, mesmos deslocamentos do Linux). Uma lista de IDs feita pelo Gemini foi recusada: não batia com o jogo.
- `src/characters.cpp`: `kBase` agora tem os DLCs; testes ajustados (340 verificações).
- Versão 1.0.1 (README, guia, LEIA-ME, CHANGELOG, `docs/notas/v1.0.1.md`). **Publicada (2026-12-04)** com o ok do usuário: ele criou a release `v1.0.1` pela página (alvo `main`, commit `d09f973`), o workflow anexou o zip. Zip conferido: 11 itens, DLL e textos na 1.0.1, nomes dos DLCs dentro da DLL.
- **Etiquetas não saem desta nuvem** (push de tag e API de refs dão 403). O workflow agora aceita versão criada pela página do GitHub: se a release já existe, só anexa o zip (`--clobber`) e põe as notas de `docs/notas/<etiqueta>.md`. Caminho: o usuário cria a release `v1.0.1` (alvo `main`) em Releases > Draft a new release; a etiqueta nova dispara o workflow.
- Ainda pendente: atalhos pelo controle (o `ReShade.ini` dele tem `PadShortcuts=1`, `PadHold=65541`, sem retorno do teste).

## Lembretes

- Commits em português, terminando com `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Fazer o push depois de cada etapa: o usuário não quer perder nada.
- Antes de publicar, rodar `scripts/build.sh`, depois `scripts/package.sh`, depois `gh release create`. Conferir o zip baixado da página pública.
- O `kof-combos.txt` não vai no zip: o addon cria sozinho, e assim uma atualização não apaga os combos de ninguém.
- Os testes do C++ e do JS precisam continuar iguais nos casos compartilhados.
- `research/local-*` fica fora do git (`.gitignore`).
