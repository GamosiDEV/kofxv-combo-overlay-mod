// Gera combos/kof-guia.txt a partir do guia GamosiDEV/kof-xv-guia (index.html).
//
// Roda a própria lógica do guia num navegador (Playwright + Chromium), então os combos saem iguais aos
// que o guia mostra: inícios resolvidos, notas traduzidas, custo, posição, passos e dicas.
//
// Uso:
//   node tools/importar-guia.mjs caminho/do/kof-xv-guia/index.html [saída]
// Precisa do pacote "playwright-core" (ou "playwright") e de um Chromium. Variáveis opcionais:
//   PLAYWRIGHT_CORE = pasta do pacote playwright-core; CHROME = caminho do executável do Chromium.
import { createRequire } from 'node:module';
import { writeFileSync, existsSync } from 'node:fs';
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const guidePath = process.argv[2] && resolve(process.argv[2]);
const outPath = resolve(process.argv[3] || join(root, 'combos/kof-guia.txt'));
if (!guidePath || !existsSync(guidePath)) {
	console.error('Uso: node tools/importar-guia.mjs caminho/do/index.html [saída]');
	process.exit(1);
}

const require = createRequire(import.meta.url);
function loadPlaywright() {
	const candidates = [process.env.PLAYWRIGHT_CORE, 'playwright-core', 'playwright'].filter(Boolean);
	for (const name of candidates) {
		try { return require(name); } catch { /* tenta o próximo */ }
	}
	console.error('Não achei o Playwright. Instale com "npm install playwright-core" ou defina PLAYWRIGHT_CORE.');
	process.exit(1);
}
const { chromium } = loadPlaywright();

const browser = await chromium.launch(process.env.CHROME ? { executablePath: process.env.CHROME } : {});
const page = await browser.newPage();
const errors = [];
page.on('pageerror', e => errors.push(e.message));
await page.goto('file://' + guidePath);

// Tudo abaixo roda dentro da página do guia, com as funções dela (collectCombos, pt, positions...).
const fighters = await page.evaluate(() => data.fighters.map(fighter => {
	const { entries } = collectCombos(fighter);
	const maxToBC = text => text.replace(/\bMAX\b(?=\s*(?:[>,~]|$))/g, 'B+C'); // o guia faz o mesmo ao montar o comando
	return {
		name: fighter.name,
		combos: entries.map(entry => {
			const records = entry.records;
			const first = records[0];
			const firstWith = key => records.find(r => r[key] !== undefined && r[key] !== null && r[key] !== '');
			const costRecord = records.find(r => Number.isFinite(r.cost));
			const type = (records.find(r => r.type === 'starter' || r.type === 'ender') || {}).type || '';
			const position = firstWith('position');
			const location = firstWith('location');
			const notes = [];
			for (const r of records) {
				if (r.notes) notes.push(pt(r.notes));
				for (const flag of r.flags || []) notes.push(pt(flag));
				if (r.meter && !costRecord) notes.push('Custo: ' + pt(r.meter));
			}
			return {
				name: first.name || '',
				label: first.label || '',
				groups: [...new Set(records.map(r => r.label).filter(Boolean))],
				template: entry.resolved.chunks.map((text, i) => maxToBC(text) + (i < entry.resolved.slots.length ? '$' + (i + 1) : '')).join(''),
				variations: entry.resolved.slots.map(slot => ({
					label: slot.label,
					options: slot.choices.map(choice => ({
						notation: maxToBC(choice.input),
						note: [choice.notes && pt(choice.notes), choice.check && 'A wiki não confirma esta variação para esta rota.'].filter(Boolean).join(' '),
					})),
				})),
				cost: costRecord ? costRecord.cost : null,
				type,
				position: position ? (positions[position.position] || position.position) : (location ? pt(location.location) : ''),
				damage: (firstWith('damage') || {}).damage ?? '',
				steps: !entry.resolved.slots.length && first.steps ? first.steps : [],
				tip: first.tip || '',
				notes: [...new Set(notes.filter(Boolean))],
			};
		}),
	};
}));
await browser.close();
if (errors.length) {
	console.error('Erros na página do guia:\n' + errors.join('\n'));
	process.exit(1);
}

// ---- Gravação no formato do overlay (o mesmo do kof-combos.txt, com linhas "@")

const oneLine = text => String(text ?? '').replace(/[\r\n]+/g, ' ').replace(/\s+/g, ' ').trim();
const notationText = text => oneLine(text).replace(/\|/g, '/'); // "|" separa a observação no formato
const nameText = text => oneLine(text).replace(/[:|]/g, ' -').replace(/^[#[@=/]+/, '').trim();
const costText = cost => String(cost).replace('.', ',');

const today = new Date().toISOString().slice(0, 10);
const lines = [
	'# Combos do KOF XV vindos do guia GamosiDEV/kof-xv-guia (gerado em ' + today + ').',
	'# Fontes do guia: KOF15 @ Wiki (combos para começar) e Dream Cancel Wiki (demais combos).',
	'# Gerado por tools/importar-guia.mjs: para atualizar, rode o script de novo em vez de editar à mão.',
	'# Seus combos ficam no kof-combos.txt; o overlay mostra os dois juntos.',
	'',
];
let total = 0;
for (const fighter of fighters) {
	if (!fighter.combos.length) continue;
	lines.push('[' + nameText(fighter.name) + ']');
	const counters = new Map();
	for (const combo of fighter.combos) {
		if (!notationText(combo.template)) continue;
		let name = nameText(combo.name);
		if (!name) {
			const label = nameText(combo.label) || 'Combo';
			const n = (counters.get(label) || 0) + 1;
			counters.set(label, n);
			name = label + ' ' + n;
		}
		lines.push(name + ': ' + notationText(combo.template));
		if (combo.groups.length) lines.push('@grupo: ' + oneLine(combo.groups.join(' · ')));
		if (combo.cost !== null && combo.cost !== undefined) lines.push('@barras: ' + costText(combo.cost));
		if (combo.type === 'starter') lines.push('@tipo: início');
		if (combo.type === 'ender') lines.push('@tipo: final');
		if (combo.position) lines.push('@posição: ' + oneLine(combo.position));
		if (combo.damage !== '') lines.push('@dano: ' + oneLine(combo.damage));
		for (const variation of combo.variations) {
			lines.push('@variação: ' + oneLine(variation.label));
			for (const option of variation.options)
				lines.push('@opção: ' + notationText(option.notation) + (option.note ? ' | ' + oneLine(option.note) : ''));
		}
		for (const [notation, text] of combo.steps) lines.push('@passo: ' + notationText(notation) + (text ? ' | ' + oneLine(text) : ''));
		if (combo.tip) lines.push('@dica: ' + oneLine(combo.tip));
		for (const note of combo.notes) lines.push('@nota: ' + oneLine(note));
		total++;
	}
	lines.push('');
}
writeFileSync(outPath, lines.join('\n'), 'utf8');
console.log(`${fighters.length} lutadores, ${total} combos em ${outPath}`);
