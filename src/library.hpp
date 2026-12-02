// Biblioteca de combos que o overlay mostra: os seus (kof-combos.txt) e os do guia (kof-guia.txt),
// juntos por personagem, com as categorias de barras para trocar rápido.
// Código portátil e testável.
#pragma once

#include "combofile.hpp"

#include <string>
#include <vector>

namespace kofc {

struct LibraryCombo {
	const Combo *combo;
	bool from_guide; // os do guia não são editados pelo overlay
};

struct LibraryCharacter {
	std::string name;
	std::vector<LibraryCombo> combos; // os seus primeiro, depois os do guia
};

// Junta os dois arquivos; personagens com o mesmo nome (sem diferenciar maiúsculas) viram um só.
std::vector<LibraryCharacter> build_library(const ComboFile &mine, const ComboFile *guide);

// "Sem barra", "½ barra", "1 barra", "1,5 barras"..., "Inícios", "Finais" ou "Custo não informado"
std::string category_of(const Combo &combo);
// Categorias que existem no personagem, na ordem para trocar: barras crescentes, depois as outras.
std::vector<std::string> categories_of(const LibraryCharacter &character);
// Índices dos combos da categoria ("" = todos).
std::vector<size_t> filter_combos(const LibraryCharacter &character, const std::string &category);

// "Como executar": a notação quebrada nos conectores, com a instrução de cada parte.
struct HowToStep {
	std::string instruction; // "Comece com", "Cancele em", "Ligue com", "Continue com", "Emende"
	std::string notation;    // "236A"
};
std::vector<HowToStep> how_to_steps(const std::string &notation);

} // namespace kofc
