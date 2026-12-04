// Personagens do KOF XV: código do jogo (ECharacterID) -> nome usado no guia e na lista do overlay.
// Código portátil e testável.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace kofc {

// "KYO" para 7; nullptr fora da faixa 1..67.
const char *chara_code(int id);

// Associação código -> nome. O elenco base e os 22 DLCs vêm prontos (quase todos conferidos no jogo);
// um código sem nome a pessoa escolhe uma vez e fica salvo.
// O que a pessoa escolhe também corrige os prontos.
class CharaMap {
public:
	struct Result {
		std::string name;      // vazio = não sei quem é
		bool confirmed = false; // conferido no jogo ou escolhido pela pessoa
	};
	Result lookup(int id) const;
	void learn(const std::string &code, const std::string &name); // nome vazio = esquecer
	const std::vector<std::pair<std::string, std::string>> &learned() const { return learned_; }

	// ReShade.ini: "D07:Rock Howard|D01:Gato" (o ReShade usa vírgula para listas)
	std::string to_string() const;
	static CharaMap from_string(const std::string &text);

private:
	std::vector<std::pair<std::string, std::string>> learned_;
};

} // namespace kofc
