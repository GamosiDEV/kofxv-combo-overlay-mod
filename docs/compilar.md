# Compilar

O addon é uma DLL de Windows x64 no formato do Visual C++ (o que o ReShade espera). Dá para compilar do Linux ou do Windows.

## Linux (como está montado hoje)

Precisa de: `clang`, `lld`, `cmake`, `ninja`, `git` e o SDK do Windows baixado pelo [xwin](https://github.com/Jake-Shadle/xwin).

```bash
sudo apt install clang lld cmake ninja-build git
```

SDK do Windows e biblioteca do C++ da Microsoft (cerca de 600 MB; ao rodar, você aceita a licença da Microsoft):

```bash
xwin --accept-license --arch x86_64 --cache-dir ~/.cache/xwin splat --output ~/.local/share/xwin-sdk
```

Se o SDK estiver em outro lugar, passe `XWIN_DIR=/caminho` antes do build.

Cabeçalhos do ReShade (v6.8.0) e do Dear ImGui (1.92.5, a versão que esse ReShade usa):

```bash
scripts/fetch_deps.sh
```

Compilar, rodar os testes e juntar os arquivos em `dist/`:

```bash
scripts/build.sh
```

O script roda os testes do leitor de notação no Linux (com AddressSanitizer) e depois compila `kof_combos.addon64` com clang-cl.

Para montar o pacote de uma versão (`dist/KOF-Combos-vX.Y.Z.zip`, com o guia de instalação), rode depois `scripts/package.sh`. A versão vem do `project(... VERSION ...)` do `CMakeLists.txt`, que também vai para dentro da DLL.

## Compilação automática no GitHub (o jeito mais simples)

O arquivo `.github/workflows/compilar.yml` faz o GitHub compilar o addon sozinho numa máquina Windows (Visual Studio), rodar os testes (no Windows e no Linux) e montar o pacote igual ao da versão publicada.

- **A cada envio para a `main`:** abra o repositório no GitHub > aba **Actions** > clique na execução mais recente de **Compilar** (com o ✓ verde) > lá embaixo, em **Artifacts**, baixe o `KOF-Combos-vX.Y.Z`. Precisa estar logado no GitHub. O pacote fica disponível por 30 dias.
- **Para publicar uma versão:** envie uma etiqueta começando com `v` (por exemplo `git tag v0.4.0 && git push origin v0.4.0`). A execução publica a versão em **Releases** com o zip. Etiqueta com `-` no nome (`v0.4.0-teste`) vira pré-lançamento. Se existir `docs/notas/<etiqueta>.md`, ele vira o texto da versão; senão o GitHub gera um resumo dos commits.
- Também dá para rodar à mão: aba **Actions** > **Compilar** > **Run workflow**.

## Windows (Visual Studio)

Com o Visual Studio 2022 (com "Desenvolvimento para desktop com C++") e o Git instalados, rode `scripts/fetch_deps.sh` pelo Git Bash e depois:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

A DLL sai em `build\Release\kof_combos.addon64`.

## Atualizar os combos do guia (kof-guia.txt)

O `combos/kof-guia.txt` é gerado a partir do `index.html` do [kof-xv-guia](https://github.com/GamosiDEV/kof-xv-guia). O script abre o guia num Chromium e roda as funções do próprio guia (`collectCombos`, `pt`...). Assim, os inícios resolvidos, as traduções e os dados saem iguais aos do guia.

```bash
git clone https://github.com/GamosiDEV/kof-xv-guia.git ../kof-xv-guia
npm install --no-save playwright-core
npx playwright-core install chromium
node tools/importar-guia.mjs ../kof-xv-guia/index.html
```

Variáveis opcionais: `PLAYWRIGHT_CORE` (pasta do pacote) e `CHROME` (executável do Chromium). Depois, `scripts/build.sh` roda os testes. Um deles abre o arquivo gerado e confere que não há linha com problema.

## Atualizar o ReShade

O addon só funciona com a versão do ImGui que o ReShade usa (o cabeçalho `reshade_overlay.hpp` confere isso na compilação). Para trocar de versão, mude `RESHADE_TAG` e `IMGUI_COMMIT` em `scripts/fetch_deps.sh`. O commit do ImGui é o do submódulo `deps/imgui` na tag do ReShade:

```bash
git ls-remote https://github.com/crosire/reshade.git refs/tags/vX.Y.Z
# depois, no clone dessa tag: git ls-tree HEAD deps/imgui
```

## Estrutura

| Arquivo | O que faz |
|---|---|
| `src/notation.*` | quebra a notação em setas, botões e conectores (portátil) |
| `src/combofile.*` | lê o `kof-combos.txt` (portátil; aceita UTF-8 e o "ANSI" do Bloco de Notas) |
| `src/addon.cpp` | addon do ReShade: desenho, atalhos e a aba de ajustes |
| `tests/test_main.cpp` | testes do leitor e da gravação do arquivo (C++) |
| `tests/notation_cases.tsv` | casos de notação usados pelos testes do C++ e do JavaScript, para o jogo e o editor desenharem igual |
| `tools/editor-de-combos.html` | editor fora do jogo; o leitor dele (`<script id="kofc-core">`) é um port de `notation.cpp` e `combofile.cpp` |
| `tests/editor_test.mjs` | testes do leitor do editor HTML (`node tests/editor_test.mjs`) |
| `src/inputs.*`, `src/tracker.*` | histórico de comandos, mapeamento de botões e marcação dos passos |
| `src/library.*` | junta seus combos e os do guia, categorias de barras e "como executar" |
| `tools/importar-guia.mjs` | gera `combos/kof-guia.txt` a partir do kof-xv-guia |
| `combos/kof-combos.txt` | arquivo de exemplo, embutido na DLL e criado na primeira vez que o addon roda |
