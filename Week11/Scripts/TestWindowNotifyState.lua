local tickCount = 0
local tickSeconds = 0

function OnAnimNotifyBegin_TestWindow(time)
    tickCount = 0
    tickSeconds = 0
    print(string.format("TestWindow Begin at %.3fs", time))
end

function OnAnimNotifyTick_TestWindow(deltaSeconds)
    tickCount = tickCount + 1
    tickSeconds = tickSeconds + deltaSeconds
    if tickCount == 1 then
        print(string.format("TestWindow Tick (first delta %.3fs)", deltaSeconds))
    end
end

function OnAnimNotifyEnd_TestWindow(time)
    print(string.format("TestWindow End at %.3fs (%d ticks, %.3fs total)", time, tickCount, tickSeconds))
end
