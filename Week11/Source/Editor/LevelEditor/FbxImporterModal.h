#pragma once

#include "Core/EngineString.h"
#include <memory>

struct FFbxImportPreview;

class FFbxImporterModal
{
public:
	FFbxImporterModal();
	~FFbxImporterModal();

	void RequestOpen() { bOpenRequested = true; }
	void Draw();

private:
	void DrawPreview();

	std::unique_ptr<FFbxImportPreview> Preview;
	FString PreviewError;
	FString ValidationError;
	bool bInitialLoadPending = false;
	bool bReplaceExisting = false;
	bool bOpenRequested = false;
	char FbxFilePath[32768 * 3] = {};
	float FbxLocationOffset[3] = {};
	float FbxRotationOffset[3] = {};
	float FbxUniformScaleOffset = 1.0f;
	bool bImportSkeletalMesh = true;
	bool bImportStaticMesh = false;
	bool bImportAnimation = false;
	char FbxSkeletonOverride[32768 * 3] = {};
};
