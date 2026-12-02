-- KofProbe (pesquisa, só leitura). Versão 4: a v3 mais os nomes dos personagens (GetCharaNameString).
--
-- A planta das classes (v2) mostrou que a lógica de luta da SNK fica fora dos objetos da Unreal, mas a
-- tela da luta pega os dados por funções com nome em UBattleHudValueGetter (UMiddleHUDWidget herda dela):
-- GetCombo, GetCharacterID, IsDuringCombo, IsCounterDamaged... e o modo de luta tem GetPlayerActorLocation.
-- Esta versão chama essas funções 10 vezes por segundo e escreve no UE4SS.log só o que muda.
-- Não lê memória solta nem propriedades (o que derrubou a v1).

local TAG = "[KofProbe] "
local function log(text) print(TAG .. text .. "\n") end

-- ECharacterID (GameProject_enums.hpp)
local CHARA = {
	[0] = "NONE", "BEN", "SHU", "MTK", "HDR", "ISR", "DLR", "KYO", "IOR", "CZR", "KKR", "ASH", "ERZ", "CLN", "KLA", "AGL",
	"YSR", "SRM", "CRS", "KDS", "MXI", "WHP", "RMN", "KOD", "ANT", "LEO", "RLF", "CLK", "TRY", "ADY", "JOE", "RYO", "RBT",
	"KNG", "YRI", "MAI", "ATN", "LUO", "MRY", "VNS", "MBS", "LBS", "CMM", "D01", "D02", "D03", "D04", "D05", "D06", "D07",
	"D08", "D09", "D10", "D11", "D12", "D15", "D15_BOSS", "D13", "D14", "D16", "D17", "D18", "D19", "D20", "D21", "D21_BOSS",
	"D22", "D23",
}
local function chara(id) return (CHARA[tonumber(id) or -1] or "?") .. "(" .. tostring(id) .. ")" end

-- Cada função é chamada protegida; a primeira falha de cada uma vai para o log e ela é desligada.
local broken = {}
local function call(name, f)
	if broken[name] then return nil end
	local ok, r = pcall(f)
	if not ok then
		broken[name] = true
		log("Falhou " .. name .. ": " .. tostring(r) .. " (desligada)")
		return nil
	end
	return r
end

local function b(v) if v == true then return "S" elseif v == false then return "n" end return "?" end
local function f2(v) if type(v) == "number" then return string.format("%.3f", v) end return "?" end

local state = { last = "", started = nil, lines = 0, side = nil }
local MAX_LINES = 6000

local function sample()
	local hud = FindFirstOf("MiddleHUDWidget")
	if hud == nil or not hud:IsValid() then
		hud = FindFirstOf("TopHUDWidget")
		if hud == nil or not hud:IsValid() then return end
	end
	if state.started == nil then
		state.started = os.clock()
		log("Tela da luta encontrada: " .. hud:GetFullName() .. ". Registrando o que muda.")
	end

	local c1, c2 = {}, {}
	call("GetCharacterID", function() hud:GetCharacterID(c1, c2) end)
	local k1, k2, v1, v2 = {}, {}, {}, {}
	call("GetCombo", function() hud:GetCombo(k1, k2, v1, v2) end)
	local d1, d2 = {}, {}
	call("IsDuringCombo", function() hud:IsDuringCombo(d1, d2) end)
	local ct1, ct2 = {}, {}
	call("IsCounterDamaged", function() hud:IsCounterDamaged(ct1, ct2) end)
	local pu1, pu2 = {}, {}
	call("IsPunish", function() hud:IsPunish(pu1, pu2) end)
	local gc1, gc2 = {}, {}
	call("IsGuardCrash", function() hud:IsGuardCrash(gc1, gc2) end)
	local h1, h2 = {}, {}
	call("GetGaugeHP", function() hud:GetGaugeHP(h1, h2) end)
	local g1, g2 = {}, {}
	call("GetGuard", function() hud:GetGuard(g1, g2) end)

	-- Lado: posição X de cada jogador (só registra quando quem está à esquerda muda)
	local side = "?"
	local gm = FindFirstOf("GameModeBattle")
	if gm ~= nil and gm:IsValid() then
		local p1 = call("GetPlayerActorLocation", function() return gm:GetPlayerActorLocation(0) end)
		local p2 = call("GetPlayerActorLocation2", function() return gm:GetPlayerActorLocation(1) end)
		local x1 = p1 and call("FVector.X", function() return p1.X end)
		local x2 = p2 and call("FVector.X2", function() return p2.X end)
		if type(x1) == "number" and type(x2) == "number" then side = (x1 < x2) and "P1 esquerda" or "P1 direita" end
	end

	local line = string.format("chars=%s/%s combo=%s/%s vis=%s/%s emCombo=%s/%s contra=%s/%s punicao=%s/%s quebraGuarda=%s/%s vida=%s/%s guarda=%s/%s lado=%s",
		chara(c1.P1), chara(c2.P2), tostring(k1.P1), tostring(k2.P2), b(v1.p1vis), b(v2.p2vis), b(d1.p1inCombo), b(d2.p2inCombo),
		b(ct1.P1), b(ct2.P2), b(pu1.P1), b(pu2.P2), b(gc1.P1), b(gc2.P2), f2(h1.P1), f2(h2.P2), f2(g1.P1), f2(g2.P2), side)
	if line ~= state.last and state.lines < MAX_LINES then
		state.last = line
		state.lines = state.lines + 1
		log(string.format("t=%.1f %s", os.clock() - state.started, line))
	end
end

-- Nomes de todos os códigos de personagem, pela função do próprio jogo (uma vez)
local names_done = false
local function dump_names()
	local sub = FindFirstOf("DebugGameInstanceSubsystem")
	if sub == nil or not sub:IsValid() then return end
	names_done = true
	log("Nomes dos personagens (GetCharaNameString):")
	for id = 0, 67 do
		local out = {}
		local ok = pcall(function() sub:GetCharaNameString(id, out) end)
		local name = ok and out.CharaName ~= nil and (pcall(function() return out.CharaName:ToString() end) and out.CharaName:ToString()) or "?"
		log(string.format("  nome %d %s = %s", id, CHARA[id] or "?", tostring(name)))
	end
end

LoopAsync(100, function()
	ExecuteInGameThread(function()
		if not names_done then pcall(dump_names) end
		pcall(sample)
	end)
	return false
end)

log("Carregado (v4). Entre no modo Treino e faça golpes e combos; o log registra o que muda.")
