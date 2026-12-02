// Testes do leitor de notação e do arquivo de combos. Rodam no Linux e no Windows, sem o jogo.
#include "combofile.hpp"
#include "inputs.hpp"
#include "notation.hpp"

#include <cstdio>
#include <fstream>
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
	EXPECT_EQ(kofc::validate_combo("Kyo", "# x", "2B", ""), "O nome do combo não pode começar com #, [, == ou //.");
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

int main()
{
	test_shared_cases();
	test_mirror();
	test_file();
	test_keypad();
	test_edit();
	test_inputs();
	std::printf("%d de %d verificações passaram\n", g_total - g_failed, g_total);
	return g_failed == 0 ? 0 : 1;
}
