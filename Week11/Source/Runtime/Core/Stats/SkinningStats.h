#pragma once

#include "Core/Stats/LightweightStats.h"

// 렌더링 경로의 CPU 비용을 모드별로 분리한다. GPU 실행 시간과는 다르다.
class FSkinningStats
{
public:
	enum EMetric { Update, Skin, VertexUpload, BoneUpload, Picking, MetricCount };
	struct FFrame
	{
		uint64 Cycles[MetricCount] = {};
		uint64 MeshUpdates = 0;
		uint64 Vertices = 0;
		uint64 Bones = 0;
		uint64 UploadBytes = 0;
	};

	struct FMode
	{
		FCycleStatData Times[MetricCount];
		FFrame Last;
		uint32 Frames = 0;
	};

	class FScope
	{
	public:
		FScope(bool bGPU, EMetric InMetric)
			: Mode(bGPU ? 1 : 0), Metric(InMetric), Start(FPlatformTime::GetCycles64()) {}
		~FScope() { Pending[Mode].Cycles[Metric] += FPlatformTime::GetCycles64() - Start; }
		FScope(const FScope&) = delete;
		FScope& operator=(const FScope&) = delete;

	private:
		int Mode;
		EMetric Metric;
		uint64 Start;
	};

	static void RecordUpdate(bool bGPU, uint64 Vertices, uint64 Bones)
	{
		FFrame& Frame = Pending[bGPU ? 1 : 0];
		++Frame.MeshUpdates;
		Frame.Vertices += Vertices;
		Frame.Bones += Bones;
	}

	static void RecordUpload(bool bGPU, uint64 Bytes) { Pending[bGPU ? 1 : 0].UploadBytes += Bytes; }
	static const FMode& GetMode(bool bGPU) { return Modes[bGPU ? 1 : 0]; }

	static void EndFrame(bool bRequestedGPU)
	{
		for (int Mode = 0; Mode < 2; ++Mode)
		{
			// 비활성 모드의 결과는 보존하고, 활성 모드의 빈 프레임은 0으로 집계한다.
			if (Mode != (bRequestedGPU ? 1 : 0) && Pending[Mode].MeshUpdates == 0 && Pending[Mode].Cycles[Picking] == 0)
				continue;

			FMode& Data = Modes[Mode];
			Data.Last = Pending[Mode];
			++Data.Frames;
			for (int Metric = 0; Metric < MetricCount; ++Metric)
				Data.Times[Metric].PushFrame(Pending[Mode].Cycles[Metric]);
		}
		Pending[0] = FFrame{};
		Pending[1] = FFrame{};
	}

	static void Reset()
	{
		for (int Mode = 0; Mode < 2; ++Mode)
		{
			Modes[Mode] = FMode{};
			Pending[Mode] = FFrame{};
		}
	}

	static void DiscardPending() { Pending[0] = FFrame{}; Pending[1] = FFrame{}; }

private:
	static FMode Modes[2];
	static FFrame Pending[2];
};

inline FSkinningStats::FMode FSkinningStats::Modes[2];
inline FSkinningStats::FFrame FSkinningStats::Pending[2];
