// Leitura do estado da luta direto da memória do KOF XV (só leitura, nada é alterado).
//
// Caminho achado por engenharia reversa do executável 2.52.0 (veja research/NOTAS.md):
//   gerente da luta = *(base + 0x51997d0)
//   personagem[i]   = *(gerente + 0x18 + 8*i)       i = 0 (jogador 1) ou 1 (jogador 2)
//   número interno  = *(int32*)(personagem + 0x148) -> ECharacterID pela tabela do próprio jogo
//   posição X       = *(float*)(personagem + 0xa0)
//   hits do combo   = *(int32*)( *(personagem + 0x90) + 0x7ac )  (o que a função virtual +0x13c0 calcula)
// Só funciona na versão do jogo conferida; em outra versão fica desligado.
#pragma once

#include <cstdint>
#include <string>

namespace kofc_game {

struct Snapshot {
	bool supported = false; // versão do jogo conhecida
	bool in_battle = false; // gerente e os dois personagens existem
	int internal_id[2] = {-1, -1};
	int chara_id[2] = {0, 0}; // ECharacterID (0 = nenhum)
	float x[2] = {0.0f, 0.0f};
	bool combo_known = false;
	int combo[2] = {0, 0}; // hits dados por cada jogador
};

Snapshot read();

// Texto para o ReShade.log: ponteiros, a função virtual dos hits e os bytes dela (para a pesquisa).
std::string diagnostics(const Snapshot &s);

} // namespace kofc_game
