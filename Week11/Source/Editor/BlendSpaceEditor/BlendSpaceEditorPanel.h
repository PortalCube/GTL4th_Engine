#pragma once

#include "Editor/EditorUI/EditorPanel.h"
#include "Containers/Array.h"
#include "Core/EngineString.h"

class UAnimSequence;
class USkeleton;

// .blendspace1d 에셋의 샘플 목록({AnimSequence, X})을 편집한다.
// 공유 에셋을 직접 고치지 않고 초안(Draft)을 편집하다가 Save 때 검증 후 한 번에 반영한다.
// TODO: UIEditor와 함께 AssetEditor 계열로 통합
class FBlendSpaceEditorPanel : public IEditorPanel
{
public:
	virtual bool Init() override { return true; }
	virtual void Tick(float DeltaTime) override {}
	virtual void OnRender() override;
	virtual const char* GetPanelName() const override { return "BlendSpace Editor"; }

	// 빈 초안으로 시작한다. 샘플 없는 BlendSpace는 저장할 수 없으므로 파일은 첫 Save 때 만든다.
	void NewAsset(const FString& Path);
	void OpenAsset(const FString& Path);
	void Save();

private:
	struct FDraftSample
	{
		UAnimSequence* Animation = nullptr;
		float X = 0.0f;
	};

	void DrawToolbar();
	void DrawSampleTable();
	void DrawPreview();

	// 같은 스켈레톤의 시퀀스만 고를 수 있다. 값이 바뀌면 true.
	bool DrawSequenceCombo(UAnimSequence*& Animation);

	USkeleton* GetDraftSkeleton() const;
	void SortDraft();
	FString ValidateDraft() const;

	FString AssetPath;
	TArray<FDraftSample> Draft;
	float PreviewInput = 0.0f;
	bool bHasAsset = false;
	bool bDirty = false;
	bool bFocusRequested = false;   // 다음 OnRender에서 창을 앞으로 가져오고 포커스를 준다
};
