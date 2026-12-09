#pragma once

#include "Core/Types.h"
#include "Serialization/SerializationUtils.h"

struct FLODBakeHeader
{
    uint32 Magic = SerializationUtils::MakeMagicNumber("SLOD");
    uint32 Version = 1;
    uint64 LOD0Hash = 0;
    uint32 LODCount = 3;
    float ScreenThresholds[3]{};
};

