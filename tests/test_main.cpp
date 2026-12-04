// Testes do leitor de notação e do arquivo de combos. Rodam no Linux e no Windows, sem o jogo.
#include "combofile.hpp"
#include "inputs.hpp"
#include "tracker.hpp"
#include "library.hpp"
#include "hotkeys.hpp"
#include "characters.hpp"
#include "inifile.hpp"
#include "padshortcuts.hpp"
#include "stats.hpp"
#include "gamescan.hpp"
#include "recorder.hpp"
#include <chrono>
#include <cstdlib>
#include "notation.hpp"

#include <cstdio>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>

static int g_failed = 0;
static int g_total = 0;

static void expect_eq(const std::string &got, const std::string &want, const char *what, int line)
{
	++g_total;
	if (got != want) {
		++g_failed;
		std::printf("FALHOU (linha %d) %s\n  esperado: %s\n  obtido:   %s\n", line, what, want.c_str(), got.c_str());
	}
}
#define EXPECT_EQ(got, want) expect_eq((got), (want), #got, __LINE__)
#define TOK(s) kofc::describe(kofc::tokenize(s))

// Casos compartilhados com o editor HTML (tests/notation_cases.tsv): os dois leitores precisam concordar.
static void test_shared_cases()
{
	std::ifstream in(KOFC_CASES_FILE);
	if (!in) {
		++g_total;
		++g_failed;
		std::printf("FALHOU: não abri %s\n", KOFC_CASES_FILE);
		return;
	}
	std::string line;
	int line_no = 0;
	while (std::getline(in, line)) {
		++line_no;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;
		const size_t tab = line.find('\t');
		if (tab == std::string::npos) continue;
		const std::string input = line.substr(0, tab), want = line.substr(tab + 1);
		expect_eq(TOK(input), want, ("notation_cases.tsv: " + input).c_str(), line_no);
	}
}

static void test_mirror()
{
	EXPECT_EQ(kofc::mirror_digits("236"), "214");
	EXPECT_EQ(kofc::mirror_digits("41236"), "63214");
	EXPECT_EQ(kofc::mirror_digits("623"), "421");
	EXPECT_EQ(kofc::mirror_digits("5"), "5");
	EXPECT_EQ(kofc::mirror_digits("789"), "987");
}

static void test_file()
{
	const std::string text =
		"\xEF\xBB\xBF# comentário\r\n"
		"[Kyo]\r\n"
		"Básico: 2B 2A > 236A | precisa de timing\r\n"
		"cl.C > 6B\r\n"
		"\r\n"
		"== Iori ==\r\n"
		"Canto: 2B > 214A\r\n"
		"Vazio:\r\n"
		"[Kyo]\r\n"
		"Outro: 5C";
	const kofc::ComboFile f = kofc::parse_combo_file(text);
	EXPECT_EQ(std::to_string(f.characters.size()), "2");
	EXPECT_EQ(f.characters[0].name, "Kyo");
	EXPECT_EQ(std::to_string(f.characters[0].combos.size()), "3");
	EXPECT_EQ(f.characters[0].combos[0].name, "Básico");
	EXPECT_EQ(f.characters[0].combos[0].note, "precisa de timing");
	EXPECT_EQ(kofc::describe(f.characters[0].combos[0].tokens), "M:2 B:B M:2 B:A > M:236 B:A");
	EXPECT_EQ(f.characters[0].combos[1].name, "Combo 2");
	EXPECT_EQ(f.characters[0].combos[2].name, "Outro");
	EXPECT_EQ(std::to_string(f.characters[0].combos[2].line), "10");
	EXPECT_EQ(f.characters[1].name, "Iori");
	EXPECT_EQ(std::to_string(f.problems.size()), "1");
	EXPECT_EQ(std::to_string(f.problems[0].line), "8");

	// Combo antes de qualquer personagem vai para "Geral".
	const kofc::ComboFile g = kofc::parse_combo_file("2B 2A\n");
	EXPECT_EQ(g.characters.at(0).name, "Geral");

	// Arquivo salvo como "ANSI" (Windows-1252) no Bloco de Notas: "Básico" com á = 0xE1.
	EXPECT_EQ(kofc::to_utf8("B\xE1sico"), "Básico");
	EXPECT_EQ(kofc::to_utf8("Básico"), "Básico");
}

// Teclado clicável: a sequência de cliques vira a notação que uma pessoa escreveria.
static void test_keypad()
{
	using kofc::PieceKind;
	auto add = [](std::string s, const char *p, PieceKind k) { return kofc::append_piece(s, p, k); };
	std::string s;
	s = add(s, "2", PieceKind::Direction);
	s = add(s, "B", PieceKind::Button);
	s = add(s, ",", PieceKind::Connector);
	s = add(s, "2", PieceKind::Direction);
	s = add(s, "A", PieceKind::Button);
	s = add(s, ">", PieceKind::Connector);
	s = add(s, "236", PieceKind::Direction);
	s = add(s, "A", PieceKind::Button);
	s = add(s, "C", PieceKind::Button);
	EXPECT_EQ(s, "2B, 2A > 236AC");
	s = add(s, ">>", PieceKind::Connector);
	s = add(s, "j.", PieceKind::Prefix);
	s = add(s, "236", PieceKind::Direction);
	s = add(s, "D", PieceKind::Button);
	EXPECT_EQ(s, "2B, 2A > 236AC >> j.236D");
	EXPECT_EQ(TOK(s), "M:2 B:B , M:2 B:A > M:236 B:AC >> pre:no ar M:236 B:D");
	EXPECT_EQ(add("cl.C", "6", PieceKind::Direction), "cl.C 6");
	EXPECT_EQ(add("", "[4]", PieceKind::Direction), "[4]");
	EXPECT_EQ(add("[4]", "6", PieceKind::Direction), "[4]6");
	EXPECT_EQ(add("2B", "(1)", PieceKind::Other), "2B (1)");

	EXPECT_EQ(kofc::remove_last_piece("2B, 2A > 236AC"), "2B, 2A > 236A");
	EXPECT_EQ(kofc::remove_last_piece("2B, 2A > "), "2B, 2A");
	EXPECT_EQ(kofc::remove_last_piece("2B, 2A >> "), "2B, 2A");
	EXPECT_EQ(kofc::remove_last_piece("2B, "), "2B");
	EXPECT_EQ(kofc::remove_last_piece("2B j."), "2B");
	EXPECT_EQ(kofc::remove_last_piece("2B [4]"), "2B");
	EXPECT_EQ(kofc::remove_last_piece("2B (no canto)"), "2B");
	EXPECT_EQ(kofc::remove_last_piece("ação"), "açã");
	EXPECT_EQ(kofc::remove_last_piece("açã"), "aç");
	EXPECT_EQ(kofc::remove_last_piece("é"), "");
	EXPECT_EQ(kofc::remove_last_piece(""), "");
}

// Gravar pelo editor: comentários, BOM e \r\n continuam iguais; só a linha certa muda.
static void test_edit()
{
	const std::string base =
		"\xEF\xBB\xBF# meus combos\r\n"
		"[Kyo]\r\n"
		"Um: 2B 2A\r\n"
		"# comentário do Kyo\r\n"
		"\r\n"
		"[Iori]\r\n"
		"Dois: 5C\r\n";

	kofc::EditResult r = kofc::add_combo(base, "Kyo", kofc::format_combo_line("Novo", "236A", "no canto"));
	EXPECT_EQ(std::to_string(r.ok), "1");
	EXPECT_EQ(r.bytes,
		"\xEF\xBB\xBF# meus combos\r\n[Kyo]\r\nUm: 2B 2A\r\nNovo: 236A | no canto\r\n# comentário do Kyo\r\n\r\n[Iori]\r\nDois: 5C\r\n");
	EXPECT_EQ(std::to_string(r.line), "4");
	const kofc::ComboFile f = kofc::parse_combo_file(r.bytes);
	EXPECT_EQ(f.characters[0].combos[1].name, "Novo");
	EXPECT_EQ(std::to_string(f.characters[0].combos[1].line), "4");
	EXPECT_EQ(f.characters[0].combos[1].raw, "Novo: 236A | no canto");

	// Personagem novo vai para o fim, separado por uma linha em branco.
	r = kofc::add_combo("[Kyo]\nUm: 2B\n", "Terry", "Três: 236C");
	EXPECT_EQ(r.bytes, "[Kyo]\nUm: 2B\n\n[Terry]\nTrês: 236C\n");
	EXPECT_EQ(std::to_string(r.line), "5");
	r = kofc::add_combo("", "Terry", "Três: 236C");
	EXPECT_EQ(r.bytes, "[Terry]\nTrês: 236C\n");
	// Seção vazia: o combo entra logo depois do cabeçalho.
	r = kofc::add_combo("[Kyo]\n\n[Iori]\nX: 5C\n", "Kyo", "Um: 2B");
	EXPECT_EQ(r.bytes, "[Kyo]\nUm: 2B\n\n[Iori]\nX: 5C\n");

	r = kofc::replace_combo(base, 3, "Um: 2B 2A", "Um: 2B 2A > 236A");
	EXPECT_EQ(r.bytes, "\xEF\xBB\xBF# meus combos\r\n[Kyo]\r\nUm: 2B 2A > 236A\r\n# comentário do Kyo\r\n\r\n[Iori]\r\nDois: 5C\r\n");
	r = kofc::remove_combo(base, 7, "Dois: 5C");
	EXPECT_EQ(r.bytes, "\xEF\xBB\xBF# meus combos\r\n[Kyo]\r\nUm: 2B 2A\r\n# comentário do Kyo\r\n\r\n[Iori]\r\n");
	// Se a linha mudou por fora, não mexe em nada.
	r = kofc::replace_combo(base, 3, "Um: outra coisa", "X: 1A");
	EXPECT_EQ(std::to_string(r.ok), "0");
	r = kofc::remove_combo(base, 99, "Dois: 5C");
	EXPECT_EQ(std::to_string(r.ok), "0");

	EXPECT_EQ(kofc::validate_combo("Kyo", "Um", "2B", ""), "");
	EXPECT_EQ(kofc::validate_combo("", "Um", "2B", ""), "Escreva o nome do personagem.");
	EXPECT_EQ(kofc::validate_combo("Kyo", "a:b", "2B", ""), "O nome do combo não pode ter \":\" nem \"|\".");
	EXPECT_EQ(kofc::validate_combo("Kyo", "# x", "2B", ""), "O nome do combo não pode começar com #, [, @, == ou //.");
	EXPECT_EQ(kofc::validate_combo("Kyo", "Um", "  ", ""), "Escreva a notação do combo.");
	EXPECT_EQ(kofc::validate_combo("Kyo", "Um", "2B | x", ""), "A notação não pode ter \"|\" (ele separa a observação).");
}


// Histórico de comandos e mapeamento de botões
static void test_inputs()
{
	using namespace kofc;
	EXPECT_EQ(std::string(1, numpad_from_axes(0, 0)), "5");
	EXPECT_EQ(std::string(1, numpad_from_axes(1, -1)), "3");
	EXPECT_EQ(std::string(1, numpad_from_axes(-1, 1)), "7");
	EXPECT_EQ(std::string(1, numpad_from_axes(0, -5)), "2");
	EXPECT_EQ(std::to_string(axis_from_stick(20000, 16000)), "1");
	EXPECT_EQ(std::to_string(axis_from_stick(-20000, 16000)), "-1");
	EXPECT_EQ(std::to_string(axis_from_stick(10000, 16000)), "0");
	EXPECT_EQ(buttons_to_string(kBtnA | kBtnC), "AC");

	ButtonMapping m;
	m.assign(kPadBase + 14, kBtnA);
	m.assign(kPadBase + 12, kBtnB);
	m.assign(0x5A, kBtnA);              // tecla Z também é A
	m.assign(kPadBase + 9, kBtnC | kBtnD); // atalho CD
	EXPECT_EQ(buttons_to_string(m.buttons_for({kPadBase + 14, kPadBase + 12})), "AB");
	EXPECT_EQ(buttons_to_string(m.buttons_for({kPadBase + 9})), "CD");
	EXPECT_EQ(std::to_string(m.inputs_for(kBtnA).size()), "2");
	m.assign(kPadBase + 14, kBtnB); // trocar o botão de lugar
	EXPECT_EQ(std::to_string(m.inputs_for(kBtnA).size()), "1");
	EXPECT_EQ(std::to_string(m.inputs_for(kBtnB).size()), "2");
	const ButtonMapping back = ButtonMapping::from_string(m.to_string());
	EXPECT_EQ(back.to_string(), m.to_string());
	EXPECT_EQ(ButtonMapping::from_string("lixo,12:99,:3,65548:2").to_string(), "65548:2");
	// Formato antigo, como o ReShade devolveu (vírgulas dobradas viram itens vazios)
	EXPECT_EQ(ButtonMapping::from_string("85:1,,73:2,,74:4,,75:8").to_string(), "85:1 73:2 74:4 75:8");
	m.clear_buttons(kBtnB);
	EXPECT_EQ(std::to_string(m.inputs_for(kBtnB).size()), "0");

	KeyboardDirections k;
	EXPECT_EQ(std::to_string(k.configured()), "0");
	k.up = 87; k.down = 83; k.left = 65; k.right = 68;
	EXPECT_EQ(KeyboardDirections::from_string(k.to_string()).to_string(), "87 83 65 68");
	EXPECT_EQ(KeyboardDirections::from_string("32,,83,,65,,68").to_string(), "32 83 65 68");
	EXPECT_EQ(std::to_string(KeyboardDirections::from_string("87,83,65,68").configured()), "1");
	EXPECT_EQ(KeyboardDirections::from_string("").to_string(), "0 0 0 0");

	// 2 (3 quadros) -> 3 -> 6+A: três linhas; o A só conta como "apertado" na linha em que começou
	InputHistory h;
	const double f = 1000.0 / 60.0;
	double t = 0;
	h.push('5', 0, t);
	for (int i = 0; i < 3; ++i) h.push('2', 0, t += f);
	h.push('3', 0, t += f);
	h.push('6', kBtnA, t += f);
	h.push('6', kBtnA, t += f);
	h.push('5', kBtnA, t += f);
	EXPECT_EQ(std::to_string(h.entries().size()), "5");
	EXPECT_EQ(std::string(1, h.entries()[1].dir), "2");
	EXPECT_EQ(std::to_string(frames_between(h.entries()[1].start_ms, h.entries()[1].end_ms)), "3");
	EXPECT_EQ(buttons_to_string(h.entries()[3].pressed), "A");
	EXPECT_EQ(buttons_to_string(h.entries()[4].held), "A");
	EXPECT_EQ(buttons_to_string(h.entries()[4].pressed), "");
	InputHistory small(3);
	for (int i = 0; i < 10; ++i) small.push(i % 2 ? '2' : '5', 0, i * f);
	EXPECT_EQ(std::to_string(small.entries().size()), "3");
}

// Marcação dos passos: sequências simuladas quadro a quadro
struct Sim {
	kofc::ComboTracker t;
	double now = 0;
	int hits = -1; // hits do jogo (-1 = sem os dados do jogo)
	std::string events;
	explicit Sim(const char *notation) { t.reset(kofc::build_steps(kofc::tokenize(notation))); }
	// segura a direção e os botões por n quadros
	Sim &in(char dir, uint8_t buttons, int n = 1)
	{
		for (int i = 0; i < n; ++i) {
			const auto e = t.update(dir, buttons, now, hits);
			if (e == kofc::ComboTracker::Event::Advanced) events += 'a';
			if (e == kofc::ComboTracker::Event::Completed) events += 'C';
			if (e == kofc::ComboTracker::Event::Dropped) events += 'D';
			now += 1000.0 / 60.0;
		}
		return *this;
	}
};

static void test_tracker()
{
	using namespace kofc;
	auto steps = [](const char *n) { return describe_steps(build_steps(tokenize(n))); };
	EXPECT_EQ(steps("2B 2A > 236AC"), "2:B | 2:A | 236:AC");
	EXPECT_EQ(steps("cr.B, cr.B > qcf + A"), "2:B | 2:B | 236:A");
	EXPECT_EQ(steps("cl.C > 6B"), ":C | 6:B");
	EXPECT_EQ(steps("(S)DM qcb db f + K/BD"), "21416:K/BD");
	EXPECT_EQ(steps("2B x3 > 214A"), "2:B | 2:B | 2:B | 214:A");
	EXPECT_EQ(steps("[4]6A"), "[4]6:A");
	EXPECT_EQ(steps("run df + A"), "66: | 3:A");
	EXPECT_EQ(steps("j.D, cl.C > 623C (no canto) {30%}"), ":D | :C | 623:C");
	EXPECT_EQ(steps("2B 2A"), "2:B | 2:A");
	// partes destacadas na tela: "2B" ocupa os tokens 0-1
	const auto st = build_steps(tokenize("2B, 236A"));
	EXPECT_EQ(std::to_string(st[0].first_token) + "-" + std::to_string(st[0].last_token), "0-1");
	EXPECT_EQ(std::to_string(st[1].first_token) + "-" + std::to_string(st[1].last_token), "3-4");

	const uint8_t A = kBtnA, B = kBtnB, C = kBtnC;
	{ // combo completo, com o ↓ segurado de um golpe para o outro
		Sim s("2B 2A > 236A");
		s.in('5', 0, 5).in('2', B, 3).in('2', 0, 6).in('2', A, 3).in('2', 0, 2).in('3', 0, 2).in('6', 0, 2).in('6', A, 2).in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
		EXPECT_EQ(std::to_string(s.t.completions()) + "/" + std::to_string(s.t.attempts()), "1/1");
	}
	{ // meia-lua começando no ↙ também vale; botão sem a meia-lua não vale
		Sim ok("qcf + A");
		ok.in('1', 0, 2).in('3', 0, 2).in('6', A, 2);
		EXPECT_EQ(ok.events, "C");
		Sim no("236A");
		no.in('5', 0, 3).in('6', A, 2);
		EXPECT_EQ(no.events, "");
	}
	{ // meia-lua lenta demais entre as direções não vale
		Sim s("236A");
		s.in('2', 0, 2).in('5', 0, 30).in('3', 0, 2).in('6', A, 2);
		EXPECT_EQ(s.events, "");
	}
	{ // caiu por tempo: parou depois do 1º golpe
		Sim s("2B 2A");
		s.in('2', B, 2).in('5', 0, 120);
		EXPECT_EQ(s.events, "aD");
		EXPECT_EQ(std::to_string(s.t.last_drop_step()), "1");
		EXPECT_EQ(std::to_string(s.t.drops()[1]), "1");
	}
	{ // recomeçou: apertou o 1º golpe de novo no meio do combo
		Sim s("2B 2A > 236A");
		s.in('2', B, 2).in('2', 0, 3).in('2', A, 2).in('5', 0, 30).in('2', B, 2);
		EXPECT_EQ(s.events, "aaD");
		EXPECT_EQ(std::to_string(s.t.current()), "1");
		EXPECT_EQ(std::to_string(s.t.attempts()), "2");
	}
	{ // carga: precisa segurar trás tempo suficiente
		Sim ok("[4]6A");
		ok.in('4', 0, 40).in('6', A, 2);
		EXPECT_EQ(ok.events, "C");
		Sim no("[4]6A");
		no.in('4', 0, 8).in('6', A, 2);
		EXPECT_EQ(no.events, "");
		Sim diag("[4]6A"); // trás-baixo também carrega trás
		diag.in('1', 0, 40).in('6', A, 2);
		EXPECT_EQ(diag.events, "C");
	}
	{ // botões juntos: AC com 2 quadros de diferença vale; com 10 não
		Sim ok("AC");
		ok.in('5', A, 2).in('5', A | C, 2);
		EXPECT_EQ(ok.events, "C");
		Sim no("AC");
		no.in('5', A, 10).in('5', A | C, 2);
		EXPECT_EQ(no.events, "");
	}
	{ // P = A ou C; K/BD aceita as duas opções
		Sim p("P");
		p.in('5', C, 2);
		EXPECT_EQ(p.events, "C");
		Sim k("K/BD");
		k.in('5', B | kBtnD, 2);
		EXPECT_EQ(k.events, "C");
	}
	{ // 6B não aceita 3B; 2B aceita 1B
		Sim no("6B");
		no.in('3', B, 2);
		EXPECT_EQ(no.events, "");
		Sim ok("2B");
		ok.in('1', B, 2);
		EXPECT_EQ(ok.events, "C");
	}
	{ // a mesma meia-lua não serve para dois especiais seguidos
		Sim s("236A, 236B");
		s.in('2', 0, 2).in('3', 0, 2).in('6', A, 2).in('6', 0, 4).in('6', B, 2);
		EXPECT_EQ(s.events, "a");
	}
	{ // segurar o botão do passo anterior não conta como apertar de novo
		Sim s("2B 2B");
		s.in('2', B, 10);
		EXPECT_EQ(s.events, "a");
		s.in('2', 0, 2).in('2', B, 2);
		EXPECT_EQ(s.events, "aC");
	}
	{ // passo só de direção (correr) e depois golpe
		Sim s("run df + A");
		s.in('5', 0, 2).in('6', 0, 2).in('5', 0, 2).in('6', 0, 3).in('3', A, 2);
		EXPECT_EQ(s.events, "aC");
	}

	// Com os hits do jogo: o passo só fica verde quando o golpe acerta
	using R = ComboTracker::DropReason;
	auto conf = [](const Sim &s) { return std::to_string(s.t.current()) + "/" + std::to_string(s.t.confirmed()); };
	{ // acertou tudo: apertado -> confirmado; completa só quando o último acerta
		Sim s("2B 2A");
		s.hits = 0;
		s.in('5', 0, 3).in('2', B, 2);
		EXPECT_EQ(conf(s), "1/0"); // apertado, ainda sem acerto
		s.hits = 1;
		s.in('2', 0, 3);
		EXPECT_EQ(conf(s), "1/1");
		s.in('2', A, 2).in('2', 0, 3);
		EXPECT_EQ(s.events, "aa");
		EXPECT_EQ(conf(s), "2/1");
		s.hits = 2;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
		EXPECT_EQ(std::to_string(s.t.completions()), "1");
	}
	{ // não acertou (defendeu ou errou)
		Sim s("2B 2A");
		s.hits = 0;
		s.in('2', B, 2).in('5', 0, 70);
		EXPECT_EQ(s.events, "aD");
		EXPECT_EQ(std::to_string(s.t.last_drop_step()), "0");
		EXPECT_EQ(std::to_string(s.t.last_drop_reason() == R::NoHit), "1");
	}
	{ // o combo caiu: os hits voltaram a 0 antes do próximo golpe
		Sim s("2B 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('5', 0, 10);
		s.hits = 0;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aD");
		EXPECT_EQ(std::to_string(s.t.last_drop_step()), "1");
		EXPECT_EQ(std::to_string(s.t.last_drop_reason() == R::Broke), "1");
	}
	{ // com o combo de pé (hits > 0), demorar não derruba
		Sim s("2B 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('5', 0, 120).in('2', A, 2);
		s.hits = 2;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
	}
	{ // o último golpe não acertou: não completa
		Sim s("2B 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('2', 0, 3).in('2', A, 2).in('5', 0, 70);
		EXPECT_EQ(s.events, "aaD");
		EXPECT_EQ(std::to_string(s.t.last_drop_step()) + std::to_string(s.t.last_drop_reason() == R::NoHit), "11");
		EXPECT_EQ(std::to_string(s.t.completions()), "0");
	}
	{ // correr não precisa acertar; AB e BC também não
		Sim s("run df + A");
		s.hits = 0;
		s.in('5', 0, 2).in('6', 0, 2).in('5', 0, 2).in('6', 0, 3);
		EXPECT_EQ(conf(s), "1/1");
		s.in('3', A, 2);
		s.hits = 1;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
		EXPECT_EQ(std::to_string(step_needs_hit(build_steps(tokenize("BC"))[0])) + std::to_string(step_needs_hit(build_steps(tokenize("AB"))[0])) +
				std::to_string(step_needs_hit(build_steps(tokenize("CD"))[0])),
			"001");
	}
	{ // sem os dados do jogo continua como antes
		Sim s("2B 2A");
		s.in('2', B, 2);
		EXPECT_EQ(conf(s), "1/1");
	}
	{ // tempo dos links: do acerto do golpe anterior até o botão seguinte, e a faixa das vezes que saiu
		Sim s("2B 2A");
		s.hits = 0;
		s.in('2', B, 2).in('2', 0, 3); // botão no quadro 0
		s.hits = 1;
		s.in('2', 0, 9);  // acertou no quadro 5
		s.in('2', A, 2);  // botão no quadro 14: 9 quadros depois do acerto
		s.hits = 2;
		s.in('5', 0, 1);
		EXPECT_EQ(s.events, "aaC");
		EXPECT_EQ(std::to_string(s.t.times()[1]) + "/" + std::to_string(s.t.times_from_hit()[1]), "9/1");
		EXPECT_EQ(std::to_string(s.t.times()[0]), std::to_string(ComboTracker::kNoTime));
		const auto r1 = s.t.good_times()[1];
		EXPECT_EQ(std::to_string(r1.min) + "-" + std::to_string(r1.max) + "x" + std::to_string(r1.count), "9-9x1");
		// segunda vez, mais devagar: 11 quadros
		s.in('5', 0, 10);
		s.in('2', B, 2).in('2', 0, 3);
		s.hits = 3;
		s.in('2', 0, 11).in('2', A, 2);
		s.hits = 4;
		s.in('5', 0, 1);
		const auto r2 = s.t.good_times()[1];
		EXPECT_EQ(std::to_string(r2.min) + "-" + std::to_string(r2.max) + "x" + std::to_string(r2.count), "9-11x2");
		// uma que caiu não entra na faixa, mas o tempo dela fica para mostrar
		s.in('5', 0, 10);
		s.in('2', B, 2).in('2', 0, 3);
		s.hits = 5;
		s.in('2', 0, 20).in('2', A, 2).in('5', 0, 70);
		EXPECT_EQ(std::to_string(s.t.times()[1]), "20");
		EXPECT_EQ(std::to_string(s.t.good_times()[1].count), "2");
	}
	{ // MAX (BC) no começo e uma pausa antes do combo: não conta como "parou"
		Sim s("BC, C");
		s.hits = 0;
		s.in('5', B | C, 2).in('5', 0, 150); // 2,5 s parado depois do BC
		EXPECT_EQ(s.events, "a");
		s.in('5', C, 2);
		s.hits = 1;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
	}
	{ // super: a animação atrasa o acerto; 1,5 s depois do botão ainda não é "não acertou"
		Sim s("2A > 236236A");
		s.hits = 0;
		s.in('2', A, 2);
		s.hits = 1;
		s.in('2', 0, 3).in('3', 0, 2).in('6', 0, 2).in('2', 0, 2).in('3', 0, 2).in('6', A, 2).in('6', 0, 90);
		EXPECT_EQ(s.events, "aa");
		s.hits = 2;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
		Sim slow("2A > 236236A > 2141236C"); // super que acerta 1,6 s depois do botão, no meio do combo: não é "parou"
		slow.hits = 0;
		slow.in('2', A, 2);
		slow.hits = 1;
		slow.in('2', 0, 3).in('3', 0, 2).in('6', 0, 2).in('2', 0, 2).in('3', 0, 2).in('6', A, 2).in('6', 0, 96);
		EXPECT_EQ(slow.events, "aa");
		slow.hits = 2;
		slow.in('5', 0, 30);
		EXPECT_EQ(slow.events, "aa");
				Sim n("2A > 236236A"); // mas se não acertar em 3 s, é "não acertou"
		n.hits = 0;
		n.in('2', A, 2);
		n.hits = 1;
		n.in('2', 0, 3).in('3', 0, 2).in('6', 0, 2).in('2', 0, 2).in('3', 0, 2).in('6', A, 2).in('6', 0, 200);
		EXPECT_EQ(n.events, "aaD");
	}
	{ // sem os dados do jogo: do botão anterior até o deste
		Sim s("2B 2A");
		s.in('2', B, 2).in('2', 0, 8).in('2', A, 2);
		EXPECT_EQ(std::to_string(s.t.times()[1]) + "/" + std::to_string(s.t.times_from_hit()[1]), "10/0");
	}
	{ // o hit do golpe anterior chega no meio da meia-lua do especial: o especial ainda vale
		Sim s("2A > 214A");
		s.hits = 0;
		s.in('2', A, 2).in('2', 0, 2).in('1', 0, 2).in('4', 0, 1);
		s.hits = 1;
		s.in('4', 0, 2).in('4', A, 2);
		s.hits = 2;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
	}
	{ // botão apertado um pouco antes de completar o comando (o jogo guarda o botão)
		Sim ok("214A");
		ok.in('2', 0, 2).in('1', A, 1).in('4', A, 2);
		EXPECT_EQ(ok.events, "C");
		Sim no("214A"); // botão muito antes não vale
		no.in('2', A, 2).in('2', 0, 8).in('1', 0, 2).in('4', 0, 2);
		EXPECT_EQ(no.events, "");
		Sim normal("2B"); // golpe normal: apertar em pé e só depois agachar não vale
		normal.in('5', B, 1).in('2', B, 2);
		EXPECT_EQ(normal.events, "");
	}
	{ // o jogo soltou o golpe antes de eu reconhecer: o hit que chegou logo antes do botão conta para ele
		Sim s("2B > 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('2', 0, 3);
		s.hits = 2; // 2A saiu no jogo e acertou
		s.in('2', 0, 3).in('2', A, 2); // e só este A foi reconhecido
		EXPECT_EQ(s.events, "aa"); // espera um pouco: o hit dele pode ainda chegar
		s.in('5', 0, 70);
		EXPECT_EQ(s.events, "aaC"); // não chegou: vale o hit adiantado, sem vermelho
		EXPECT_EQ(std::to_string(s.t.completions()), "1");
	}
	{ // com hit adiantado de reserva, mas o golpe acerta de verdade: completa com o hit dele
		Sim s("2B > 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('2', 0, 3);
		s.hits = 2;
		s.in('2', 0, 3).in('2', A, 2).in('2', 0, 3);
		EXPECT_EQ(s.events, "aa");
		s.hits = 3;
		s.in('5', 0, 1);
		EXPECT_EQ(s.events, "aaC");
	}
	{ // com hit adiantado de reserva, o combo acaba (hits a 0) antes de 1 s: completou, não caiu
		Sim s("2B > 2A");
		s.hits = 0;
		s.in('2', B, 2);
		s.hits = 1;
		s.in('2', 0, 3);
		s.hits = 2;
		s.in('2', 0, 3).in('2', A, 2).in('2', 0, 10);
		s.hits = 0;
		s.in('5', 0, 2);
		EXPECT_EQ(s.events, "aaC");
	}
}

// Linhas "@" com as informações do combo (formato do guia)
static void test_meta()
{
	const std::string text =
		"[Kyo Kusanagi]\n"
		"Canto: $1 > 236D ~ D, 236C\n"
		"@barras: 0,5\n"
		"@Posição: No canto\n"
		"@dano: 284\n"
		"@tipo: início\n"
		"@variação: Início do combo\n"
		"@opção: 2B > 2A > 3D (1) | Início com golpes fracos.\n"
		"@opção: cl.C > 3D (1)\n"
		"@passo: 236D | 75 Shiki Kai forte\n"
		"@dica: Cancele no primeiro impacto.\n"
		"@nota: Só no canto.\n"
		"@chave-nova: ignorada\n"
		"Outro: 2B\n"
		"@barras: ½\n";
	const kofc::ComboFile f = kofc::parse_combo_file(text);
	const kofc::Combo &c = f.characters.at(0).combos.at(0);
	EXPECT_EQ(std::to_string(f.problems.size()), "0");
	EXPECT_EQ(std::to_string(c.cost), "0.500000");
	EXPECT_EQ(c.position, "No canto");
	EXPECT_EQ(c.damage, "284");
	EXPECT_EQ(c.kind, "início");
	EXPECT_EQ(std::to_string(c.variations.size()) + "/" + std::to_string(c.variations[0].options.size()), "1/2");
	EXPECT_EQ(c.variations[0].options[0].note, "Início com golpes fracos.");
	EXPECT_EQ(c.steps.at(0).notation + " = " + c.steps.at(0).text, "236D = 75 Shiki Kai forte");
	EXPECT_EQ(c.tip, "Cancele no primeiro impacto.");
	EXPECT_EQ(c.notes.at(0), "Só no canto.");
	EXPECT_EQ(kofc::resolve_notation(c, {}), "2B > 2A > 3D (1) > 236D ~ D, 236C");
	EXPECT_EQ(kofc::resolve_notation(c, {1}), "cl.C > 3D (1) > 236D ~ D, 236C");
	EXPECT_EQ(kofc::describe(c.tokens), "M:2 B:B > M:2 B:A > M:3 B:D hit:1 > M:236 B:D ~ B:D , M:236 B:C");
	EXPECT_EQ(std::to_string(f.characters[0].combos.at(1).cost), "0.500000");
	EXPECT_EQ(std::to_string(kofc::parse_cost("Sem barra")) + " " + std::to_string(kofc::parse_cost("2 barras")) + " " + std::to_string(kofc::parse_cost("?")),
		"0.000000 2.000000 -1.000000");

	// variação sem opção: o desenho avisa em vez de quebrar
	const kofc::ComboFile g = kofc::parse_combo_file("[X]\nA: $1 > 236A\n");
	EXPECT_EQ(kofc::resolve_notation(g.characters[0].combos[0], {}), "(início a confirmar) > 236A");
	// "@" sem combo acima vira aviso
	EXPECT_EQ(std::to_string(kofc::parse_combo_file("[X]\n@barras: 1\n").problems.size()), "1");

	// apagar leva as linhas "@" junto; trocar mantém
	const std::string two = "[K]\nUm: 2B\n@barras: 0\n@dica: x\nDois: 5C\n";
	EXPECT_EQ(kofc::remove_combo(two, 2, "Um: 2B").bytes, "[K]\nDois: 5C\n");
	EXPECT_EQ(kofc::replace_combo(two, 2, "Um: 2B", "Um: 2A").bytes, "[K]\nUm: 2A\n@barras: 0\n@dica: x\nDois: 5C\n");
	// combo novo entra depois das linhas "@" do último combo
	EXPECT_EQ(kofc::add_combo("[K]\nUm: 2B\n@barras: 0\n", "K", "Dois: 5C").bytes, "[K]\nUm: 2B\n@barras: 0\nDois: 5C\n");
}

// Biblioteca: seus combos + guia, categorias de barras e "como executar"
static void test_library()
{
	using namespace kofc;
	const ComboFile mine = parse_combo_file("[Kyo Kusanagi]\nMeu: 2B 2A\n[Terry]\nX: 5C\n");
	const ComboFile guide = parse_combo_file(
		"[kyo kusanagi]\nA: 2B > 236A\n@barras: 0\nB: 2B > 214236P\n@barras: 1\nC: 2B\n@barras: 0,5\nD: cl.C\n@tipo: início\n"
		"E: 236236P\n@barras: 1.51\nF: 2B\n[Iori Yagami]\nG: 2B\n@barras: 2\n");
	const auto lib = build_library(mine, &guide);
	EXPECT_EQ(std::to_string(lib.size()), "3");
	EXPECT_EQ(lib[0].name, "Kyo Kusanagi");
	EXPECT_EQ(std::to_string(lib[0].combos.size()), "7");
	EXPECT_EQ(std::to_string(lib[0].combos[0].from_guide) + std::to_string(lib[0].combos[1].from_guide), "01");
	std::string cats;
	for (const auto &c : categories_of(lib[0])) cats += c + "|";
	EXPECT_EQ(cats, "Sem barra|½ barra|1 barra|1,5 barras|Inícios|Custo não informado|");
	EXPECT_EQ(std::to_string(filter_combos(lib[0], "Sem barra").size()), "1");
	EXPECT_EQ(std::to_string(filter_combos(lib[0], "").size()), "7");
	EXPECT_EQ(category_of(*lib[2].combos[0].combo), "2 barras");

	auto how = [](const char *n) {
		std::string out;
		for (const auto &s : how_to_steps(n)) out += s.instruction + ": " + s.notation + " | ";
		return out;
	};
	EXPECT_EQ(how("2B > 2A > 3D (1) > 236D ~ D, 236C >> 214236P"),
		"Comece com: 2B | Cancele em: 2A | Cancele em: 3D (1) | Cancele em: 236D | Continue com: D | Ligue com: 236C | Emende: 214236P | ");
	EXPECT_EQ(how("[dl. 214C > 236236K], 2B"), "Comece com: [dl. 214C > 236236K] | Ligue com: 2B | ");
	EXPECT_EQ(how("2A xx 623C"), "Comece com: 2A | Cancele em: 623C | ");
	EXPECT_EQ(how("CD, 6A, > 236A"), "Comece com: CD | Ligue com: 6A | Cancele em: 236A | ");
}

// O arquivo gerado do guia (combos/kof-guia.txt): abre sem problemas, rápido, e todas as opções resolvem.
static void test_guide_file()
{
	std::ifstream in(KOFC_GUIDE_FILE, std::ios::binary);
	if (!in) {
		std::printf("(sem combos/kof-guia.txt: pulei o teste do guia)\n");
		return;
	}
	std::stringstream buf;
	buf << in.rdbuf();
	const auto t0 = std::chrono::steady_clock::now();
	const kofc::ComboFile f = kofc::parse_combo_file(buf.str());
	const auto lib = kofc::build_library(kofc::ComboFile{}, &f);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	size_t combos = 0, resolved = 0, loose = 0, no_steps = 0;
	for (const auto &ch : f.characters)
		for (const auto &c : ch.combos) {
			++combos;
			const size_t n = c.variations.empty() || c.variations[0].options.empty() ? 1 : c.variations[0].options.size();
			for (size_t o = 0; o < n; ++o) {
				const std::string notation = kofc::resolve_notation(c, {static_cast<int>(o)});
				++resolved;
				for (const auto &t : kofc::tokenize(notation))
					if (t.kind == kofc::TokenKind::Text) { ++loose; break; }
				if (kofc::how_to_steps(notation).empty()) ++no_steps;
			}
		}
	std::printf("guia: %zu personagens, %zu combos, %zu desenhos, %zu com texto solto, carregou em %.0f ms\n",
		f.characters.size(), combos, resolved, loose, ms);
	EXPECT_EQ(std::to_string(f.problems.size()), "0");
	EXPECT_EQ(std::to_string(lib.size()), std::to_string(f.characters.size()));
	EXPECT_EQ(std::to_string(no_steps), "0");
	EXPECT_EQ(std::to_string(loose * 100 / std::max<size_t>(resolved, 1) < 5), "1"); // menos de 5% com algum texto solto
}

// Atalhos configuráveis
static void test_hotkeys()
{
	using namespace kofc;
	// Padrões: nenhum atalho repetido
	int dup = 0;
	for (int a = 0; a < kActionCount; ++a)
		for (int b = a + 1; b < kActionCount; ++b)
			if (action_info(static_cast<Action>(a)).def == action_info(static_cast<Action>(b)).def) ++dup;
	EXPECT_EQ(std::to_string(dup), "0");
	const Hotkey def = action_info(Action::PrevCharacter).def;
	EXPECT_EQ(hotkey_to_config(def), "117 0 1 0");
	EXPECT_EQ(hotkey_label(def, "F6"), "Shift+F6");
	Hotkey k;
	EXPECT_EQ(std::to_string(hotkey_from_config("118 1 0 1", k)), "1");
	EXPECT_EQ(hotkey_label(k, "F7"), "Ctrl+Alt+F7");
	EXPECT_EQ(std::to_string(hotkey_from_config("118,1,0,1", k)), "1"); // vírgulas também
	EXPECT_EQ(std::to_string(hotkey_from_config("0 0 0 0", k)), "1"); // sem atalho
	EXPECT_EQ(std::to_string(k.empty()), "1");
	EXPECT_EQ(std::to_string(hotkey_from_config("16 0 0 0", k)), "0"); // Shift sozinho não vale
	EXPECT_EQ(std::to_string(hotkey_from_config("abc", k)), "0");
	EXPECT_EQ(std::to_string(hotkey_from_config("999 0 0 0", k)), "0");
	EXPECT_EQ(hotkey_label(Hotkey{}, ""), "nenhum");
}

// Personagens: código do jogo -> nome do guia
static void test_characters()
{
	using namespace kofc;
	EXPECT_EQ(std::string(chara_code(7)), "KYO");
	EXPECT_EQ(std::string(chara_code(49)), "D07");
	EXPECT_EQ(std::to_string(chara_code(0) == nullptr) + std::to_string(chara_code(68) == nullptr), "11");
	CharaMap m;
	EXPECT_EQ(m.lookup(2).name + "/" + std::to_string(m.lookup(2).confirmed), "Shun’ei/1"); // conferido no jogo
	EXPECT_EQ(m.lookup(7).name + "/" + std::to_string(m.lookup(7).confirmed), "Kyo Kusanagi/1");
	EXPECT_EQ(m.lookup(38).name + "/" + std::to_string(m.lookup(38).confirmed), "Blue Mary/1"); // MRY, conferido
	EXPECT_EQ(m.lookup(13).name, "Krohnen McDougall");
	EXPECT_EQ(std::to_string(m.lookup(11).confirmed), "1"); // ASH, conferido no jogo
	EXPECT_EQ(m.lookup(35).name + "/" + std::to_string(m.lookup(35).confirmed), "Mai Shiranui/1"); // MAI, conferido no jogo
	EXPECT_EQ(m.lookup(49).name + "/" + std::to_string(m.lookup(49).confirmed), "Orochi Yashiro/1"); // D07, conferido
	EXPECT_EQ(m.lookup(55).name + "/" + m.lookup(67).name, "Omega Rugal/Vice"); // D15 e D23
	EXPECT_EQ(m.lookup(58).name + "/" + m.lookup(56).name, "/"); // D14 e D15_BOSS: ninguém sabe ainda
	m.learn("D07", "Rock Howard"); // correção da pessoa vale mais
	EXPECT_EQ(m.lookup(49).name + "/" + std::to_string(m.lookup(49).confirmed), "Rock Howard/1");
	m.learn("MRY", "Blue Mary"); // confirmar um pronto (fica salvo do mesmo jeito)
	EXPECT_EQ(std::to_string(m.lookup(38).confirmed), "1");
	EXPECT_EQ(m.to_string(), "D07:Rock Howard|MRY:Blue Mary");
	const CharaMap back = CharaMap::from_string(m.to_string());
	EXPECT_EQ(back.to_string(), m.to_string());
	EXPECT_EQ(CharaMap::from_string("XYZ:Nada|D01: Gato |:x|D02:").to_string(), "D01:Gato");
	m.learn("D07", ""); // esquecer: volta ao conferido
	EXPECT_EQ(m.lookup(49).name, "Orochi Yashiro");

	// Todos os nomes prontos existem no guia gerado (nenhum nome digitado errado)
	std::ifstream in(KOFC_GUIDE_FILE, std::ios::binary);
	if (!in) return;
	std::stringstream buf;
	buf << in.rdbuf();
	const ComboFile f = parse_combo_file(buf.str());
	int missing = 0;
	for (int id = 1; chara_code(id) != nullptr; ++id) {
		const std::string name = CharaMap().lookup(id).name;
		if (id > 39 && name.empty()) continue;
		bool found = false;
		for (const auto &c : f.characters) found = found || c.name == name;
		if (!found) {
			++missing;
			std::printf("  nome pronto fora do guia: %s\n", name.c_str());
		}
	}
	EXPECT_EQ(std::to_string(missing), "0");
}

// Ajuste do ReShade.ini (fonte Lato)
static void test_inifile()
{
	using namespace kofc;
	const std::string base = "[GENERAL]\nA=1\n\n[STYLE]\nAlpha=1.0\nFont=\nFontSize=13\n\n[ZED]\nFont=x\n";
	const std::string out = ini_set_if_empty(base, "STYLE", "Font", "S:\\Jogo\\Lato-Medium.ttf");
	EXPECT_EQ(ini_get(out, "STYLE", "Font"), "S:\\Jogo\\Lato-Medium.ttf");
	EXPECT_EQ(ini_get(out, "ZED", "Font"), "x"); // outra seção não muda
	EXPECT_EQ(ini_get(out, "STYLE", "FontSize"), "13");
	EXPECT_EQ(std::to_string(out.size() - base.size()), std::to_string(std::string("S:\\Jogo\\Lato-Medium.ttf").size()));
	// já tem fonte escolhida: não mexe
	const std::string mine = "[STYLE]\nFont=C:\\minha.ttf\n";
	EXPECT_EQ(ini_set_if_empty(mine, "STYLE", "Font", "S:\\x.ttf"), mine);
	// sem a chave: entra logo depois do cabeçalho
	EXPECT_EQ(ini_set_if_empty("[STYLE]\nAlpha=1\n", "STYLE", "Font", "f.ttf"), "[STYLE]\nFont=f.ttf\nAlpha=1\n");
	// sem a seção: vai no fim
	EXPECT_EQ(ini_set_if_empty("[INPUT]\nK=1\n", "STYLE", "Font", "f.ttf"), "[INPUT]\nK=1\n\n[STYLE]\nFont=f.ttf\n");
	EXPECT_EQ(ini_set_if_empty("", "STYLE", "Font", "f.ttf"), "[STYLE]\nFont=f.ttf\n");
	// CRLF continua CRLF; vírgula vira ",,"
	EXPECT_EQ(ini_set_if_empty("[STYLE]\r\nFont=\r\n", "STYLE", "Font", "a,b.ttf"), "[STYLE]\r\nFont=a,,b.ttf\r\n");
}

// Atalhos pelo controle (segurar Back + outro botão)
static void test_padshortcuts()
{
	using namespace kofc;
	PadShortcuts p;
	auto name = [](PadAction a) { return std::to_string(static_cast<int>(a)); };
	EXPECT_EQ(name(p.update({kPadRight})), name(PadAction::None)); // sem segurar: nada
	EXPECT_EQ(std::to_string(p.holding()), "0");
	EXPECT_EQ(name(p.update({kPadBack})), name(PadAction::None)); // só o de segurar: nada
	EXPECT_EQ(std::to_string(p.holding()), "1");
	EXPECT_EQ(name(p.update({kPadBack, kPadRight})), name(PadAction::NextCombo));
	EXPECT_EQ(name(p.update({kPadBack, kPadRight})), name(PadAction::None)); // segurando: não repete
	EXPECT_EQ(name(p.update({kPadBack})), name(PadAction::None));
	EXPECT_EQ(name(p.update({kPadBack, kPadRight})), name(PadAction::NextCombo)); // apertou de novo
	EXPECT_EQ(name(p.update({kPadBack, kPadY})), name(PadAction::ToggleDetails));
	EXPECT_EQ(name(p.update({kPadBack, kPadY, kPadLB})), name(PadAction::PrevCharacter));
	EXPECT_EQ(name(p.update({kPadBack, kPadL3})), name(PadAction::ToggleFavorite));
	EXPECT_EQ(name(p.update({kPadBack, kPadR3})), name(PadAction::ToggleRoutine));
	// direita já segura antes do Back: não dispara ao apertar o Back
	p.update({});
	p.update({kPadRight});
	EXPECT_EQ(name(p.update({kPadRight, kPadBack})), name(PadAction::None));
	// outro botão de segurar (LB): ele mesmo não vira ação
	PadShortcuts q;
	q.hold = kPadLB;
	EXPECT_EQ(name(q.update({kPadLB})), name(PadAction::None));
	EXPECT_EQ(name(q.update({kPadLB, kPadA})), name(PadAction::ToggleVisible));
	// desligado
	PadShortcuts off;
	off.enabled = false;
	off.update({kPadBack});
	EXPECT_EQ(name(off.update({kPadBack, kPadRight})), name(PadAction::None));
	EXPECT_EQ(std::to_string(off.holding()), "0");
}

// Estatísticas guardadas entre as sessões
static void test_stats()
{
	using namespace kofc;
	StatsBook b;
	const int none = -100000;
	b.record("Shun’ei:Combo A", "2026-12-03", 3, true, -1, {none, 9, 5});
	b.record("Shun’ei:Combo A", "2026-12-03", 3, false, 2, {none, 12, none});
	b.record("Shun’ei:Combo A", "2026-12-04", 3, true, -1, {none, 11, 4});
	const ComboStats *c = b.find("Shun’ei:Combo A");
	EXPECT_EQ(std::to_string(c != nullptr), "1");
	EXPECT_EQ(std::to_string(c->attempts) + "/" + std::to_string(c->completions), "3/2");
	EXPECT_EQ(std::to_string(c->drops[2]), "1");
	EXPECT_EQ(std::to_string(c->good[1].min) + ".." + std::to_string(c->good[1].max) + "x" + std::to_string(c->good[1].count), "9..11x2");
	EXPECT_EQ(std::to_string(c->days.at("2026-12-03").first) + "/" + std::to_string(c->days.at("2026-12-03").second), "2/1");
	// ida e volta pelo texto do arquivo
	const std::string text = b.to_string();
	const StatsBook back = StatsBook::from_string(text);
	EXPECT_EQ(back.to_string(), text);
	EXPECT_EQ(std::to_string(back.find("Shun’ei:Combo A")->good[2].min), "4");
	// combo que mudou de tamanho recomeça quedas e tempos, mas mantém os totais
	b.record("Shun’ei:Combo A", "2026-12-04", 4, false, 3, {});
	c = b.find("Shun’ei:Combo A");
	EXPECT_EQ(std::to_string(c->drops.size()) + "/" + std::to_string(c->drops[3]) + "/" + std::to_string(c->good[1].count), "4/1/0");
	EXPECT_EQ(std::to_string(c->attempts), "4");
	// linhas estranhas são ignoradas; CRLF funciona
	const StatsBook odd = StatsBook::from_string("# comentario\r\nX\t2\t1\t0,1\t1=3..4x1\t2026-12-01=2/1\r\nsó uma coluna\r\n");
	EXPECT_EQ(std::to_string(odd.size()) + "/" + std::to_string(odd.find("X")->good[1].max), "1/4");
	// guarda só os 60 dias mais recentes
	StatsBook many;
	for (int d = 1; d <= 70; ++d) {
		char date[16];
		std::snprintf(date, sizeof(date), "2026-%02d-%02d", 1 + (d - 1) / 28, 1 + (d - 1) % 28);
		many.record("K", date, 1, true, -1, {});
	}
	EXPECT_EQ(std::to_string(many.find("K")->days.size()) + "/" + std::to_string(many.find("K")->attempts), "60/70");
	EXPECT_EQ(many.find("K")->days.begin()->first, "2026-01-11");
}

// Fase 6: achar os pontos pelo formato do código
static void test_gamescan()
{
	using namespace kofc;
	// Trechos de bytes copiados das funções do KOF XV 2.52.0 (rodam em qualquer máquina)
	RegionImage img;
	auto put = [&](uint64_t va, std::vector<uint8_t> bytes) { img.regions.push_back({va, std::move(bytes), true, false}); };
	put(0x1410ac430, {0x0F, 0xBF, 0x81, 0x4A, 0x07, 0x00, 0x00, 0xC3});
	put(0x1410ac950, {0x48, 0x8B, 0x81, 0x10, 0x04, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x75, 0x01, 0xC3, 0x8B, 0x40, 0x28, 0xC3, 0xCC, 0xCC, 0xCC});
	put(0x140e65cd0, {0x48, 0x8B, 0x81, 0x90, 0x00, 0x00, 0x00, 0xC3});
	put(0x1410adde0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0x20, 0x0C, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x75, 0x05, 0x48, 0x83, 0xC4,
		0x28, 0xC3, 0x48, 0x05, 0xAC, 0x07, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x28, 0xC3, 0xCC, 0xCC});
	uint32_t a = 0, b = 0;
	bool r = decode_guard(img, 0x1410ac430, a);
	EXPECT_EQ(std::to_string(r) + "/" + std::to_string(a), "1/1866"); // 0x74a
	r = decode_guard_max(img, 0x1410ac950, a, b);
	EXPECT_EQ(std::to_string(r) + "/" + std::to_string(a) + "/" + std::to_string(b), "1/1040/40");
	r = decode_field_getter(img, 0x140e65cd0, a);
	EXPECT_EQ(std::to_string(r) + "/" + std::to_string(a), "1/144");
	r = decode_combo_vfn(img, 0x1410adde0, a, b);
	EXPECT_EQ(std::to_string(r) + "/" + std::to_string(a) + "/" + std::to_string(b), "1/3104/1964");
	EXPECT_EQ(std::to_string(decode_guard(img, 0x140e65cd0, a)), "0"); // formato errado: recusa

	// O executável de verdade, se estiver nesta máquina
	const char *env = std::getenv("KOFC_GAME_EXE");
	const char *home = std::getenv("HOME");
	const std::string exe = env != nullptr ? env : std::string(home != nullptr ? home : "") +
		"/snap/steam/common/.local/share/Steam/steamapps/common/THE KING OF FIGHTERS XV/KOFXV/Binaries/Win64/KOFXV-Win64-Shipping.exe";
	RegionImage game;
	uint64_t base = 0;
	if (!RegionImage::from_file(exe, game, base)) {
		std::printf("  (executável do KOF XV não encontrado: pulei o teste com o jogo de verdade)\n");
		return;
	}
	const auto t0 = std::chrono::steady_clock::now();
	const GameOffsets o = scan_game(game);
	const long ms = static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
	std::printf("  varredura do executável: %ld ms%s%s\n", ms, o.ok ? "" : ", falhou em ", o.error.c_str());
	char buf[512];
	std::snprintf(buf, sizeof(buf), "%d %llx %x %x %u %u %x %x %x %x %x %llx %x", o.ok ? 1 : 0, static_cast<unsigned long long>(o.manager_va - base),
		o.info_base, o.flags_off, o.counter_bit, o.punish_bit, o.chara_slots, o.combo_vt, o.guard_vt, o.guard_max_vt, o.internal_id,
		static_cast<unsigned long long>(o.convert_va - base), o.pos_x);
	// Os mesmos valores achados à mão na pesquisa (research/NOTAS.md)
	EXPECT_EQ(std::string(buf), "1 51997d0 6b4e0 4 0 8 18 13c0 1150 1168 148 fe3960 a0");
	EXPECT_EQ(std::to_string(o.super_cancel_bit) + " " + std::to_string(o.advanced_cancel_bit) + " " + std::to_string(o.climax_cancel_bit), "4 5 6");
	// Funções virtuais do personagem (tabela virtual em base + 0x3dd7170)
	const uint64_t vt = base + 0x3dd7170;
	uint64_t f1 = 0, f2 = 0, f3 = 0, f4 = 0;
	game.get(vt + o.combo_vt, f1);
	game.get(vt + o.guard_vt, f2);
	game.get(vt + o.guard_max_vt, f3);
	uint32_t inner = 0, count = 0, obj = 0, g1 = 0, gobj = 0, goff = 0;
	r = decode_combo_vfn(game, f1, inner, count);
	EXPECT_EQ(std::to_string(r) + " " + std::to_string(inner) + " " + std::to_string(count), "1 3104 1964");
	game.get(vt + inner, f4);
	r = decode_field_getter(game, f4, obj);
	EXPECT_EQ(std::to_string(r) + " " + std::to_string(obj), "1 144");
	r = decode_guard(game, f2, g1);
	EXPECT_EQ(std::to_string(r) + " " + std::to_string(g1), "1 1866");
	r = decode_guard_max(game, f3, gobj, goff);
	EXPECT_EQ(std::to_string(r) + " " + std::to_string(gobj) + " " + std::to_string(goff), "1 1040 40");
	// Conversão de personagem: os conferidos no jogo e os casos do fim da função (0x116, 0x11a, 0x320, 0x3e7)
	std::string conv;
	for (int internal : {39, 61, 6, 9, 0x116, 0x11a, 0x320, 0x3e7, 5000, -5})
		conv += std::to_string(convert_character(game, o.convert_va, internal)) + " ";
	EXPECT_EQ(conv, "2 5 28 25 56 65 58 42 0 0 ");
	int mapped = 0;
	for (int internal = -1; internal <= 0x400; ++internal) mapped += convert_character(game, o.convert_va, internal) > 0;
	std::printf("  números internos com personagem: %d\n", mapped);
}

// Gravar um combo: o que foi apertado (e acertou) vira notação
static void test_recorder()
{
	using namespace kofc;
	const uint8_t A = kBtnA, B = kBtnB, C = kBtnC;
	double now = 0;
	ComboRecorder r;
	auto feed = [&](char dir, uint8_t held, int frames, int hits) {
		for (int i = 0; i < frames; ++i) {
			r.update(dir, held, now, hits);
			now += 1000.0 / 60.0;
		}
	};
	{ // 2B, 2A > 236A com os hits do jogo; termina quando o contador volta a 0
		r.start();
		feed('5', 0, 5, 0);
		feed('2', B, 2, 0);
		feed('2', 0, 3, 1);
		feed('2', A, 2, 1);
		feed('2', 0, 3, 2);
		feed('3', 0, 2, 2);
		feed('6', A, 2, 2);
		feed('6', 0, 3, 3);
		EXPECT_EQ(std::to_string(r.finished()), "0");
		feed('5', 0, 2, 0);
		EXPECT_EQ(std::to_string(r.finished()), "1");
		EXPECT_EQ(r.notation(), "2B, 2A > 236A");
		EXPECT_EQ(std::to_string(r.hits()), "3");
	}
	{ // botão apertado à toa (não acertou) fica de fora
		r.start();
		feed('2', B, 2, 0);
		feed('2', 0, 3, 1);
		feed('5', C, 2, 1); // não acertou
		feed('5', 0, 5, 1);
		feed('2', A, 2, 1);
		feed('2', 0, 3, 2);
		feed('5', 0, 2, 0);
		EXPECT_EQ(r.notation(), "2B, 2A");
	}
	{ // golpe de carga e botões juntos
		r.start();
		feed('4', 0, 40, 0);
		feed('6', A, 2, 0);
		feed('6', 0, 3, 1);
		feed('5', A, 1, 1);
		feed('5', A | C, 2, 1);
		feed('5', 0, 3, 2);
		feed('5', 0, 2, 0);
		EXPECT_EQ(r.notation(), "[4]6A, AC");
	}
	{ // sem os dados do jogo: tudo o que foi apertado; termina 1,5 s depois do último botão
		r.start();
		feed('2', B, 2, -1);
		feed('2', 0, 8, -1);
		feed('2', A, 2, -1);
		feed('5', 0, 60, -1);
		EXPECT_EQ(std::to_string(r.finished()), "0");
		feed('5', 0, 40, -1);
		EXPECT_EQ(std::to_string(r.finished()) + " " + r.notation() + " " + std::to_string(r.hits()), "1 2B, 2A -1");
	}
	{ // cancelar
		r.start();
		feed('2', B, 2, 0);
		r.cancel();
		EXPECT_EQ(std::to_string(r.active()) + std::to_string(r.finished()), "00");
	}
}

int main()
{
	test_shared_cases();
	test_mirror();
	test_file();
	test_keypad();
	test_edit();
	test_inputs();
	test_tracker();
	test_meta();
	test_library();
	test_guide_file();
	test_hotkeys();
	test_characters();
	test_inifile();
	test_padshortcuts();
	test_stats();
	test_gamescan();
	test_recorder();
	std::printf("%d de %d verificações passaram\n", g_total - g_failed, g_total);
	return g_failed == 0 ? 0 : 1;
}
