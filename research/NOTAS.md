# Pesquisa: ler acertos e personagem no KOF XV

Objetivo: saber se o overlay consegue ler, sem alterar nada no jogo, (1) se os golpes acertaram e (2) qual personagem cada jogador está usando, e também o lado da tela.

## Ambiente

- KOF XV 2.52.0, Steam (Linux, Proton Experimental), DirectX 11.
- UE4SS v4.0.0 ([UE4SS-RE/RE-UE4SS](https://github.com/UE4SS-RE/RE-UE4SS)), instalado só para a pesquisa: `dwmapi.dll` + pasta `ue4ss/` em `KOFXV/Binaries/Win64`.
- Opção de inicialização: `PROTON_LOG=1 WINEDLLOVERRIDES="dwmapi=n,b;dxgi=n,b" %command%`.
- Só os mods de leitura ligados (`mods.txt`): `KofProbe` (este diretório) e `Keybinds`.

## O que já se sabe

1. **Motor:** Unreal Engine 4.26, build Shipping (`++UE4+Release-4.26` no executável). O UE4SS v4 reconhece o motor e acha `GUObjectArray`, `FName::ToString`, `GNatives` etc. sem configuração.
2. **A lógica de luta não está nos objetos da Unreal.** O `BP_GameModeBattle_C` (mapa `GameBattle_000TRA`, o Treino) só cuida do visual: câmera, luzes, efeitos e anúncios. Não há personagem, vida nem hits nas propriedades dele.
3. **O contador de hits da tela não guarda o número.** `UComboCounterWidget` desenha cada dígito como imagem (`Num_0`…`Num_9`, `WidgetSwitcher_num`).
4. **A ponte entre a luta e a tela é `UBattleHudValueGetter`** (módulo `GameProject`), da qual herdam `UMiddleHUDWidget`, `UTopHUDWidget`, `UBottomHUDWidget` e `UAnnounceYou`. Funções nativas com nome:
   - `GetCombo(int32& P1, int32& P2, bool& p1vis, bool& p2vis)`
   - `GetCharacterID(ECharacterID& P1, ECharacterID& P2)` e `GetTeamMemberIDArray(...)`
   - `IsDuringCombo(bool& p1inCombo, bool& p2inCombo)`, `IsCounterDamaged`, `IsPunish`, `IsGuardCrash`, `IsCritical`, `IsStun`, `IsReversalMove`, `IsSuperCancel`, `IsClimaxCancel`, `IsAdvancedCancel`...
   - `GetGaugeHP`, `GetGuard`, `GetPowerGauge`, `GetClimaxGauge`, `GetStunPower`, `GetCurrentRound`, `GetBattleTime`...
5. **Posição dos jogadores:** `AGameModeBattle::GetPlayerActorLocation(EPlayerID)` e `UGamePlayGameInstanceSubsystem::GetPlayerWorldPosition(EPlayerID)`. `EPlayerID`: 0 = Player1, 1 = Player2.
6. **Personagens:** `ECharacterID` usa códigos de 3 letras (`KYO` = 7, `IOR` = 8, `SHU` = 2, `TRY` = 28...). Os DLCs aparecem como `D01`…`D23` (mais `D15_BOSS` e `D21_BOSS`); os nomes foram conferidos no jogo (veja "Nomes dos DLCs" abaixo).
7. **UE4SS em Lua:** parâmetros de saída se passam como tabela vazia; depois da chamada, a tabela tem um campo com o nome do parâmetro (`t.P1`).

## Tentativas

- **v1:** despejava as propriedades com valores. Derrubou o jogo ao chamar `GetFullName` num objeto inválido de um widget; `pcall` não protege de acesso inválido à memória. Lição: não ler propriedades de objeto genericamente.
- **v2:** só gerou a planta das classes (`GenerateSDK`, o mesmo do Ctrl+H). Funcionou, em 0,4 s. Foi daí que vieram os itens 4 a 6.
- **v3:** chama as funções do item 4 e `GetPlayerActorLocation` 10 vezes por segundo e registra só o que muda. Rodou uns 5 minutos de treino, com 3 duplas de personagens, **sem travar e sem nenhuma função falhando** (438 mudanças registradas). Resultados abaixo.

## Resultados da v3 (2026-12-02)

| O quê | Resultado |
|---|---|
| `GetCharacterID` | Certo nas 3 duplas, conferido pelas capturas do jogo: SHU = Shun'ei, ISR = Isla, MTK = Meitenkun, HDR = Heidern, BEN = Benimaru, DLR = Dolores. Fica `NONE` nas telas de carregamento e troca na hora, tanto voltando ao menu quanto pela troca de membros do treino. |
| `GetCombo` | Conta os hits **dados** por cada lado (P1 = hits do jogador 1 no jogador 2): 1, 2, 3... junto com a queda de vida do adversário, e volta a 0 quando o combo acaba. `p1vis` liga a partir do 2º hit, igual ao contador da tela. |
| Defesa | Golpe defendido não aumenta `GetCombo`; a guarda (`GetGuard`) de quem defende cai (ex.: 1,000 → 0,940) e depois se recupera. Dá para separar acerto de defesa. |
| `IsDuringCombo` | Liga no 1º acerto e desliga quando o combo acaba. |
| `GetGaugeHP` | Vida de 0 a 1, atualizada a cada golpe; o treino recarrega a vida depois. |
| `GetPlayerActorLocation` | Comparar o X dos dois diz quem está à esquerda; acompanhou as trocas de lado (pulos por cima). |
| `IsCounterDamaged`, `IsPunish`, `IsGuardCrash` | Nunca ligaram neste teste. Não dá para dizer se não houve contra-ataque, punição e quebra de guarda, ou se as funções significam outra coisa. Falta um teste dirigido. |

Conclusão: **dá para saber se o golpe acertou, o personagem de cada lado e o lado da tela**, chamando as mesmas funções que a tela da luta usa, sem ler a memória da lógica de luta.

## Como levar isso para o overlay (opções)

1. **Ponte pelo UE4SS:** um mod do UE4SS lê essas funções e passa os valores para o addon do ReShade (memória compartilhada). É rápido de fazer, mas o jogador precisa instalar o UE4SS também, com uma instalação a mais e o cuidado de não jogar online com ele.
2. **Tudo no addon:** o addon acha sozinho os objetos da Unreal (como o UE4SS faz, por padrões de bytes do executável) e chama essas funções. A instalação continua a mesma, mas dá mais trabalho: as funções precisam rodar na thread do jogo, e o ReShade desenha em outra, então é preciso um gancho.
3. **Ler direto a memória da luta:** desmontar as funções nativas (`execGetCombo`...) para achar onde a SNK guarda os valores e só ler a memória. Sem gancho, mas mais frágil a atualizações do jogo.

## Caminho 3: ler direto da memória (2026-12-02)

Análise estática do executável 2.52.0 (`TimeDateStamp` 0x6a7dc969, `SizeOfImage` 0x58f4000) com `llvm-objdump`, a partir das tabelas de funções nativas da Unreal (pares nome → função `exec`):

- `execGetCombo` (0x14145adc0) chama `UBattleHudValueGetter::GetCombo` (0x14127b2c0), que faz, para cada jogador: gerente = `*(0x1451997d0)`; jogador = gerente + 0x6B4E0 + 8×i (o 1º byte é o número do jogador); personagem = `*(gerente + 0x18 + 8×número)`; hits = `*(int*)(vtable[0x13c0](personagem))`; visível = hits > 1.
- vtable[0x13c0] = 0x1410adde0: chama vtable[0xc20] (0x140e65cd0 = `mov rax, [rcx+0x90]; ret`) e devolve esse ponteiro + 0x7ac. Logo **hits = `*(int*)(*(personagem + 0x90) + 0x7ac)`**. A tabela virtual (RVA 0x3dd7170) é a mesma para Shun'ei, Isla, Terry e Leona.
- `GetCharacterID` (0x14127b120): `ECharacterID` = conversão (0x140fe3960, um switch com tabela de saltos) de `*(int*)(personagem + 0x148)`. A tabela foi reproduzida: 63 números internos com personagem.
- `GetPlayerActorLocation` (0x1412123e0): posição = `*(float*)(personagem + 0xa0/0xa4/0xa8)` × 10.

**Conferido no jogo pelo addon** (lendo a memória com `ReadProcessMemory`, sem chamar código do jogo): personagens Shun'ei (interno 39 → SHU), Isla (61 → ISR), Terry (6 → TRY) e Leona (9 → LEO) certos; posição X acompanhando os movimentos e a troca de lado. **Hits conferidos no jogo:** lendo `*(*(personagem+0x90)+0x7ac)`, o addon reproduziu a mesma sequência que a função do jogo (`GetCombo` pelo UE4SS) e o contador da tela, até o combo de 5 hits. A conferência da tabela virtual passou em todas as leituras.

`UDebugGameInstanceSubsystem::GetCharaNameString` devolve texto vazio no jogo final: os nomes dos DLCs (`D01`…`D23`) precisam ser confirmados no jogo.

### Nomes dos DLCs (conferidos no jogo, 2026-12-03, Windows)

O usuário jogou cada DLC no Treino e escolheu o nome no menu "Quem é"; o ReShade.log mostra, logo depois de cada escolha, combos daquele personagem marcados, a maioria saindo com os hits contados.

| Código | Personagem | Código | Personagem |
|---|---|---|---|
| D01 | Rock Howard | D13 | Najd |
| D02 | B. Jenet | D14 | (não apareceu) |
| D03 | Gato | D15 | Omega Rugal |
| D04 | Geese Howard | D16 | Kim Kaphwan |
| D05 | Billy Kane | D17 | Sylvie Paula Paula |
| D06 | Ryuji Yamazaki | D18 | Shingo Yabuki |
| D07 | Orochi Yashiro | D19 | Hinako Shijo |
| D08 | Orochi Shermie | D20 | Duo Lon |
| D09 | Orochi Chris | D21 | Goenitz |
| D10 | Haohmaru | D22 | Mature |
| D11 | Nakoruru | D23 | Vice |
| D12 | Darli Dagger | | |

A numeração não segue a ordem de lançamento (Omega Rugal, o primeiro DLC, é D15; Najd é D13). `D15_BOSS` e `D21_BOSS` ficam ao lado de Omega Rugal e Goenitz, os dois chefes do Boss Challenge, mas isso não foi visto no jogo: ficam sem nome. Uma lista de "IDs internos" gerada por outra IA (d01–d22, Kim em d15, Mature em d21, d04_BOSS, d17_BOSS) não bateu com o jogo.

Na mesma sessão o usuário passou por todo o elenco base com o personagem automático ligado e não corrigiu nenhum nome: os 29 que faltavam ficaram como conferidos (Blue Mary não deixou combo no log, mas o usuário confirmou que passou por ela).

## Conclusão

O addon consegue ler, **direto da memória e sem UE4SS**, o personagem de cada lado, a posição (o lado da tela) e os hits do combo, na versão 2.52.0 do jogo. A leitura não chama código do jogo e se desliga sozinha em outra versão.

O UE4SS foi removido do jogo depois da pesquisa (cópia local em `research/local-ue4ss-*`, fora do git).

## O que ainda está em aberto

- `IsCounterDamaged`, `IsPunish`, `IsGuardCrash`: falta um teste dirigido, com contra-ataque ligado no treino.
- `D14`, `D15_BOSS` e `D21_BOSS`: ainda não vistos no jogo.
- Defesa pela memória: o UE4SS mostrou a guarda caindo ao defender (`GetGuard`), mas o campo na memória ainda não foi procurado.

## Fase 4: sinais da tela e guarda (2026-12-03)

Mesmo método (pares nome → `exec` da tabela de `UBattleHudValueGetter`, em 0x143f8b000…0x143f8f000; a outra tabela com os mesmos nomes, em 0x143f86000, é de outra classe):

- Todas as funções `Is*` fazem: gerente = `*(0x1451997d0)` (0x1410efb40); bloco do jogador = gerente + (0xd69c + lado)×8 = gerente + 0x6B4E0 + 8×lado (0x1410efe60); valor = um bit do `uint32` em bloco + 4.
- Bits: 0 `IsCounterDamaged` (0x141124070), 1 `IsCritical`, 2 `IsGuardCrash`, 3 `IsStun`, 4 `IsSuperCancel`, 5 `IsAdvancedCancel`, 6 `IsClimaxCancel`, 7 `IsReversalMove`, 8 `IsPunish` (0x141124310).
- `GetGuard` (0x14127b500) = atual / máxima. Personagem do jogador: 0x1410eaaf0 → 0x141093ed0 = `*(gerente + 0x18 + 8×número)`. Atual = virtual +0x1150 (0x1410ac430: `movsx eax, word [rcx+0x74a]`). Máxima = virtual +0x1168 (0x1410ac950: `[[rcx+0x410]+0x28]`, 0 se o ponteiro for nulo).
- O addon lê tudo isso em `gamestate.cpp`, conferindo as entradas da tabela virtual, e com `GameDiagnostics=1` grava no ReShade.log ("Pesquisa: sinais ... guarda ... hits ...") quando os sinais ou os hits mudam ou a guarda cai.
- Falta conferir no jogo: de quem é o sinal (quem recebeu ou quem deu o contra-ataque), se é um pulso de poucos quadros, e se a guarda cai só na defesa.

### Teste no jogo (2026-12-03, Shun'ei contra o boneco do treino)

- **Guarda: confirmada.** Defendendo, a guarda do boneco caiu a cada golpe (1000 → 940 → 890 → 851…, até 534) com os hits em 0, e depois se recuperou. Golpe que acerta sobe os hits e não mexe na guarda; golpe no vento não mexe em nada. Valores na mesma escala do UE4SS (0,940 = 940/1000).
- **Sinais (`Is*`): ficaram em 0 o teste inteiro**, nos dois lados, com a leitura conferida (bloco do jogador com número 0/1). O usuário tentou contra-ataque e punição, mas não confirmou se o jogo mostrou "COUNTER"/"PUNISH" na tela. Em aberto: os sinais podem não ligar no Treino, ou não ter acontecido nenhum contra-ataque/punição.
- O addon passou a usar a queda da guarda do adversário (até 1,5 s antes da queda do combo) para dizer "foi defendido" ou "não encostou".
- O usuário confirmou que **"COUNTER" e "PUNISH" apareceram na tela** nesse teste. A lista completa das funções nativas da tela da luta (40, tabela 0x143f8bbb0) não tem outra fonte para esses avisos, então a hipótese é que os bits ficam ligados por muito pouco tempo e a leitura uma vez por quadro (no Present, sempre na mesma fase do quadro do jogo) nunca pega. O addon ganhou uma vigia rápida: uma thread só de leitura (≈1000 vezes por segundo, `Sleep(1)`) que acumula os bits que ligarem (`Snapshot::flags_seen`). A thread segura uma referência ao addon (`GetModuleHandleEx` + `FreeLibraryAndExitThread`) e o `AddonUninit` exportado espera ela sair antes de o ReShade descarregar o addon.

### Teste com a vigia rápida (2026-12-03)

**Confirmado no jogo, com prints:** os bits ligam por pouco tempo e a vigia rápida pega. Às 13:44:43 e 13:44:54 o bit 8 (punição) ligou no bloco do **P1**, junto com 1 hit do P1, e os prints mostram "PUNISH" do lado do P1. Às 13:45:19, 13:45:24 e 13:45:28 o bit 0 (`IsCounterDamaged`) ligou no **P1**, com 1 hit, e o print mostra "COUNTER" do lado do P1. Pouco antes das punições, o bit 7 (reversal) ligou no P2, o boneco. Portanto, **os sinais ficam no lado de quem acertou** (apesar do nome "CounterDamaged"). Abrir, recarregar e fechar o jogo com a thread funcionou sem erro.

## Fase 6: achar os pontos pelo formato do código (2026-12-03)

`src/gamescan.*` refaz sozinho, ao abrir o jogo, o caminho desta pesquisa:
1. Acha as funções da tela da luta pelo nome (texto "IsCounterDamaged\0" etc. → ponteiro para o texto numa tabela de funções nativas → a função `exec` ao lado). A implementação é o alvo de `call` que aparece uma vez só na `exec` (os outros são o leitor de parâmetros; o `GetCombo` lê 4 parâmetros, por isso a janela de 0x300 bytes).
2. Desmonta formas fixas: `mov rax,[rip+X]; ret` (gerente), `movzx eax,dl; add rax,imm; lea rax,[rcx+rax*8]; ret` (bloco do jogador = imm×8), bits dos sinais (`movzx/and al,1`, `shr`), `mov rax,[rcx+rax*8+d]` (personagens), `call/jmp [reg+imm32]` (virtuais de hits e guarda), `mov ecx,[rcx+id]; jmp conversão`, `movss xmm0,[rax+X]` (posição).
3. As virtuais do personagem são desmontadas do objeto em tempo real (`mov rax,[rcx+0x90]`, `add rax,0x7ac`, `movsx eax,word [rcx+0x74a]`, `[[rcx+0x410]+0x28]`).
4. A conversão de número interno para `ECharacterID` é feita **executando** a função do jogo num interpretador mínimo (cmp/jcc/inc/movsxd/lea/movzx/mov/add/jmp reg/mov al/ret). Isso corrigiu três personagens que a tabela copiada à mão deixava de fora: 0x11a → D21_BOSS (65), 0x320 → D14 (58), 0x3e7 → CMM (42). São 67 números internos com personagem.

Contra o executável 2.52.0, a varredura (19–34 ms sobre as seções de dados) acha exatamente os valores da pesquisa manual (teste `test_gamescan`, que roda quando o executável está na máquina). A trava por `TimeDateStamp` saiu: se algum ponto não for achado, a leitura se desliga e o ReShade.log diz qual.
