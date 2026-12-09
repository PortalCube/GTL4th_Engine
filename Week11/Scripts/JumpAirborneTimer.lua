local timerWidget, timerText
local elapsedSeconds = 0
local isAirborne = false

function BeginPlay()
    timerWidget = CreateWidget("Assets/UI/AirborneTimer.widget")
    if not timerWidget then return end

    timerText = timerWidget:Find("AirborneTime")
    timerWidget.Visible = true
    timerWidget:AddToViewport(10)
end

function OnAnimNotifyBegin_JumpAirborne()
    if not timerText then return end

    elapsedSeconds = 0
    isAirborne = true
    timerText:SetText("AIRBORNE  0.00 s")
end

function OnAnimNotifyTick_JumpAirborne(deltaSeconds)
    if not isAirborne or not timerText then return end

    elapsedSeconds = elapsedSeconds + deltaSeconds
    timerText:SetText(string.format("AIRBORNE  %.2f s", elapsedSeconds))
end

function OnAnimNotifyEnd_JumpAirborne()
    isAirborne = false
end

function EndPlay()
    if timerWidget and timerWidget:IsValid() then
        timerWidget:Destroy()
    end
    timerWidget, timerText = nil, nil
end
