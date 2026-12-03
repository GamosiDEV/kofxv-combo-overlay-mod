#include "gamescan.hpp"

#include <cstring>
#include <fstream>
#include <string_view>

namespace kofc {

// ---------------------------------------------------------------- imagem por pedaços

bool RegionImage::read(uint64_t va, void *out, size_t n) const
{
	for (const Region &r : regions)
		if (va >= r.va && va + n <= r.va + r.bytes.size()) {
			std::memcpy(out, r.bytes.data() + (va - r.va), n);
			return true;
		}
	return false;
}

std::vector<uint64_t> RegionImage::find_data(const std::string &bytes) const
{
	std::vector<uint64_t> out;
	if (bytes.empty()) return out;
	for (const Region &r : regions) {
		if (!r.data) continue;
		const std::string_view hay(reinterpret_cast<const char *>(r.bytes.data()), r.bytes.size());
		for (size_t pos = hay.find(bytes); pos != std::string_view::npos; pos = hay.find(bytes, pos + 1)) out.push_back(r.va + pos);
	}
	return out;
}

bool RegionImage::is_code(uint64_t va) const
{
	for (const Region &r : regions)
		if (r.code && va >= r.va && va < r.va + r.bytes.size()) return true;
	return false;
}

bool RegionImage::from_file(const std::string &path, RegionImage &out, uint64_t &base)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	auto u16 = [&](size_t o) { return o + 2 <= file.size() ? static_cast<uint32_t>(file[o] | file[o + 1] << 8) : 0u; };
	auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= file.size()) std::memcpy(&v, &file[o], 4); return v; };
	if (u16(0) != 0x5A4D) return false;
	const size_t pe = u32(0x3c);
	if (u32(pe) != 0x4550) return false;
	const uint32_t nsec = u16(pe + 6), optsz = u16(pe + 20);
	if (pe + 24 + 32 > file.size()) return false;
	std::memcpy(&base, &file[pe + 24 + 24], 8);
	out.regions.clear();
	for (uint32_t i = 0; i < nsec; ++i) {
		const size_t o = pe + 24 + optsz + 40u * i;
		if (o + 40 > file.size()) return false;
		const std::string name(reinterpret_cast<const char *>(&file[o]), strnlen(reinterpret_cast<const char *>(&file[o]), 8));
		const uint32_t vsize = u32(o + 8), va = u32(o + 12), rsize = u32(o + 16), raw = u32(o + 20);
		Region r;
		r.va = base + va;
		const size_t n = std::min<size_t>(rsize, file.size() > raw ? file.size() - raw : 0);
		r.bytes.assign(file.begin() + raw, file.begin() + raw + n);
		if (r.bytes.size() < vsize) r.bytes.resize(vsize, 0);
		r.code = name == ".text";
		r.data = name == ".rdata" || name == ".data";
		out.regions.push_back(std::move(r));
	}
	return true;
}

namespace {

std::vector<uint8_t> bytes_at(const Image &img, uint64_t va, size_t n)
{
	std::vector<uint8_t> b(n);
	while (n > 0 && !img.read(va, b.data(), n)) b.resize(--n); // perto do fim de uma seção
	return b;
}

int32_t rd32(const uint8_t *p)
{
	int32_t v;
	std::memcpy(&v, p, 4);
	return v;
}

bool match(const std::vector<uint8_t> &b, size_t at, std::initializer_list<int> pattern) // -1 = qualquer byte
{
	if (at + pattern.size() > b.size()) return false;
	size_t i = at;
	for (int p : pattern) {
		if (p >= 0 && b[i] != static_cast<uint8_t>(p)) return false;
		++i;
	}
	return true;
}

// Alvos de "call rel32" no começo da função, na ordem (só alvos alinhados a 16 dentro do código)
std::vector<uint64_t> call_targets(const Image &img, uint64_t fn, size_t n)
{
	std::vector<uint64_t> out;
	const std::vector<uint8_t> b = bytes_at(img, fn, n);
	for (size_t i = 0; i + 5 <= b.size(); ++i) {
		if (b[i] != 0xE8) continue;
		const uint64_t t = fn + i + 5 + static_cast<int64_t>(rd32(&b[i + 1]));
		if (t % 16 == 0 && img.is_code(t)) {
			out.push_back(t);
			i += 4;
		}
	}
	return out;
}

// Primeiro "jmp rel32" no começo da função (0 = nenhum)
uint64_t first_jump(const Image &img, uint64_t fn, size_t n)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, n);
	for (size_t i = 0; i + 5 <= b.size(); ++i)
		if (b[i] == 0xE9) {
			const uint64_t t = fn + i + 5 + static_cast<int64_t>(rd32(&b[i + 1]));
			if (img.is_code(t)) return t;
		}
	return 0;
}

// Chamada ou salto por tabela virtual: call [rax/rdx+imm32] (FF 90/92) ou jmp [rdx+imm32] (FF A2, com ou sem 48)
bool find_vcall(const Image &img, uint64_t fn, size_t n, uint32_t &off)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, n);
	for (size_t i = 0; i + 6 <= b.size(); ++i)
		if (b[i] == 0xFF && (b[i + 1] == 0x90 || b[i + 1] == 0x92 || b[i + 1] == 0xA2)) {
			off = static_cast<uint32_t>(rd32(&b[i + 2]));
			return off > 0 && off < 0x10000 && off % 8 == 0;
		}
	return false;
}

// Funções da tela da luta pelo nome: devolve as funções exec das tabelas de funções nativas
std::vector<uint64_t> find_execs(const Image &img, const std::string &name)
{
	std::vector<uint64_t> out;
	for (uint64_t s : img.find_data(name + std::string(1, '\0'))) {
		uint8_t before = 1;
		if (!img.get(s - 1, before) || before != 0) continue; // começo do texto
		std::string ptr(8, '\0');
		std::memcpy(&ptr[0], &s, 8);
		for (uint64_t p : img.find_data(ptr)) {
			uint64_t exec = 0;
			if (img.get(p + 8, exec) && img.is_code(exec)) out.push_back(exec);
		}
	}
	return out;
}

// A implementação chamada pela exec: os alvos que aparecem uma vez só (os outros são do leitor de parâmetros)
std::vector<uint64_t> impl_candidates(const Image &img, const std::string &name)
{
	std::vector<uint64_t> out;
	for (uint64_t exec : find_execs(img, name)) {
		const std::vector<uint64_t> calls = call_targets(img, exec, 0x300); // a exec lê os parâmetros antes de chamar
		for (uint64_t t : calls) {
			size_t n = 0;
			for (uint64_t u : calls) n += u == t;
			if (n == 1) out.push_back(t);
		}
	}
	return out;
}

// mov rax,[rip+X]; ret
bool decode_global(const Image &img, uint64_t fn, uint64_t &va)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 8);
	if (!match(b, 0, {0x48, 0x8B, 0x05, -1, -1, -1, -1, 0xC3})) return false;
	va = fn + 7 + static_cast<int64_t>(rd32(&b[3]));
	return true;
}

// movzx eax,dl; add rax,imm32; lea rax,[rcx+rax*8]; ret
bool decode_info(const Image &img, uint64_t fn, uint32_t &base)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 14);
	if (!match(b, 0, {0x0F, 0xB6, 0xC2, 0x48, 0x05, -1, -1, -1, -1, 0x48, 0x8D, 0x04, 0xC1, 0xC3})) return false;
	base = static_cast<uint32_t>(rd32(&b[5])) * 8u;
	return true;
}

// Um bit do campo de sinais: movzx eax,byte [rcx+d]; and al,1 | mov eax,[rcx+d]; shr eax,(1|n); and al,1
bool decode_flag(const Image &img, uint64_t fn, uint32_t &off, uint32_t &bit)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 10);
	if (match(b, 0, {0x0F, 0xB6, 0x41, -1, 0x24, 0x01, 0xC3})) {
		off = b[3];
		bit = 0;
		return true;
	}
	if (match(b, 0, {0x8B, 0x41, -1, 0xD1, 0xE8, 0x24, 0x01, 0xC3})) {
		off = b[2];
		bit = 1;
		return true;
	}
	if (match(b, 0, {0x8B, 0x41, -1, 0xC1, 0xE8, -1, 0x24, 0x01, 0xC3})) {
		off = b[2];
		bit = b[5];
		return bit < 32;
	}
	return false;
}

// Personagem do jogador: a função pula para "cmp edx,3; ja; movsxd rax,edx; mov rax,[rcx+rax*8+d]"
bool decode_char_slots(const Image &img, uint64_t fn, uint32_t &slots)
{
	for (uint64_t f : {fn, first_jump(img, fn, 0x30)}) {
		if (f == 0) continue;
		const std::vector<uint8_t> b = bytes_at(img, f, 0x20);
		for (size_t i = 0; i + 5 <= b.size(); ++i) {
			if (match(b, i, {0x48, 0x8B, 0x44, 0xC1, -1})) {
				slots = b[i + 4];
				return true;
			}
			if (match(b, i, {0x48, 0x8B, 0x84, 0xC1, -1, -1, -1, -1})) {
				slots = static_cast<uint32_t>(rd32(&b[i + 4]));
				return true;
			}
		}
	}
	return false;
}

} // namespace

bool decode_field_getter(const Image &img, uint64_t fn, uint32_t &off)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 8);
	if (match(b, 0, {0x48, 0x8B, 0x81, -1, -1, -1, -1, 0xC3})) {
		off = static_cast<uint32_t>(rd32(&b[3]));
		return true;
	}
	if (match(b, 0, {0x48, 0x8B, 0x41, -1, 0xC3})) {
		off = b[3];
		return true;
	}
	return false;
}

bool decode_combo_vfn(const Image &img, uint64_t fn, uint32_t &inner_vt, uint32_t &count_off)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 0x24);
	if (!find_vcall(img, fn, 0x10, inner_vt)) return false;
	for (size_t i = 0; i + 6 <= b.size(); ++i) {
		if (match(b, i, {0x48, 0x05, -1, -1, -1, -1})) {
			count_off = static_cast<uint32_t>(rd32(&b[i + 2]));
			return true;
		}
		if (match(b, i, {0x48, 0x83, 0xC0, -1})) {
			count_off = b[i + 3];
			return true;
		}
	}
	return false;
}

bool decode_guard(const Image &img, uint64_t fn, uint32_t &off)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 8);
	if (match(b, 0, {0x0F, 0xBF, 0x81, -1, -1, -1, -1, 0xC3})) {
		off = static_cast<uint32_t>(rd32(&b[3]));
		return true;
	}
	if (match(b, 0, {0x0F, 0xBF, 0x41, -1, 0xC3})) {
		off = b[3];
		return true;
	}
	return false;
}

bool decode_guard_max(const Image &img, uint64_t fn, uint32_t &obj, uint32_t &off)
{
	const std::vector<uint8_t> b = bytes_at(img, fn, 0x14);
	if (match(b, 0, {0x48, 0x8B, 0x81, -1, -1, -1, -1, 0x48, 0x85, 0xC0, 0x75, 0x01, 0xC3, 0x8B, 0x40, -1, 0xC3})) {
		obj = static_cast<uint32_t>(rd32(&b[3]));
		off = b[15];
		return true;
	}
	return false;
}

int convert_character(const Image &img, uint64_t convert_va, int internal)
{
	uint64_t ip = convert_va, rax = 0, rcx = static_cast<uint32_t>(internal), rdx = 0;
	int64_t cmp_a = 0, cmp_b = 0; // última comparação (cmp ecx, imm)
	for (int steps = 0; steps < 64; ++steps) {
		const std::vector<uint8_t> b = bytes_at(img, ip, 8);
		if (b.size() < 2) return -1;
		const int32_t ecx = static_cast<int32_t>(rcx);
		auto jump = [&](bool take, size_t len, int64_t rel) { ip = take ? ip + len + rel : ip + len; };
		const bool gt = cmp_a > cmp_b, eq = cmp_a == cmp_b;
		const bool above = static_cast<uint32_t>(cmp_a) > static_cast<uint32_t>(cmp_b);
		if (match(b, 0, {0x81, 0xF9, -1, -1, -1, -1})) { cmp_a = ecx; cmp_b = rd32(&b[2]); ip += 6; }
		else if (match(b, 0, {0x83, 0xF9, -1})) { cmp_a = ecx; cmp_b = static_cast<int8_t>(b[2]); ip += 3; }
		else if (b[0] == 0x0F && b.size() >= 6 && (b[1] == 0x8F || b[1] == 0x84 || b[1] == 0x85 || b[1] == 0x87)) {
			const bool take = b[1] == 0x8F ? gt : b[1] == 0x84 ? eq : b[1] == 0x85 ? !eq : above;
			jump(take, 6, rd32(&b[2]));
		} else if (b[0] == 0x7F || b[0] == 0x74 || b[0] == 0x75 || b[0] == 0x77) {
			const bool take = b[0] == 0x7F ? gt : b[0] == 0x74 ? eq : b[0] == 0x75 ? !eq : above;
			jump(take, 2, static_cast<int8_t>(b[1]));
		} else if (b[0] == 0xEB) jump(true, 2, static_cast<int8_t>(b[1]));
		else if (b[0] == 0xE9 && b.size() >= 5) jump(true, 5, rd32(&b[1]));
		else if (match(b, 0, {0xFF, 0xC1})) { rcx = static_cast<uint32_t>(ecx + 1); ip += 2; }
		else if (match(b, 0, {0x48, 0x63, 0xC1})) { rax = static_cast<uint64_t>(static_cast<int64_t>(ecx)); ip += 3; }
		else if (match(b, 0, {0x48, 0x8D, 0x15, -1, -1, -1, -1})) { rdx = ip + 7 + static_cast<int64_t>(rd32(&b[3])); ip += 7; }
		else if (match(b, 0, {0x0F, 0xB6, 0x84, 0x02, -1, -1, -1, -1})) {
			uint8_t v = 0;
			if (!img.get(rdx + rax + static_cast<int64_t>(rd32(&b[4])), v)) return -1;
			rax = v;
			ip += 8;
		} else if (match(b, 0, {0x8B, 0x8C, 0x82, -1, -1, -1, -1})) {
			uint32_t v = 0;
			if (!img.get(rdx + rax * 4 + static_cast<int64_t>(rd32(&b[3])), v)) return -1;
			rcx = v;
			ip += 7;
		} else if (match(b, 0, {0x48, 0x03, 0xCA})) { rcx += rdx; ip += 3; }
		else if (match(b, 0, {0xFF, 0xE1})) ip = rcx;
		else if (match(b, 0, {0x32, 0xC0})) { rax = 0; ip += 2; }
		else if (b[0] == 0xB0) { rax = b[1]; ip += 2; }
		else if (b[0] == 0xC3) return static_cast<int>(rax & 0xFF);
		else if (b[0] == 0x90) ip += 1;
		else if (match(b, 0, {0x66, 0x90})) ip += 2;
		else return -1; // instrução que este interpretador não conhece
	}
	return -1;
}

GameOffsets scan_game(const Image &img)
{
	GameOffsets o;
	auto fail = [&](const char *what) {
		o.error = what;
		return o;
	};

	// Sinais e gerente: IsCounterDamaged = [gerente, bloco do jogador, bit]
	bool found = false;
	for (uint64_t impl : impl_candidates(img, "IsCounterDamaged")) {
		const std::vector<uint64_t> c = call_targets(img, impl, 0x40);
		if (c.size() >= 3 && decode_global(img, c[0], o.manager_va) && decode_info(img, c[1], o.info_base) &&
			decode_flag(img, c[2], o.flags_off, o.counter_bit)) {
			found = true;
			break;
		}
	}
	if (!found) return fail("IsCounterDamaged");
	found = false;
	for (uint64_t impl : impl_candidates(img, "IsPunish")) {
		const std::vector<uint64_t> c = call_targets(img, impl, 0x40);
		uint32_t off = 0;
		if (c.size() >= 3 && decode_flag(img, c[2], off, o.punish_bit) && off == o.flags_off) {
			found = true;
			break;
		}
	}
	if (!found) return fail("IsPunish");

	// Cancelamentos: o mesmo formato; se algum não for achado, só ele fica de fora
	auto flag_bit = [&](const char *name, uint32_t &bit) {
		for (uint64_t impl : impl_candidates(img, name)) {
			const std::vector<uint64_t> c = call_targets(img, impl, 0x40);
			uint32_t off = 0, b = 32;
			if (c.size() >= 3 && decode_flag(img, c[2], off, b) && off == o.flags_off) {
				bit = b;
				return;
			}
		}
	};
	flag_bit("IsSuperCancel", o.super_cancel_bit);
	flag_bit("IsAdvancedCancel", o.advanced_cancel_bit);
	flag_bit("IsClimaxCancel", o.climax_cancel_bit);

	// Hits: GetCombo = [gerente, bloco, acessor]; o acessor chama o personagem e a virtual dos hits
	found = false;
	for (uint64_t impl : impl_candidates(img, "GetCombo")) {
		const std::vector<uint64_t> c = call_targets(img, impl, 0x40);
		if (c.size() < 3) continue;
		const std::vector<uint64_t> h = call_targets(img, c[2], 0x30);
		if (h.size() >= 2 && decode_char_slots(img, h[1], o.chara_slots) && find_vcall(img, c[2], 0x38, o.combo_vt)) {
			found = true;
			break;
		}
	}
	if (!found) return fail("GetCombo");

	// Guarda: GetGuard = [gerente, bloco, gerente, bloco, atual, máxima]
	found = false;
	for (uint64_t impl : impl_candidates(img, "GetGuard")) {
		const std::vector<uint64_t> c = call_targets(img, impl, 0x60);
		if (c.size() >= 6 && find_vcall(img, c[4], 0x30, o.guard_vt) && find_vcall(img, c[5], 0x30, o.guard_max_vt)) {
			found = true;
			break;
		}
	}
	if (!found) return fail("GetGuard");

	// Personagem: GetCharacterID = [gerente, bloco, acessor]; o acessor pula para "mov ecx,[rcx+id]; jmp conversão"
	found = false;
	for (uint64_t impl : impl_candidates(img, "GetCharacterID")) {
		const std::vector<uint64_t> c = call_targets(img, impl, 0x40);
		if (c.size() < 3) continue;
		const uint64_t j = first_jump(img, c[2], 0x40);
		const std::vector<uint8_t> b = bytes_at(img, j, 11);
		if (j != 0 && match(b, 0, {0x8B, 0x89, -1, -1, -1, -1, 0xE9, -1, -1, -1, -1})) {
			o.internal_id = static_cast<uint32_t>(rd32(&b[2]));
			o.convert_va = j + 11 + static_cast<int64_t>(rd32(&b[7]));
			found = img.is_code(o.convert_va);
			if (found) break;
		}
	}
	if (!found) return fail("GetCharacterID");

	// Posição: GetPlayerActorLocation lê "movss xmm0,[rax+X]"
	found = false;
	for (uint64_t impl : impl_candidates(img, "GetPlayerActorLocation")) {
		const std::vector<uint8_t> b = bytes_at(img, impl, 0x40);
		for (size_t i = 0; i + 8 <= b.size() && !found; ++i)
			if (match(b, i, {0xF3, 0x0F, 0x10, 0x80, -1, -1, -1, -1})) {
				o.pos_x = static_cast<uint32_t>(rd32(&b[i + 4]));
				found = true;
			}
		if (found) break;
	}
	if (!found) return fail("GetPlayerActorLocation");

	o.ok = true;
	return o;
}

} // namespace kofc
