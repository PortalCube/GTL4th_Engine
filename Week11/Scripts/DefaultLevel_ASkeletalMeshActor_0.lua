-- Lua 상태 머신: 판단은 Lua, 재생·블렌드·Evaluate는 C++

-- 상태별 출구 목록. C++의 AddTransition / AddAutoTransition과 같은 역할
local Exits = {
  Locomotion = function()
    if obj:WasAttackRequested() then return "Attack", 0.15 end   -- 조건 출구
  end,
  Attack = function()
    if obj:IsAnimFinished() then return "Locomotion", 0.15 end   -- 클립 끝 출구
  end,
}

function BeginPlay()
  obj:SetAnimScriptDriven(true)   -- C++ 출구 검사 끄기 = 판단자를 Lua로
end

function Tick(dt)
  local exit = Exits[obj.AnimState]   -- 현재 상태는 매번 C++에서 읽는다 (Lua 변수에 들고 있지 않음)
  if not exit then return end

  local target, blend = exit()
  if target then
    obj:SetAnimState(target, blend)   -- 바로 바꾸지 않고 Pending에 적힘 → 다음 프레임 Update에서 적용
  end
end