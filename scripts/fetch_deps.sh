#!/usr/bin/env bash
# Baixa os cabeçalhos de addon do ReShade e o Dear ImGui na versão exata que esse ReShade usa.
set -euo pipefail
# No Git Bash do Windows, "/include/" viraria um caminho do Windows (C:/Program Files/Git/include/)
export MSYS_NO_PATHCONV=1
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RESHADE_TAG="v6.8.0"
IMGUI_COMMIT="3912b3d9a9c1b3f17431aebafd86d2f40ee6e59c" # submódulo deps/imgui do ReShade v6.8.0 (ImGui 1.92.5)

mkdir -p "$ROOT/third_party"
cd "$ROOT/third_party"

if [[ ! -d reshade ]]; then
	git clone --depth 1 --branch "$RESHADE_TAG" --filter=blob:none --sparse https://github.com/crosire/reshade.git reshade
	git -C reshade sparse-checkout set --no-cone /include/ /LICENSE.md /.gitmodules
fi

if [[ ! -d imgui ]]; then
	git init -q imgui
	git -C imgui remote add origin https://github.com/ocornut/imgui.git
	git -C imgui fetch -q --depth 1 origin "$IMGUI_COMMIT"
	git -C imgui checkout -q FETCH_HEAD
fi

[[ -f reshade/include/reshade.hpp && -f imgui/imgui.h ]] || { echo "Falhou: faltam reshade/include/reshade.hpp ou imgui/imgui.h em third_party/" >&2; exit 1; }
echo "ReShade $RESHADE_TAG e ImGui $(grep -m1 'define IMGUI_VERSION ' imgui/imgui.h | cut -d'"' -f2) prontos em third_party/"
