# KOF Combos

Overlay de combos para o **The King of Fighters XV** no modo Treino: mostra o combo na tela, golpe por golpe, e marca cada um com o que de fato aconteceu no jogo. Funciona no Windows e no Linux (Steam com Proton).

**[Baixar a versão mais recente](https://github.com/GamosiDEV/kofxv-combo-overlay-mod/releases/latest)** · [Como instalar](#baixar-e-instalar) · [O que mudou em cada versão](CHANGELOG.md)

| Combo que saiu | Combo que caiu |
|---|---|
| ![O combo saiu: os quatro golpes verdes, com o tempo de cada link embaixo](docs/imagens/combo-concluido.png) | ![O combo caiu no passo 3: a caixa compara o tempo desta vez com o das vezes que saiu](docs/imagens/combo-caiu.png) |

## O que ele faz

- **Mais de 5 mil combos** dos 61 lutadores, do guia [kof-xv-guia](https://github.com/GamosiDEV/kof-xv-guia), separados por barras, com passo a passo, dicas e opções de início. E os seus próprios combos: escritos no editor do jogo, no editor do navegador ou **gravados** fazendo o combo (Ctrl+F9).
- **Marcação dos passos:** cada golpe vira um bloco. Fica verde quando acerta; quando não, a caixa diz se **foi defendido**, se **não encostou** ou se **o combo caiu**. Avisa **contra-ataque**, **punição** e **cancelamentos** (super, advanced e climax cancel), e funciona com super, climax e modo MAX.
- **Tempo dos links:** quantos quadros você levou entre o acerto e o próximo botão, comparado com as vezes que o combo saiu.
- **Estatísticas** guardadas entre as sessões e **rotina de treino** com os favoritos.
- **Modo memória**, **histórico de comandos**, **busca** e **favoritos**.
- **Personagem e lado automáticos:** a lista vai para o personagem que você está jogando e as setas viram quando você troca de lado.
- **Fácil para quem está começando:** primeiros passos guiados, menu em abas com explicações, atalhos configuráveis (teclado e controle) e a caixa posicionada arrastando com o mouse.
- **Aguenta atualizações do jogo:** acha sozinho, ao abrir o jogo, os pontos que lê.

## Como funciona

É um addon do [ReShade](https://reshade.me): o desenho sai pela própria imagem do jogo. Por isso funciona igual no Windows e no Linux (Proton), inclusive em tela cheia. O addon não altera nada no jogo: ele desenha por cima da imagem e **lê** da memória (só leitura) o personagem de cada lado, a posição, os hits, a guarda e os avisos de contra-ataque, punição e cancelamento, para marcar o combo com o que de fato aconteceu.

> **Estado (versão 1.0.0):** testado no KOF XV (versão 2.52.0) no Windows e no Linux com Proton (DirectX 11). Tudo foi testado no jogo, menos os atalhos pelo controle (segurar o Back), que ainda não foram experimentados com um controle de verdade.

## Baixar e instalar

Baixe o `KOF-Combos-vX.Y.Z.zip` na página de [versões (Releases)](https://github.com/GamosiDEV/kofxv-combo-overlay-mod/releases). Dentro dele, o **COMO INSTALAR.html** explica a instalação passo a passo, para Windows e Linux, mesmo para quem nunca instalou um mod. O mesmo guia está em [docs/como-instalar.html](docs/como-instalar.html) (baixe e abra no navegador).

O pacote já traz os combos do guia (`kof-guia.txt`). O ReShade é baixado à parte, no site oficial ([reshade.me](https://reshade.me)), na versão **"with full add-on support"**.

## O que você precisa

- Os arquivos `kof_combos.addon64`, `kof-guia.txt` (combos do guia), `Lato-Medium.ttf` e `OFL-Lato.txt` (a letra da caixa). O `kof-combos.txt` (seus combos) é criado sozinho na primeira vez. Ao compilar, todos ficam na pasta `dist/`.
- O **ReShade com suporte completo a add-ons**: no site, é o botão "Download with full add-on support". A versão comum não carrega addons.

> **Online:** o próprio ReShade avisa para não usar a versão com add-ons em jogos online com anti-cheat. Não foi confirmado se o KOF XV tem anti-cheat. Use no modo treino e, antes de jogar online, tire o ReShade (veja "Desligar para jogar online").

## Instalar no Windows

1. Rode o instalador do ReShade com add-ons e escolha o executável do KOF XV. É o `.exe` do jogo dentro da pasta `Binaries\Win64` da instalação, não o atalho da Steam.
2. Quando ele perguntar a API gráfica, escolha **DirectX 10/11/12**.
3. Na lista de efeitos, pode pular tudo: o overlay não precisa de nenhum.
4. Copie `kof_combos.addon64`, `kof-combos.txt`, `kof-guia.txt` e `Lato-Medium.ttf` (com a licença `OFL-Lato.txt`) para a **mesma pasta onde o instalador colocou o `dxgi.dll`** (a pasta do `.exe`). A Lato é a letra da caixa: na primeira vez o mod põe essa letra no campo Font do ReShade, se ele estiver vazio, e ela vale a partir da segunda vez que o jogo abre.
5. Abra o jogo. Uma faixa do ReShade aparece no topo por alguns segundos. Aperte **Home** para abrir o menu e confira, na aba **Add-ons**, se "KOF Combos" está marcado.

## Instalar no Linux (Steam com Proton)

O instalador do ReShade é um programa de Windows. O jeito mais simples é tirar a DLL de dentro dele:

1. Baixe o instalador com add-ons (`ReShade_Setup_X.Y.Z_Addon.exe`).
2. Ele é um arquivo zip disfarçado. Tire a DLL de 64 bits com:

   ```bash
   unzip -j ReShade_Setup_*_Addon.exe ReShade64.dll
   ```

3. Na Steam, clique com o botão direito no KOF XV > **Gerenciar** > **Explorar arquivos locais** e entre na pasta `Binaries/Win64` (onde está o `.exe` do jogo).
4. Copie para lá o `ReShade64.dll` **renomeado para `dxgi.dll`**, mais o `kof_combos.addon64`, o `kof-combos.txt`, o `kof-guia.txt`, o `Lato-Medium.ttf` e o `OFL-Lato.txt`.
5. Na Steam, botão direito no KOF XV > **Propriedades** > **Opções de inicialização**, coloque:

   ```
   WINEDLLOVERRIDES="dxgi=n,b" %command%
   ```

6. Abra o jogo e confira o menu do ReShade (**Home**) > aba **Add-ons**.

Se o ReShade não aparecer, o jogo pode estar usando outra API. Nesse caso me mande o arquivo `ReShade.log`, que fica na mesma pasta.

## Adicionar combos fora do jogo (um a um ou vários de uma vez)

Abra [`tools/editor-de-combos.html`](tools/editor-de-combos.html) com dois cliques. Ele abre no navegador, funciona sem internet e não manda nada para lugar nenhum.

1. **Abrir kof-combos.txt** (ou arraste o arquivo para a página): mostra os combos que você já tem, por personagem, desenhados como no jogo.
2. **Um por vez:** personagem, notação (escrita ou pelo mesmo teclado clicável do jogo, com prévia), nome e observação opcionais. **Enter** adiciona, e o cursor volta para a notação, pronto para o próximo.
3. **Vários de uma vez:** cole uma lista, um combo por linha. Cada linha aparece desenhada com a situação (pronto, repetido ou problema) antes de você confirmar. Aceita:
   - `[Personagem]` numa linha para trocar de personagem;
   - `Nome: notação | observação`, ou só a notação;
   - marcadores de lista (`-`, `•`, `1.`), que são ignorados;
   - combos que já existem são pulados.
4. **Salvar arquivo:**
   - no Chrome ou Edge, grava direto no arquivo aberto;
   - no Firefox, baixa um `kof-combos.txt` novo, que você põe na pasta do jogo no lugar do antigo.

   Com o jogo aberto, o overlay atualiza sozinho.

Comentários, acentos e a formatação do arquivo são mantidos. Enquanto você não salva, o editor guarda um rascunho no navegador e oferece recuperar se a aba fechar.

## Adicionar combos pelo jogo

Com o jogo aberto, aperte **Home** > aba **Add-ons** > **KOF Combos** > aba **Meus combos**:

1. **Personagem:** escreva o nome, ou escolha na setinha um que já está no arquivo. Se não existir, ele é criado.
2. **Nome do combo:** opcional. Vazio vira "Combo 1", "Combo 2"...
3. **Notação:** escreva, ou monte clicando:
   - setas (teclado numérico) e golpes prontos: meia-lua, Z, meia-volta, duas meias-luas;
   - caixas amarelas para golpes de carga ("segure trás");
   - bolinhas A B C D (duas seguidas = apertar juntos, como AC) e P/K;
   - perto, longe, no ar, hop;
   - conectores: `,` depois, `>` cancela, `>>` super, `~` segue;
   - **Apagar último** e **Limpar**.

   A **prévia** mostra o combo desenhado como vai ficar na tela. O que não virar seta nem botão aparece num aviso amarelo.
4. **Observação:** opcional.
5. **Salvar novo combo:** ele é gravado no `kof-combos.txt` e já aparece na tela.

Embaixo fica a lista de combos do personagem: clique no nome para mostrar na tela, **Editar** para mudar e **Apagar** (pede confirmação). Antes de cada gravação, a versão anterior do arquivo fica salva em `kof-combos.txt.bak`.

## Gravar um combo

Aperte **Ctrl+F9** (ou o botão na aba Meus combos) e faça o combo no Treino. A gravação começa no primeiro botão e termina quando o contador de hits volta a zero (sem os dados da luta, 1,5 s depois do último botão). Os especiais são reconhecidos com as mesmas regras da marcação dos passos (meia-lua, Z, meia-volta, carga...), e, com os dados da luta, só entram os golpes que acertaram. A caixa mostra o combo gravado e o editor da aba **Meus combos** fica preenchido com o personagem, um nome ("Gravado 03/12 14:30") e a notação, pronto para salvar.

O que o mod não tem como saber, e por isso é bom conferir antes de salvar: se o golpe foi de perto ou de longe (`cl.`/`f.`), se foi no ar, e se cada golpe foi cancelado ou ligado. Ele põe `>` antes de especiais e `,` entre os outros.

## Escrever seus combos no arquivo

Também dá para editar `kof-combos.txt` no Bloco de Notas (ou pelo botão **Abrir arquivo** no menu do ReShade > Add-ons > KOF Combos). Salve, e o overlay atualiza sozinho em até 1 segundo, com o jogo aberto.

```
[Kyo Kusanagi]
Nome do combo: notação | observação opcional
```

As instruções completas estão no começo do próprio arquivo. Resumo:

| Escreva | Aparece como |
|---|---|
| `236A` | meia-lua para frente + A |
| `2B` | baixo + B |
| `j.D` / `cl.C` / `cr.B` | D no ar / C de perto / B agachado |
| `>` / `,` / `>>` | cancela / próximo golpe / cancelamento de super |
| `[4]6A` | segure trás, depois frente + A |
| `LP LK HP HK` | o mesmo que A B C D |
| `qcf + A`, `hcb + K`, `dp + C` | notação da SuperCombo Wiki, também funciona |
| `(1)` / `{40%}` / `(no canto)` | até o 1º acerto / dano / observação |

Se o arquivo tiver uma linha que o overlay não entende, ele avisa na tela com o número da linha.

## Combos do guia do KOF XV

Com o `kof-guia.txt` na pasta do jogo, o overlay mostra também os combos do guia [GamosiDEV/kof-xv-guia](https://github.com/GamosiDEV/kof-xv-guia): 5.381 combos dos 61 lutadores. Eles aparecem junto com os seus, no mesmo personagem; os seus vêm primeiro.

- **Categorias de barras:** **Ctrl+F6 / Ctrl+F7** trocam entre Todos, Sem barra, ½ barra, 1 barra, 1,5 barras... e também Inícios, Finais e Custo não informado. **F6 / F7** andam dentro da categoria. O cabeçalho mostra a categoria e a posição, por exemplo "1 barra 3/12".
- **Opções de início:** muitos combos da Dream Cancel começam com "…" e servem para mais de um início. A caixa mostra "Início do combo: opção 1 de 3 (F3 troca)". **F3** troca a primeira parte variável e **Shift+F3** a segunda. A marcação dos passos acompanha a opção escolhida.
- **Como executar (F4):** mostra embaixo do combo:
  - os passos com explicação, quando o guia tem (ex.: "236D — 75 Shiki Kai forte");
  - ou, quando não tem, a sequência quebrada em "Comece com / Cancele em / Ligue com / Continue com / Emende";
  - a dica e as notas.

  Se não couber na tela, ele avisa. No menu (Home > Add-ons > KOF Combos > "Como executar, dica e notas") aparece tudo, sem cortar.
- **Informações de cada combo:** custo, posição (no canto, meio da tela...), dano e a palavra "guia" aparecem numa linha pequena embaixo do desenho.
- No menu dá para desligar os combos do guia ("Mostrar os combos do guia").

Os combos do guia não são editados pelo overlay. Para ter uma versão sua, crie o combo no editor com o mesmo nome de personagem (a lista de personagens do editor já traz os do guia).

**De onde vêm:** do próprio guia, que usa a KOF15 @ Wiki (combos "Para começar", com passos e dicas em português) e a Dream Cancel Wiki (demais combos, com as notas traduzidas pelo guia). O `kof-guia.txt` é gerado pela lógica do próprio guia (`tools/importar-guia.mjs`, veja [docs/compilar.md](docs/compilar.md)), então os combos e os inícios saem iguais aos do guia. Nada foi escrito à mão.

## Informações extras no arquivo (linhas com @)

Logo abaixo de um combo, linhas que começam com `@` acrescentam informações. Elas também funcionam nos seus combos:

```
[Kyo Kusanagi]
Meu combo de canto: $1 > 236D ~ D, 236C
@barras: 0
@posição: No canto
@dano: 284
@variação: Início do combo
@opção: 2B > 2A > 3D (1) | início com golpes fracos
@opção: cl.C > 3D (1) | início com golpe forte
@passo: 236D | 75 Shiki Kai forte
@dica: Cancele no primeiro impacto do 88 Shiki.
@nota: Só funciona perto do canto.
```

`$1` na notação é trocado pela opção escolhida da 1ª `@variação` (`$2` pela 2ª). Chaves que o overlay não conhece são ignoradas. Ao apagar um combo pelo editor, as linhas `@` dele vão junto.

## Histórico de comandos e configuração dos botões

O overlay pode mostrar embaixo do combo o que você está apertando: a direção, os botões do jogo (A B C D) e quantos quadros cada um durou. O mais novo fica à direita. Um botão apagado quer dizer que ele continuou seguro desde antes.

O histórico aparece sozinho durante a configuração dos botões e fica mais 15 segundos para você conferir. Depois sai da tela. **F9** mostra ou esconde quando você quiser. No lugar dele fica só uma dica discreta: "Shift+F9 reconfigura os botões · F9 mostra os comandos". Ela pode ser desligada no menu.

Para o overlay saber qual botão do seu controle é o A, o B, o C e o D, ele precisa de uma calibração. O KOF XV deixa trocar os botões e guarda isso num save criptografado, então o overlay não consegue ler a configuração do jogo.

1. Com o controle na mão, aperte **Shift+F9** (ou Home > Add-ons > KOF Combos > aba **Controle** > **Configurar botões**).
2. O overlay pede: "aperte o botão que é o A no seu jogo", depois B, C e D.
3. Para não errar, faça isso na **tela de configuração de botões do KOF XV**, que mostra qual botão é qual. O overlay aparece por cima dela.
4. Para conferir, aperte os botões no button check do jogo e veja se as letras no histórico batem.

Mais detalhes:
- **Teclado:** se você apertar teclas na calibração, ela também pede as 4 direções.
- **Atalhos:** botões que apertam vários de uma vez, como C+D, ficam no menu.
- **Ajustar depois:** dá para trocar um botão só a qualquer momento ("Trocar").
- **Onde fica salvo:** no `ReShade.ini`.
- **Instalação nova:** o rodapé do painel avisa "botões não configurados: aperte Shift+F9".

**Limites:**
- O overlay lê o que você aperta, não o que acontece no jogo. Ele não sabe se o golpe saiu ou acertou.
- Ele lê controles XInput (Xbox e compatíveis). No Linux, os controles de PlayStation aparecem como XInput pelo Proton. No Windows, eles precisam do Steam Input ligado.

## Marcar os passos enquanto você executa

Com os botões configurados, o overlay acompanha o combo da tela:
- cada golpe do combo vira um bloco; o da vez fica **dourado** e a linha de baixo diz o que fazer ("Agora ...");
- o golpe que acertou fica **verde** com ✓ (sem os dados da luta, verde = apertou certo);
- quando o combo sai inteiro, aparece "✓ Combo concluído";
- se você parar no meio (mais de 1,5 s sem o próximo golpe) ou recomeçar pelo primeiro golpe, o passo onde parou pisca **vermelho**.

Embaixo do combo aparece "Completos: X de Y". No menu (Home > Add-ons > KOF Combos > aba **Treino**) aparece também em que passo você mais para, com o botão de zerar a contagem. A contagem recomeça quando você troca de combo, e dá para desligar a marcação no menu.

Como ele confere cada passo:
- **Botões juntos:** como AC, valem com até uns 4 quadros de diferença. P vale A ou C, e K vale B ou D.
- **Golpe especial:** a sequência de direções precisa vir em ordem, com até uns 12 quadros entre uma direção e a próxima, e terminar até uns 10 quadros antes do botão. Numa direção reta, a diagonal vizinha também vale (o ↓ do 236 pode ser ↙). A meia-lua de um especial não vale de novo para o especial seguinte.
- **Golpe de carga:** segurar a direção por uns 30 quadros.
- **Golpe normal com direção:** o 2B vale com qualquer direção para baixo; o 6B precisa de frente.
- **Perto, longe e no ar:** não dá para saber pelo controle, então vale só o botão.

**Limites:** os tempos acima são aproximados, porque o KOF XV não publica os valores exatos, e ficam juntos em `src/tracker.hpp` para ajustar. Sem os dados da luta (veja abaixo), o overlay confere só o que você **aperta**: num link muito justo, ele pode marcar o passo e o golpe não sair no jogo.

## Dados da luta

O overlay lê três coisas da memória do jogo, sem alterar nada: o personagem de cada lado, a posição na tela e os hits do combo. Com isso:
- **O passo só fica verde quando o golpe acerta.** Apertou certo e o golpe ainda não acertou: o passo fica **amarelo**. Se ele não acertar em cerca de 1 s, pisca vermelho com "não acertou (defendeu ou errou)". Se o contador de hits voltar a 0 no meio, aparece "o combo caiu". Correr, rolar (AB) e ativar o MAX (BC) não precisam acertar.
- **O lado vira sozinho:** quando você passa para o outro lado do adversário, as setas viram. Usar o F8 desliga o automático; para voltar, marque a opção no menu.
- **A lista vai para o personagem que você está jogando**, mantendo a categoria de barras.

Tudo fica em Home > Add-ons > KOF Combos > aba **Dados da luta**, onde você também escolhe se é o jogador 1 ou 2.

**Quem é cada personagem:** o jogo identifica os personagens por códigos (KYO, IOR...). Dez foram conferidos no jogo (Shun'ei, Meitenkun, Benimaru, Heidern, Isla, Dolores, Terry, Leona, Ash e Mai). Os outros 29 do elenco base seguem a ordem dos times do jogo, que bate com o guia, mas ainda não foram conferidos: o menu mostra "ainda não conferido" e tem o botão **Está certo** e a lista **Quem é** para corrigir. Os personagens de DLC o overlay não sabe: na primeira vez, ele pede para você escolher quem é, e lembra.

O mod acha esses pontos sozinho ao abrir o jogo, pelo formato do código (testado na versão 2.52.0), então uma atualização que só mude as coisas de lugar não quebra a leitura. Se algum ponto não for achado, a leitura se desliga, o overlay volta a conferir só os comandos e o menu (aba Dados da luta) e o `ReShade.log` dizem qual faltou.

## Defesa, contra-ataque e punição

Com os dados da luta, quando um golpe do combo não acerta, a caixa diz se ele **foi defendido** (a guarda do adversário caiu) ou se **não encostou**. Quando o combo começa com **contra-ataque** ou **punição** (os mesmos avisos "COUNTER" e "PUNISH" do jogo), isso aparece embaixo do primeiro bloco e no resultado. Nos combos que começam com contra-ataque (como os "Counterhit" do guia), se o primeiro golpe não foi contra-ataque e o combo cai, a caixa avisa. Os cancelamentos que o jogo registra (**super cancel**, **advanced cancel** e **climax cancel**) aparecem embaixo do golpe que cancelou e no resultado.

**Botão de atalho do jogo** (uma tecla que faz C+D, por exemplo): ensine ao mod na aba Controle > Atalhos. Quando um golpe de dois botões nem é visto, a caixa lembra disso.

## Tempo dos links

Embaixo de cada bloco aparece quantos **quadros** (60 = 1 segundo) você levou do acerto do golpe anterior até apertar o botão deste. Sem os dados da luta, o tempo é contado a partir do botão anterior. O mod guarda os tempos das tentativas que saíram inteiras: o número fica **verde** quando está dentro dessa faixa e **dourado** quando está fora. Quando o combo cai, a caixa compara, por exemplo: "Desta vez: 15 quadros depois do acerto do golpe anterior. Quando saiu: 9 a 11 quadros." A aba Treino do menu lista os tempos de cada passo.

O KOF XV não publica a janela de cada link, então o mod não diz "cedo" ou "tarde": ele só compara com as suas próprias tentativas certas.

## Estatísticas e rotina de treino

O mod guarda no `kof-estatisticas.txt` (na pasta do jogo), para cada combo e cada opção de início: tentativas, acertos, em que passo mais cai, a faixa de tempo de cada passo nas vezes que saiu e um resumo dos últimos 60 dias. Os tempos voltam na sessão seguinte, então o verde/dourado embaixo dos blocos já começa com a sua referência. A aba **Treino** mostra os números do combo da tela, com o botão de zerar; na caixa, ao lado de "Completos", aparece o total de todas as sessões. Apagar o arquivo zera tudo.

**Rotina de treino:** favorite os combos com **Ctrl+F4** (ou na aba Combos) e ligue a rotina com **Ctrl+F5** (ou na aba Treino). O mod passa pelos favoritos do personagem um de cada vez e troca para o próximo depois de N acertos seguidos (5, por padrão; de 1 a 20). O cabeçalho da caixa mostra "Rotina 3/5".

## Modo memória

Para decorar o combo em vez de ficar lendo a tela. Ligue com **Shift+F5** ou no menu.
1. A caixa mostra o combo para você ler.
2. Quando você acerta o primeiro golpe, ela some.
3. Ela volta quando você termina, certo ou errado: mostra "✓ Combo concluído" ou, em vermelho, o golpe onde você parou.

No menu dá para escolher se ela some depois de 1, 2 ou 3 golpes. O modo memória precisa dos botões configurados (Shift+F9), porque é a marcação dos passos que sabe quando o combo começou e terminou.

## Atalhos

| Tecla | Faz |
|---|---|
| F5 | mostrar / esconder |
| Shift + F5 | modo memória |
| F6 / F7 | combo anterior / próximo (dentro da categoria) |
| Ctrl + F6 / Ctrl + F7 | categoria: Todos, Sem barra, ½ barra, 1 barra... |
| Shift + F6 / Shift + F7 | personagem anterior / próximo |
| F3 / Shift + F3 | opção de início (quando o combo tem) |
| F4 | mostrar / esconder "como executar", dica e notas |
| F8 | trocar de lado à mão (desliga o lado automático) |
| F9 | mostrar / esconder o histórico de comandos |
| Shift + F9 | configurar os botões (A, B, C, D) |
| Ctrl + F4 | favoritar / tirar dos favoritos o combo da tela |
| Ctrl + F5 | rotina de treino com os favoritos (liga / desliga) |
| Ctrl + F9 | gravar um combo (começa / cancela) |
| Home | menu do ReShade: na aba Add-ons ficam tamanho, posição, transparência e a lista de combos |

**Pelo controle:** segure o **Back** (Share/Select) e aperte: direcional para os lados = combo, para cima/baixo = barras, LB/RB = personagem, Y = como executar, X = modo memória, B = opção de início, A = mostrar/esconder a caixa, L3 = favoritar, R3 = rotina de treino. O jogo também recebe esses botões (o personagem pode andar ou golpear), e a marcação dos passos não conta enquanto o Back está seguro. O botão de segurar pode ser trocado na aba Controle do menu.

**Todos os atalhos podem ser trocados** em Home > Add-ons > KOF Combos > **Atalhos**: clique em Trocar e aperte a tecla nova (com Ctrl, Shift ou Alt, se quiser). O menu avisa se dois atalhos ficarem iguais, ou se um deles for a tecla do menu ou da captura de tela do ReShade, e tem um botão para voltar aos padrões. Os atalhos atuais também aparecem no rodapé da caixa (dá para esconder no menu). A caixa fica presa pelo canto de cima à esquerda e cresce para a direita e para baixo, então dá para deixá-la no lado esquerdo da tela. Para mudar a caixa de lugar, abra o menu do mod e arraste a caixa com o mouse.

**Menu do mod** (Home > Add-ons > KOF Combos), em abas: **Combos** (busca em todos os personagens, favoritos, opção de início, como executar), **Treino** (mostrar a caixa, marcação, modo memória, caixa compacta, histórico), **Controle** (botões), **Dados da luta**, **Meus combos** (editor), **Aparência** (tamanho, fundo, letra) e **Atalhos**.

**Letra:** o pacote traz a fonte Lato (licença livre OFL, em `OFL-Lato.txt`). Na primeira vez, o mod põe essa letra no campo Font do ReShade, se ele estiver vazio; ela aparece a partir da segunda vez que o jogo abre.

As escolhas ficam salvas no `ReShade.ini`, na seção `[KOF_COMBOS]`.

## Desligar para jogar online

- **Windows:** renomeie o `dxgi.dll` da pasta do jogo (por exemplo para `dxgi.dll.off`). Para voltar, tire o `.off`.
- **Linux:** além de renomear o `dxgi.dll`, apague as opções de inicialização da Steam.

## O que falta

- Testar os atalhos pelo controle (segurar o Back) com um controle de verdade.
- Conferir no jogo os 29 personagens do elenco base que ainda não foram conferidos e os nomes dos personagens de DLC (o menu Dados da luta tem "Está certo" e "Quem é").
- Corrigir no projeto [kof-xv-guia](https://github.com/GamosiDEV/kof-xv-guia) os combos com texto solto listados em [docs/guia-texto-solto.md](docs/guia-texto-solto.md).

## Desenvolvimento

- **Compilar:** [docs/compilar.md](docs/compilar.md) (Linux com clang-cl, ou Windows com o Visual Studio). A cada envio para a `main`, o GitHub compila o addon no Windows, roda os testes no Windows e no Linux e deixa o pacote em *Actions > Artifacts*; uma etiqueta `v...` publica a versão.
- **Código:** `src/` (o addon e as partes portáteis, com testes em `tests/`), `tools/` (editor HTML, importação e relatório do guia), `scripts/`, `combos/`.
- **Pesquisa no jogo:** [research/NOTAS.md](research/NOTAS.md) explica como o mod lê a luta (e o que foi conferido no jogo).
- **Notas de desenvolvimento:** [docs/desenvolvimento/MEMORIA.md](docs/desenvolvimento/MEMORIA.md), com o estado do projeto, as decisões e o histórico. O mod foi desenvolvido com a ajuda de um assistente de IA (Claude Code).
- **Problemas:** abra uma [issue](https://github.com/GamosiDEV/kofxv-combo-overlay-mod/issues) com o arquivo `ReShade.log` da pasta do jogo.

## Licença e créditos

- Código sob a [licença MIT](LICENSE); os arquivos de terceiros estão em [AVISOS.md](AVISOS.md).
- Combos do guia: projeto [kof-xv-guia](https://github.com/GamosiDEV/kof-xv-guia), que reúne dados da KOF15 @ Wiki e da Dream Cancel Wiki.
- Fonte [Lato](http://www.latofonts.com), de Łukasz Dziedzic, sob a SIL Open Font License ([assets/fontes/OFL-Lato.txt](assets/fontes/OFL-Lato.txt)).
- O [ReShade](https://reshade.me), de crosire, é baixado à parte no site oficial.
- The King of Fighters é marca da SNK. Este é um projeto de fã, sem ligação com a SNK.
