#include "EnginePCH.h"
#include "Editor/LevelEditor/FbxImporterModal.h"

#include "Editor/Asset/FbxImporter/FbxImporter.h"
#include "Editor/HitoriEd/EditorFileUtils.h"

#include <algorithm>
#include <imgui.h>

FFbxImporterModal::FFbxImporterModal() = default;
FFbxImporterModal::~FFbxImporterModal() = default;

void FFbxImporterModal::Draw()
{
	// 메뉴 팝업이 닫힌 뒤, 매 프레임 같은 창의 ID 범위에서 모달을 연다.
	if (bOpenRequested)
	{
		FbxFilePath[0] = '\0';
		std::fill_n(FbxLocationOffset, 3, 0.0f);
		std::fill_n(FbxRotationOffset, 3, 0.0f);
		FbxUniformScaleOffset = 1.0f;
		bImportSkeletalMesh = true;
		bImportStaticMesh = false;
		bImportAnimation = false;
		FbxSkeletonOverride[0] = '\0';
		Preview.reset();
		PreviewError.clear();
		ValidationError.clear();
		bInitialLoadPending = false;
		bReplaceExisting = false;
		ImGui::OpenPopup("FBX Importer");
		bOpenRequested = false;
	}

	const auto* Viewport = ImGui::GetMainViewport();
	const float WindowWidth = (std::min)(1500.0f, Viewport->WorkSize.x * 0.96f);
	ImGui::SetNextWindowSize(ImVec2(WindowWidth, 0.0f));
	ImGui::SetNextWindowPos(Viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("FBX Importer", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		Preview.reset();
		return;
	}

	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.65f);
	bool bSourceChanged = ImGui::InputText("File Path", FbxFilePath, sizeof(FbxFilePath));
	bool bEditingSource = ImGui::IsItemActive();
	ImGui::SameLine();
	if (ImGui::Button("Open File"))
	{
		FString Path;
		if (FEditorFileUtils::OpenFbxFileDialog(Path))
		{
			strcpy_s(FbxFilePath, sizeof(FbxFilePath), Path.c_str());
			bSourceChanged = true;
			bEditingSource = false;
		}
	}
	if (bSourceChanged)
	{
		Preview.reset();
		PreviewError.clear();
		ValidationError.clear();
		bReplaceExisting = false;
		bInitialLoadPending = true;
	}

	ImGui::Separator();
	ImGui::PushItemWidth(300.0f);
	ImGui::InputFloat3("Location Offset", FbxLocationOffset);
	ImGui::InputFloat3("Rotation Offset", FbxRotationOffset);
	ImGui::InputFloat("Uniform Scale Offset", &FbxUniformScaleOffset);
	ImGui::SetItemTooltip("Use a positive scale. Location is in meters and rotation is in degrees (X/Y/Z).");
	ImGui::PopItemWidth();

	ImGui::Separator();
	const auto DrawImportType = [&](const char* Label, bool& bEnabled, uint32 Output)
	{
		const bool bAvailable = !Preview || !Preview->IsReady() || (Preview->AvailableOutputs & Output);
		bool bChecked = bAvailable && bEnabled;
		ImGui::BeginDisabled(!bAvailable);
		const bool bChanged = ImGui::Checkbox(Label, &bChecked);
		ImGui::EndDisabled();
		if (bChanged) bEnabled = bChecked;
		return bChanged;
	};
	bool bSelectionChanged = DrawImportType("Skeletal Mesh", bImportSkeletalMesh, FbxPreviewSkeletal);
	ImGui::SameLine();
	bSelectionChanged |= DrawImportType("Static Mesh", bImportStaticMesh, FbxPreviewStatic);
	ImGui::SameLine();
	bSelectionChanged |= DrawImportType("Animation", bImportAnimation, FbxPreviewAnimation);

	// 대상 스켈레톤은 OK를 눌렀을 때 적용하며 원본 Scene을 다시 읽지 않습니다.
	{
		ImGui::TextUnformatted("Skeleton Override");
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.65f);
		bSelectionChanged |= ImGui::InputTextWithHint("##SkeletonOverride", "Use Skeleton from FBX",
			FbxSkeletonOverride, sizeof(FbxSkeletonOverride));

		ImGui::SameLine();
		if (ImGui::Button("Browse"))
		{
			FString Path;
			if (FEditorFileUtils::OpenSkeletonFileDialog(Path))
			{
				strcpy_s(FbxSkeletonOverride, sizeof(FbxSkeletonOverride), Path.c_str());
				bSelectionChanged = true;
			}
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(FbxSkeletonOverride[0] == '\0');
		if (ImGui::Button("Clear"))
		{
			FbxSkeletonOverride[0] = '\0';
			bSelectionChanged = true;
		}
		ImGui::EndDisabled();
	}

	ImGui::Separator();
	const FFbxImportOffset Offset{
		FVector(FbxLocationOffset[0], FbxLocationOffset[1], FbxLocationOffset[2]),
		FVector(FbxRotationOffset[0], FbxRotationOffset[1], FbxRotationOffset[2]),
		FbxUniformScaleOffset
	};
	const bool bValidOffset = Offset.IsValid();
	if (!bValidOffset) ImGui::TextUnformatted("Enter finite offsets and a positive uniform scale.");

	const bool bCanPreview = FbxFilePath[0] != '\0';
	ImGui::BeginDisabled(!bCanPreview);
	const bool bRefresh = ImGui::Button("Reload File");
	ImGui::EndDisabled();
	// 파일 선택 시 목록만 읽습니다. 옵션 변경은 유지한 Scene에 최종 추출 시 적용합니다.
	if (bCanPreview && (bRefresh || (bInitialLoadPending && !bEditingSource)))
	{
		bInitialLoadPending = false;
		bReplaceExisting = false;
		auto Updated = std::make_unique<FFbxImportPreview>();
		FFbxImporter::PrepareImport(FbxFilePath, *Updated, PreviewError);
		Preview = std::move(Updated);
		bSelectionChanged = true;
	}

	const bool bShowPreview = Preview != nullptr;
	if (bShowPreview && Preview->IsReady() && bSelectionChanged)
	{
		const uint32 Selection = (bImportSkeletalMesh ? FbxPreviewSkeletal : 0) |
			(bImportStaticMesh ? FbxPreviewStatic : 0) | (bImportAnimation ? FbxPreviewAnimation : 0);
		Preview->SelectedOutputs = Preview->AvailableOutputs & Selection;
		for (auto& Row : Preview->Rows)
			if (Row.Type == "Skeleton" && Row.Path.ends_with("/Animations/Embedded.skeleton"))
				Row.Outputs = FbxSkeletonOverride[0] == '\0' ? FbxPreviewAnimation : 0;
		FFbxImporter::ValidateImport(*Preview, bReplaceExisting, ValidationError);
	}
	if (bShowPreview) DrawPreview();
	if (bShowPreview && !PreviewError.empty()) ImGui::TextWrapped("%s", PreviewError.c_str());
	if (bShowPreview && !ValidationError.empty()) ImGui::TextWrapped("%s", ValidationError.c_str());
	if (bShowPreview && Preview->IsReady())
		ImGui::TextUnformatted("Choose outputs and names, then click OK to import. Source compatibility is checked during import.");

	ImGui::BeginDisabled(!bShowPreview || !bValidOffset || !bCanPreview || !Preview->IsReady() ||
		!Preview->SelectedOutputs || !ValidationError.empty());
	if (ImGui::Button("OK", ImVec2(100.0f, 0.0f)))
	{
		if (FFbxImporter::SaveImport(*Preview, bReplaceExisting, FbxSkeletonOverride, Offset, PreviewError))
		{
			Preview.reset();
			ImGui::CloseCurrentPopup();
		}
		else if (Preview->IsReady())
		{
			FFbxImporter::ValidateImport(*Preview, bReplaceExisting, ValidationError);
		}
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
	{
		Preview.reset();
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

void FFbxImporterModal::DrawPreview()
{
	bool bChanged = false;
	if (!Preview->Rows.IsEmpty() && ImGui::BeginTable("FBX Output", 4,
		ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
		ImGuiTableFlags_SizingStretchProp, ImVec2(0, 450)))
	{
		ImGui::TableSetupColumn("Asset", ImGuiTableColumnFlags_WidthStretch, 0.12f);
		ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthStretch, 0.20f);
		ImGui::TableSetupColumn("Save Name", ImGuiTableColumnFlags_WidthStretch, 0.23f);
		ImGui::TableSetupColumn("Output Path", ImGuiTableColumnFlags_WidthStretch, 0.45f);
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableHeadersRow();

		for (int32 Index = 0; Index < Preview->Rows.Num(); ++Index)
		{
			auto& Row = Preview->Rows[Index];
			const bool bSelected = (Row.Outputs & Preview->SelectedOutputs) != 0;
			ImGui::PushID(Index);
			ImGui::TableNextRow();
			ImGui::BeginDisabled(!bSelected);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(Row.Type.c_str());
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", Row.SourceName.c_str());
			ImGui::TableNextColumn();
			if (Row.Type == "Static Mesh" || Row.Type == "Skeletal Mesh" || Row.Type == "Animation")
			{
				char Name[256] = {};
				std::copy_n(Row.Name.begin(), (std::min)(Row.Name.size(), sizeof(Name) - 1), Name);
				ImGui::SetNextItemWidth(-FLT_MIN);
				if (ImGui::InputText("##Name", Name, sizeof(Name)))
				{
					Row.Name = Name;
					bChanged = true;
				}
			}
			ImGui::TableNextColumn();
			ImGui::TextWrapped("%s", Row.Path.c_str());
			if (Row.bExists) ImGui::TextUnformatted("Existing file");
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	if (Preview->IsReady())
	{
		bChanged |= ImGui::Checkbox("Replace existing files", &bReplaceExisting);
		if (bChanged)
		{
			PreviewError.clear();
			FFbxImporter::ValidateImport(*Preview, bReplaceExisting, ValidationError);
		}
	}
	if (!Preview->Warnings.IsEmpty() && ImGui::TreeNode("Import Warnings"))
	{
		for (const auto& Warning : Preview->Warnings) ImGui::TextWrapped("%s", Warning.c_str());
		ImGui::TreePop();
	}
}
