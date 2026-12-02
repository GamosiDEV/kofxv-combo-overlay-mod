// Leitura do arquivo de combos (texto simples, editável no Bloco de Notas).
//
//   # comentário
//   [Kyo Kusanagi]
//   Nome do combo: 2B 2A > 236A | observação opcional
//
// Código portátil: não depende de Windows, ReShade nem ImGui.
#pragma once

#include "notation.hpp"

#include <string>
#include <vector>

namespace kofc {

// Parte variável do combo: "$1" na notação é trocado pela opção escolhida (ex.: o início do combo).
struct Variation {
	std::string label; // "Início do combo"
	struct Option {
		std::string notation, note;
	};
	std::vector<Option> options;
};

struct ComboStep {
	std::string notation, text; // "236D", "75 Shiki Kai forte"
};

struct Combo {
	std::string name;       // "Combo de canto"
	std::string notation;   // como foi escrito no arquivo (pode ter $1, $2... das variações)
	std::string note;       // texto depois do "|", pode ser vazio
	std::vector<Token> tokens; // da notação com a 1ª opção de cada variação
	int line = 0;           // linha no arquivo (começa em 1)
	std::string raw;        // a linha inteira, sem espaços nas pontas (para conferir antes de editar)

	// Informações opcionais, das linhas "@chave: valor" logo abaixo do combo
	double cost = -1.0;     // barras (0, 0,5, 1...); menor que 0 = não informado
	std::string kind;       // "início", "final" ou vazio
	std::string position, damage, group, tip;
	std::vector<std::string> notes;
	std::vector<ComboStep> steps;
	std::vector<Variation> variations;
};

struct Character {
	std::string name;
	std::vector<Combo> combos;
};

struct Problem {
	int line;
	std::string message; // em português, para mostrar na tela
};

struct ComboFile {
	std::vector<Character> characters;
	std::vector<Problem> problems;
};

// Lê o conteúdo do arquivo. Aceita UTF-8 (com ou sem BOM) e o "ANSI" do Bloco de Notas antigo (Windows-1252).
ComboFile parse_combo_file(const std::string &bytes);

// Converte para UTF-8 válido; textos que já são UTF-8 voltam iguais.
std::string to_utf8(const std::string &bytes);

// Notação com as opções escolhidas no lugar de $1, $2... (selection[i] = opção da variação i; faltando = 1ª).
std::string resolve_notation(const Combo &combo, const std::vector<int> &selection);

// "0" -> 0; "0,5" e "½" -> 0.5; "1.5 barras" -> 1.5; vazio ou inválido -> -1
double parse_cost(const std::string &text);

// ---- Edição pelo overlay. Mantém comentários, BOM e quebras de linha (\r\n ou \n) do arquivo.

// Devolve uma mensagem em português se algo impede gravar o combo; vazio se está tudo certo.
std::string validate_combo(const std::string &character, const std::string &name, const std::string &notation, const std::string &note);

// "Nome: notação | nota"
std::string format_combo_line(const std::string &name, const std::string &notation, const std::string &note);

struct EditResult {
	bool ok = false;
	std::string bytes;  // conteúdo novo do arquivo, pronto para gravar
	std::string error;  // mensagem em português quando ok == false
	int line = 0;       // linha do combo depois da edição (0 quando apagou)
};

// Põe o combo depois do último combo do personagem; cria "[Personagem]" no fim se ele não existir.
EditResult add_combo(const std::string &bytes, const std::string &character, const std::string &combo_line);
// Trocam ou apagam a linha só se ela ainda for igual a expected_old (o arquivo pode ter mudado por fora).
// Apagar também tira as linhas "@..." do combo.
EditResult replace_combo(const std::string &bytes, int line, const std::string &expected_old, const std::string &combo_line);
EditResult remove_combo(const std::string &bytes, int line, const std::string &expected_old);

} // namespace kofc
