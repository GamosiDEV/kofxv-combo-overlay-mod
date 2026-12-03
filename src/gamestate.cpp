#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "gamestate.hpp"
#include "gamescan.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>

namespace kofc_game {
namespace {

// Lê sem risco: um endereço inválido devolve false em vez de derrubar o jogo.
bool read_mem(uintptr_t address, void *out, size_t size)
{
	if (address < 0x10000) return false;
	SIZE_T got = 0;
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), out, size, &got) && got == size;
}
template <typename T> bool read_as(uintptr_t address, T &out) { return read_mem(address, &out, sizeof(T)); }

// O executável do jogo em memória. Para a varredura, copia as seções de dados (.rdata/.data) uma vez;
// o código é lido direto (as funções que o módulo desmonta são poucas e pequenas).
class LiveImage : public kofc::Image {
public:
	uint64_t text_begin = 0, text_end = 0;
	std::vector<kofc::RegionImage::Region> data; // só preenchido durante a varredura

	bool read(uint64_t va, void *out, size_t n) const override { return read_mem(static_cast<uintptr_t>(va), out, n); }
	bool is_code(uint64_t va) const override { return va >= text_begin && va < text_end; }
	std::vector<uint64_t> find_data(const std::string &bytes) const override
	{
		std::vector<uint64_t> out;
		for (const auto &r : data) {
			const std::string_view hay(reinterpret_cast<const char *>(r.bytes.data()), r.bytes.size());
			for (size_t pos = hay.find(bytes); pos != std::string_view::npos; pos = hay.find(bytes, pos + 1)) out.push_back(r.va + pos);
		}
		return out;
	}

	// Seções do executável a partir dos cabeçalhos em memória
	bool load_sections(uintptr_t base, bool copy_data)
	{
		IMAGE_DOS_HEADER dos{};
		IMAGE_NT_HEADERS64 nt{};
		if (!read_as(base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || !read_as(base + dos.e_lfanew, nt) || nt.Signature != IMAGE_NT_SIGNATURE)
			return false;
		const uintptr_t first = base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
		for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
			IMAGE_SECTION_HEADER sec{};
			if (!read_as(first + i * sizeof(IMAGE_SECTION_HEADER), sec)) return false;
			char name[9] = {};
			std::memcpy(name, sec.Name, 8);
			const uint64_t va = base + sec.VirtualAddress, size = sec.Misc.VirtualSize;
			if (std::strcmp(name, ".text") == 0) {
				text_begin = va;
				text_end = va + size;
			} else if (copy_data && (std::strcmp(name, ".rdata") == 0 || std::strcmp(name, ".data") == 0)) {
				kofc::RegionImage::Region r{va, std::vector<uint8_t>(static_cast<size_t>(size)), false, true};
				// Copia em pedaços: uma página sem acesso só zera aquele pedaço
				for (size_t off = 0; off < r.bytes.size(); off += 0x10000) {
					const size_t n = std::min<size_t>(0x10000, r.bytes.size() - off);
					if (!read_mem(static_cast<uintptr_t>(va + off), r.bytes.data() + off, n)) std::memset(r.bytes.data() + off, 0, n);
				}
				data.push_back(std::move(r));
			}
		}
		return text_end > text_begin;
	}
};

LiveImage g_code;                 // leitura do código (sem cópias), para as funções virtuais e a conversão
kofc::GameOffsets g_off;          // o que a varredura achou
std::atomic<int> g_scan{0};       // 0 = ainda não, 1 = achou tudo, 2 = não achou
std::string g_scan_message;

// Funções virtuais do personagem, desmontadas uma vez por tabela virtual
struct VtInfo {
	bool combo = false, guard = false;
	uint32_t inner_vt = 0, combo_obj = 0, combo_count = 0;
	uint32_t guard_off = 0, guard_max_obj = 0, guard_max_off = 0;
};
std::map<uintptr_t, VtInfo> g_vtables;
std::map<int, int> g_ids; // número interno -> ECharacterID (pela função do jogo)

const VtInfo &vtable_info(uintptr_t vt)
{
	auto it = g_vtables.find(vt);
	if (it != g_vtables.end()) return it->second;
	VtInfo v;
	uint64_t fn = 0, inner = 0, gf = 0, gm = 0;
	if (read_as(vt + g_off.combo_vt, fn) && kofc::decode_combo_vfn(g_code, fn, v.inner_vt, v.combo_count) && read_as(vt + v.inner_vt, inner) &&
		kofc::decode_field_getter(g_code, inner, v.combo_obj))
		v.combo = true;
	if (read_as(vt + g_off.guard_vt, gf) && kofc::decode_guard(g_code, gf, v.guard_off) && read_as(vt + g_off.guard_max_vt, gm) &&
		kofc::decode_guard_max(g_code, gm, v.guard_max_obj, v.guard_max_off))
		v.guard = true;
	if (g_vtables.size() > 64) g_vtables.clear(); // não deveria haver tantas
	return g_vtables[vt] = v;
}

int convert_id(int internal)
{
	auto it = g_ids.find(internal);
	if (it != g_ids.end()) return it->second;
	const int id = kofc::convert_character(g_code, g_off.convert_va, internal);
	return g_ids[internal] = id < 0 ? 0 : id;
}

// Hits dados pelo jogador: o mesmo caminho da função virtual do jogo ([personagem + obj] + contagem)
bool read_combo(uintptr_t chara, const VtInfo &v, int &hits)
{
	if (!v.combo) return false;
	uintptr_t obj = 0;
	int32_t value = 0;
	if (!read_as(chara + v.combo_obj, obj)) return false;
	if (obj == 0) { // o jogo devolve ponteiro nulo -> 0 hits
		hits = 0;
		return true;
	}
	if (!read_as(obj + v.combo_count, value)) return false;
	hits = value;
	return true;
}

bool read_guard(uintptr_t chara, const VtInfo &v, int &cur, int &max)
{
	if (!v.guard) return false;
	uintptr_t obj = 0;
	int16_t value = 0;
	int32_t value_max = 0;
	if (!read_as(chara + v.guard_off, value) || !read_as(chara + v.guard_max_obj, obj)) return false;
	if (obj != 0 && !read_as(obj + v.guard_max_off, value_max)) return false;
	cur = value;
	max = obj != 0 ? value_max : 0;
	return true;
}

uintptr_t chara_ptr(uintptr_t manager, int i)
{
	uintptr_t p = 0;
	return read_as(manager + g_off.chara_slots + 8u * static_cast<uintptr_t>(i), p) ? p : 0;
}

// Sinais do jogo -> os bits deste módulo (os bits do jogo vêm da varredura)
uint32_t normalize(uint32_t raw)
{
	auto bit = [raw](uint32_t b, uint32_t flag) { return b < 32 && ((raw >> b) & 1u) ? flag : 0u; };
	return bit(g_off.counter_bit, kCounter) | bit(g_off.punish_bit, kPunish) | bit(g_off.super_cancel_bit, kSuperCancel) |
		bit(g_off.advanced_cancel_bit, kAdvancedCancel) | bit(g_off.climax_cancel_bit, kClimaxCancel);
}

// ---------------------------------------------------------------- vigia rápida (e varredura, no começo)

std::atomic<uint32_t> g_seen[2] = {{0}, {0}};
std::atomic<bool> g_stop{false};
bool g_started = false;
HMODULE g_self = nullptr;
HANDLE g_thread = nullptr;

void latch_flags()
{
	uintptr_t manager = 0;
	if (!read_as(static_cast<uintptr_t>(g_off.manager_va), manager) || manager == 0) return;
	for (int i = 0; i < 2; ++i) {
		uint8_t number = 0xFF;
		uint32_t flags = 0;
		const uintptr_t info = manager + g_off.info_base + 8u * static_cast<uintptr_t>(i);
		if (read_as(info, number) && number <= 1 && read_as(info + g_off.flags_off, flags) && flags != 0) g_seen[number].fetch_or(flags);
	}
}

DWORD WINAPI watch_thread(LPVOID)
{
	// Primeiro acha os pontos pelo formato do código (alguns centésimos de segundo), fora do quadro do jogo
	{
		LiveImage img;
		const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
		kofc::GameOffsets off;
		if (img.load_sections(base, true)) off = kofc::scan_game(img);
		else off.error = "cabeçalhos do executável";
		char buf[256];
		if (off.ok) {
			g_off = off;
			std::snprintf(buf, sizeof(buf), "Leitura da luta: pontos achados pelo formato do código (gerente +%llx, bloco +%x, personagens +%x, hits vt +%x, guarda vt +%x/+%x, id +%x, X +%x).",
				static_cast<unsigned long long>(off.manager_va - base), off.info_base, off.chara_slots, off.combo_vt, off.guard_vt, off.guard_max_vt,
				off.internal_id, off.pos_x);
		} else {
			std::snprintf(buf, sizeof(buf), "Leitura da luta desligada: não achei no executável o ponto \"%s\" (o jogo pode ter mudado).", off.error.c_str());
		}
		g_scan_message = buf;
		g_scan.store(off.ok ? 1 : 2);
	}
	while (g_scan.load() == 1 && !g_stop.load()) {
		latch_flags();
		Sleep(1);
	}
	// A thread segurou uma referência ao addon: solta aqui, já fora do código dele
	FreeLibraryAndExitThread(g_self, 0);
}

} // namespace

void start_watch()
{
	if (g_started) return;
	g_started = true;
	if (!g_code.load_sections(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), false)) {
		g_scan_message = "Leitura da luta desligada: não consegui ler o executável do jogo.";
		g_scan.store(2);
		return;
	}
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
		WaitForSingleObject(g_thread, 5000);
		CloseHandle(g_thread);
		g_thread = nullptr;
	}
}

std::string scan_status() { return g_scan.load() == 0 ? std::string() : g_scan_message; }

Snapshot read()
{
	Snapshot s;
	s.supported = g_scan.load() == 1;
	if (!s.supported) return s;
	uintptr_t manager = 0;
	if (!read_as(static_cast<uintptr_t>(g_off.manager_va), manager) || manager == 0) return s;
	const uintptr_t c[2] = {chara_ptr(manager, 0), chara_ptr(manager, 1)};
	if (c[0] == 0 || c[1] == 0) return s;
	s.in_battle = true;
	s.combo_known = s.guard_known = true;
	for (int i = 0; i < 2; ++i) {
		int32_t internal = -1;
		if (read_as(c[i] + g_off.internal_id, internal)) {
			s.internal_id[i] = internal;
			s.chara_id[i] = convert_id(internal);
		}
		read_as(c[i] + g_off.pos_x, s.x[i]);
		uintptr_t vt = 0;
		const VtInfo none;
		const VtInfo &v = read_as(c[i], vt) ? vtable_info(vt) : none;
		if (!read_combo(c[i], v, s.combo[i])) s.combo_known = false;
		if (!read_guard(c[i], v, s.guard[i], s.guard_max[i])) s.guard_known = false;
	}
	// Sinais: cada bloco diz de qual jogador é (byte +0); a vigia rápida guarda os que ligaram entre as leituras
	s.flags_known = true;
	for (int i = 0; i < 2; ++i) {
		uint8_t number = 0xFF;
		uint32_t flags = 0;
		const uintptr_t info = manager + g_off.info_base + 8u * static_cast<uintptr_t>(i);
		if (!read_as(info, number) || !read_as(info + g_off.flags_off, flags) || number > 1) {
			s.flags_known = false;
			continue;
		}
		s.flags[number] = normalize(flags);
	}
	for (int i = 0; i < 2; ++i) s.flags_seen[i] = normalize(g_seen[i].exchange(0)) | s.flags[i];
	return s;
}

std::string diagnostics(const Snapshot &s)
{
	char buf[512];
	if (!s.supported) return "KOF Combos: " + (scan_status().empty() ? std::string("procurando os pontos da luta...") : scan_status());
	std::string out = "KOF Combos jogo: luta=" + std::to_string(s.in_battle ? 1 : 0);
	for (int i = 0; i < 2; ++i) {
		std::snprintf(buf, sizeof(buf), " | P%d interno=%d id=%d x=%.1f hits=%d (conhecido=%d) guarda=%d/%d", i + 1, s.internal_id[i], s.chara_id[i],
			static_cast<double>(s.x[i]), s.combo[i], s.combo_known ? 1 : 0, s.guard[i], s.guard_max[i]);
		out += buf;
	}
	return out;
}

} // namespace kofc_game
