// Testes do leitor do editor HTML (tools/editor-de-combos.html). Rodar: node tests/editor_test.mjs
// Usa os mesmos casos do addon (tests/notation_cases.tsv), para o editor e o jogo desenharem igual.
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

let total = 0, failed = 0;
function eq(got, want, what) {
	total++;
	if (got !== want) {
		failed++;
		console.log(`FALHOU ${what}\n  esperado: ${JSON.stringify(want)}\n  obtido:   ${JSON.stringify(got)}`);
	}
}
const tok = s => K.describe(K.tokenize(s));

// Casos compartilhados com o C++
readFileSync(join(root, 'tests/notation_cases.tsv'), 'utf8').split('\n').forEach((line, i) => {
	line = line.replace(/\r$/, '');
	if (!line || line.startsWith('#') || !line.includes('\t')) return;
	const [input, want] = line.split('\t');
	eq(tok(input), want, `notation_cases.tsv:${i + 1} ${input}`);
});

// Espelho
eq(K.mirrorDigits('41236'), '63214', 'espelho');

// Teclado (mesmos casos do C++)
let s = '';
for (const [p, k] of [['2', 'Direction'], ['B', 'Button'], [',', 'Connector'], ['2', 'Direction'], ['A', 'Button'], ['>', 'Connector'], ['236', 'Direction'], ['A', 'Button'], ['C', 'Button']])
	s = K.appendPiece(s, p, k);
eq(s, '2B, 2A > 236AC', 'teclado: sequência');
eq(K.appendPiece('[4]', '6', 'Direction'), '[4]6', 'teclado: carga');
eq(K.appendPiece('cl.C', '6', 'Direction'), 'cl.C 6', 'teclado: espaço');
eq(K.removeLastPiece('2B, 2A >> '), '2B, 2A', 'apagar >>');
eq(K.removeLastPiece('2B j.'), '2B', 'apagar prefixo');
eq(K.removeLastPiece('açã'), 'aç', 'apagar acento');

// Arquivo: mesmas regras do C++ (comentários e \r\n mantidos)
const base = '# meus combos\r\n[Kyo]\r\nUm: 2B 2A\r\n# comentário do Kyo\r\n\r\n[Iori]\r\nDois: 5C\r\n';
let r = K.addCombo(base, 'Kyo', K.formatComboLine('Novo', '236A', 'no canto'));
eq(r.text, '# meus combos\r\n[Kyo]\r\nUm: 2B 2A\r\nNovo: 236A | no canto\r\n# comentário do Kyo\r\n\r\n[Iori]\r\nDois: 5C\r\n', 'adicionar');
eq(r.line, 4, 'adicionar: linha');
eq(K.addCombo('[Kyo]\nUm: 2B\n', 'Terry', 'Três: 236C').text, '[Kyo]\nUm: 2B\n\n[Terry]\nTrês: 236C\n', 'personagem novo');
eq(K.addCombo('', 'Terry', 'Três: 236C').text, '[Terry]\nTrês: 236C\n', 'arquivo vazio');
eq(K.replaceCombo(base, 3, 'Um: 2B 2A', 'Um: 2B').text, '# meus combos\r\n[Kyo]\r\nUm: 2B\r\n# comentário do Kyo\r\n\r\n[Iori]\r\nDois: 5C\r\n', 'trocar');
eq(K.removeCombo(base, 7, 'Dois: 5C').text, '# meus combos\r\n[Kyo]\r\nUm: 2B 2A\r\n# comentário do Kyo\r\n\r\n[Iori]\r\n', 'apagar');
eq(K.replaceCombo(base, 3, 'outra coisa', 'X: 1').ok, false, 'trocar: linha mudou');
eq(K.validateCombo('Kyo', 'a:b', '2B', ''), 'O nome do combo não pode ter ":" nem "|".', 'validar');
eq(K.validateCombo('Kyo', '@x', '2B', ''), 'O nome do combo não pode começar com #, [, @, == ou //.', 'validar @');

const parsed = K.parse(base);
eq(parsed.characters[0].combos[0].raw, 'Um: 2B 2A', 'parse: raw');
eq(parsed.characters[1].combos[0].line, 7, 'parse: linha');

// Colar vários
const bulk = K.parseBulk('- 2B 2A\n• Canto: cl.C > 236A | no canto\n1. 2B 2A\n\n[Iori]\n3) 5C\nRuim: \n', 'Kyo', parsed);
eq(bulk.map(i => i.status).join(','), 'dup,ok,dup,dup,err', 'lote: situação');
eq(bulk[1].name, 'Canto', 'lote: nome');
eq(bulk[1].note, 'no canto', 'lote: observação');
eq(bulk[3].character, 'Iori', 'lote: cabeçalho troca personagem');
const bulk2 = K.parseBulk('236A\n214B\n[Terry]\n2B', 'Kyo', parsed);
eq(bulk2.map(i => `${i.character}/${i.name}/${i.status}`).join(','), 'Kyo/Combo 2/ok,Kyo/Combo 3/ok,Terry/Combo 1/ok', 'lote: nomes automáticos');
eq(K.parseBulk('2B', '', parsed)[0].status, 'err', 'lote: sem personagem');

// Linhas "@" (mesmo caso do teste em C++)
{
	const f = K.parse('[Kyo Kusanagi]\nCanto: $1 > 236D ~ D, 236C\n@barras: 0,5\n@Posição: No canto\n@variação: Início do combo\n@opção: 2B > 2A > 3D (1) | Início com golpes fracos.\n@opção: cl.C > 3D (1)\n@passo: 236D | 75 Shiki Kai forte\n@dica: Cancele no primeiro impacto.\nOutro: 2B\n@barras: ½\n');
	const c = f.characters[0].combos[0];
	eq(f.problems.length, 0, '@: sem problemas');
	eq(c.cost, 0.5, '@: barras');
	eq(c.position, 'No canto', '@: posição');
	eq(c.variations[0].options.length, 2, '@: opções');
	eq(K.resolveNotation(c, [1]), 'cl.C > 3D (1) > 236D ~ D, 236C', '@: variação');
	eq(K.describe(c.tokens), 'M:2 B:B > M:2 B:A > M:3 B:D hit:1 > M:236 B:D ~ B:D , M:236 B:C', '@: desenho');
	eq(f.characters[0].combos[1].cost, 0.5, '@: ½');
	eq(f.characters[0].combos.length, 2, '@: linhas @ não viram combos');
	eq(K.removeCombo('[K]\nUm: 2B\n@barras: 0\n@dica: x\nDois: 5C\n', 2, 'Um: 2B').text, '[K]\nDois: 5C\n', '@: apagar leva junto');
	eq(K.addCombo('[K]\nUm: 2B\n@barras: 0\n', 'K', 'Dois: 5C').text, '[K]\nUm: 2B\n@barras: 0\nDois: 5C\n', '@: novo depois das linhas @');
	eq(K.parseBulk('[K]\n2B\n@barras: 1\n', '', null).length, 1, '@: colar ignora linhas @');
}

console.log(`${total - failed} de ${total} verificações passaram (editor)`);
process.exit(failed ? 1 : 0);
