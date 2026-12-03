// Leitura do estado da luta direto da memória do KOF XV (só leitura, nada é alterado).
//
// Os pontos abaixo (valores da versão 2.52.0) são achados ao abrir o jogo pelo formato do código (gamescan.*),
// então um patch que só mova as coisas de lugar não quebra a leitura. Caminho (veja research/NOTAS.md):
//   gerente da luta = *(base + 0x51997d0)
//   personagem[i]   = *(gerente + 0x18 + 8*i)       i = 0 (jogador 1) ou 1 (jogador 2)
//   número interno  = *(int32*)(personagem + 0x148) -> ECharacterID pela tabela do próprio jogo
//   posição X       = *(float*)(personagem + 0xa0)
//   hits do combo   = *(int32*)( *(personagem + 0x90) + 0x7ac )  (o que a função virtual +0x13c0 calcula)
//   sinais da tela  = *(uint32*)(gerente + 0x6B4E0 + 8*i + 4)   (o byte +0 é o número do jogador)
//                     bit 0 contra-ataque, 1 crítico, 2 quebra de guarda, 3 atordoado, 4 super cancel,
//                     5 advanced cancel, 6 climax cancel, 7 reversal, 8 punição (funções Is* de UBattleHudValueGetter)
//   guarda          = *(int16*)(personagem + 0x74a) / *(int32*)( *(personagem + 0x410) + 0x28 )  (virtuais +0x1150 / +0x1168)
// Se a varredura não achar algum ponto, a leitura fica desligada e scan_status() diz qual.
#pragma once

#include <cstdint>
#include <string>

namespace kofc_game {

struct Snapshot {
	bool supported = false; // a varredura achou os pontos da luta
	bool in_battle = false; // gerente e os dois personagens existem
	int internal_id[2] = {-1, -1};
	int chara_id[2] = {0, 0}; // ECharacterID (0 = nenhum)
	float x[2] = {0.0f, 0.0f};
	bool combo_known = false;
	int combo[2] = {0, 0}; // hits dados por cada jogador
	bool flags_known = false;
	uint32_t flags[2] = {0, 0};      // sinais que a tela da luta usa (veja os bits acima), agora
	uint32_t flags_seen[2] = {0, 0}; // sinais que ligaram desde a leitura anterior (vigia rápida)
	bool guard_known = false;
	int guard[2] = {0, 0}, guard_max[2] = {0, 0}; // guarda de cada jogador (cai quando defende)
};

enum Flag : uint32_t {
	kCounter = 1u << 0,
	kCritical = 1u << 1,
	kGuardCrash = 1u << 2,
	kStun = 1u << 3,
	kSuperCancel = 1u << 4,
	kAdvancedCancel = 1u << 5,
	kClimaxCancel = 1u << 6,
	kReversal = 1u << 7,
	kPunish = 1u << 8,
};
constexpr uint32_t kAnyCancel = kSuperCancel | kAdvancedCancel | kClimaxCancel;

Snapshot read();

// Vigia rápida dos sinais: o jogo liga "contra-ataque"/"punição" por pouco tempo, entre uma leitura
// por quadro e outra. Uma thread só de leitura olha cerca de mil vezes por segundo e guarda o que ligar.
// start_watch: no primeiro quadro. stop_watch: no AddonUninit (antes do ReShade descarregar o addon).
void start_watch();
void stop_watch();
// Resultado da varredura, para o log e o menu ("" = ainda procurando)
std::string scan_status();

// Texto para o ReShade.log: ponteiros, a função virtual dos hits e os bytes dela (para a pesquisa).
std::string diagnostics(const Snapshot &s);

} // namespace kofc_game
