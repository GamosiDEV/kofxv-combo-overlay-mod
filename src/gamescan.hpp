// Acha no executável do KOF XV, pelo formato do código, os pontos que o addon lê (fase 6: aguentar patches).
//
// Caminho: as funções da tela da luta têm nome (tabelas de funções nativas da Unreal: pares nome -> função).
// A partir de IsCounterDamaged, IsPunish, GetCombo, GetGuard, GetCharacterID e GetPlayerActorLocation, o
// módulo desmonta as poucas instruções de cada uma (formas fixas, como "mov rax,[rip+X]; ret") e tira delas
// os endereços e deslocamentos. As funções virtuais do personagem são desmontadas do objeto em tempo real.
// Código portátil (sem Windows): testado contra o executável de verdade e contra trechos de bytes.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace kofc {

// Memória da imagem do jogo: leitura por endereço e busca de bytes nas seções de dados.
class Image {
public:
	virtual ~Image() = default;
	virtual bool read(uint64_t va, void *out, size_t n) const = 0;
	virtual std::vector<uint64_t> find_data(const std::string &bytes) const = 0; // .rdata e .data
	virtual bool is_code(uint64_t va) const = 0;                                 // dentro do .text
	template <typename T> bool get(uint64_t va, T &out) const { return read(va, &out, sizeof(T)); }
};

// Imagem montada a partir de pedaços (para os testes e para o addon, que copia as seções de dados)
class RegionImage : public Image {
public:
	struct Region {
		uint64_t va;
		std::vector<uint8_t> bytes;
		bool code;
		bool data;
	};
	std::vector<Region> regions;
	bool read(uint64_t va, void *out, size_t n) const override;
	std::vector<uint64_t> find_data(const std::string &bytes) const override;
	bool is_code(uint64_t va) const override;
	// Lê um executável PE do disco (para os testes)
	static bool from_file(const std::string &path, RegionImage &out, uint64_t &base);
};

struct GameOffsets {
	bool ok = false;
	std::string error;    // o que não foi achado
	uint64_t manager_va = 0;   // ponteiro global do gerente da luta
	uint32_t info_base = 0;    // gerente + info_base + 8*lado: bloco do jogador (byte 0 = número)
	uint32_t flags_off = 0;    // sinais no bloco do jogador
	uint32_t counter_bit = 0, punish_bit = 0;
	// Cancelamentos (opcionais: 32 = não achado, a leitura deles fica desligada)
	uint32_t super_cancel_bit = 32, advanced_cancel_bit = 32, climax_cancel_bit = 32;
	uint32_t chara_slots = 0;  // personagem[n] = *(gerente + chara_slots + 8*n)
	uint32_t combo_vt = 0;     // função virtual dos hits
	uint32_t guard_vt = 0, guard_max_vt = 0;
	uint32_t internal_id = 0;  // número interno do personagem
	uint64_t convert_va = 0;   // função do jogo: número interno -> ECharacterID
	uint32_t pos_x = 0;        // posição X do personagem
};

GameOffsets scan_game(const Image &img);

// Funções virtuais do personagem (desmontadas do objeto em tempo real)
bool decode_combo_vfn(const Image &img, uint64_t fn, uint32_t &inner_vt, uint32_t &count_off); // hits: [[obj+inner]...]+count
bool decode_field_getter(const Image &img, uint64_t fn, uint32_t &off);                         // mov rax,[rcx+off]; ret
bool decode_guard(const Image &img, uint64_t fn, uint32_t &off);                                 // movsx eax, word [rcx+off]; ret
bool decode_guard_max(const Image &img, uint64_t fn, uint32_t &obj, uint32_t &off);              // [[rcx+obj]+off]

// Executa a função de conversão do jogo (só as instruções que ela usa). -1 = não deu para executar.
int convert_character(const Image &img, uint64_t convert_va, int internal);

} // namespace kofc
