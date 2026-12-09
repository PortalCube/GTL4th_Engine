#include "EnginePCH.h"
#include "FbxImporter.h"
#include "Animation/AnimationAssetIO.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Asset/AssetManager.h"

#include <array>
#include <atomic>
#include <chrono>
#include <fstream>

namespace
{
	// 중도 반환 시에도 목록 조회와 최종 추출·저장의 경과 시간을 기록합니다.
	class FFbxStageTimer
	{
	public:
		explicit FFbxStageTimer(const char* InStage)
			: Stage(InStage), Start(std::chrono::steady_clock::now()) {}

		~FFbxStageTimer()
		{
			const double Milliseconds = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - Start).count();
			HTR_LOG(Info, "[FBX Timing] {}: {:.2f} ms", Stage, Milliseconds);
		}

	private:
		const char* Stage;
		std::chrono::steady_clock::time_point Start;
	};

	FbxAxisSystem EngineAxisSystem()
	{
		return FbxAxisSystem(FbxAxisSystem::eZAxis, FbxAxisSystem::eParityEven, FbxAxisSystem::eLeftHanded);
	}

	FbxAMatrix MakeSceneOffset(const FFbxImportOffset& Offset)
	{
		const FQuat Rotation = FRotator(Offset.Rotation.Y, Offset.Rotation.Z, Offset.Rotation.X).Quaternion();
		FbxAMatrix Result;
		Result.SetTQS(FbxVector4(Offset.Location.X, Offset.Location.Y, Offset.Location.Z),
			FbxQuaternion(Rotation.X, Rotation.Y, Rotation.Z, Rotation.W),
			FbxVector4(Offset.UniformScale, Offset.UniformScale, Offset.UniformScale));
		return Result;
	}

	// Node Geometry를 이어 붙이며 정점/Index/Material Slot 참조와 경계를 보정한다.
	void AppendGeometry(const FStaticMeshData& Mesh, FStaticMeshData& Result)
	{
		if (Mesh.Vertices.IsEmpty()) return;
		const uint32 VertexBase = static_cast<uint32>(Result.Vertices.Num());
		const uint32 IndexBase = static_cast<uint32>(Result.Indices.Num());
		const uint32 SlotBase = static_cast<uint32>(Result.MaterialSlots.Num());
		if (Result.Vertices.IsEmpty()) Result.AABB = Mesh.AABB;
		else Result.AABB.Expand(Mesh.AABB);
		Result.Vertices.Append(Mesh.Vertices);
		for (uint32 Index : Mesh.Indices) Result.Indices.Add(VertexBase + Index);
		Result.MaterialSlots.Append(Mesh.MaterialSlots);
		for (const FStaticMeshSection& Section : Mesh.Sections)
			Result.Sections.Add({ IndexBase + Section.StartIndex, Section.IndexCount, SlotBase + Section.MaterialSlotIndex });
	}

	// Cluster의 Bone별 Weight를 Control Point별로 모으고, 동일 Bone 합산 후 상위 Influence를 정규화한다.
	bool ReadControlPointWeights(FbxNode* Node, const TMap<FbxNode*, int32>& BoneIndices, TArray<FSkinWeight>& Result, TArray<FString>& Warnings, FString& Error)
	{
		FbxMesh* Mesh = Node->GetMesh();
		const int32 Count = Mesh->GetControlPointsCount();
		TArray<TMap<int32, double>> Influences;
		Influences.SetNum(Count);
		bool bWarnedLinkMode = false;
		for (int S = 0; S < Mesh->GetDeformerCount(FbxDeformer::eSkin); ++S)
		{
			auto* Skin = static_cast<FbxSkin*>(Mesh->GetDeformer(S, FbxDeformer::eSkin));
			if (Skin->GetSkinningType() == FbxSkin::eDualQuaternion || Skin->GetSkinningType() == FbxSkin::eBlend)
			{
				// TODO: 현재는 Dual Quaternion/Blend도 Linear Skinning으로 처리하여 원본의 변형 방식을 보존하지 못한다.
				// 해당 변형 방식에 필요한 데이터를 출력에 보존하고, 런타임 Skinning도 이를 사용하도록 확장해야 한다.
				Warnings.Add("FBX: Dual Quaternion/Blend skin imported as Linear: " + FString(Node->GetName()));
			}
			for (int C = 0; C < Skin->GetClusterCount(); ++C)
			{
				FbxCluster* Cluster = Skin->GetCluster(C);
				const int32* BoneIndex = BoneIndices.Find(Cluster->GetLink());
				if (!BoneIndex) { Error = "FBX: weight Cluster Link is outside skeleton: " + FString(Node->GetName()); return false; }
				if (Cluster->GetLinkMode() != FbxCluster::eNormalize && !bWarnedLinkMode)
				{
					Warnings.Add("FBX: TotalOne/Additive weights normalized for Linear skinning: " + FString(Node->GetName()));
					bWarnedLinkMode = true;
				}
				const int Entries = Cluster->GetControlPointIndicesCount();
				const int* Points = Cluster->GetControlPointIndices();
				const double* Weights = Cluster->GetControlPointWeights();
				if (Entries < 0 || (Entries > 0 && (!Points || !Weights))) { Error = "FBX: invalid Cluster weight arrays: " + FString(Node->GetName()); return false; }
				for (int I = 0; I < Entries; ++I)
				{
					const int CP = Points[I];
					const double Weight = Weights[I];
					if (CP < 0 || CP >= Count || !std::isfinite(Weight) || Weight < 0) { Error = "FBX: invalid Control Point index or weight: " + FString(Node->GetName()); return false; }
					if (Weight == 0) continue;
					double& Sum = Influences[CP].FindOrAdd(*BoneIndex);
					Sum += Weight;
					if (!std::isfinite(Sum)) { Error = "FBX: weight sum overflow: " + FString(Node->GetName()); return false; }
				}
			}
		}
		Result.SetNum(Count);
		for (int32 CP = 0; CP < Count; ++CP)
		{
			TArray<std::pair<int32, double>> Sorted;
			for (const auto& Influence : Influences[CP]) Sorted.Add({ Influence.first, Influence.second });
			if (Sorted.IsEmpty())
			{
				// TODO: 현재는 양수 Weight가 없는 Control Point가 하나라도 있으면 Import 전체가 실패한다.
				// 이런 정점의 처리 정책을 먼저 정하고, 임의 Bone에 귀속하지 않으면서 Import를 계속할 대체 처리를 추가해야 한다.
				Error = "FBX: Control Point has no positive influence: " + FString(Node->GetName()) + " [" + std::to_string(CP) + "]";
				return false;
			}
			// 동률은 Bone 번호로 정렬하여 TMap 순회 순서와 관계없이 같은 결과를 만든다.
			std::sort(Sorted.begin(), Sorted.end(), [](const auto& A, const auto& B)
			{
				return A.second != B.second ? A.second > B.second : A.first < B.first;
			});
			const int32 Used = std::min(MaxBoneInfluences, Sorted.Num());
			double Sum = 0;
			for (int32 I = 0; I < Used; ++I) Sum += Sorted[I].second;
			if (!std::isfinite(Sum)) { Error = "FBX: weight sum overflow: " + FString(Node->GetName()); return false; }
			FSkinWeight Weight;
			for (int32 I = 0; I < Used; ++I)
			{
				Weight.BoneIndex[I] = static_cast<uint8>(Sorted[I].first);
				Weight.Weight[I] = static_cast<float>(Sorted[I].second / Sum);
			}
			Result[CP] = Weight;
		}
		return true;
	}

	bool IsBoneNode(FbxNode* Node)
	{
		const FbxNodeAttribute* Attribute = Node->GetNodeAttribute();
		if (!Attribute) return false;
		const auto Type = Attribute->GetAttributeType();
		return Type == FbxNodeAttribute::eSkeleton || Type == FbxNodeAttribute::eNull || Type == FbxNodeAttribute::eMesh;
	}

	FbxNode* FindSkeletonRoot(FbxNode* Node, FbxScene* Scene, bool bIsBlender)
	{
		while (FbxNode* Parent = Node->GetParent())
		{
			if (Parent == Scene->GetRootNode() || !IsBoneNode(Parent)) break;
			const auto Type = Parent->GetNodeAttribute()->GetAttributeType();
			// Blender의 Armature 컨테이너는 Bone에서 제외한다. 그 Transform은 Root의 Global에 남는다.
			if (bIsBlender && Type == FbxNodeAttribute::eNull && Parent->GetParent() == Scene->GetRootNode() && _stricmp(Parent->GetName(), "armature") == 0) break;
			// UE GetRootSkeleton처럼 Skin Mesh가 Bone의 조상인 경우 그 Mesh까지 올라가지 않는다.
			if (Type == FbxNodeAttribute::eMesh && Parent->GetMesh()->GetDeformerCount(FbxDeformer::eSkin) > 0) break;
			Node = Parent;
		}
		return Node;
	}

	void CollectBoneNodes(FbxNode* Node, TArray<FbxNode*>& Nodes)
	{
		if (!IsBoneNode(Node)) return;
		Nodes.Add(Node);
		for (int Child = 0; Child < Node->GetChildCount(); ++Child) CollectBoneNodes(Node->GetChild(Child), Nodes);
	}

	// 이 Bone의 Bind Global을 Bind Pose → Cluster Link → 현재 Global 순서로 찾는다.
	// "Bone missing from Bind Pose"는 파일의 모든 Bind Pose에서 이 Node를 찾지 못했다는 뜻이다.
	// 파일 전체에 Bind Pose가 없거나 Import에 실패했다는 뜻은 아니다. Weight 없는 IK/보조 Bone도
	// Skeleton에 포함하므로, 이런 Bone의 Bind Pose 항목이 원본에 없으면 같은 경고가 발생할 수 있다.
	// Bind Pose에 있으면 저장된 Global 행렬을 사용한다. 없으면 경고를 남긴 뒤 이 Node를 Link로
	// 참조하는 Cluster의 TransformLinkMatrix를 사용하고, 그런 Cluster도 없으면 현재 Global을 사용한다.
	// 현재 Global을 사용하는 경우 원래 Bind 시점의 자세를 복구하는 것은 아니며, 현재 자세를 Bind로 삼는다.
	// Bone 자체는 제외하지 않는다. 호출부가 반환된 Global로 Local Bind와 Inverse Bind를 구성한다.
	FbxAMatrix ReadBindGlobal(FbxScene* Scene, FbxNode* Node, const TArray<FbxCluster*>& Clusters, TArray<FString>& Warnings)
	{
		FbxAMatrix Global;
		for (int I = 0; I < Scene->GetPoseCount(); ++I)
		{
			FbxPose* Pose = Scene->GetPose(I);
			if (!Pose->IsBindPose()) continue;
			const int Index = Pose->Find(Node);
			if (Index < 0) continue;
			const FbxMatrix& Matrix = Pose->GetMatrix(Index);
			std::copy_n(static_cast<const double*>(Matrix), 16, static_cast<double*>(Global));
			return Global;
		}
		Warnings.Add("Bone missing from Bind Pose; using Cluster Link or current Global: " + FString(Node->GetName()));
		for (FbxCluster* Cluster : Clusters)
		{
			if (Cluster->GetLink() != Node) continue;
			Cluster->GetTransformLinkMatrix(Global);
			return Global;
		}
		return Node->EvaluateGlobalTransform();
	}

	bool IsFiniteMatrix(const FbxAMatrix& Matrix)
	{
		const double* Values = Matrix;
		return std::all_of(Values, Values + 16, [](double Value) { return std::isfinite(Value); });
	}

	using FVertexKey = std::pair<int32, std::array<float, 9>>;

	// OBJ Importer와 같은 방식으로 정점 조합의 해시를 만든다.
	struct FVertexKeyHash
	{
		size_t operator()(const FVertexKey& Key) const
		{
			size_t Hash = std::hash<int32>{}(Key.first);
			for (float Value : Key.second)
				Hash = Hash * 31 + std::hash<float>{}(Value);
			return Hash;
		}
	};

	std::filesystem::path PathOf(const FString& Text)
	{
		return std::filesystem::path(std::u8string(Text.begin(), Text.end()));
	}

	void Warn(TArray<FString>& Warnings, const FString& Text)
	{
		if (std::find(Warnings.begin(), Warnings.end(), Text) == Warnings.end()) Warnings.Add(Text);
	}

	FVector ToVector(const FbxVector4& Value)
	{
		return FVector(static_cast<float>(Value[0]), static_cast<float>(Value[1]), static_cast<float>(Value[2]));
	}

	// Mapping은 대상 칸을, Reference는 그 칸이 값인지 값 배열의 Index인지를 결정한다.
	template <typename Element, typename Value>
	bool ReadElement(const Element* Layer, int ControlPoint, int PolygonVertex, int Polygon, Value& OutValue, FString& Error)
	{
		int Index;
		switch (Layer->GetMappingMode())
		{
		case FbxLayerElement::eByControlPoint: Index = ControlPoint; break;
		case FbxLayerElement::eByPolygonVertex: Index = PolygonVertex; break;
		case FbxLayerElement::eByPolygon: Index = Polygon; break;
		case FbxLayerElement::eAllSame: Index = 0; break;
		default: Error = "unsupported layer mapping"; return false;
		}
		if (Layer->GetReferenceMode() == FbxLayerElement::eIndexToDirect)
		{
			if (Index < 0 || Index >= Layer->GetIndexArray().GetCount()) { Error = "layer index array out of range"; return false; }
			Index = Layer->GetIndexArray().GetAt(Index);
		}
		else if (Layer->GetReferenceMode() != FbxLayerElement::eDirect)
		{
			Error = "unsupported layer reference mode";
			return false;
		}
		if (Index < 0 || Index >= Layer->GetDirectArray().GetCount()) { Error = "layer direct array out of range"; return false; }
		OutValue = Layer->GetDirectArray().GetAt(Index);
		return true;
	}

	// SDK 기본 추출은 동일 파일명의 공유 Texture 경로를 잘못 연결할 수 있어 원본 전체 경로로 대응시킨다.
	// Open 중에만 사용하는 상태다. 추출 파일의 수명은 호출자가 관리하는 작업 폴더를 따른다.
	struct FEmbeddedExtraction
	{
		std::filesystem::path Folder;
		TMap<FString, FString> Files;
		FString Error;

		static FString Key(const char* Name)
		{
			const auto Text = PathOf(Name).lexically_normal().generic_u8string();
			return FString(Text.begin(), Text.end());
		}

		static FbxCallback::State Read(void* User, FbxClassId Hint, const char* Name, const void* Data, size_t Size)
		{
			// 현재 Import 대상은 이미지다. 다른 Embedded media는 디스크에 추출하지 않는다.
			if (Hint != FbxVideo::ClassId) return FbxCallback::eHandled;
			auto& State = *static_cast<FEmbeddedExtraction*>(User);
			if (!State.Error.empty()) return FbxCallback::eFailure;
			try
			{
				if (!Name || !*Name || !Data || !Size) { State.Error = "FBX: empty embedded texture"; return FbxCallback::eFailure; }
				const FString Original = Key(Name);
				if (State.Files.Contains(Original)) return FbxCallback::eHandled;
				// 서로 다른 폴더의 동일 파일명도 보존하며, 원본 경로를 추출 대상 경로로 사용하지 않는다.
				const auto Directory = State.Folder / std::to_string(State.Files.Num());
				std::filesystem::create_directory(Directory);
				const auto Target = Directory / PathOf(Name).filename();
				std::ofstream File(Target, std::ios::binary | std::ios::trunc);
				File.write(static_cast<const char*>(Data), static_cast<std::streamsize>(Size));
				File.close();
				if (!File) { State.Error = "FBX: cannot extract embedded texture: " + Original; return FbxCallback::eFailure; }
				const auto Text = Target.generic_u8string();
				State.Files.Add(Original, FString(Text.begin(), Text.end()));
				return FbxCallback::eHandled;
			}
			catch (const std::exception& Exception)
			{
				State.Error = "FBX: embedded texture extraction failed: " + FString(Exception.what());
				return FbxCallback::eFailure;
			}
		}

		void ResolveTextures(FbxScene* Scene) const
		{
			for (int I = 0; I < Scene->GetSrcObjectCount<FbxFileTexture>(); ++I)
			{
				FbxFileTexture* Texture = Scene->GetSrcObject<FbxFileTexture>(I);
				if (const FString* Extracted = Files.Find(Key(Texture->GetFileName()))) Texture->SetFileName(Extracted->c_str());
			}
		}
	};

	// Material의 지정 속성에 연결된 첫 File Texture를 찾아 원본 또는 추출 파일의 절대 경로를 반환한다.
	// 절대 경로 → FBX 폴더+상대 경로 → FBX 폴더+파일명 순으로 탐색하며, 파일 복사/이미지 로딩은 하지 않는다.
	// 연결이 없으면 빈 경로를 반환하고, 파일 누락이나 지원하지 않는 Texture 방식은 경고로 알린다.
	FString ReadTexture(FbxSurfaceMaterial* Material, const char* PropertyName, const std::filesystem::path& Folder, const char* UVName, TArray<FString>& Warnings)
	{
		const FbxProperty Property = Material->FindProperty(PropertyName);
		if (!Property.IsValid()) return {};
		if (Property.GetSrcObjectCount<FbxLayeredTexture>() > 0)
		{
			Warn(Warnings, "Layered texture is unsupported: " + FString(Material->GetName()));
			return {};
		}
		const int Count = Property.GetSrcObjectCount<FbxFileTexture>();
		if (!Count) return {};
		if (Count > 1) Warn(Warnings, "Only the first file texture is used: " + FString(Material->GetName()));
		FbxFileTexture* Texture = Property.GetSrcObject<FbxFileTexture>(0);
		const FString TextureUV = Texture->UVSet.Get().Buffer();
		if (!TextureUV.empty() && TextureUV != "default" && TextureUV != UVName) Warn(Warnings, "Texture requests an unused UV set: " + TextureUV);
		const auto FileName = PathOf(Texture->GetFileName());
		const auto RelativeName = PathOf(Texture->GetRelativeFileName());
		const auto Relative = RelativeName.empty() ? FileName : RelativeName;
		const auto Leaf = FileName.empty() ? RelativeName.filename() : FileName.filename();
		const std::array<std::filesystem::path, 3> Candidates = { FileName.is_absolute() ? FileName : std::filesystem::path(), !Relative.empty() && !Relative.is_absolute() ? Folder / Relative : std::filesystem::path(), Leaf.empty() ? std::filesystem::path() : Folder / Leaf };
		for (const auto& Candidate : Candidates)
		{
			std::error_code EC;
			if (Candidate.empty() || !std::filesystem::is_regular_file(Candidate, EC)) continue;
			const auto Absolute = std::filesystem::absolute(Candidate, EC);
			if (EC) continue;
			const auto Text = Absolute.lexically_normal().generic_u8string();
			return FString(Text.begin(), Text.end());
		}
		Warn(Warnings, "Texture file not found: " + FString(Material->GetName()) + "/" + PropertyName + " : " + Texture->GetFileName());
		return {};
	}

	// Node의 Material 순서를 유지하여 Slot 표를 만들고 이름, Diffuse 색상, Diffuse/Normal Texture 경로를 채운다.
	// NormalMap 경로를 찾지 못하면 Bump를 대신 조회하고, Material이 없는 Node에는 기본 Slot 하나를 만든다.
	// 여기서는 Slot 표만 만들며, 삼각형별 Slot 지정과 Section 구성은 ReadMeshNode에서 처리한다.
	void ReadMaterials(FbxNode* Node, const std::filesystem::path& Folder, const char* UVName, TArray<FStaticMaterialSlot>& Slots, TArray<FString>& Warnings)
	{
		for (int I = 0; I < std::max(1, Node->GetMaterialCount()); ++I)
		{
			FStaticMaterialSlot Slot;
			Slot.Name = "Default";
			FbxSurfaceMaterial* Material = I < Node->GetMaterialCount() ? Node->GetMaterial(I) : nullptr;
			if (Material)
			{
				Slot.Name = Material->GetName();
				const FbxProperty Diffuse = Material->FindProperty(FbxSurfaceMaterial::sDiffuse);
				if (Diffuse.IsValid())
				{
					const FbxDouble3 Color = Diffuse.Get<FbxDouble3>();
					Slot.BaseColor = FVector4(static_cast<float>(Color[0]), static_cast<float>(Color[1]), static_cast<float>(Color[2]), 1.0f);
				}
				Slot.DiffuseTexturePath = ReadTexture(Material, FbxSurfaceMaterial::sDiffuse, Folder, UVName, Warnings);
				Slot.NormalTexturePath = ReadTexture(Material, FbxSurfaceMaterial::sNormalMap, Folder, UVName, Warnings);
				if (Slot.NormalTexturePath.empty()) Slot.NormalTexturePath = ReadTexture(Material, FbxSurfaceMaterial::sBump, Folder, UVName, Warnings);
			}
			Slots.Add(std::move(Slot));
		}
	}

	// 삼각형화가 끝난 Mesh 하나에서 엔진 기준 Geometry/Material과 정점별 Control Point 번호를 추출한다.
	// Node와 Skin 유무도 보관하여 후속 Skeleton 분류와 Weight 연결에 사용한다. 여기서는 Bone/Weight를 읽지 않는다.
	bool ReadMeshNode(FbxNode* Node, FbxMesh* Mesh, const FbxAMatrix& Global, const std::filesystem::path& Folder, FFbxMeshNodeData& Result, TArray<FString>& Warnings, FString& Error)
	{
		Result.Node = Node;
		Result.bHasSkin = Mesh->GetDeformerCount(FbxDeformer::eSkin) > 0;
		FStaticMeshData& Geometry = Result.Geometry;
		if (!Mesh->GetPolygonCount()) { Warn(Warnings, "Empty mesh: " + FString(Node->GetName())); return true; }

		// multiple layer에 대한 처리는 하지 않는다.
		FbxLayer* Layer = Mesh->GetLayer(0);
		if (!Layer || !Layer->GetNormals())
		{
			if (!Mesh->GenerateNormals(true, false)) { Error = "normal generation failed"; return false; }
			Layer = Mesh->GetLayer(0);
			Warn(Warnings, "Missing normals generated: " + FString(Node->GetName()));
		}
		if (!Layer || !Layer->GetNormals()) { Error = "no normal layer"; return false; }

		const auto* Normals = Layer->GetNormals();
		const auto* UVs = Layer->GetUVs();
		const auto* Colors = Layer->GetVertexColors();
		const auto* Materials = Layer->GetMaterials();
		if (!UVs) Warn(Warnings, "Missing UVs use (0,0): " + FString(Node->GetName()));
		if (Mesh->GetElementUVCount() > 1) Warn(Warnings, "Only the first layer-0 UV set is used: " + FString(Node->GetName()));
		if (Mesh->GetDeformerCount(FbxDeformer::eBlendShape)) Warn(Warnings, "Blend shapes are not imported: " + FString(Node->GetName()));
		if (Mesh->GetDeformerCount(FbxDeformer::eVertexCache)) Warn(Warnings, "Vertex cache deformation is not imported: " + FString(Node->GetName()));

		// Mesh 자체에 적용되는 Geometric Translation/Rotation/Scale을 G 행렬로 만든다.
		// 전달받은 현재 또는 Bind Global과 결합해 정점을 굽고, Normal에는 결합 행렬의 역전치를 적용한다.
		FbxAMatrix Geometric;
		Geometric.SetT(Node->GetGeometricTranslation(FbxNode::eSourcePivot));
		Geometric.SetR(Node->GetGeometricRotation(FbxNode::eSourcePivot));
		Geometric.SetS(Node->GetGeometricScaling(FbxNode::eSourcePivot));
		
		// SDK는 열벡터이므로 엔진의 p*G*M에 해당하는 행렬은 M*G다.
		const FbxAMatrix Total = Global * Geometric;
		// 좌표계 반사와 Polygon 순서는 DeepConvertScene에서 변환됐다.
		// 여기서는 정점에 굽는 Geometric/Global의 음수 Scale에 의한 뒤집기만 검사한다.
		const double FinalDeterminant = Total.Determinant();
		if (!std::isfinite(FinalDeterminant) || FinalDeterminant == 0) { Error = "singular/non-finite mesh transform"; return false; }
		
		const FbxAMatrix NormalMatrix = Total.Inverse().Transpose();
		
		ReadMaterials(Node, Folder, UVs ? UVs->GetName() : "", Geometry.MaterialSlots, Warnings);
		
		std::vector<TArray<uint32>> SlotIndices(Geometry.MaterialSlots.Num());
		TMap<FVertexKey, uint32, FVertexKeyHash> VerticesByValue;
		// 삼각형마다 Material Slot을 정하고, 세 Polygon Vertex를 엔진 정점 번호로 변환한다.
		// 정점 조합은 Node 전체에서 공유하고, 삼각형 Index는 Slot별로 모아 나중에 Section으로 묶는다.
		for (int Polygon = 0; Polygon < Mesh->GetPolygonCount(); ++Polygon)
		{
			if (Mesh->GetPolygonSize(Polygon) != 3) { Error = "triangulation left a non-triangle"; return false; }
			int Slot = 0;
			// ByPolygon이면 현재 Polygon 칸, AllSame이면 0번 칸을 읽는다.
			// Material IndexArray의 값은 Node의 Material Slot 번호다. 누락되거나 범위를 벗어나면 Slot 0을 사용한다.
			if (Materials)
			{
				const auto Mapping = Materials->GetMappingMode();
				if (Mapping != FbxLayerElement::eByPolygon && Mapping != FbxLayerElement::eAllSame) { Error = "unsupported material mapping"; return false; }
				if (Materials->GetReferenceMode() != FbxLayerElement::eIndexToDirect) { Error = "unsupported material reference mode"; return false; }
				const int Index = Mapping == FbxLayerElement::eAllSame ? 0 : Polygon;
				Slot = Index < Materials->GetIndexArray().GetCount() ? Materials->GetIndexArray().GetAt(Index) : -1;
				if (Slot < 0 || Slot >= Geometry.MaterialSlots.Num()) { Slot = 0; Warn(Warnings, "Invalid material assignment uses slot 0: " + FString(Node->GetName())); }
			}
			else Warn(Warnings, "Missing material layer uses slot 0: " + FString(Node->GetName()));
			uint32 Triangle[3];
			// 각 꼭짓점의 CP(위치 번호)와 PV(Polygon Vertex 칸 번호)로 Normal/UV/Color를 조회한다.
			// 엔진 좌표계의 Position/Normal을 옮기고 Normal 정규화와 UV의 V 반전을 적용한다.
			// 같은 (CP, Normal, UV, Color) 조합은 기존 정점을 재사용하고, 새 정점이면 CP 대응표와 AABB도 갱신한다.
			// Triangle에 넣는 값은 CP 번호가 아니라 최종 Geometry.Vertices의 정점 번호다.
			for (int Corner = 0; Corner < 3; ++Corner)
			{
				const int CP = Mesh->GetPolygonVertex(Polygon, Corner);
				if (CP < 0 || CP >= Mesh->GetControlPointsCount()) { Error = "control point index out of range"; return false; }
				const int PV = Mesh->GetPolygonVertexIndex(Polygon) + Corner;
				FbxVector4 Normal;
				FbxVector2 UV(0, 0);
				FbxColor Color(1, 1, 1, 1);
				if (!ReadElement(Normals, CP, PV, Polygon, Normal, Error)) return false;
				if (UVs && !ReadElement(UVs, CP, PV, Polygon, UV, Error)) return false;
				if (Colors && !ReadElement(Colors, CP, PV, Polygon, Color, Error)) return false;
				// 방향에는 3x3 성분만 곱하여 평행이동을 제외한다.
				FbxVector4 TransformedNormal(0, 0, 0, 0);
				for (int Row = 0; Row < 3; ++Row)
					for (int Column = 0; Column < 3; ++Column) TransformedNormal[Row] += NormalMatrix.Get(Column, Row) * Normal[Column];
				const double Length = std::sqrt(TransformedNormal[0] * TransformedNormal[0] + TransformedNormal[1] * TransformedNormal[1] + TransformedNormal[2] * TransformedNormal[2]);
				if (!std::isfinite(Length) || Length == 0) { Error = "zero/non-finite normal"; return false; }
				FVertex Vertex;
				Vertex.Position = ToVector(Total.MultT(Mesh->GetControlPointAt(CP)));
				Vertex.Normal = ToVector(TransformedNormal / Length);
				Vertex.UV = FVector2(static_cast<float>(UV[0]), UVs ? static_cast<float>(1.0 - UV[1]) : 0.0f);
				Vertex.Color = FVector4(static_cast<float>(Color.mRed), static_cast<float>(Color.mGreen), static_cast<float>(Color.mBlue), static_cast<float>(Color.mAlpha));
				const FVertexKey Key{ CP, { Vertex.Normal.X, Vertex.Normal.Y, Vertex.Normal.Z, Vertex.UV.X, Vertex.UV.Y, Vertex.Color.X, Vertex.Color.Y, Vertex.Color.Z, Vertex.Color.W } };
				if (!std::isfinite(Vertex.Position.X) || !std::isfinite(Vertex.Position.Y) || !std::isfinite(Vertex.Position.Z) || !std::all_of(Key.second.begin(), Key.second.end(), [](float V) { return std::isfinite(V); })) { Error = "non-finite vertex attribute"; return false; }
				if (const uint32* ExistingIndex = VerticesByValue.Find(Key))
				{
					Triangle[Corner] = *ExistingIndex;
				}
				else
				{
					const uint32 NewIndex = static_cast<uint32>(Geometry.Vertices.Num());
					VerticesByValue.Add(Key, NewIndex);
					if (Geometry.Vertices.IsEmpty()) Geometry.AABB = { Vertex.Position, Vertex.Position };
					else Geometry.AABB.Expand({ Vertex.Position, Vertex.Position });
					Geometry.Vertices.Add(Vertex);
					Result.ControlPointIndices.Add(CP);
					Triangle[Corner] = NewIndex;
				}
			}
			if (FinalDeterminant < 0) std::swap(Triangle[1], Triangle[2]);
			for (uint32 Index : Triangle) SlotIndices[Slot].Add(Index);
		}
		// Slot별로 모아 둔 Index를 최종 배열에 이어 붙여 같은 Material을 쓰는 삼각형이 연속하도록 한다.
		// 각 Section에는 이어 붙이기 전 시작 위치, Index 개수, Material Slot 번호를 기록한다. 사용하지 않은 Slot은 Section을 만들지 않는다.
		for (int Slot = 0; Slot < Geometry.MaterialSlots.Num(); ++Slot)
		{
			if (SlotIndices[Slot].IsEmpty()) continue;
			Geometry.Sections.Add({ static_cast<uint32>(Geometry.Indices.Num()), static_cast<uint32>(SlotIndices[Slot].Num()), static_cast<uint32>(Slot) });
			Geometry.Indices.Append(SlotIndices[Slot]);
		}
		return true;
	}
}

FFbxImporter::~FFbxImporter()
{
	Close();
}

bool FFbxImporter::Open(const FString& Path, FString& OutError, const FString& ExtractionFolder)
{
	Close();
	OutError.clear();

	Manager = FbxManager::Create();
	if (!Manager)
	{
		OutError = "FBX: failed to create SDK manager";
		return false;
	}

	FbxIOSettings* Settings = FbxIOSettings::Create(Manager, IOSROOT);	// IOSRoot라는 이름으로 FbxIOSettings 객체를 생성
	if (!Settings)
	{
		OutError = "FBX: failed to create IO settings";
		Close();
		return false;
	}
	Manager->SetIOSettings(Settings);


	// Asset Import는 호출자가 관리하는 임시 폴더로 추출한다. 폴더 없는 Scene 조회는 디스크에 쓰지 않는다.
	Settings->SetBoolProp(IMP_FBX_EXTRACT_EMBEDDED_DATA, !ExtractionFolder.empty());

	Scene = FbxScene::Create(Manager, "ImportScene");
	// importer에 이름을 지정하면, 이름을 기반으로 로그를 남길 때 유용하게 사용할 수 있지만
	// 현재는 multiple importer가 필요하지 않아서 이름은 지정하지 않았다.
	FbxImporter* Reader = FbxImporter::Create(Manager, "");
	if (!Scene || !Reader)
	{
		OutError = "FBX: failed to create scene or reader";
		Close();
		return false;
	}

	if (!Reader->Initialize(Path.c_str(), -1, Settings))
	{
		OutError = "FBX: cannot open '" + Path + "': " + Reader->GetStatus().GetErrorString();
		Close();
		return false;
	}
	if (!Reader->IsFBX())
	{
		OutError = "FBX: not an FBX file: '" + Path + "'";
		Close();
		return false;
	}
	FEmbeddedExtraction Extraction;
	FbxEmbeddedFileCallback* Callback = nullptr;
	if (!ExtractionFolder.empty())
	{
		Extraction.Folder = PathOf(ExtractionFolder);
		Reader->SetEmbeddingExtractionFolder(ExtractionFolder.c_str());
		Callback = FbxEmbeddedFileCallback::Create(Manager, "EmbeddedTextures");
		if (!Callback || Callback->RegisterReadFunction(FEmbeddedExtraction::Read, &Extraction) < 0)
		{
			OutError = "FBX: cannot create embedded texture callback";
			Close();
			return false;
		}
		// Initialize가 callback을 초기화하므로 Initialize 이후, Import 이전에 등록한다.
		Reader->SetEmbeddedFileReadCallback(Callback);
	}
	const bool Imported = Reader->Import(Scene);
	// callback의 지역 상태를 가리키는 포인터가 Open 반환 뒤에 남지 않도록 해제한다.
	if (Callback)
	{
		Reader->SetEmbeddedFileReadCallback(nullptr);
		Callback->Destroy();
	}
	if (!Imported || !Extraction.Error.empty())
	{
		OutError = Extraction.Error.empty() ? "FBX: cannot import '" + Path + "': " + Reader->GetStatus().GetErrorString() : Extraction.Error;
		Close();
		return false;
	}
	Extraction.ResolveTextures(Scene);

	// Creator는 Reader가 살아 있을 때 읽어 두고 Blender Armature 예외 판별에 사용한다.
	const FbxIOFileHeaderInfo* Header = Reader->GetFileHeaderInfo();
	bIsBlender = Header && FString(Header->mCreator.Buffer()).starts_with("Blender");
	// 파일 읽기는 끝났으므로 Reader를 닫고 메모리에 있는 Scene만 유지한다.
	Reader->Destroy();
	SourcePath = Path;
	return true;
}

void FFbxImporter::Close()
{
	ClearSkeletonData();
	MeshNodes.Empty();
	bIsBlender = false;
	bScenePrepared = false;
	SceneOffset.SetIdentity();
	// Manager가 아직 남아 있는 Reader, Scene, IOSettings를 함께 해제한다.
	if (Manager)
	{
		Manager->Destroy();
	}
	Manager = nullptr;
	Scene = nullptr;
	SourcePath.clear();
}

bool FFbxImporter::PrepareScene(FString& OutError)
{
	if (!Scene)
	{
		OutError = "FBX: no scene is open";
		return false;
	}

	if (bScenePrepared) return true;

	FbxRootNodeUtility::RemoveAllFbxRoots(Scene);
	// Mesh/Bone을 읽기 전에 장면 전체를 엔진 좌표계(+Z 위, +X 앞, 왼손)로 맞춘다.
	// DeepConvertScene은 Transform뿐 아니라 정점/Normal, Polygon 순서, Pose/Cluster도 변환한다.
	// 이후 값을 옮길 때 Y나 Quaternion을 다시 반전하지 않는다.
	const FbxAxisSystem Target = EngineAxisSystem();
	if (Scene->GetGlobalSettings().GetAxisSystem() != Target) Target.DeepConvertScene(Scene);
	// 엔진의 1유닛은 1m이므로 정점과 바인드 포즈를 추출하기 전에 장면 단위를 맞춥니다.
	const FbxSystemUnit SourceUnit = Scene->GetGlobalSettings().GetSystemUnit();
	const double MetersPerUnit = SourceUnit.GetConversionFactorTo(FbxSystemUnit::m);
	if (!std::isfinite(MetersPerUnit) || MetersPerUnit <= 0.0)
	{
		OutError = "FBX: invalid scene unit";
		return false;
	}
	if (SourceUnit != FbxSystemUnit::m) FbxSystemUnit::m.ConvertScene(Scene);
	// 축/단위 변환 전 자식 Node의 Global 캐시가 남지 않도록 비운다. UE ConvertScene 경로와 같은 처리다.
	Scene->GetAnimationEvaluator()->Reset();
	bScenePrepared = true;
	return true;
}

// 열린 Scene의 축/단위를 변환한 뒤, Mesh Node별 Geometry/Material과 Control Point 대응표를 만든다.
// 모든 Node 추출이 성공했을 때만 Results를 MeshNodes에 보관한다.
bool FFbxImporter::ReadMeshData(TArray<FString>& OutWarnings, FString& OutError)
{
	ClearSkeletonData();
	MeshNodes.Empty();
	OutWarnings.Empty();
	OutError.clear();
	if (!PrepareScene(OutError)) return false;

	FbxGeometryConverter Converter(Manager);
	TArray<FFbxMeshNodeData> Results;
	// Scene의 Node 목록에서 Mesh를 찾는다. Mesh가 없는 Node는 건너뛴다.
	// 지원하지 않는 Geometry/복수 Mesh Attribute는 오류로 처리하고,
	// 각 Mesh를 삼각형화한 뒤 새 Mesh에서 Node별 데이터를 추출한다.
	for (int I = 0; I < Scene->GetNodeCount(); ++I)
	{
		FbxNode* Node = Scene->GetNode(I);
		int MeshCount = 0;
		for (int A = 0; A < Node->GetNodeAttributeCount(); ++A)
		{
			const auto Type = Node->GetNodeAttributeByIndex(A)->GetAttributeType();
			if (Type == FbxNodeAttribute::eMesh) 
				++MeshCount;
			if (Type == FbxNodeAttribute::eNurbs || Type == FbxNodeAttribute::eNurbsSurface || Type == FbxNodeAttribute::ePatch) 
			{ 
				OutError = "FBX: unsupported Patch/NURBS: " + FString(Node->GetName()); 
				return false; 
			}
		}
		if (!MeshCount) continue;
		if (MeshCount != 1 || !Node->GetMesh()) 
		{ 
			OutError = "FBX: unsupported multiple/non-default mesh attributes: " + FString(Node->GetName()); 
			return false; 
		}

		// replace를 true로 하였기때문에, 기존 데이터는 사라지고, 삼각형으로 변환된 데이터만 남게 된다.
		if (!Converter.Triangulate(Node->GetMesh(), true)) 
		{ 
			OutError = "FBX: triangulation failed: " + FString(Node->GetName()); 
			return false; 
		}
		// Triangulate가 기존 Mesh를 교체할 수 있으므로 Node에서 다시 얻는다.
		FFbxMeshNodeData Result;
		if (!ReadMeshNode(Node, Node->GetMesh(), SceneOffset * Node->EvaluateGlobalTransform(), PathOf(SourcePath).parent_path(), Result, OutWarnings, OutError))
		{
			OutError = "FBX: " + FString(Node->GetName()) + ": " + OutError;
			return false;
		}
		Results.Add(std::move(Result));
	}
	if (Results.IsEmpty()) { OutError = "FBX: no mesh nodes"; return false; }
	MeshNodes = std::move(Results);
	return true;
}

// Node별로 추출한 Geometry를 하나의 Static 출력 데이터로 합친다.
// Skin이 있는 Node도 포함하며, 이미 구워진 Position/Normal에 Transform을 다시 적용하지 않는다.
void FFbxImporter::BuildStaticMesh(FStaticMeshData& OutData) const
{
	OutData = {};
	for (const FFbxMeshNodeData& Node : MeshNodes)
		AppendGeometry(Node.Geometry, OutData);
}


void FFbxImporter::ClearSkeletonData()
{
	Bones.Empty();
	BoneIndices.Empty();
	RigidBindMeshes.Empty();
	for (FFbxMeshNodeData& Mesh : MeshNodes) Mesh.RigidBoneIndex = -1;
}

bool FFbxImporter::ReadBoneHierarchy(bool bAllowUnskinned, TArray<FBoneInfo>& ResultBones,
	TMap<FbxNode*, int32>& ResultIndices, TArray<FbxAMatrix>& BindGlobals,
	TArray<FString>& OutWarnings, FString& OutError)
{
	// 여러 Mesh의 Cluster를 모아 Bone 계층과 Bind를 조회한다. Weight 값은 읽지 않는다.
	TArray<FbxCluster*> Clusters;
	FbxNode* Root = nullptr;
	for (int Index = 0; Index < Scene->GetNodeCount(); ++Index)
	{
		FbxNode* MeshNode = Scene->GetNode(Index);
		FbxMesh* Geometry = MeshNode->GetMesh();
		if (!Geometry) continue;
		for (int S = 0; S < Geometry->GetDeformerCount(FbxDeformer::eSkin); ++S)
		{
			auto* Skin = static_cast<FbxSkin*>(Geometry->GetDeformer(S, FbxDeformer::eSkin));
			if (!Skin->GetClusterCount()) { OutError = "FBX: Skin has no clusters: " + FString(MeshNode->GetName()); return false; }
			for (int C = 0; C < Skin->GetClusterCount(); ++C)
			{
				FbxCluster* Cluster = Skin->GetCluster(C);
				FbxNode* Link = Cluster->GetLink();
				if (!Link) { OutError = "FBX: Cluster has no Link: " + FString(MeshNode->GetName()); return false; }
				FbxNode* Candidate = FindSkeletonRoot(Link, Scene, bIsBlender);
				if (Root && Root != Candidate) { OutError = "FBX: multiple skeleton roots"; return false; }
				Root = Candidate;
				Clusters.Add(Cluster);
			}
		}
	}
	// 메시가 없는 애니메이션 FBX는 Skeleton 노드 자체에서 계층을 찾습니다.
	if (!Root && bAllowUnskinned)
	{
		for (int Index = 0; Index < Scene->GetNodeCount(); ++Index)
		{
			FbxNode* Node = Scene->GetNode(Index);
			if (!Node->GetSkeleton()) continue;

			FbxNode* Candidate = FindSkeletonRoot(Node, Scene, bIsBlender);
			if (Root && Root != Candidate)
			{
				OutError = "FBX: multiple skeleton roots; select a Skeleton Override";
				return false;
			}
			Root = Candidate;
		}
	}
	if (!Root)
	{
		OutError = bAllowUnskinned ? "FBX: no embedded Skeleton; select a Skeleton Override" : "FBX: no skeleton bones";
		return false;
	}
	TArray<FbxNode*> Nodes;
	CollectBoneNodes(Root, Nodes);
	if (Nodes.IsEmpty()) { OutError = "FBX: no skeleton bones"; return false; }
	// 기존 FSkinWeight::BoneIndex가 uint8이므로 최종 출력으로 표현할 수 있는 Bone 수에 맞춘다.
	if (!bAllowUnskinned && Nodes.Num() > 256) { OutError = "FBX: bone count exceeds 256"; return false; }

	TSet<FString> Names;
	TArray<FMatrix> BindWorlds;
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		FbxNode* Node = Nodes[I];
		FBoneInfo Bone;
		Bone.Name = Node->GetName();
		if (Names.Contains(Bone.Name)) { OutError = "FBX: duplicate bone name: " + Bone.Name; return false; }
		Names.Add(Bone.Name);
		if (I > 0)
		{
			const int32* Parent = ResultIndices.Find(Node->GetParent());
			if (!Parent) { OutError = "FBX: bone parent is not in skeleton: " + Bone.Name; return false; }
			Bone.ParentIndex = *Parent;
		}

		const FbxAMatrix Global = ReadBindGlobal(Scene, Node, Clusters, OutWarnings);
		const double GlobalDeterminant = Global.Determinant();
		if (!IsFiniteMatrix(Global) || !std::isfinite(GlobalDeterminant) || GlobalDeterminant == 0) { OutError = "FBX: invalid Bind Global: " + Bone.Name; return false; }
		// 장면 오프셋은 루트에만 저장합니다. 자식은 원래 부모 기준 변환을 유지합니다.
		const FbxAMatrix Local = Bone.ParentIndex < 0 ? SceneOffset * Global : BindGlobals[Bone.ParentIndex].Inverse() * Global;
		if (!IsFiniteMatrix(Local)) { OutError = "FBX: non-finite Bind Local: " + Bone.Name; return false; }
		const FbxVector4 Translation = Local.GetT();
		const FbxQuaternion Rotation = Local.GetQ();
		const FbxVector4 Scale = Local.GetS();
		// Scene의 Bind 행렬도 이미 엔진 좌표계이므로 분해한 TRS에 추가 반사를 하지 않는다.
		Bone.LocalBindPose.Location = ToVector(Translation);
		Bone.LocalBindPose.Scale = FVector(static_cast<float>(Scale[0]), static_cast<float>(Scale[1]), static_cast<float>(Scale[2]));
		// SDK에서 Euler로 변환하여 정확히 +/-90도인 회전도 보존한다. FRotator 저장 순서는 Pitch(Y), Yaw(Z), Roll(X)다.
		FbxAMatrix EngineRotation;
		EngineRotation.SetQ(Rotation);
		const FbxVector4 Euler = EngineRotation.GetR();
		Bone.LocalBindPose.Rotation = FRotator(static_cast<float>(Euler[1]), static_cast<float>(Euler[2]), static_cast<float>(Euler[0]));
		const FMatrix LocalMatrix = Bone.LocalBindPose.GetLocalMatrix();
		const double LocalDeterminant = LocalMatrix.Determinant();
		if (!std::isfinite(LocalDeterminant) || LocalDeterminant == 0) { OutError = "FBX: non-finite/zero-scale Bind Local: " + Bone.Name; return false; }
		// 런타임과 같은 저장 Local 누적에서 역행렬을 만들어 TRS 분해 후의 자세와 일치시킨다.
		const FMatrix World = Bone.ParentIndex < 0 ? LocalMatrix : LocalMatrix * BindWorlds[Bone.ParentIndex];
		Bone.InverseBindPose = World.Inverse();
		for (int R = 0; R < 4; ++R)
		{
			for (int C = 0; C < 4; ++C)
			{
				if (!std::isfinite(World.M[R][C]) || !std::isfinite(Bone.InverseBindPose.M[R][C])) { OutError = "FBX: non-finite accumulated Bind: " + Bone.Name; return false; }
			}
		}
		ResultIndices.Add(Node, I);
		ResultBones.Add(std::move(Bone));
		BindGlobals.Add(Global);
		BindWorlds.Add(World);
	}
	for (FbxCluster* Cluster : Clusters)
	{
		if (!ResultIndices.Contains(Cluster->GetLink())) { OutError = "FBX: Cluster Link is outside the selected bone hierarchy"; return false; }
	}

	return true;
}

// ReadMeshData로 축과 단위를 변환한 Scene에서 Bone 계층과 Bind를 읽습니다.
bool FFbxImporter::ReadSkeletonData(TArray<FString>& OutWarnings, FString& OutError)
{
	ClearSkeletonData();
	OutWarnings.Empty();
	OutError.clear();
	if (!Scene || MeshNodes.IsEmpty()) { OutError = "FBX: read mesh data before skeleton data"; return false; }

	TArray<FBoneInfo> ResultBones;
	TMap<FbxNode*, int32> ResultIndices;
	TArray<FbxAMatrix> BindGlobals;
	if (!ReadBoneHierarchy(false, ResultBones, ResultIndices, BindGlobals, OutWarnings, OutError)) return false;

	// 현재 Global 기준 자료는 Static 출력에 남기고, rigid만 선택된 Bind Global로 다시 읽는다.
	// 모든 추출이 성공하기 전에는 멤버를 갱신하지 않아 실패 후 부분 결과가 남지 않는다.
	TMap<FbxNode*, FFbxMeshNodeData> ResultRigidMeshes;
	constexpr double RigidPoseTolerance = 1e-6;
	for (const FFbxMeshNodeData& Mesh : MeshNodes)
	{
		if (Mesh.bHasSkin) continue;
		const int32* BoneIndex = ResultIndices.Find(Mesh.Node);
		if (!BoneIndex) continue;
		const FbxAMatrix& Bind = BindGlobals[*BoneIndex];
		const FbxAMatrix Current = Mesh.Node->EvaluateGlobalTransform();
		double MaxDifference = 0;
		for (int Row = 0; Row < 4; ++Row)
			for (int Column = 0; Column < 4; ++Column) MaxDifference = std::max(MaxDifference, std::abs(Current.Get(Row, Column) - Bind.Get(Row, Column)));
		if (MaxDifference > RigidPoseTolerance) Warn(OutWarnings, "FBX: rigid mesh baked at bind pose (differs from current pose): " + FString(Mesh.Node->GetName()));
		FFbxMeshNodeData Result;
		if (!ReadMeshNode(Mesh.Node, Mesh.Node->GetMesh(), SceneOffset * Bind, PathOf(SourcePath).parent_path(), Result, OutWarnings, OutError))
		{
			OutError = "FBX: " + FString(Mesh.Node->GetName()) + ": " + OutError;
			return false;
		}
		Result.RigidBoneIndex = *BoneIndex;
		ResultRigidMeshes.Add(Mesh.Node, std::move(Result));
	}
	Bones = std::move(ResultBones);
	BoneIndices = std::move(ResultIndices);
	RigidBindMeshes = std::move(ResultRigidMeshes);
	for (FFbxMeshNodeData& Mesh : MeshNodes)
		if (const FFbxMeshNodeData* Rigid = RigidBindMeshes.Find(Mesh.Node)) Mesh.RigidBoneIndex = Rigid->RigidBoneIndex;
	return true;
}

// Node별 Geometry와 Weight를 같은 정점 순서로 합친 뒤, SDK 포인터 없는 엔진 자료를 반환한다.
bool FFbxImporter::BuildSkeletalMesh(FSkeletalMeshData& OutData, TArray<FString>& OutWarnings, FString& OutError) const
{
	OutData = {};
	OutWarnings.Empty();
	OutError.clear();
	if (!Scene || Bones.IsEmpty()) { OutError = "FBX: read skeleton data before building skeletal mesh"; return false; }

	FStaticMeshData Geometry;
	FSkeletalMeshData Result;
	for (const FFbxMeshNodeData& SourceMesh : MeshNodes)
	{
		const FFbxMeshNodeData* Rigid = RigidBindMeshes.Find(SourceMesh.Node);
		const FFbxMeshNodeData& Mesh = Rigid ? *Rigid : SourceMesh;
		if (!Mesh.bHasSkin && Mesh.RigidBoneIndex < 0) continue;
		if (Mesh.bHasSkin)
		{
			TArray<FSkinWeight> ControlPointWeights;
			if (!ReadControlPointWeights(Mesh.Node, BoneIndices, ControlPointWeights, OutWarnings, OutError)) return false;
			// UV/Normal 등으로 분리된 Render Vertex에도 원본 Control Point와 같은 Weight를 전달한다.
			for (int32 CP : Mesh.ControlPointIndices) Result.SkinWeight.Add(ControlPointWeights[CP]);
		}
		else
		{
			FSkinWeight Weight;
			Weight.BoneIndex[0] = static_cast<uint8>(Mesh.RigidBoneIndex);
			Weight.Weight[0] = 1.0f;
			for (int32 I = 0; I < Mesh.Geometry.Vertices.Num(); ++I) Result.SkinWeight.Add(Weight);
		}
		AppendGeometry(Mesh.Geometry, Geometry);
	}
	// Position/Normal/UV는 이미 변환된 상태이므로 기존 Tangent 계산만 적용한다.
	Geometry.BuildTangentSpace();
	Result.BindVertices = std::move(Geometry.Vertices);
	Result.Indices = std::move(Geometry.Indices);
	Result.Sections.Reserve(Geometry.Sections.Num());
	for (const FStaticMeshSection& Section : Geometry.Sections)
		Result.Sections.Add({ Section.StartIndex, Section.IndexCount, Section.MaterialSlotIndex });
	Result.MaterialSlots.Reserve(Geometry.MaterialSlots.Num());
	for (FStaticMaterialSlot& Slot : Geometry.MaterialSlots)
		Result.MaterialSlots.Add({ std::move(Slot.Name), Slot.BaseColor, std::move(Slot.DiffuseTexturePath), std::move(Slot.NormalTexturePath) });
	Result.BindAABB = Geometry.AABB;
	Result.Bones = Bones;
	Result.SourcePath = SourcePath;
	if (!Result.Validate(OutError)) return false;
	OutData = std::move(Result);
	return true;
}

namespace
{
	FString Utf8Path(const std::filesystem::path& Path)
	{
		const auto Text = Path.generic_u8string();
		return FString(Text.begin(), Text.end());
	}

	FString SanitizeAssetName(const FString& SourceName)
	{
		FString Name;
		for (char C : SourceName)
		{
			if ((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '-' || C == '_') Name += C;
			else if (Name.empty() || Name.back() != '_') Name += '_';
		}
		if (Name.empty() || Name == "_") Name = "FBX";
		FString Upper = Name;
		for (char& C : Upper) if (C >= 'a' && C <= 'z') C -= 'a' - 'A';
		if (Upper == "CON" || Upper == "PRN" || Upper == "AUX" || Upper == "NUL" || (Upper.size() == 4 && (Upper.starts_with("COM") || Upper.starts_with("LPT")) && Upper[3] >= '1' && Upper[3] <= '9')) Name = "_" + Name;
		return Name;
	}

	FString AssetFileName(const std::filesystem::path& Path)
	{
		return SanitizeAssetName(Utf8Path(Path.stem()));
	}

	FString SourceAssetFileName(const std::filesystem::path& SourcePath)
	{
		FString Name = AssetFileName(SourcePath);
		const FString Stem = Utf8Path(SourcePath.stem());
		if (std::none_of(Stem.begin(), Stem.end(), [](char C)
		{
			return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9');
		}))
		{
			// 영숫자가 남지 않는 출력 이름은 확장자를 제외한 원본 이름의 FNV-1a 32bit로 구분한다.
			// stem의 UTF-8 바이트를 사용하여 원본 폴더나 PC가 달라도 같은 이름은 같은 출력에 덮어쓴다.
			constexpr uint32 OffsetBasis = 2166136261u;
			constexpr uint32 Prime = 16777619u;
			uint32 Hash = OffsetBasis;
			for (unsigned char Byte : Stem) Hash = (Hash ^ Byte) * Prime;
			Name = "FBX_";
			for (int Shift = 28; Shift >= 0; Shift -= 4) Name += "0123456789abcdef"[(Hash >> Shift) & 0xf];
		}
		return Name;
	}

	bool SameSource(const FFbxSourceInfo& A, const FFbxSourceInfo& B)
	{
		return A.Path == B.Path && A.Size == B.Size && A.ModifiedTime == B.ModifiedTime &&
			A.Mode == B.Mode && A.Offset == B.Offset;
	}

	// 새로 만든 작업 폴더만 정리한다. 복구에 실패하면 백업을 보존한다.
	struct FImportFiles
	{
		using FEntries = TArray<std::pair<std::filesystem::path, std::filesystem::path>>;

		std::filesystem::path Folder;
		FEntries Files;
		bool bKeepBackup = false;
		~FImportFiles()
		{
			if (!Folder.empty() && !bKeepBackup) { std::error_code EC; std::filesystem::remove_all(Folder, EC); }
		}
		bool Commit(FString& Error)
		{
			return Commit(Files, Error, true, false);
		}

		bool Commit(const FEntries& Selected, FString& Error, bool bReplaceExisting, bool bRetainStaged)
		{
			// 모든 기존 파일을 먼저 보관한 뒤 개별 교체한다. 여러 파일 전체의 원자성은 보장하지 않는다.
			TArray<uint8> Existing;
			for (int32 I = 0; I < Selected.Num(); ++I)
			{
				const auto& Target = Selected[I].second;
				const bool Exists = std::filesystem::exists(Target);
				if (Exists && !bReplaceExisting)
				{
					Error = "FBX: output already exists: " + Utf8Path(Target);
					return false;
				}
				Existing.Add(Exists);
				if (Exists)
					std::filesystem::copy_file(Target, Folder / ("backup_" + std::to_string(I)),
						std::filesystem::copy_options::overwrite_existing);
			}
			for (int32 I = 0; I < Selected.Num(); ++I)
			{
				const DWORD Flags = MOVEFILE_WRITE_THROUGH | (bReplaceExisting ? MOVEFILE_REPLACE_EXISTING : 0);
				if (MoveFileExW(Selected[I].first.c_str(), Selected[I].second.c_str(), Flags)) continue;
				Error = "FBX: cannot replace file: " + Utf8Path(Selected[I].second) + " (Windows " + std::to_string(GetLastError()) + ")";
				for (int32 J = I - 1; J >= 0; --J)
				{
					if (bRetainStaged)
					{
						// 저장을 다시 시도할 수 있도록 교체했던 새 파일도 작업 폴더로 돌려놓습니다.
						if (MoveFileExW(Selected[J].second.c_str(), Selected[J].first.c_str(), MOVEFILE_WRITE_THROUGH))
						{
							if (!Existing[J]) continue;
						}
						else bKeepBackup = true;
					}
					if (Existing[J])
					{
						const auto Backup = Folder / ("backup_" + std::to_string(J));
						if (!MoveFileExW(Backup.c_str(), Selected[J].second.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) bKeepBackup = true;
					}
					else { std::error_code EC; std::filesystem::remove(Selected[J].second, EC); if (EC) bKeepBackup = true; }
				}
				if (bKeepBackup) Error += "; rollback incomplete; backups kept at " + Utf8Path(Folder);
				return false;
			}
			return true;
		}
	};

	bool RegisterImported(const TArray<FString>& Paths, bool bChanged, TArray<FString>& Warnings, FString& Error)
	{
		for (const auto& Path : Paths)
		{
			const FString Key = std::filesystem::relative(PathOf(Path), "Assets").generic_string();
			if (bChanged && UAssetManager::FindLoadedAsset(Key))
			{
				// TODO: 현재는 재Import로 파일을 갱신해도 이미 로드된 Asset은 유지되어 변경 내용을 사용하려면 엔진을 재시작해야 한다.
				// Asset을 참조하는 Component와 렌더 자원의 수명을 고려해 Mesh/Material/Texture를 안전하게 갱신해야 한다.
				Warnings.Add("FBX: asset already loaded; restart the engine to use updated files: " + Key);
			}
			if (!UAssetManager::LoadFbxMesh(Path, Error))
			{
				Error = "FBX files are available, but asset registration failed: " + Error;
				return false;
			}
		}
		return true;
	}
}

struct FFbxImportFiles
{
	FImportFiles Staged;
	// Scene을 먼저 해제한 뒤 내장 텍스처가 있는 작업 폴더를 정리합니다.
	std::unique_ptr<FFbxImporter> Importer;
	TArray<std::filesystem::path> CatalogTargets;
	std::filesystem::path Source;
	uintmax_t Size = 0;
	std::filesystem::file_time_type ModifiedTime;

	bool SourceChanged() const
	{
		return std::filesystem::file_size(Source) != Size ||
			std::filesystem::last_write_time(Source) != ModifiedTime;
	}
};

FFbxImportPreview::FFbxImportPreview() = default;
FFbxImportPreview::~FFbxImportPreview() = default;
FFbxImportPreview::FFbxImportPreview(FFbxImportPreview&&) noexcept = default;
FFbxImportPreview& FFbxImportPreview::operator=(FFbxImportPreview&&) noexcept = default;

bool FFbxImporter::ImportToAssets(const FString& Path, EFbxImportMode Mode, FFbxImportResult& OutResult, FString& OutError,
	const FFbxImportOffset& Offset)
{
	return ImportMesh(Path, Mode, OutResult, OutError, Offset, nullptr);
}

bool FFbxImporter::ImportMesh(const FString& Path, EFbxImportMode Mode, FFbxImportResult& OutResult, FString& OutError,
	const FFbxImportOffset& Offset, FFbxImportPreview* Preview, FFbxImporter* OpenedImporter)
{
	OutResult = {};
	OutError.clear();
	struct FWarningLog
	{
		const TArray<FString>& Warnings;
		~FWarningLog() { for (const auto& Warning : Warnings) HTR_LOG(Warning, "{}", Warning); }
	} WarningLog{ OutResult.Warnings };
	if (Mode != EFbxImportMode::Static && Mode != EFbxImportMode::Skeletal) { OutError = "FBX: invalid Import mode"; return false; }
	if (!Offset.IsValid()) { OutError = "FBX: invalid import offset"; return false; }
	try
	{
		const auto SourcePath = std::filesystem::canonical(PathOf(Path));
		FFbxSourceInfo Source;
		Source.Path = Utf8Path(SourcePath);
		Source.Size = std::filesystem::file_size(SourcePath);
		Source.ModifiedTime = std::filesystem::last_write_time(SourcePath).time_since_epoch().count();
		Source.Mode = Mode;
		Source.Offset = Offset;
		const FString Name = SourceAssetFileName(SourcePath);
		const FString Stem = Utf8Path(SourcePath.stem());
		const auto Folder = std::filesystem::path("Assets/FBX") / Name;
		const auto StaticPath = Folder / (Name + "_Static.fbx.bin");
		const auto SkeletalPath = Folder / (Name + ".fbx.bin");
		const auto SkeletonPath = Folder / (Name + ".skeleton");
		const FString SkeletonKey = Utf8Path(SkeletonPath.lexically_relative("Assets"));
		const auto Primary = Mode == EFbxImportMode::Static ? StaticPath : SkeletalPath;
		FFbxBakedMesh Previous;
		FString ReadError;
		if (!Preview && FFbxMeshBake::Read(Utf8Path(Primary), Previous, ReadError) && SameSource(Source, Previous.Source)
			&& Previous.Kind == (Mode == EFbxImportMode::Static ? EFbxMeshKind::Static : EFbxMeshKind::Skeletal))
		{
			bool Complete = Mode != EFbxImportMode::Static || Previous.Source.Outputs == static_cast<uint32>(EFbxMeshKind::Static);
			TArray<FString> Paths;
			for (EFbxMeshKind Kind : { EFbxMeshKind::Static, EFbxMeshKind::Skeletal })
			{
				if (!(Previous.Source.Outputs & static_cast<uint32>(Kind))) continue;
				const FString OutputPath = Utf8Path(Kind == EFbxMeshKind::Static ? StaticPath : SkeletalPath);
				FFbxBakedMesh Other;
				if (!FFbxMeshBake::Read(OutputPath, Other, ReadError) || !SameSource(Source, Other.Source)
					|| Other.Source.Outputs != Previous.Source.Outputs
					|| Other.Kind != Kind) Complete = false;
				if (Complete && Kind == EFbxMeshKind::Skeletal)
				{
					USkeleton CachedSkeleton;
					Complete = Other.SkeletonPath == SkeletonKey &&
						FAnimationAssetIO::LoadSkeleton(Utf8Path(SkeletonPath), CachedSkeleton, ReadError) &&
						CachedSkeleton.HasSameBoneStructure(FReferenceSkeleton(Other.SkeletalMesh.Bones), ReadError);
				}
				Paths.Add(OutputPath);
			}
			if (Complete)
			{
				// TODO: 현재는 FBX 원본만 비교하므로 외부 Texture만 변경되면 Import를 건너뛰어 변경 내용이 반영되지 않는다.
				// 참조하는 외부 Texture의 변경 정보도 저장·비교하여 이미지가 바뀐 경우 재Import하도록 해야 한다.
				OutResult.bSkipped = true;
				OutResult.Paths = std::move(Paths);
				HTR_LOG(Info, "FBX Import skipped (source unchanged): {}", Source.Path);
				return RegisterImported(OutResult.Paths, false, OutResult.Warnings, OutError);
			}
		}

		// SDK 추출부터 최종 파일 교체까지 같은 작업 폴더를 유지한다. 실패 시에도 소멸자가 정리한다.
		FImportFiles Local;
		auto& Staged = Preview ? Preview->Files->Staged : Local;
		if (!Preview)
		{
			std::filesystem::create_directories(Folder / "Textures");
			const auto Temporary = Folder / (".import-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
			if (!std::filesystem::create_directory(Temporary)) { OutError = "FBX: temporary directory already exists"; return false; }
			Staged.Folder = Temporary;
		}
		const auto& Temporary = Staged.Folder;
		const auto Extraction = std::filesystem::absolute(Temporary / "embedded");
		FFbxImporter LocalImporter;
		FFbxImporter& Importer = OpenedImporter ? *OpenedImporter : LocalImporter;
		if (!OpenedImporter)
		{
			std::filesystem::create_directory(Extraction);
			if (!Importer.Open(Source.Path, OutError, Utf8Path(Extraction))) return false;
		}
		Importer.SceneOffset = MakeSceneOffset(Offset);
		TArray<FString> Warnings;
		if (!Importer.ReadMeshData(Warnings, OutError)) { OutResult.Warnings.Append(Warnings); return false; }
		OutResult.Warnings.Append(Warnings);
		TArray<FFbxBakedMesh> Outputs;
		const auto PrepareSkeletal = [&]()
		{
			if (!Importer.ReadSkeletonData(Warnings, OutError)) { OutResult.Warnings.Append(Warnings); return false; }
			OutResult.Warnings.Append(Warnings);
			FFbxBakedMesh Skeletal;
			Skeletal.Kind = EFbxMeshKind::Skeletal;
			if (!Importer.BuildSkeletalMesh(Skeletal.SkeletalMesh, Warnings, OutError)) { OutResult.Warnings.Append(Warnings); return false; }
			OutResult.Warnings.Append(Warnings);
			USkeleton Skeleton;
			if (!Skeleton.Build(Skeletal.SkeletalMesh.Bones, OutError)) return false;
			const auto SkeletonTemp = Staged.Folder / "skeleton.stage";
			if (!FAnimationAssetIO::SaveSkeleton(Utf8Path(SkeletonTemp), Skeleton, OutError)) return false;
			Staged.Files.Add({ SkeletonTemp, SkeletonPath });
			if (Preview) Preview->Rows.Add({ "Skeleton", {}, {}, Utf8Path(SkeletonPath), FbxPreviewSkeletal });
			Skeletal.SkeletonPath = SkeletonKey;
			Outputs.Add(std::move(Skeletal));
			return true;
		};
		if (Mode == EFbxImportMode::Skeletal && !PrepareSkeletal())
		{
			if (!Preview) return false;
			OutResult.Warnings.Add("Skeletal Mesh: " + OutError);
			OutError.clear();
		}
		FFbxBakedMesh Static;
		if (Mode == EFbxImportMode::Static || (Preview && (Preview->SelectedOutputs & FbxPreviewStatic))) Importer.BuildStaticMesh(Static.StaticMesh);
		else if (!Preview) for (const auto& Mesh : Importer.GetMeshNodes()) if (!Mesh.bHasSkin && Mesh.RigidBoneIndex < 0) AppendGeometry(Mesh.Geometry, Static.StaticMesh);
		if (!Static.StaticMesh.Vertices.IsEmpty())
		{
			if (Static.StaticMesh.Validate(OutError)) Outputs.Add(std::move(Static));
			else
			{
				if (!Preview) return false;
				OutResult.Warnings.Add("Static Mesh: " + OutError);
				OutError.clear();
			}
		}
		// Scene을 닫아도 추출 파일은 Staged가 소유하므로 아래 Texture 복사까지 살아 있다.
		if (!OpenedImporter) Importer.Close();
		if (Outputs.IsEmpty()) { OutError = "FBX: no mesh output"; return false; }
		for (const auto& Output : Outputs) Source.Outputs |= static_cast<uint32>(Output.Kind);
		TMap<FString, int32> Copied;
		TSet<FString> Names;
		for (auto& Output : Outputs)
		{
			Output.Source = Source;
			const uint32 OutputMask = Output.Kind == EFbxMeshKind::Static ? FbxPreviewStatic : FbxPreviewSkeletal;
			auto CopyTextures = [&](auto& Slots)
			{
				for (auto& Slot : Slots) for (FString* Texture : { &Slot.DiffuseTexturePath, &Slot.NormalTexturePath })
				{
					if (Texture->empty()) continue;
					const auto Original = std::filesystem::canonical(PathOf(*Texture));
					const FString OriginalKey = Utf8Path(Original);
					if (const auto* Existing = Copied.Find(OriginalKey))
					{
						*Texture = Utf8Path(Staged.Files[*Existing].second);
						if (Preview) Preview->Rows[*Existing].Outputs |= OutputMask;
						continue;
					}
					FString Extension = Original.extension().string();
					for (char& C : Extension) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
					if (!std::all_of(Extension.begin(), Extension.end(), [](unsigned char C)
					{
						return C == '.' || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9');
					})) Extension = ".texture";
					const FString Base = AssetFileName(Original);
					FString File = Base + Extension;
					int Suffix = 1;
					auto Lower = [](FString Text)
					{
						for (char& C : Text) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
						return Text;
					};
					while (Names.Contains(Lower(File))) File = Base + "_" + std::to_string(Suffix++) + Extension;
					Names.Add(Lower(File));
					const auto Target = Folder / "Textures" / File;
					const auto Temp = Staged.Folder / ("texture_" + std::to_string(Copied.Num()));
					std::filesystem::copy_file(Original, Temp);
					Copied.Add(OriginalKey, Staged.Files.Num());
					Staged.Files.Add({ Temp, Target });
					*Texture = Utf8Path(Target);
					if (Preview) Preview->Rows.Add({ "Texture", {}, {}, *Texture, OutputMask });
				}
			};
			if (Output.Kind == EFbxMeshKind::Static) CopyTextures(Output.StaticMesh.MaterialSlots);
			else CopyTextures(Output.SkeletalMesh.MaterialSlots);
		}
		TArray<FString> Paths;
		for (const auto& Output : Outputs)
		{
			const auto Target = Output.Kind == EFbxMeshKind::Static ? StaticPath : SkeletalPath;
			// 작업 폴더가 남아도 Asset 검색에서 완성된 FBX Binary로 인식하지 않게 한다.
			const auto Temp = Staged.Folder / (Output.Kind == EFbxMeshKind::Static ? "static.tmp" : "skeletal.tmp");
			if (!FFbxMeshBake::Write(Utf8Path(Temp), Output, OutError)) return false;
			Staged.Files.Add({ Temp, Target });
			Paths.Add(Utf8Path(Target));
			if (Preview)
			{
				if (Output.Kind == EFbxMeshKind::Skeletal)
					Preview->Rows.Add({ "Skeletal Mesh", Stem, Name, Paths.Last(), FbxPreviewSkeletal });
				else
					Preview->Rows.Add({ "Static Mesh", {}, {}, Paths.Last(), FbxPreviewStatic });
			}
		}
		if (Source.Size != std::filesystem::file_size(SourcePath) || Source.ModifiedTime != std::filesystem::last_write_time(SourcePath).time_since_epoch().count()) { OutError = "FBX: source changed during Import; retry"; return false; }
		if (Preview) return true;
		if (!Staged.Commit(OutError)) return false;
		OutResult.Paths = std::move(Paths);
		HTR_LOG(Info, "FBX Import saved: {} ({} files)", Source.Path, OutResult.Paths.Num());
		return RegisterImported(OutResult.Paths, true, OutResult.Warnings, OutError);
	}
	catch (const std::filesystem::filesystem_error& E)
	{
		OutError = "FBX: file operation failed: " + FString(E.what());
		return false;
	}
}

namespace
{
	struct FClipKeyRange
	{
		bool bHasKeys = false;
		FbxTime Start;
		FbxTime Stop;

		void Include(FbxAnimCurve& Curve)
		{
			const int Count = Curve.KeyGetCount();
			if (Count == 0) return;

			const FbxTime First = Curve.KeyGetTime(0);
			const FbxTime Last = Curve.KeyGetTime(Count - 1);
			if (!bHasKeys || First < Start) Start = First;
			if (!bHasKeys || Last > Stop) Stop = Last;
			bHasKeys = true;
		}
	};

	FClipKeyRange FindClipKeyRange(FbxAnimStack& Stack, const TArray<FbxNode*>& Nodes)
	{
		FClipKeyRange Range;
		for (int LayerIndex = 0; LayerIndex < Stack.GetMemberCount<FbxAnimLayer>(); ++LayerIndex)
		{
			FbxAnimLayer* Layer = Stack.GetMember<FbxAnimLayer>(LayerIndex);
			for (FbxNode* Node : Nodes)
			{
				for (FbxProperty Property : { FbxProperty(Node->LclTranslation), FbxProperty(Node->LclRotation), FbxProperty(Node->LclScaling) })
				{
					FbxAnimCurveNode* CurveNode = Property.GetCurveNode(Layer);
					if (!CurveNode) continue;

					for (unsigned Channel = 0; Channel < CurveNode->GetChannelsCount(); ++Channel)
					{
						for (int CurveIndex = 0; CurveIndex < CurveNode->GetCurveCount(Channel); ++CurveIndex)
						{
							if (FbxAnimCurve* Curve = CurveNode->GetCurve(Channel, CurveIndex)) Range.Include(*Curve);
						}
					}
				}
			}
		}
		return Range;
	}

	bool MapAnimationBones(FbxScene& Scene, const FReferenceSkeleton& Skeleton,
		TArray<FbxNode*>& Nodes, FString& OutError)
	{
		Nodes.SetNum(Skeleton.BoneInfo.Num());
		for (int Index = 0; Index < Scene.GetNodeCount(); ++Index)
		{
			FbxNode* Node = Scene.GetNode(Index);
			const int32 BoneIndex = Skeleton.FindBoneIndex(Node->GetName());
			if (BoneIndex < 0) continue;
			if (Nodes[BoneIndex])
			{
				OutError = "FBX: duplicate animation bone: " + FString(Node->GetName());
				return false;
			}
			Nodes[BoneIndex] = Node;
		}
		if (!Nodes[0])
		{
			OutError = "FBX: animation root not found: " + Skeleton.BoneInfo[0].Name;
			return false;
		}

		for (int32 Index = 1; Index < Nodes.Num(); ++Index)
		{
			const int32 Parent = Skeleton.BoneInfo[Index].ParentIndex;
		if (Nodes[Index] && (!Nodes[Parent] || Nodes[Index]->GetParent() != Nodes[Parent]))
			{
				OutError = "FBX: animation bone parent mismatch: " + Skeleton.BoneInfo[Index].Name;
				return false;
			}
		}

		// 대상 루트 아래의 알 수 없는 본은 무시하지 않습니다. 일반 메시나 보조 Null은 본으로 간주하지 않습니다.
		TArray<FbxNode*> Pending{ Nodes[0] };
		for (int32 Index = 0; Index < Pending.Num(); ++Index)
		{
			FbxNode* Node = Pending[Index];
			if (Node->GetSkeleton() && Skeleton.FindBoneIndex(Node->GetName()) < 0)
			{
				OutError = "FBX: unknown animation bone: " + FString(Node->GetName());
				return false;
			}
			for (int Child = 0; Child < Node->GetChildCount(); ++Child) Pending.Add(Node->GetChild(Child));
		}
		return true;
	}

	double FindRootUnitScale(FbxScene& Scene, FbxNode& Root, const FReferenceSkeleton& Skeleton,
		const FbxAMatrix& ToEngine, const FbxAMatrix& FromEngine, double MetersPerUnit, float TargetSkeletonImportScale)
	{
		if (MetersPerUnit == 1.0) return 1.0;

		TArray<FbxCluster*> RootClusters;
		for (int Index = 0; Index < Scene.GetGeometryCount(); ++Index)
		{
			FbxGeometry* Geometry = Scene.GetGeometry(Index);
			for (int SkinIndex = 0; SkinIndex < Geometry->GetDeformerCount(FbxDeformer::eSkin); ++SkinIndex)
			{
				auto* Skin = static_cast<FbxSkin*>(Geometry->GetDeformer(SkinIndex, FbxDeformer::eSkin));
				for (int ClusterIndex = 0; ClusterIndex < Skin->GetClusterCount(); ++ClusterIndex)
				{
					FbxCluster* Cluster = Skin->GetCluster(ClusterIndex);
					if (Cluster->GetLink() == &Root) RootClusters.Add(Cluster);
				}
			}
		}

		TArray<FString> BindWarnings;
		const FbxAMatrix Bind = ReadBindGlobal(&Scene, &Root, RootClusters, BindWarnings);
		const FbxVector4 SourceScale = (ToEngine * Bind * FromEngine).GetS();
		const FVector& TargetScale = Skeleton.BonePose[0].Scale3D;

		// 메시 임포트가 원본 단위 배율을 루트에 보존한 경우만 같은 표현을 사용합니다.
		for (int Axis = 0; Axis < 3; ++Axis)
		{
			const double Expected = SourceScale[Axis] * MetersPerUnit;
			const double TargetWithoutOffset = static_cast<double>(TargetScale[Axis]) / TargetSkeletonImportScale;
			if (!std::isfinite(Expected) || std::abs(Expected) <= SMALL_NUMBER ||
				std::abs(TargetWithoutOffset - Expected) > std::abs(Expected) * 1.e-4)
			{
				return 1.0;
			}
		}
		return MetersPerUnit;
	}

	bool BakeAnimationStack(const FReferenceSkeleton& Skeleton, const TArray<FbxNode*>& Nodes,
		const FFrameRate& Rate, FbxTime Start, FbxTime Stop, const FbxAMatrix& ToEngine,
		const FbxAMatrix& FromEngine, double MetersPerUnit, double RootUnitScale,
		const FFbxImportOffset& Offset, int64& RemainingKeys,
		FAnimSequenceData& OutData, FString& OutError)
	{
		const double StartSeconds = Start.GetSecondDouble();
		const double Length = Stop.GetSecondDouble() - StartSeconds;
		const double FPS = static_cast<double>(Rate.Numerator) / Rate.Denominator;
		const double IntervalCount = std::ceil(Length * FPS);
		int32 TrackCount = 0;
		for (FbxNode* Node : Nodes) if (Node) ++TrackCount;

		if (Length < 0.0 || !std::isfinite(IntervalCount) ||
			IntervalCount + 1 > static_cast<double>(RemainingKeys / TrackCount))
		{
			OutError = "FBX: invalid animation range or baked key limit exceeded";
			return false;
		}
		const int32 Intervals = static_cast<int32>(IntervalCount);
		RemainingKeys -= (int64(Intervals) + 1) * TrackCount;
		OutData.PlayLength = static_cast<float>(Length);
		OutData.FrameRate = Rate;

		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			if (!Nodes[Index]) continue;
			FBoneAnimationTrack Track;
			Track.Name = Skeleton.BoneInfo[Index].Name;
			Track.BoneIndex = Index;
			Track.InternalTrack.PosKeys.Reserve(Intervals + 1);
			Track.InternalTrack.RotKeys.Reserve(Intervals + 1);
			Track.InternalTrack.ScaleKeys.Reserve(Intervals + 1);
			OutData.BoneAnimationTracks.Add(std::move(Track));
		}

		const bool bHasOffset = !(Offset == FFbxImportOffset{});
		const FbxAMatrix RootOffset = MakeSceneOffset(Offset);
		TArray<FbxAMatrix> Globals;
		Globals.SetNum(Nodes.Num());
		for (int32 Frame = 0; Frame <= Intervals; ++Frame)
		{
			const bool bLast = Frame == Intervals;
			const double Offset = bLast ? Length : Frame / FPS;
			const float StoredTime = static_cast<float>(Offset);
			// float 시각에서 끝 키와 겹치는 중간 키는 생략하고 마지막에는 원본 종료 시각을 평가합니다.
			if ((!bLast && Frame > 0 && StoredTime >= OutData.PlayLength) ||
				(!OutData.SampleTimes.IsEmpty() && StoredTime <= OutData.SampleTimes.Last())) continue;

			FbxTime Time = bLast ? Stop : Start;
			if (Frame > 0 && !bLast) Time.SetSecondDouble(StartSeconds + Offset);
			OutData.SampleTimes.Add(StoredTime);

			for (FBoneAnimationTrack& Track : OutData.BoneAnimationTracks)
			{
				const int32 Index = Track.BoneIndex;
				const int32 Parent = Skeleton.BoneInfo[Index].ParentIndex;
				Globals[Index] = Nodes[Index]->EvaluateGlobalTransform(Time);
				if (!IsFiniteMatrix(Globals[Index]))
				{
					OutError = "FBX: non-finite animated global transform: " + Track.Name;
					return false;
				}
				const double ParentDeterminant = Parent < 0 ? 1.0 : Globals[Parent].Determinant();
				if (!std::isfinite(ParentDeterminant) || ParentDeterminant == 0.0)
				{
					OutError = "FBX: singular animated parent transform: " + Track.Name;
					return false;
				}

				// 메시 바인드와 동일하게 루트는 Global, 자식은 부모 기준 Local을 저장합니다.
				const FbxAMatrix Local = Parent < 0 ? Globals[Index] : Globals[Parent].Inverse() * Globals[Index];
				if (!IsFiniteMatrix(Local))
				{
					OutError = "FBX: non-finite animated local transform: " + Track.Name;
					return false;
				}

				// 레이어 합성이 끝난 변환에만 축과 단위를 적용합니다.
				const FbxAMatrix Converted = ToEngine * Local * FromEngine;
				// 루트에 들어간 단위 배율은 자식 로컬 이동에 다시 적용하지 않습니다.
				const double TranslationScale = Parent < 0 ? MetersPerUnit : MetersPerUnit / RootUnitScale;
				FbxVector4 Translation = Converted.GetT() * TranslationScale;
				FbxVector4 Scaling = Converted.GetS() * (Parent < 0 ? RootUnitScale : 1.0);
				FbxQuaternion Q = Converted.GetQ();
				if (Parent < 0 && bHasOffset)
				{
					// 미터 기준으로 변환한 루트에 메시 바인드와 같은 장면 오프셋을 합성합니다.
					FbxAMatrix Root;
					Root.SetTQS(Translation, Q, Scaling);
					Root = RootOffset * Root;
					Translation = Root.GetT();
					Scaling = Root.GetS();
					Q = Root.GetQ();
				}

				const FVector Position = ToVector(Translation);
				const FVector Scale = ToVector(Scaling);
				const FQuat Rotation(static_cast<float>(Q[0]), static_cast<float>(Q[1]),
					static_cast<float>(Q[2]), static_cast<float>(Q[3]));
				if (!FVector::IsFinite(Position) || !FVector::IsFinite(Scale) || !FQuat::IsFinite(Rotation) ||
					FQuat::Dot(Rotation, Rotation) <= SMALL_NUMBER)
				{
					OutError = "FBX: invalid animated TRS: " + Track.Name;
					return false;
				}
				Track.InternalTrack.PosKeys.Add(Position);
				Track.InternalTrack.RotKeys.Add(Rotation.Normalized());
				Track.InternalTrack.ScaleKeys.Add(Scale);
			}
		}
		return true;
	}
}

bool FFbxImporter::ReadAnimationData(const FFbxAnimationImportOptions& Options,
	TArray<FAnimSequenceData>& OutClips, TArray<FString>& OutClipNames,
	TArray<FString>& OutWarnings, FString& OutError, float TargetSkeletonImportScale)
{
	OutClips.Empty();
	OutClipNames.Empty();
	OutWarnings.Empty();
	OutError.clear();
	if (!Options.Offset.IsValid()) { OutError = "FBX: invalid import offset"; return false; }
	if (!Options.TargetSkeleton || Options.BakeRate.Numerator <= 0 || Options.BakeRate.Denominator <= 0)
	{
		OutError = "FBX: animation import requires a target Skeleton and a positive bake rate";
		return false;
	}
	const FReferenceSkeleton& Skeleton = Options.TargetSkeleton->GetReferenceSkeleton();
	if (!Skeleton.Validate(OutError)) return false;
	if (!Scene)
	{
		OutError = "FBX: no scene is open";
		return false;
	}
	if (bScenePrepared)
	{
		// 메시용 Scene은 원본 커브를 변환하므로 레이어 평가에는 원본을 다시 엽니다.
		FFbxImporter Original;
		return Original.Open(SourcePath, OutError) &&
			Original.ReadAnimationData(Options, OutClips, OutClipNames, OutWarnings, OutError, TargetSkeletonImportScale);
	}

	FbxAMatrix SourceAxes, TargetAxes;
	Scene->GetGlobalSettings().GetAxisSystem().GetMatrix(SourceAxes);
	EngineAxisSystem().GetMatrix(TargetAxes);
	const FbxAMatrix ToEngine = TargetAxes * SourceAxes.Inverse();
	const FbxAMatrix FromEngine = ToEngine.Inverse();
	const double MetersPerUnit = Scene->GetGlobalSettings().GetSystemUnit().GetConversionFactorTo(FbxSystemUnit::m);
	if (!std::isfinite(MetersPerUnit) || MetersPerUnit <= 0.0)
	{
		OutError = "FBX: invalid animation scene unit";
		return false;
	}

	TArray<FbxNode*> Nodes;
	if (!MapAnimationBones(*Scene, Skeleton, Nodes, OutError)) return false;
	const double RootUnitScale = FindRootUnitScale(*Scene, *Nodes[0], Skeleton, ToEngine, FromEngine,
		MetersPerUnit, TargetSkeletonImportScale);
	TArray<FbxNode*> CurveNodes;
	for (FbxNode* Node : Nodes) if (Node) CurveNodes.Add(Node);
	// 루트 위 컨테이너의 움직임도 루트 Global 평가에 포함됩니다.
	for (FbxNode* Parent = Nodes[0]->GetParent(); Parent; Parent = Parent->GetParent()) CurveNodes.Add(Parent);

	struct FRestoreStack
	{
		FbxScene* Scene;
		FbxAnimStack* Previous;
		~FRestoreStack()
		{
			if (Previous) Scene->SetCurrentAnimationStack(Previous);
			Scene->GetAnimationEvaluator()->Reset();
		}
	} Restore{ Scene, Scene->GetCurrentAnimationStack() };

	TArray<FAnimSequenceData> Clips;
	TArray<FString> Names;
	int64 RemainingKeys = 4'000'000;
	for (int Index = 0; Index < Scene->GetSrcObjectCount<FbxAnimStack>(); ++Index)
	{
		FbxAnimStack* Stack = Scene->GetSrcObject<FbxAnimStack>(Index);
		const FString Name = Stack->GetName();
		const FClipKeyRange KeyRange = FindClipKeyRange(*Stack, CurveNodes);
		if (!KeyRange.bHasKeys)
		{
			OutWarnings.Add("FBX: skipped stack without target transform keys: " + Name);
			continue;
		}

		const FbxTimeSpan Span = Stack->GetLocalTimeSpan();
		FbxTime Start = Span.GetStart();
		FbxTime Stop = Span.GetStop();
		if (Start.Get() == 0 && Stop.Get() == 0)
		{
			Start = KeyRange.Start;
			Stop = KeyRange.Stop;
		}

		Scene->SetCurrentAnimationStack(Stack);
		Scene->GetAnimationEvaluator()->Reset();
		FAnimSequenceData Data;
		if (!BakeAnimationStack(Skeleton, Nodes, Options.BakeRate, Start, Stop,
			ToEngine, FromEngine, MetersPerUnit, RootUnitScale, Options.Offset, RemainingKeys, Data, OutError))
		{
			OutError = "FBX stack '" + Name + "': " + OutError;
			return false;
		}
		Clips.Add(std::move(Data));
		Names.Add(Name);
	}

	if (Clips.IsEmpty())
	{
		OutError = "FBX: no animation stacks with target bone transform keys";
		return false;
	}
	OutClips = std::move(Clips);
	OutClipNames = std::move(Names);
	return true;
}

bool FFbxImporter::ImportAnimationsToAssets(const FString& Path, const FFbxAnimationImportOptions& Options,
	FFbxImportResult& OutResult, FString& OutError)
{
	return ImportAnimations(Path, Options, OutResult, OutError, nullptr);
}

bool FFbxImporter::ImportAnimations(const FString& Path, const FFbxAnimationImportOptions& Options,
	FFbxImportResult& OutResult, FString& OutError, FFbxImportPreview* Preview, FFbxImporter* OpenedImporter)
{
	OutResult = {};
	OutError.clear();
	if (!Options.Offset.IsValid()) { OutError = "FBX: invalid import offset"; return false; }
	try
	{
		const auto Source = std::filesystem::canonical(PathOf(Path));
		FFbxImporter LocalImporter;
		FFbxImporter& Importer = OpenedImporter ? *OpenedImporter : LocalImporter;
		if (!OpenedImporter && !Importer.Open(Utf8Path(Source), OutError)) return false;

		const auto Folder = std::filesystem::path("Assets/FBX") / SourceAssetFileName(Source) / "Animations";
		const auto SkeletonPath = Folder / "Embedded.skeleton";
		USkeleton EmbeddedSkeleton;
		FFbxAnimationImportOptions ResolvedOptions = Options;
		if (!ResolvedOptions.TargetSkeleton)
		{
			Importer.SceneOffset = MakeSceneOffset(Options.Offset);
			TArray<FBoneInfo> EmbeddedBones;
			TMap<FbxNode*, int32> BoneIndices;
			TArray<FbxAMatrix> BindGlobals;
			if (!Importer.PrepareScene(OutError) ||
				!Importer.ReadBoneHierarchy(true, EmbeddedBones, BoneIndices, BindGlobals, OutResult.Warnings, OutError) ||
				!EmbeddedSkeleton.Build(EmbeddedBones, OutError)) return false;

			EmbeddedSkeleton.SetPath(Utf8Path(SkeletonPath.lexically_relative("Assets")));
			ResolvedOptions.TargetSkeleton = &EmbeddedSkeleton;
		}

		TArray<FAnimSequenceData> Clips;
		TArray<FString> Names;
		TArray<FString> ClipWarnings;
		// 내장 스켈레톤의 루트 스케일에는 사용자 오프셋도 포함되므로 단위 배율과 구분합니다.
		const float TargetSkeletonImportScale = Options.TargetSkeleton ? 1.0f : Options.Offset.UniformScale;
		const bool bRead = Importer.ReadAnimationData(ResolvedOptions, Clips, Names, ClipWarnings, OutError,
			TargetSkeletonImportScale);
		OutResult.Warnings.Append(ClipWarnings);
		if (!bRead) return false;
		if (!OpenedImporter) Importer.Close();

		FImportFiles Local;
		auto& Staged = Preview ? Preview->Files->Staged : Local;
		if (!Preview)
		{
			std::filesystem::create_directories(Folder);
			const auto Temporary = Folder / (".import-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
			if (!std::filesystem::create_directory(Temporary))
			{
				OutError = "FBX: animation temporary directory already exists";
				return false;
			}
			Staged.Folder = Temporary;
		}
		const auto& Temporary = Staged.Folder;

		if (!Options.TargetSkeleton)
		{
			if (auto* Loaded = UAssetManager::FindLoadedAsset(EmbeddedSkeleton.GetPath()))
			{
				const auto* LoadedSkeleton = Cast<USkeleton>(Loaded);
				if (!LoadedSkeleton ||
					!EmbeddedSkeleton.HasSameReferencePose(LoadedSkeleton->GetReferenceSkeleton(), OutError))
				{
					OutError = "FBX: embedded Skeleton changed while loaded; restart the editor before reimporting";
					return false;
				}
			}

			const auto SkeletonTemp = Temporary / "embedded-skeleton.stage";
			if (!FAnimationAssetIO::SaveSkeleton(Utf8Path(SkeletonTemp), EmbeddedSkeleton, OutError)) return false;
			Staged.Files.Add({ SkeletonTemp, SkeletonPath });
			if (Preview) Preview->Rows.Add({ "Skeleton", {}, {}, Utf8Path(SkeletonPath), FbxPreviewAnimation });
		}

		TSet<FString> UsedNames;
		TArray<FString> Paths;
		for (int32 Index = 0; Index < Clips.Num(); ++Index)
		{
			const FString Base = SanitizeAssetName(Names[Index]);
			FString Name = Base;
			const auto Lower = [](FString Value)
			{
				for (char& C : Value) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
				return Value;
			};
			for (int32 Suffix = 2; UsedNames.Contains(Lower(Name)); ++Suffix)
				Name = Base + "_" + std::to_string(Suffix);
			UsedNames.Add(Lower(Name));

			TUniquePtr<UAnimSequence> Sequence(NewObject<UAnimSequence>());
			if (!Sequence)
			{
				OutError = "FBX: cannot create animation sequence";
				return false;
			}
			if (!Sequence->SetSkeleton(ResolvedOptions.TargetSkeleton, OutError) ||
				!Sequence->SetData(Clips[Index], OutError)) return false;

			const auto Temp = Temporary / (std::to_string(Index) + ".stage");
			const auto Target = Folder / (Name + ".anim");
			if (!FAnimationAssetIO::SaveSequence(Utf8Path(Temp), *Sequence, OutError)) return false;
			Staged.Files.Add({ Temp, Target });
			if (Preview) Preview->Rows.Add({ "Animation", Names[Index], Name, Utf8Path(Target), FbxPreviewAnimation });
			Paths.Add(Utf8Path(Target));
		}

		if (Preview) return true;
		if (!Staged.Commit(OutError)) return false;
		OutResult.Paths = std::move(Paths);
		for (const FString& AssetPath : OutResult.Paths)
		{
			const FString Key = Utf8Path(PathOf(AssetPath).lexically_relative("Assets"));
			if (UAssetManager::FindLoadedAsset(Key))
			{
				OutResult.Warnings.Add("FBX: animation already loaded; restart the engine to use updated file: " + Key);
				continue;
			}
			if (!UAssetManager::GetAssetByPath<UAnimSequence>(Key))
			{
				OutError = "FBX: animation saved but asset registration failed: " + Key;
				return false;
			}
		}
		return true;
	}
	catch (const std::filesystem::filesystem_error& Error)
	{
		OutError = "FBX: animation file operation failed: " + FString(Error.what());
		return false;
	}
}

bool FFbxImporter::PrepareImport(const FString& Path, FFbxImportPreview& OutPreview, FString& OutError)
{
	FFbxStageTimer Timer("Load FBX and list assets");
	OutPreview = {};
	OutError.clear();
	try
	{
		FFbxImportPreview Preview;
		Preview.Files = std::make_unique<FFbxImportFiles>();
		auto& Files = *Preview.Files;
		Files.Source = std::filesystem::canonical(PathOf(Path));
		Files.Size = std::filesystem::file_size(Files.Source);
		Files.ModifiedTime = std::filesystem::last_write_time(Files.Source);

		// 내장 텍스처는 SDK Import 중에만 추출할 수 있으므로 Scene과 함께 보관합니다.
		const auto WorkRoot = std::filesystem::absolute("Intermediate/FbxImport");
		std::filesystem::create_directories(WorkRoot);
		static std::atomic_uint32_t NextId{ 0 };
		const auto Folder = WorkRoot / (std::to_string(GetCurrentProcessId()) + "-" +
			std::to_string(GetTickCount64()) + "-" + std::to_string(NextId++));
		if (!std::filesystem::create_directory(Folder))
		{
			OutError = "FBX: cannot create preview directory";
			return false;
		}
		Files.Staged.Folder = Folder;
		const auto Extraction = Folder / "embedded";
		std::filesystem::create_directory(Extraction);
		Files.Importer = std::make_unique<FFbxImporter>();
		if (!Files.Importer->Open(Utf8Path(Files.Source), OutError, Utf8Path(Extraction))) return false;

		FbxScene* Scene = Files.Importer->GetScene();
		const FString Name = SourceAssetFileName(Files.Source);
		const auto AssetFolder = std::filesystem::path("Assets/FBX") / Name;
		FString MeshNames;
		bool bHasSkeleton = false;
		for (int Index = 0; Index < Scene->GetNodeCount(); ++Index)
		{
			FbxNode* Node = Scene->GetNode(Index);
			if (Node->GetSkeleton()) bHasSkeleton = true;
			if (FbxMesh* Mesh = Node->GetMesh())
			{
				if (!MeshNames.empty()) MeshNames += ", ";
				MeshNames += Node->GetName();
				bHasSkeleton |= Mesh->GetDeformerCount(FbxDeformer::eSkin) > 0;
			}
		}
		if (!MeshNames.empty())
		{
			Preview.Rows.Add({ "Static Mesh", MeshNames, Name + "_Static",
				Utf8Path(AssetFolder / (Name + "_Static.fbx.bin")), FbxPreviewStatic });
			if (bHasSkeleton)
			{
				Preview.Rows.Add({ "Skeleton", {}, {}, Utf8Path(AssetFolder / (Name + ".skeleton")), FbxPreviewSkeletal });
				Preview.Rows.Add({ "Skeletal Mesh", MeshNames, Name,
					Utf8Path(AssetFolder / (Name + ".fbx.bin")), FbxPreviewSkeletal });
			}
		}

		TSet<FString> UsedNames;
		for (int Index = 0; Index < Scene->GetSrcObjectCount<FbxAnimStack>(); ++Index)
		{
			const FString SourceName = Scene->GetSrcObject<FbxAnimStack>(Index)->GetName();
			const FString Base = SanitizeAssetName(SourceName);
			FString ClipName = Base;
			const auto Lower = [](FString Value)
			{
				for (char& C : Value) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
				return Value;
			};
			for (int Suffix = 2; UsedNames.Contains(Lower(ClipName)); ++Suffix)
				ClipName = Base + "_" + std::to_string(Suffix);
			UsedNames.Add(Lower(ClipName));
			Preview.Rows.Add({ "Animation", SourceName, ClipName,
				Utf8Path(AssetFolder / "Animations" / (ClipName + ".anim")), FbxPreviewAnimation });
		}
		if (Scene->GetSrcObjectCount<FbxAnimStack>() > 0)
			Preview.Rows.Add({ "Skeleton", {}, {}, Utf8Path(AssetFolder / "Animations/Embedded.skeleton"), FbxPreviewAnimation });

		if (Preview.Rows.IsEmpty()) { OutError = "FBX: no meshes or animation stacks found"; return false; }
		if (Files.SourceChanged()) { OutError = "FBX: source changed during catalog loading; reload the file."; return false; }
		for (const auto& Row : Preview.Rows)
		{
			Preview.AvailableOutputs |= Row.Outputs;
			Files.CatalogTargets.Add(PathOf(Row.Path));
		}
		Preview.SelectedOutputs = Preview.AvailableOutputs;
		OutPreview = std::move(Preview);
		return true;
	}
	catch (const std::filesystem::filesystem_error& Error)
	{
		OutError = Error.what();
		return false;
	}
}

bool FFbxImporter::ValidateImport(FFbxImportPreview& Preview, bool bReplaceExisting, FString& OutError)
{
	OutError.clear();
	if (!Preview.IsReady() || Preview.Rows.IsEmpty()) return false;

	TSet<FString> UsedPaths;
	for (int32 Index = 0; Index < Preview.Rows.Num(); ++Index)
	{
		auto& Row = Preview.Rows[Index];
		const bool bSelected = (Row.Outputs & Preview.SelectedOutputs) != 0;
		auto Target = Preview.Files->Importer ? Preview.Files->CatalogTargets[Index] : Preview.Files->Staged.Files[Index].second;
		Row.Path.clear();
		Row.bExists = false;
		if (Row.Type == "Static Mesh" || Row.Type == "Skeletal Mesh" || Row.Type == "Animation")
		{
			const FString Extension = Row.Type == "Animation" ? ".anim" : ".fbx.bin";
			if (Row.Name.size() + Extension.size() > 255 || SanitizeAssetName(Row.Name) != Row.Name)
			{
				if (bSelected && OutError.empty()) OutError = "Enter a valid asset name using letters A-Z, digits, _ or -.";
				continue;
			}
			Target.replace_filename(Row.Name + Extension);
		}
		Row.Path = Utf8Path(Target);
		if (!bSelected) continue;

		std::error_code FileError;
		Row.bExists = std::filesystem::exists(Target, FileError);
		FString Key = Row.Path;
		for (char& C : Key) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
		if (UsedPaths.Contains(Key) && OutError.empty()) OutError = "Duplicate output: " + Row.Path;
		UsedPaths.Add(Key);

		if (FileError && OutError.empty()) OutError = "Cannot check output: " + Row.Path;
		if (Row.bExists && OutError.empty())
		{
			if (!std::filesystem::is_regular_file(Target, FileError) || FileError)
				OutError = "Output is not a regular file: " + Row.Path;
			else if (!bReplaceExisting)
				OutError = "Output already exists: " + Row.Path;
		}
	}
	return (Preview.AvailableOutputs & Preview.SelectedOutputs) != 0 && OutError.empty();
}

bool FFbxImporter::SaveImport(FFbxImportPreview& Preview, bool bReplaceExisting,
	const FString& SkeletonOverride, const FFbxImportOffset& Offset, FString& OutError)
{
	FFbxStageTimer Timer("Extract and save assets after OK");
	if (!Offset.IsValid()) { OutError = "FBX: invalid import offset"; return false; }
	for (auto& Row : Preview.Rows)
		if (Row.Type == "Skeleton" && Row.Path.ends_with("/Animations/Embedded.skeleton"))
			Row.Outputs = SkeletonOverride.empty() ? FbxPreviewAnimation : 0;
	if (!ValidateImport(Preview, bReplaceExisting, OutError)) return false;
	if (!Preview.Files->Importer) { OutError = "FBX: reload the source file before importing"; return false; }
	try
	{
		auto& SourceFiles = *Preview.Files;
		if (SourceFiles.SourceChanged()) { OutError = "FBX: source changed; reload the file."; return false; }

		// 실패한 추출은 별도 작업 폴더와 함께 폐기하며 원본 목록과 사용자 이름은 유지합니다.
		FFbxImportPreview Prepared;
		Prepared.Files = std::make_unique<FFbxImportFiles>();
		Prepared.Files->Source = SourceFiles.Source;
		Prepared.Files->Size = SourceFiles.Size;
		Prepared.Files->ModifiedTime = SourceFiles.ModifiedTime;
		Prepared.SelectedOutputs = Preview.SelectedOutputs;
		static std::atomic_uint32_t NextExtraction{ 0 };
		// 복구용 백업이 남는 경우 원본 Scene 폴더 정리가 백업까지 지우지 않도록 분리합니다.
		auto Folder = SourceFiles.Staged.Folder;
		Folder += "-outputs-" + std::to_string(NextExtraction++);
		if (!std::filesystem::create_directory(Folder)) { OutError = "FBX: cannot create extraction directory"; return false; }
		Prepared.Files->Staged.Folder = Folder;
		const FString Source = Utf8Path(SourceFiles.Source);
		FFbxImportResult Result;
		FFbxImporter* Importer = SourceFiles.Importer.get();

		// 기존 메시 우선 처리 순서를 유지하고 같은 Scene에서 스켈레톤 자료를 재사용합니다.
		if (Preview.SelectedOutputs & (FbxPreviewStatic | FbxPreviewSkeletal))
		{
			const EFbxImportMode Mode = (Preview.SelectedOutputs & FbxPreviewSkeletal) ? EFbxImportMode::Skeletal : EFbxImportMode::Static;
			if (!ImportMesh(Source, Mode, Result, OutError, Offset, &Prepared, Importer))
			{
				Preview.Warnings.Append(Result.Warnings);
				return false;
			}
			Prepared.Warnings.Append(Result.Warnings);
			for (const auto& Requested : Preview.Rows)
			{
				if (!(Requested.Outputs & Preview.SelectedOutputs) ||
					(Requested.Type != "Static Mesh" && Requested.Type != "Skeletal Mesh")) continue;
				bool bBuilt = false;
				for (const auto& Row : Prepared.Rows) bBuilt |= Row.Type == Requested.Type;
				if (!bBuilt)
				{
					Preview.Warnings.Append(Prepared.Warnings);
					OutError = "FBX: failed to build selected " + Requested.Type + ". See Import Warnings.";
					return false;
				}
			}
		}

		// 메시용 Scene이 변환된 경우 애니메이션 평가에 필요한 원본 재로딩은 유지합니다.
		if (Preview.SelectedOutputs & FbxPreviewAnimation)
		{
			FFbxAnimationImportOptions Options;
			Options.Offset = Offset;
			if (!SkeletonOverride.empty())
			{
				if (!FAnimationAssetIO::IsAssetReference(SkeletonOverride, ".skeleton"))
				{
					OutError = "Select a Skeleton inside Assets.";
					return false;
				}
				Options.TargetSkeleton = UAssetManager::GetAssetByPath<USkeleton>(SkeletonOverride);
				if (!Options.TargetSkeleton) { OutError = "Cannot load Skeleton Override: " + SkeletonOverride; return false; }
			}
			if (!ImportAnimations(Source, Options, Result, OutError, &Prepared, Importer))
			{
				Preview.Warnings.Append(Result.Warnings);
				return false;
			}
			Prepared.Warnings.Append(Result.Warnings);
		}

		// 목록에서 지정한 이름을 실제 생성된 출력에 적용합니다. 텍스처는 추출 후 검증합니다.
		for (auto& Row : Prepared.Rows)
		{
			Prepared.AvailableOutputs |= Row.Outputs;
			for (const auto& Requested : Preview.Rows)
			{
				if (Row.Type != Requested.Type) continue;
				if (Row.Type == "Animation" && Row.SourceName != Requested.SourceName) continue;
				if (Row.Type == "Animation" || Row.Type == "Static Mesh" || Row.Type == "Skeletal Mesh") Row.Name = Requested.Name;
			}
		}
		if (!SavePreparedImport(Prepared, bReplaceExisting, OutError))
		{
			Preview.Warnings.Append(Prepared.Warnings);
			return false;
		}
		Preview.Warnings.Append(Prepared.Warnings);
		Preview.Files.reset();
		return true;
	}
	catch (const std::filesystem::filesystem_error& Error)
	{
		OutError = "FBX: extraction failed: " + FString(Error.what());
		return false;
	}
}

bool FFbxImporter::SavePreparedImport(FFbxImportPreview& Preview, bool bReplaceExisting, FString& OutError)
{
	if (!ValidateImport(Preview, bReplaceExisting, OutError)) return false;
	try
	{
		if (Preview.Files->SourceChanged())
		{
			OutError = "FBX: source changed after preview; refresh the preview.";
			return false;
		}

		auto& Staged = Preview.Files->Staged;
		FImportFiles::FEntries Selected;
		for (int32 Index = 0; Index < Preview.Rows.Num(); ++Index)
		{
			const auto& Row = Preview.Rows[Index];
			if (!(Row.Outputs & Preview.SelectedOutputs)) continue;

			const auto Target = PathOf(Row.Path);
			std::filesystem::create_directories(Target.parent_path());
			Selected.Add({ Staged.Files[Index].first, Target });
		}
		if (!Staged.Commit(Selected, OutError, bReplaceExisting, true))
		{
			if (Staged.bKeepBackup) Preview.Files.reset();
			return false;
		}
		Preview.Files.reset();

		TArray<FString> MeshPaths;
		for (const auto& Row : Preview.Rows)
		{
			if (!(Row.Outputs & Preview.SelectedOutputs)) continue;
			if (Row.Type == "Skeletal Mesh" || Row.Type == "Static Mesh") MeshPaths.Add(Row.Path);
			if (Row.Type != "Animation") continue;

			const FString Key = Utf8Path(PathOf(Row.Path).lexically_relative("Assets"));
			if (UAssetManager::FindLoadedAsset(Key))
				Preview.Warnings.Add("FBX: animation already loaded; restart the engine to use updated file: " + Key);
			else if (!UAssetManager::GetAssetByPath<UAnimSequence>(Key))
				Preview.Warnings.Add("FBX: animation saved but asset registration failed: " + Key);
		}
		FString RegistrationError;
		if (!RegisterImported(MeshPaths, true, Preview.Warnings, RegistrationError))
			Preview.Warnings.Add(RegistrationError);
		for (const auto& Warning : Preview.Warnings) HTR_LOG(Warning, "{}", Warning);
		HTR_LOG(Info, "FBX Import saved {} files.", Selected.Num());
		return true;
	}
	catch (const std::filesystem::filesystem_error& Error)
	{
		OutError = Error.what();
		return false;
	}
}
