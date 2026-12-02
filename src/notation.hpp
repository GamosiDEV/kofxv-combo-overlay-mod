// Leitura da notação de combos (numérica do KOF XV e abreviações da SuperCombo Wiki).
// Código portátil: não depende de Windows, ReShade nem ImGui, para poder ser testado no Linux.
#pragma once

#include <string>
#include <vector>

namespace kofc {

enum class TokenKind {
	Motion,      // direções no teclado numérico, ex.: "236" (meia-lua para frente), "5" (neutro)
	Hold,        // segurar uma direção (golpe de carga), ex.: "[4]" ou "(db)"
	Buttons,     // botões apertados juntos, ex.: "A", "AC", "P" (qualquer soco), "K" (qualquer chute)
	Prefix,      // posição antes do golpe: perto, longe, agachado, no ar...
	Link,        // ","   próximo golpe depois que o anterior termina
	Cancel,      // ">"   cancela o golpe anterior
	SuperCancel, // ">>"  cancelamento de super / MAX
	Chain,       // "~"   continuação do mesmo golpe
	Or,          // "/"   um ou outro
	Plus,        // "+"   junto / em seguida
	Repeat,      // "x3"  repetir
	HitCount,    // "(1)" cancelar até este acerto
	Damage,      // "{40%}" dano ou barras gastas
	Label,       // palavra-chave curta: corre, no ar, DM, MAX, EX...
	Note,        // observação em texto entre parênteses
	Text,        // qualquer outra coisa, mostrada como está
};

struct Token {
	TokenKind kind;
	std::string text; // dígitos para Motion/Hold, letras para Buttons, texto a mostrar nos outros casos
};

// Quebra uma linha de notação em partes que o overlay sabe desenhar.
std::vector<Token> tokenize(const std::string &notation);

// Espelha as direções para quem está do lado direito da tela (1<->3, 4<->6, 7<->9).
std::string mirror_digits(const std::string &digits);

// Representação curta, usada nos testes: "M:236 B:A".
std::string describe(const std::vector<Token> &tokens);

// ---- Teclado clicável do editor: monta a notação peça por peça, com os espaços no lugar certo.
enum class PieceKind {
	Direction, // "2", "236", "[4]"  (encosta em direções e prefixos: "j.236")
	Button,    // "A", "C"           (encosta na direção: "236A"; botão + botão = juntos: "AC")
	Connector, // ",", ">", ">>", "~"
	Prefix,    // "cl.", "j."...
	Other,     // "(1)" e afins, sempre separado por espaço
};
std::string append_piece(const std::string &notation, const std::string &piece, PieceKind kind);
// Apaga a última peça: um botão, uma direção, um conector, um prefixo, um "[4]" ou um "(...)".
std::string remove_last_piece(const std::string &notation);

} // namespace kofc
