#!/usr/bin/env bash
# Compila e testa tudo a partir do Linux:
#   1. testes do leitor de notação (nativos, com verificação de memória)
#   2. addon para Windows (clang-cl + SDK do xwin)
#   3. junta o que vai para o jogo em dist/
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if [[ ! -f third_party/reshade/include/reshade.hpp || ! -f third_party/imgui/imgui.h ]]; then
	echo "Faltam os cabeçalhos do ReShade/ImGui. Rode: scripts/fetch_deps.sh" >&2
	exit 1
fi

echo "== Testes (Linux) =="
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Debug \
	-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" >/dev/null
cmake --build build/linux
./build/linux/kofc_tests

if command -v node >/dev/null; then
	echo "== Testes do editor HTML (Node) =="
	node tests/editor_test.mjs
else
	echo "(Node não encontrado: pulei os testes do editor HTML)"
fi

echo "== Addon (Windows x64) =="
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/clang-cl-xwin.cmake" >/dev/null
cmake --build build/windows

mkdir -p dist
cp build/windows/kof_combos.addon64 dist/
cp combos/kof-combos.txt dist/
cp tools/editor-de-combos.html dist/
[[ -f combos/kof-guia.txt ]] && cp combos/kof-guia.txt dist/
cp assets/fontes/Lato-Medium.ttf assets/fontes/OFL-Lato.txt dist/
echo "Pronto: dist/kof_combos.addon64, kof-combos.txt, kof-guia.txt, editor-de-combos.html e a fonte Lato"
