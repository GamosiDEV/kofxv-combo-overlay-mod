// Testes do leitor de notação e do arquivo de combos. Rodam no Linux e no Windows, sem o jogo.
#include "combofile.hpp"
#include "notation.hpp"

#include <cstdio>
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

static void test_numpad()
{
	EXPECT_EQ(TOK("2B 2A > 236A"), "M:2 B:B M:2 B:A > M:236 B:A");
	EXPECT_EQ(TOK("cl.C > 6B > 214AC"), "pre:perto B:C > M:6 B:B > M:214 B:AC");
	EXPECT_EQ(TOK("j.D, 5C"), "pre:no ar B:D , M:5 B:C");
	EXPECT_EQ(TOK("236236AC"), "M:236236 B:AC");
	EXPECT_EQ(TOK("[4]6A"), "H:4 M:6 B:A");
	EXPECT_EQ(TOK("2B x3"), "M:2 B:B x3");
	EXPECT_EQ(TOK("2A xx 623C"), "M:2 B:A > M:623 B:C");
	EXPECT_EQ(TOK("LP, HK -> 236HP"), "B:A , B:D > M:236 B:C");
	EXPECT_EQ(TOK("f.C > BC, run"), "pre:longe B:C > B:BC , L:corre");
	EXPECT_EQ(TOK("MAX: 2B > 214A"), "L:MAX txt:: M:2 B:B > M:214 B:A");
	EXPECT_EQ(TOK("2A → 236B"), "M:2 B:A > M:236 B:B");
}

// Trechos reais de combos da SuperCombo Wiki usados no app do KOF 2002.
static void test_supercombo()
{
	EXPECT_EQ(TOK("cr.B, cr.B >"), "pre:agachado B:B , pre:agachado B:B >");
	EXPECT_EQ(TOK("DM qcb db f + P {1 stock}"), "L:DM M:214 M:1 M:6 B:P dmg:1 stock");
	EXPECT_EQ(TOK("df + A (1) >"), "M:3 B:A hit:1 >");
	EXPECT_EQ(TOK("qcb + A {20%}"), "M:214 B:A dmg:20%");
	EXPECT_EQ(TOK("hcf + P,"), "M:41236 B:P ,");
	EXPECT_EQ(TOK("qcf qcf + AC > BCD {Max Mode + 1 stock}"), "M:236 M:236 B:AC > B:BCD dmg:Max Mode + 1 stock");
	EXPECT_EQ(TOK("run df + A, hj.C (Timing required.) {45%}"),
		"L:corre M:3 B:A , pre:hyper pulo B:C note:Timing required. dmg:45%");
	EXPECT_EQ(TOK("air qcf + K, P >> (Corner.) {25%}"), "L:no ar M:236 B:K , B:P >> note:Corner. dmg:25%");
	EXPECT_EQ(TOK("(S)DM qcb db f + K/BD"), "L:(S) L:DM M:214 M:1 M:6 B:K / B:BD");
	EXPECT_EQ(TOK("qcfx2+AC"), "M:236236 B:AC");
	EXPECT_EQ(TOK("2xqcf + A"), "M:236236 B:A");
	EXPECT_EQ(TOK("(db) f + A"), "H:1 M:6 B:A");
	EXPECT_EQ(TOK("cl.C (1) >> BC"), "pre:perto B:C hit:1 >> B:BC");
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

int main()
{
	test_numpad();
	test_supercombo();
	test_mirror();
	test_file();
	test_keypad();
	test_edit();
	std::printf("%d de %d verificações passaram\n", g_total - g_failed, g_total);
	return g_failed == 0 ? 0 : 1;
}
