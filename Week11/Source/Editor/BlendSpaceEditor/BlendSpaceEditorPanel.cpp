#include "EnginePCH.h"
#include "Editor/BlendSpaceEditor/BlendSpaceEditorPanel.h"

#include "Asset/AssetManager.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationAssetIO.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "UObject/UObjectIterator.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace
{
	FString GetDisplayName(const FString& Path)
	{
		return std::filesystem::path(Path).stem().string();
	}

	const ImVec4 ErrorColor(1.0f, 0.4f, 0.4f, 1.0f);
}

void FBlendSpaceEditorPanel::OnRender()
{
	// 도킹된 창이면 탭도 이 창으로 바뀐다.
	if (bFocusRequested)
	{
		ImGui::SetNextWindowFocus();
		bFocusRequested = false;
	}

	ImGui::Begin(GetPanelName(), nullptr, ImGuiWindowFlags_MenuBar);
	DrawToolbar();

	if (!bHasAsset)
	{
		ImGui::TextDisabled("Double-click a .blendspace1d file in the Content Drawer to open it here.");
		ImGui::End();
		return;
	}

	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
		ImGui::IsKeyDown(ImGuiMod_Ctrl) && ImGui::IsKeyPressed(ImGuiKey_S, false))
	{
		Save();
	}

	USkeleton* Skeleton = GetDraftSkeleton();
	ImGui::Text("Skeleton: %s", Skeleton ? GetDisplayName(Skeleton->GetPath()).c_str() : "(taken from the first sample)");
	ImGui::Separator();

	DrawSampleTable();

	const FString Error = ValidateDraft();
	if (!Error.empty())
	{
		ImGui::TextColored(ErrorColor, "%s", Error.c_str());
	}

	ImGui::Separator();
	DrawPreview();

	ImGui::End();
}

void FBlendSpaceEditorPanel::DrawToolbar()
{
	if (!ImGui::BeginMenuBar()) return;

	ImGui::BeginDisabled(!bHasAsset || !ValidateDraft().empty());
	if (ImGui::MenuItem("Save", "Ctrl+S")) Save();
	ImGui::EndDisabled();

	ImGui::TextDisabled("%s%s", AssetPath.c_str(), bDirty ? " *" : "");
	ImGui::EndMenuBar();
}

void FBlendSpaceEditorPanel::DrawSampleTable()
{
	int32 RemoveIndex = -1;

	if (ImGui::BeginTable("BlendSamples", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH))
	{
		ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 24.0f);
		ImGui::TableSetupColumn("Animation", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("X", ImGuiTableColumnFlags_WidthFixed, 100.0f);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0f);
		ImGui::TableHeadersRow();

		bool bSortNeeded = false;
		for (int32 Index = 0; Index < Draft.Num(); ++Index)
		{
			FDraftSample& Sample = Draft[Index];
			ImGui::PushID(Index);
			ImGui::TableNextRow();

			ImGui::TableNextColumn();
			ImGui::Text("%d", Index);

			ImGui::TableNextColumn();
			bDirty |= DrawSequenceCombo(Sample.Animation);

			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-1.0f);
			bDirty |= ImGui::DragFloat("##X", &Sample.X, 1.0f, 0.0f, 0.0f, "%.1f");
			// 드래그 중에 정렬하면 잡고 있던 행이 바뀌므로 편집이 끝난 뒤에만 정렬한다.
			bSortNeeded |= ImGui::IsItemDeactivatedAfterEdit();

			ImGui::TableNextColumn();
			if (ImGui::SmallButton("x")) RemoveIndex = Index;

			ImGui::PopID();
		}
		ImGui::EndTable();

		if (bSortNeeded) SortDraft();
	}

	// 순회가 끝난 뒤 지운다.
	if (RemoveIndex >= 0)
	{
		Draft.RemoveAt(static_cast<uint32>(RemoveIndex));
		bDirty = true;
	}

	if (ImGui::Button("+ Add Sample"))
	{
		float NextX = 0.0f;
		for (const FDraftSample& Sample : Draft) NextX = (std::max)(NextX, Sample.X + 100.0f);
		Draft.Add({ nullptr, NextX });
		bDirty = true;
	}
}

bool FBlendSpaceEditorPanel::DrawSequenceCombo(UAnimSequence*& Animation)
{
	const FString CurrentName = Animation ? GetDisplayName(Animation->GetPath()) : "None";

	ImGui::SetNextItemWidth(-1.0f);
	const bool bOpen = ImGui::BeginCombo("##Animation", CurrentName.c_str());
	if (ImGui::IsItemHovered() && Animation) ImGui::SetTooltip("%s", Animation->GetPath().c_str());
	if (!bOpen) return false;

	// 스켈레톤은 다른 샘플들이 정한다. 이 행만 남았다면 아무 시퀀스나 고를 수 있다.
	USkeleton* Required = nullptr;
	for (const FDraftSample& Sample : Draft)
	{
		if (Sample.Animation && &Sample.Animation != &Animation)
		{
			Required = Sample.Animation->GetSkeleton();
			break;
		}
	}

	bool bChanged = false;
	auto Select = [&](UAnimSequence* Picked)
	{
		if (Picked != Animation)
		{
			Animation = Picked;
			bChanged = true;
		}
	};

	// 이미 로드된 시퀀스: 스켈레톤으로 거른다
	for (TObjectIterator<UAnimSequence> Itr; Itr; ++Itr)
	{
		const FString ItemPath = Itr->GetPath();
		if (ItemPath.empty() || (Required && Itr->GetSkeleton() != Required)) continue;

		ImGui::PushID(*Itr);
		const bool bSelected = (*Itr == Animation);
		if (ImGui::Selectable(GetDisplayName(ItemPath).c_str(), bSelected)) Select(*Itr);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", ItemPath.c_str());
		if (bSelected) ImGui::SetItemDefaultFocus();
		ImGui::PopID();
	}

	// 아직 로드되지 않은 시퀀스: 스켈레톤을 알 수 없으므로 고를 때 로드해서 확인한다
	const TArray<FString> Unloaded = UAssetManager::GetUnloadedAssetPaths(EAssetType::AnimSequence);
	if (!Unloaded.IsEmpty())
	{
		ImGui::SeparatorText("Not loaded");
		for (const FString& ItemPath : Unloaded)
		{
			ImGui::PushID(ItemPath.c_str());
			if (ImGui::Selectable(GetDisplayName(ItemPath).c_str(), false))
			{
				UAnimSequence* Loaded = UAssetManager::GetAssetByPath<UAnimSequence>(ItemPath);
				if (!Loaded)
				{
					HTR_LOG(Warning, "BlendSpace Editor: 시퀀스를 불러오지 못했습니다: {}", ItemPath);
				}
				else if (Required && Loaded->GetSkeleton() != Required)
				{
					HTR_LOG(Warning, "BlendSpace Editor: 다른 스켈레톤의 시퀀스입니다: {}", ItemPath);
				}
				else
				{
					Select(Loaded);
				}
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", ItemPath.c_str());
			ImGui::PopID();
		}
	}

	ImGui::EndCombo();
	return bChanged;
}

void FBlendSpaceEditorPanel::DrawPreview()
{
	// 정렬된 유효 샘플로 입력값에 대한 양옆 샘플과 가중치를 보여 준다.
	TArray<const FDraftSample*> Valid;
	for (const FDraftSample& Sample : Draft)
	{
		if (Sample.Animation && std::isfinite(Sample.X)) Valid.Add(&Sample);
	}
	if (Valid.IsEmpty())
	{
		ImGui::TextDisabled("Preview: add a sample with an animation.");
		return;
	}
	std::sort(Valid.begin(), Valid.end(), [](const FDraftSample* A, const FDraftSample* B) { return A->X < B->X; });

	const float MinX = Valid[0]->X;
	const float MaxX = Valid[Valid.Num() - 1]->X;
	PreviewInput = std::clamp(PreviewInput, MinX, MaxX);

	ImGui::SetNextItemWidth(-1.0f);
	if (MaxX > MinX)
	{
		ImGui::SliderFloat("##PreviewInput", &PreviewInput, MinX, MaxX, "Preview %.1f");
	}
	else
	{
		ImGui::TextDisabled("Preview %.1f", MinX);
	}

	int32 Upper = 0;
	while (Upper < Valid.Num() && Valid[Upper]->X < PreviewInput) ++Upper;

	if (Upper == 0 || Upper == Valid.Num() || Valid[Upper]->X == PreviewInput)
	{
		const FDraftSample* Only = Valid[(std::min)(Upper, Valid.Num() - 1)];
		ImGui::Text("%s 1.00", GetDisplayName(Only->Animation->GetPath()).c_str());
		return;
	}

	const FDraftSample* A = Valid[Upper - 1];
	const FDraftSample* B = Valid[Upper];
	const float Alpha = (PreviewInput - A->X) / (B->X - A->X);
	ImGui::Text("%s %.2f / %s %.2f",
		GetDisplayName(A->Animation->GetPath()).c_str(), 1.0f - Alpha,
		GetDisplayName(B->Animation->GetPath()).c_str(), Alpha);
}

USkeleton* FBlendSpaceEditorPanel::GetDraftSkeleton() const
{
	for (const FDraftSample& Sample : Draft)
	{
		if (Sample.Animation) return Sample.Animation->GetSkeleton();
	}
	return nullptr;
}

void FBlendSpaceEditorPanel::SortDraft()
{
	std::stable_sort(Draft.begin(), Draft.end(), [](const FDraftSample& A, const FDraftSample& B) { return A.X < B.X; });
}

FString FBlendSpaceEditorPanel::ValidateDraft() const
{
	// UBlendSpace1D::SetSamples와 같은 규칙을 저장 전에 미리 보여 준다.
	if (Draft.IsEmpty()) return "At least one sample is required.";

	USkeleton* Skeleton = GetDraftSkeleton();
	for (int32 Index = 0; Index < Draft.Num(); ++Index)
	{
		const FDraftSample& Sample = Draft[Index];
		if (!Sample.Animation) return std::format("#{}: pick an animation.", Index);
		if (Sample.Animation->GetSkeleton() != Skeleton) return std::format("#{}: uses a different skeleton.", Index);
		if (Sample.Animation->GetPlayLength() <= 0.0f) return std::format("#{}: animation has no length.", Index);
		if (!std::isfinite(Sample.X)) return std::format("#{}: X is not a finite number.", Index);

		for (int32 Other = 0; Other < Index; ++Other)
		{
			if (Draft[Other].X == Sample.X) return std::format("#{} and #{} have the same X.", Other, Index);
		}
	}
	return {};
}

void FBlendSpaceEditorPanel::NewAsset(const FString& Path)
{
	AssetPath = Path;
	Draft.Reset();
	PreviewInput = 0.0f;
	bHasAsset = true;
	bDirty = true;   // 아직 디스크에 없다
	bFocusRequested = true;
	SetOpen(true);
}

void FBlendSpaceEditorPanel::OpenAsset(const FString& Path)
{
	UBlendSpace1D* Asset = UAssetManager::GetAssetByPath<UBlendSpace1D>(Path);
	if (!Asset)
	{
		HTR_LOG(Error, "Cannot open blend space asset: {}", Path);
		return;
	}

	Draft.Reset();
	for (const FBlendSample& Sample : Asset->GetBlendSamples())
	{
		Draft.Add({ Sample.Animation, Sample.SampleValue.X });
	}

	AssetPath = Path;
	PreviewInput = Draft.IsEmpty() ? 0.0f : Draft[0].X;
	bHasAsset = true;
	bDirty = false;
	bFocusRequested = true;
	SetOpen(true);
}

void FBlendSpaceEditorPanel::Save()
{
	if (!bHasAsset || AssetPath.empty()) return;

	const FString DraftError = ValidateDraft();
	if (!DraftError.empty())
	{
		HTR_LOG(Error, "Cannot save blend space {}: {}", AssetPath, DraftError);
		return;
	}

	SortDraft();
	TArray<FBlendSample> Samples;
	for (const FDraftSample& Sample : Draft)
	{
		Samples.Add({ Sample.Animation, FVector(Sample.X, 0.0f, 0.0f) });
	}
	USkeleton* Skeleton = GetDraftSkeleton();

	// 임시 에셋에서 검증과 저장을 끝낸 뒤에만 공유 에셋에 반영한다.
	FString Error;
	TUniquePtr<UBlendSpace1D> Temp(NewObject<UBlendSpace1D>());
	if (!Temp || !Temp->SetSamples(Skeleton, Samples, Error) || !FAnimationAssetIO::SaveBlendSpace(AssetPath, *Temp, Error))
	{
		HTR_LOG(Error, "Cannot save blend space {}: {}", AssetPath, Error);
		return;
	}

	// 이미 로드돼 있으면 그 객체도 갱신하고, 아니면 지금 로드해서 Details 콤보에 나오게 한다.
	const bool bWasLoaded = UAssetManager::FindLoadedAsset(AssetPath) != nullptr;
	UBlendSpace1D* Live = UAssetManager::GetAssetByPath<UBlendSpace1D>(AssetPath);
	if (Live && bWasLoaded)
	{
		if (Live->GetSkeleton() != Skeleton)
		{
			// 재생 중인 컴포넌트가 있을 수 있어 스켈레톤은 바꾸지 않는다.
			HTR_LOG(Warning, "BlendSpace {}: 스켈레톤이 바뀌어 다시 시작해야 반영됩니다.", AssetPath);
		}
		else if (!Live->SetSamples(Skeleton, std::move(Samples), Error))
		{
			HTR_LOG(Error, "BlendSpace {}: 로드된 에셋 갱신 실패 ({})", AssetPath, Error);
		}
	}

	bDirty = false;
}
