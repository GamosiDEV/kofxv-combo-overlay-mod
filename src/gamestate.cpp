#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gamestate.hpp"

#include <atomic>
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
// A função dos hits (+0x13c0) faz: p = virtual +0xc20 (que devolve *(personagem + 0x90)); devolve p + 0x7ac.
constexpr uintptr_t kComboFunction = 0x10adde0;  // RVA esperado em vtable +0x13c0
constexpr uintptr_t kComboInner = 0xc20;
constexpr uintptr_t kComboInnerFunction = 0xe65cd0; // RVA esperado em vtable +0xc20 (mov rax, [rcx+0x90]; ret)
constexpr uintptr_t kComboObject = 0x90;
constexpr uintptr_t kComboCount = 0x7ac;
// Sinais da tela da luta (IsCounterDamaged, IsPunish... de UBattleHudValueGetter): gerente + 0x6B4E0 + 8*i
constexpr uintptr_t kPlayerInfo = 0x6B4E0;
constexpr uintptr_t kPlayerFlags = 4;
// Guarda (GetGuard): atual = virtual +0x1150 (movsx eax, word [rcx+0x74a]); máxima = virtual +0x1168 ([[rcx+0x410]+0x28])
constexpr uintptr_t kGuardVirtual = 0x1150, kGuardFunction = 0x10ac430;
constexpr uintptr_t kGuardMaxVirtual = 0x1168, kGuardMaxFunction = 0x10ac950;
constexpr uintptr_t kGuardValue = 0x74a, kGuardMaxObject = 0x410, kGuardMaxValue = 0x28;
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

// Hits dados pelo jogador: o mesmo que a função virtual +0x13c0 do jogo calcula. Só confia se a tabela
// virtual do personagem aponta para as funções conferidas no executável.
bool read_combo(uintptr_t chara, int &hits)
{
	uintptr_t vt = 0, fn = 0, inner = 0, obj = 0;
	int32_t value = 0;
	if (!read_as(chara, vt) || !read_as(vt + kComboVirtual, fn) || !read_as(vt + kComboInner, inner)) return false;
	if (fn != g_base + kComboFunction || inner != g_base + kComboInnerFunction) return false;
	if (!read_as(chara + kComboObject, obj)) return false;
	if (obj == 0) { // o jogo devolve ponteiro nulo -> 0 hits
		hits = 0;
		return true;
	}
	if (!read_as(obj + kComboCount, value)) return false;
	hits = value;
	return true;
}

// Guarda atual e máxima, só se a tabela virtual aponta para as funções conferidas
bool read_guard(uintptr_t chara, int &cur, int &max)
{
	uintptr_t vt = 0, fn = 0, fn_max = 0, obj = 0;
	int16_t value = 0;
	int32_t value_max = 0;
	if (!read_as(chara, vt) || !read_as(vt + kGuardVirtual, fn) || !read_as(vt + kGuardMaxVirtual, fn_max)) return false;
	if (fn != g_base + kGuardFunction || fn_max != g_base + kGuardMaxFunction) return false;
	if (!read_as(chara + kGuardValue, value) || !read_as(chara + kGuardMaxObject, obj)) return false;
	if (obj != 0 && !read_as(obj + kGuardMaxValue, value_max)) return false;
	cur = value;
	max = obj != 0 ? value_max : 0;
	return true;
}

uintptr_t chara_ptr(uintptr_t manager, int i)
{
	uintptr_t p = 0;
	return read_as(manager + kCharaSlots + 8u * static_cast<uintptr_t>(i), p) ? p : 0;
}

// Vigia rápida
std::atomic<uint32_t> g_seen[2] = {{0}, {0}};
std::atomic<bool> g_stop{false};
bool g_started = false;
HMODULE g_self = nullptr;
HANDLE g_thread = nullptr;

void latch_flags()
{
	uintptr_t manager = 0;
	if (!read_as(g_base + kBattleManager, manager) || manager == 0) return;
	for (int i = 0; i < 2; ++i) {
		uint8_t number = 0xFF;
		uint32_t flags = 0;
		const uintptr_t info = manager + kPlayerInfo + 8u * static_cast<uintptr_t>(i);
		if (read_as(info, number) && number <= 1 && read_as(info + kPlayerFlags, flags) && flags != 0) g_seen[number].fetch_or(flags);
	}
}

DWORD WINAPI watch_thread(LPVOID)
{
	while (!g_stop.load()) {
		latch_flags();
		Sleep(1);
	}
	// A thread segurou uma referência ao addon: solta aqui, já fora do código dele
	FreeLibraryAndExitThread(g_self, 0);
}

} // namespace

void start_watch()
{
	if (g_started || !check_version()) return;
	g_started = true;
	// Referência extra ao addon: ele não sai da memória enquanto a thread roda
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&watch_thread), &g_self)) return;
	g_thread = CreateThread(nullptr, 0, watch_thread, nullptr, 0, nullptr);
	if (g_thread == nullptr) FreeLibrary(g_self);
}

// Chamada no AddonUninit (fora do DllMain): espera a thread sair e soltar a referência, para o ReShade
// conseguir descarregar o addon de verdade (e carregar de novo do zero, se for o caso).
void stop_watch()
{
	g_stop.store(true);
	if (g_thread != nullptr) {
		WaitForSingleObject(g_thread, 2000);
		CloseHandle(g_thread);
		g_thread = nullptr;
	}
}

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
		if (!read_combo(c[i], s.combo[i])) s.combo_known = false;
	}
	s.guard_known = read_guard(c[0], s.guard[0], s.guard_max[0]) && read_guard(c[1], s.guard[1], s.guard_max[1]);
	// Sinais: cada bloco diz de qual jogador é (byte +0)
	s.flags_known = true;
	for (int i = 0; i < 2; ++i) {
		uint8_t number = 0xFF;
		uint32_t flags = 0;
		const uintptr_t info = manager + kPlayerInfo + 8u * static_cast<uintptr_t>(i);
		if (!read_as(info, number) || !read_as(info + kPlayerFlags, flags) || number > 1) {
			s.flags_known = false;
			continue;
		}
		s.flags[number] = flags;
	}
	for (int i = 0; i < 2; ++i) s.flags_seen[i] = g_seen[i].exchange(0) | s.flags[i];
	return s;
}

std::string diagnostics(const Snapshot &s)
{
	char buf[640];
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
		std::snprintf(buf, sizeof(buf), " | P%d interno=%d id=%d x=%.1f hitsConferido=%d vtable=+%llx funcHits=+%llx bytes=%s hits=%d", i + 1,
			s.internal_id[i], s.chara_id[i], static_cast<double>(s.x[i]), s.combo_known ? 1 : 0, vt ? static_cast<unsigned long long>(vt - g_base) : 0ull,
			fn ? static_cast<unsigned long long>(fn - g_base) : 0ull, hex, s.combo[i]);
		out += buf;
	}
	return out;
}

} // namespace kofc_game
