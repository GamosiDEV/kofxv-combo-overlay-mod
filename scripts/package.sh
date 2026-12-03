#!/usr/bin/env bash
# Monta o pacote da versão (dist/KOF-Combos-vX.Y.Z.zip) a partir do que o build.sh deixou em dist/.
# O ReShade não vai junto: o guia manda baixar no site oficial.
# O kof-combos.txt também não: o addon cria sozinho, e assim uma atualização não apaga os combos de ninguém.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
VERSION="$(grep -m1 -oE 'project\(kof_combos VERSION [0-9.]+' CMakeLists.txt | awk '{print $3}')"
NAME="KOF-Combos-v$VERSION"
for f in dist/kof_combos.addon64 dist/kof-guia.txt dist/editor-de-combos.html dist/Lato-Medium.ttf dist/OFL-Lato.txt; do
	[[ -f "$f" ]] || { echo "Falta $f: rode scripts/build.sh antes." >&2; exit 1; }
done

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/$NAME/Arquivos do mod" "$STAGE/$NAME/Editor de combos"
cp dist/kof_combos.addon64 dist/kof-guia.txt dist/Lato-Medium.ttf dist/OFL-Lato.txt "$STAGE/$NAME/Arquivos do mod/"
cp dist/editor-de-combos.html "$STAGE/$NAME/Editor de combos/"
cp docs/como-instalar.html "$STAGE/$NAME/COMO INSTALAR.html"
cat LICENSE <(printf '\n---\n\n') AVISOS.md | sed 's/$/\r/' > "$STAGE/$NAME/LICENÇA.txt"
# LEIA-ME com quebras de linha do Windows, para abrir certo no Bloco de Notas antigo
sed 's/$/\r/' docs/LEIA-ME.txt > "$STAGE/$NAME/LEIA-ME.txt"

rm -f "dist/$NAME.zip"
(cd "$STAGE" && zip -qr -X "$ROOT/dist/$NAME.zip" "$NAME")
echo "Pacote: dist/$NAME.zip"
unzip -l "dist/$NAME.zip"
