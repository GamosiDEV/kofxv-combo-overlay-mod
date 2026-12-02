#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gamestate.hpp"

#include <cstdio>
#include <cstring>

namespace kofc_game {
namespace {

// Versão conferida: KOF XV 2.52.0 (cabeçalho do executável)
constexpr DWORD kTimeDateStamp = 0x6a7dc969;
constexpr DWORD kSizeOfImage = 0x58f4000;

constexpr uintptr_t kBattleManager = 0x51997d0; // RVA do ponteiro global
constexpr uintptr_t kCharaSlots = 0x18;
constexpr uintptr_t kCharaInternalId = 0x148;
constexpr uintptr_t kCharaPosX = 0xa0;
constexpr uintptr_t kComboVirtual = 0x13c0;
constexpr uintptr_t kIdIndexTable = 0xfe3b88;  // tabela de bytes do switch (função 0x140fe3960)
constexpr uintptr_t kIdTargetTable = 0xfe3a84; // tabela de saltos do mesmo switch

uintptr_t g_base = 0;
int g_supported = -1; // -1 = ainda não conferido

// Lê sem risco: um endereço inválido devolve false em vez de derrubar o jogo.
bool read_mem(uintptr_t address, void *out, size_t size)
{
	if (address < 0x10000) return false;
	SIZE_T got = 0;
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), out, size, &got) && got == size;
}
template <typename T> bool read_as(uintptr_t address, T &out) { return read_mem(address, &out, sizeof(T)); }

bool check_version()
{
	if (g_supported >= 0) return g_supported == 1;
	g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
	g_supported = 0;
	IMAGE_DOS_HEADER dos{};
	IMAGE_NT_HEADERS64 nt{};
	if (read_as(g_base, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE && read_as(g_base + dos.e_lfanew, nt) &&
		nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.TimeDateStamp == kTimeDateStamp && nt.OptionalHeader.SizeOfImage == kSizeOfImage)
		g_supported = 1;
	return g_supported == 1;
}

// Número interno -> ECharacterID, imitando o switch da função 0x140fe3960 do jogo.
int convert_id(int internal)
{
	if (internal == 0x116) return 0x38;
	if (internal > 0x116 || internal < -1) return 0;
	const int idx = internal + 1;
	if (idx > 0xca) return 0;
	uint8_t k = 0;
	int32_t rel = 0;
	if (!read_as(g_base + kIdIndexTable + idx, k) || !read_as(g_base + kIdTargetTable + 4u * k, rel)) return 0;
	uint8_t code[3] = {};
	if (!read_mem(g_base + static_cast<uintptr_t>(static_cast<intptr_t>(rel)), code, sizeof(code))) return 0;
	if (code[0] == 0xB0 && code[2] == 0xC3) return code[1]; // mov al, N; ret
	return 0;                                              // xor al, al; ret
}

// A função virtual dos hits devolve um ponteiro para o número. Formatos simples são decodificados aqui;
// os outros ficam desconhecidos (e os bytes vão para o log).
bool combo_offset(uintptr_t fn, int32_t &offset)
{
	uint8_t c[8] = {};
	if (!read_mem(fn, c, sizeof(c))) return false;
	if (c[0] == 0x48 && c[1] == 0x8D && c[2] == 0x81 && c[7] == 0xC3) { // lea rax, [rcx+disp32]; ret
		std::memcpy(&offset, c + 3, 4);
		return true;
	}
	if (c[0] == 0x48 && c[1] == 0x8D && c[2] == 0x41 && c[4] == 0xC3) { // lea rax, [rcx+disp8]; ret
		offset = static_cast<int8_t>(c[3]);
		return true;
	}
	return false;
}

uintptr_t chara_ptr(uintptr_t manager, int i)
{
	uintptr_t p = 0;
	return read_as(manager + kCharaSlots + 8u * static_cast<uintptr_t>(i), p) ? p : 0;
}

} // namespace

Snapshot read()
{
	Snapshot s;
	s.supported = check_version();
	if (!s.supported) return s;
	uintptr_t manager = 0;
	if (!read_as(g_base + kBattleManager, manager) || manager == 0) return s;
	const uintptr_t c[2] = {chara_ptr(manager, 0), chara_ptr(manager, 1)};
	if (c[0] == 0 || c[1] == 0) return s;
	s.in_battle = true;
	s.combo_known = true;
	for (int i = 0; i < 2; ++i) {
		int32_t internal = -1;
		if (read_as(c[i] + kCharaInternalId, internal)) {
			s.internal_id[i] = internal;
			s.chara_id[i] = convert_id(internal);
		}
		read_as(c[i] + kCharaPosX, s.x[i]);
		uintptr_t vt = 0, fn = 0;
		int32_t off = 0;
		int32_t hits = 0;
		if (read_as(c[i], vt) && read_as(vt + kComboVirtual, fn) && combo_offset(fn, off) && read_as(c[i] + static_cast<intptr_t>(off), hits))
			s.combo[i] = hits;
		else
			s.combo_known = false;
	}
	return s;
}

std::string diagnostics(const Snapshot &s)
{
	char buf[512];
	if (!s.supported) return "KOF Combos: versão do jogo não conferida; leitura da luta desligada.";
	uintptr_t manager = 0;
	read_as(g_base + kBattleManager, manager);
	std::string out;
	std::snprintf(buf, sizeof(buf), "KOF Combos jogo: gerente=%s luta=%d", manager ? "ok" : "nulo", s.in_battle ? 1 : 0);
	out = buf;
	for (int i = 0; i < 2 && manager; ++i) {
		const uintptr_t c = chara_ptr(manager, i);
		uintptr_t vt = 0, fn = 0;
		uint8_t code[24] = {};
		if (c) read_as(c, vt);
		if (vt) read_as(vt + kComboVirtual, fn);
		if (fn) read_mem(fn, code, sizeof(code));
		char hex[64] = {};
		for (int k = 0; k < 24; ++k) std::snprintf(hex + 2 * k, 3, "%02x", code[k]);
		std::snprintf(buf, sizeof(buf), " | P%d interno=%d id=%d x=%.1f vtable=+%llx funcHits=+%llx bytes=%s hits=%d", i + 1, s.internal_id[i],
			s.chara_id[i], static_cast<double>(s.x[i]), vt ? static_cast<unsigned long long>(vt - g_base) : 0ull,
			fn ? static_cast<unsigned long long>(fn - g_base) : 0ull, hex, s.combo[i]);
		out += buf;
	}
	return out;
}

} // namespace kofc_game
