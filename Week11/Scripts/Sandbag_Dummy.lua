-- 시연 씬 B "샌드백": 훈련용 더미 캐릭터의 스크립트
-- 더미도 ACharacter라 같은 상태 머신(Locomotion · Attack · Hit)을 쓴다. 판단은 C++ 기본 규칙 그대로.
-- 이 스크립트가 하는 일 = 전투 규칙 (언제 공격할지, 펀치가 맞았는지). 애니메이션 재생·전환은 C++.
--
-- 보여 주는 것
--   1. 플레이어 펀치(J)가 닿으면 더미가 Hit  → 공격 중이던 더미도 끊긴다 (Any → Hit 우선)
--   2. 더미가 주기적으로 펀치 → 닿으면 플레이어가 Hit → 플레이어의 공격도 끊긴다
--   3. 플레이 중 아래 숫자를 고쳐 저장하면 바로 반영된다 (핫 리로드)
--
-- Notify가 아직 없어서 "주먹이 닿는 순간"은 공격 시작 후 HIT_DELAY초로 근사한다.
--
-- 플레이어는 ACharacter(펀치 = Attack 상태)와 APlayerCharacter(펀치 = 상체 레이어, 좌클릭 콤보) 둘 다 된다.
-- 두 경우를 player:IsPunching()과 player.PunchCount 바인딩이 감춰 준다.
-- print 문구는 영어로 쓴다 (Lua print의 한글이 Output Log에서 ???로 깨진다)

local ATTACK_RANGE   = 1.3    -- 이 거리 안이면 펀치가 닿는다 (캐릭터 키 ≈ 1.7)
local FACING_DOT     = 0.5    -- 상대가 내 앞쪽 60° 안에 있어야 맞는다 (cos 60°)
local HIT_DELAY      = 0.3    -- 공격 시작부터 주먹이 닿기까지 (Punch_Cross 기준, 눈으로 맞춘다)
local DUMMY_INTERVAL = 2.5    -- 더미가 펀치를 시도하는 간격 (초)
local HIT_SOUND      = "Assets/Sounds/Hit.wav"

local player = nil
local lastPunching = false     -- 지난 프레임에 플레이어가 펀치 중이었나
local lastPunchCount = nil     -- APlayerCharacter의 펀치 수 (콤보 한 대 한 대를 세려고)
local hitCount = 0          -- 더미가 맞은 횟수
local playerHitCount = 0    -- 플레이어가 맞은 횟수

-- 수평 거리와, from이 바라보는 방향 기준으로 to가 얼마나 앞에 있는지(dot)
local function DistanceAndFacing(from, to)
  local a, b = from.Location, to.Location
  local dx, dy = b.x - a.x, b.y - a.y
  local dist = math.sqrt(dx * dx + dy * dy)
  if dist < 1e-4 then return dist, 1.0 end
  local yaw = math.rad(from.Rotation.yaw)
  local dot = (math.cos(yaw) * dx + math.sin(yaw) * dy) / dist
  return dist, dot
end

local function CanHit(attacker, target)
  local dist, dot = DistanceAndFacing(attacker, target)
  return dist <= ATTACK_RANGE and dot >= FACING_DOT
end

-- 더미가 플레이어를 바라보게 (Yaw만)
local function FacePlayer()
  local a, b = obj.Location, player.Location
  local yaw = math.deg(math.atan(b.y - a.y, b.x - a.x))
  obj.Rotation = FRotator(0, yaw, 0)
end

-- 플레이어의 펀치 한 번: HIT_DELAY 뒤에도 여전히 펀치 중이고 닿으면 더미가 맞는다
local function PlayerPunch()
  wait(HIT_DELAY)
  if not player:IsPunching() then return end        -- 그 사이 플레이어가 맞아서 펀치가 끊겼다
  if not CanHit(player, obj) then return end

  obj:RequestHit()
  hitCount = hitCount + 1
  print("[Sandbag] dummy hit x" .. hitCount)
  PlaySound2D(HIT_SOUND)
  StartHitStop(0.06, 0.05)      -- 아주 잠깐 멈춤 = 타격감
  StartCameraShake(0.4)
end

-- 더미의 펀치 한 번
local function DummyPunch()
  obj:RequestAttack()
  wait(HIT_DELAY)
  if obj.AnimState ~= "Attack" then return end      -- 그 사이 더미가 맞아서 공격이 끊겼다
  if not CanHit(obj, player) then return end

  player:RequestHit()
  playerHitCount = playerHitCount + 1
  print("[Sandbag] player hit x" .. playerHitCount)
  PlaySound2D(HIT_SOUND, 0.7)
  StartCameraShake(0.8)
end

-- 더미 AI: 일정 간격으로, 서 있을 때만 펀치
local function DummyLoop()
  while true do
    wait(DUMMY_INTERVAL)
    if player and obj.AnimState == "Locomotion" then
      StartCoroutine(DummyPunch)
    end
  end
end

function BeginPlay()
  obj:SetAnimScriptDriven(false)   -- 더미의 상태 전환은 C++ 규칙으로
  player = GetPlayerPawn()
  if not player then
    print("[Sandbag] no player pawn (nothing possessed)")
    return
  end
  print("[Sandbag] start: punch the dummy, it strikes back every " .. DUMMY_INTERVAL .. "s")
  StartCoroutine(DummyLoop)
end

-- 저장하면 코루틴이 모두 멈추므로 다시 시작한다
function OnReload()
  player = GetPlayerPawn()
  print("[Sandbag] reload: RANGE=" .. ATTACK_RANGE .. " DELAY=" .. HIT_DELAY .. " INTERVAL=" .. DUMMY_INTERVAL)
  if player then StartCoroutine(DummyLoop) end
end

function Tick(dt)
  if not player then return end

  -- 서 있을 때만 플레이어를 바라본다 (공격·피격 중에는 방향 유지)
  if obj.AnimState == "Locomotion" then
    FacePlayer()
  end

  -- 플레이어가 "새 펀치를 시작한" 프레임을 잡아 펀치 판정을 시작한다
  --   APlayerCharacter: 펀치 수가 늘었을 때 (콤보로 이어지는 펀치도 한 대씩)
  --   ACharacter      : 펀치 중이 아니다가 펀치 중이 됐을 때
  local punching = player:IsPunching()
  local count = player.PunchCount
  local started
  if count ~= nil then
    started = lastPunchCount ~= nil and count ~= lastPunchCount
    lastPunchCount = count
  else
    started = punching and not lastPunching
  end
  lastPunching = punching

  if started then
    StartCoroutine(PlayerPunch)
  end
end
