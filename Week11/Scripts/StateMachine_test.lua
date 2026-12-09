-- Character용 Lua 상태 머신 (Work.md [선택학습 5] + C++/Lua 비교 검증)
-- 판단(어느 상태로 갈지)만 Lua가 한다. 재생·블렌드·Evaluate는 C++ StateMachine이 한다.
--
-- 조작: WASD 이동 / J 공격 / H 피격 (Character C++이 읽어 RequestAttack·RequestHit)
--       L = 판단자 전환 (C++ ↔ Lua). 같은 캐릭터·같은 입력으로 두 구현을 번갈아 시험한다.
-- 확인: Output Log의 [SM] 줄 끝 (C++) / (Lua). Lua 쪽은 구조상 1프레임 늦게 바뀐다.
--
-- C++ 쪽 등록(CharacterAnimInstance::NativeInitializeAnimation)과 같은 규칙·같은 블렌드 시간을 쓴다.
--   Any  → Hit        : 피격 요청 (0.05초, Hit 중 다시 맞으면 처음부터)
--   Locomotion → Attack : 공격 요청 (0.15초)
--   Attack → Locomotion : 클립 끝 (0.15초)
--   Hit → Locomotion    : 클립 끝 (0.15초)

-- 상태별 출구 목록. 위에서부터 검사 = 우선순위
local Exits = {
  Locomotion = function()
    if obj:WasAttackRequested() then return "Attack", 0.15 end
  end,
  Attack = function()
    if obj:IsAnimFinished() then return "Locomotion", 0.15 end
  end,
  Hit = function()
    if obj:IsAnimFinished() then return "Locomotion", 0.15 end
  end,
}

local function PrintMode()
  print("[LuaSM] decider = " .. (obj:IsAnimScriptDriven() and "Lua" or "C++") .. "  (press L to switch)")
end

function BeginPlay()
  obj:SetAnimScriptDriven(false)   -- C++ 판단으로 시작. L을 누르면 Lua로
  PrintMode()
end

-- 저장하면 핫 리로드된다. 현재 상태는 C++에 있으므로 이어서 그대로 동작한다
function OnReload()
  PrintMode()
end

function Tick(dt)
  -- 판단자 전환 스위치 (C++ 출구 검사를 끄고 켠다)
  if IsKeyPressed("L") then
    obj:SetAnimScriptDriven(not obj:IsAnimScriptDriven())
    PrintMode()
  end

  if not obj:IsAnimScriptDriven() then
    return   -- C++ 모드: 판단은 C++ 출구 검사가 한다
  end

  -- Any 출구 먼저 (어느 상태에서든 피격이 이긴다)
  if obj:WasHitRequested() then
    obj:SetAnimState("Hit", 0.05, true)   -- true = Hit 중이어도 처음부터 다시
    return
  end

  -- 현재 상태의 출구. 현재 상태는 매번 C++에서 읽는다 (Lua 변수에 들고 있지 않음 → 재로드에 안전)
  local exit = Exits[obj.AnimState]
  if not exit then return end

  local target, blend = exit()
  if target then
    obj:SetAnimState(target, blend)   -- 바로 바뀌지 않고 Pending에 적힘 → 다음 프레임 Update에서 적용
  end
end
