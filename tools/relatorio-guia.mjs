// Lista os combos do guia (combos/kof-guia.txt) com "texto solto": partes da notação que o leitor não
// reconhece como golpe, conector ou rótulo, e que aparecem na caixa só como texto. Serve para decidir o
// que corrigir no projeto kof-xv-guia. Rodar: node tools/relatorio-guia.mjs > docs/guia-texto-solto.md
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const html = readFileSync(join(root, 'tools/editor-de-combos.html'), 'utf8');
const core = html.match(/<script id="kofc-core">([\s\S]*?)<\/script>/)[1];
const sandbox = { TextEncoder, module: { exports: null } };
vm.runInNewContext(core, sandbox);
const K = sandbox.module.exports;

const file = K.parse(readFileSync(join(root, 'combos/kof-guia.txt'), 'utf8'));
const found = [];
const words = new Map();
for (const ch of file.characters) {
	for (const co of ch.combos) {
		// Todas as opções de início (cada uma vira uma notação)
		const variants = [[]];
		for (const v of co.variations || []) {
			const n = Math.max(1, v.options.length);
			const next = [];
			for (const sel of variants) for (let i = 0; i < n; i++) next.push([...sel, i]);
			variants.splice(0, variants.length, ...next.slice(0, 16));
		}
		const loose = new Set();
		for (const sel of variants) {
			const notation = co.variations && co.variations.length ? K.resolveNotation(co, sel) : co.notation;
			for (const t of K.tokenize(notation)) if (t.kind === 'Text') loose.add(t.text);
		}
		if (loose.size) {
			found.push({ character: ch.name, name: co.name, notation: co.notation, line: co.line, loose: [...loose] });
			for (const w of loose) words.set(w, (words.get(w) || 0) + 1);
		}
	}
}

const out = [];
out.push('# Combos do guia com texto solto');
out.push('');
out.push(`Gerado por \`tools/relatorio-guia.mjs\` a partir de \`combos/kof-guia.txt\`. São **${found.length} combos** em que parte da notação não é reconhecida como golpe, conector ou rótulo: na caixa, essa parte aparece só como texto, e a marcação dos passos não a confere.`);
out.push('');
out.push('A correção é no projeto **kof-xv-guia** (de onde vem o kof-guia.txt). Depois, basta gerar o kof-guia.txt de novo (veja `docs/compilar.md`).');
out.push('');
out.push('## Os textos que mais aparecem');
out.push('');
out.push('| Texto solto | Combos |');
out.push('|---|---|');
for (const [w, n] of [...words].sort((a, b) => b[1] - a[1]).slice(0, 25)) out.push(`| \`${w.replace(/\|/g, '\\|')}\` | ${n} |`);
out.push('');
out.push('## Por personagem');
let current = '';
for (const f of found) {
	if (f.character !== current) {
		current = f.character;
		out.push('');
		out.push(`### ${current}`);
		out.push('');
	}
	out.push(`- **${f.name}** (linha ${f.line}): \`${f.notation}\``);
	out.push(`  - texto solto: ${f.loose.map(w => '`' + w + '`').join(', ')}`);
}
console.log(out.join('\n'));
