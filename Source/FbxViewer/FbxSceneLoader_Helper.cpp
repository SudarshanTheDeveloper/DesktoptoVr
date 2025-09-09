#include "FbxSceneLoader.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "StaticMeshAttributes.h"
#include "Materials/MaterialInstanceDynamic.h"

class UStaticMesh* AFbxSceneLoader::CreateStaticMesh(const TArray<FVector>& Vertices, const TArray<FVector>& Normals, const TArray<FVector>& Tangents
	, const TArray<FVector2D>& UV, const TArray<int>& Indices, UMaterialInstanceDynamic* MeshMaterial)
{
	const int32 VertexCount = Vertices.Num();
	const int32 IndicesCount = Indices.Num();
	const int32 TrianglesCount = IndicesCount / 3;

	if (VertexCount < 3)
		return nullptr;

	UStaticMesh* NewStaticMesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	NewStaticMesh->bAllowCPUAccess = true;

	const FName MaterialSlotName = NewStaticMesh->AddMaterial(MeshMaterial);

	const bool HasUV = UV.Num() > 0;
	const bool HasTangent = Tangents.Num() > 0;


	// Create a mesh description
	FMeshDescription MeshDescription;
	FStaticMeshAttributes Attributes(MeshDescription);
	Attributes.Register();

	const bool OddNegativeScale = false;// IsOddNegativeScale(TotalMatrix);

	TVertexAttributesRef<FVector3f> VertexPositions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> VertexInstanceNormals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> VertexInstanceTangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> VertexInstanceBinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> VertexInstanceUVs = Attributes.GetVertexInstanceUVs();
	TPolygonGroupAttributesRef<FName> PolygonGroupImportedMaterialSlotNames = Attributes.GetPolygonGroupMaterialSlotNames();


	// Only 1 set of uvs
	VertexInstanceUVs.SetNumChannels(1);

	MeshDescription.ReserveNewVertexInstances(VertexCount);


	for (int32 VertexIndex = 0; VertexIndex < VertexCount; VertexIndex++)
	{
		const FVector2f SMeshUV = HasUV ? FVector2f(UV[VertexIndex].X, UV[VertexIndex].Y) : FVector2f(0, 0);
		
		FVertexID AddedVertexId = MeshDescription.CreateVertex();
		VertexPositions[AddedVertexId] = FVector3f(Vertices[VertexIndex].X, Vertices[VertexIndex].Y, Vertices[VertexIndex].Z);
		if (AddedVertexId.GetValue() != VertexIndex)
		{
			UE_LOG(LogClass, Error, TEXT("Can not create vertex for mesh"));
			return nullptr;
		}

		// ---------------------------------------
		// Add vertex instance data
		FVertexInstanceID AddedVertexInstanceId = MeshDescription.CreateVertexInstance(AddedVertexId);

		//Make sure the Added vertex instance ID is matching the expected vertex instance ID
		checkSlow(AddedVertexInstanceId == AddedVertexId);

		VertexInstanceUVs.Set(AddedVertexInstanceId, 0, SMeshUV);
		VertexInstanceNormals[AddedVertexInstanceId] = FVector3f(Normals[VertexIndex].X, Normals[VertexIndex].Y, Normals[VertexIndex].Z);

		if (HasTangent)
			VertexInstanceTangents[AddedVertexInstanceId] = FVector3f(Tangents[VertexIndex].X, Tangents[VertexIndex].Y, Tangents[VertexIndex].Z);
		else
			VertexInstanceTangents[AddedVertexInstanceId] = FVector3f::ForwardVector;

		VertexInstanceBinormalSigns[AddedVertexInstanceId] = 0.0f;
	}

	MeshDescription.ReserveNewEdges(IndicesCount);
	MeshDescription.ReserveNewTriangles(TrianglesCount);


	FPolygonGroupID PolygonGroupID = MeshDescription.CreatePolygonGroup();
	PolygonGroupImportedMaterialSlotNames[PolygonGroupID] = MaterialSlotName;

	TArray<FVertexInstanceID> CornerInstanceIDs;
	CornerInstanceIDs.AddUninitialized(3);
	int32 VertIndInPoly = 0;
	for (int32 i = 0; i < IndicesCount; i++)
	{

		const int32 VertexInd = Indices[i];

		checkSlow(VertexInd < VertexCount);

		const FVertexInstanceID VertexInstanceID(VertexInd);
		CornerInstanceIDs[VertIndInPoly++] = VertexInstanceID;

		if (VertIndInPoly == 3)
		{
			const bool ZeroAreaTriangle = CornerInstanceIDs[0] == CornerInstanceIDs[1] || CornerInstanceIDs[0] == CornerInstanceIDs[2] || CornerInstanceIDs[2] == CornerInstanceIDs[1];

			if (!ZeroAreaTriangle)
			{
				// Insert a polygon into the mesh
				TArray<FEdgeID> NewEdgeIDs;
				const FTriangleID NewPolygonID = MeshDescription.CreateTriangle(PolygonGroupID, CornerInstanceIDs, &NewEdgeIDs);
			}
			//check(NewEdgeIDs.Num() == 0);
			VertIndInPoly = 0;
		}
	}

	// Build the static mesh render data, one FMeshDescription* per LOD.
	TArray<const FMeshDescription*> MeshDescriptionPtrs;
	MeshDescriptionPtrs.Emplace(&MeshDescription);

	NewStaticMesh->BuildFromMeshDescriptions(MeshDescriptionPtrs);

	return NewStaticMesh;
}

void AFbxSceneLoader::GetMaterialProperty(FVector4& OutVal, FString& OutTextureID, const aiScene* AssimpScene, aiMaterial* Mat
	, const std::string& property_id, int type, int idx, aiTextureType textype, bool IsFloatType, const FVector4& DefaultValue)
{
	OutVal = DefaultValue;
	if (IsFloatType)
	{
		float floatValue = 1.0f;
		if (Mat->Get(property_id.c_str(), type, idx, floatValue) == AI_SUCCESS)
		{
			OutVal = FVector4(floatValue, floatValue, floatValue, floatValue);
		}
	}
	else
	{
		aiColor4D AssimpColorDiffuse;
		if (Mat->Get(property_id.c_str(), type, idx, AssimpColorDiffuse) == AI_SUCCESS)
		{
			OutVal = FVector4(AssimpColorDiffuse.r, AssimpColorDiffuse.g, AssimpColorDiffuse.b, AssimpColorDiffuse.a);
		}
	}

	OutTextureID = TEXT("");
	if (Mat->GetTextureCount(textype) > 0)
	{
		int textureIndex = 0;

		aiString AssimpOpacityTextureFilename;
		Mat->GetTexture(textype, textureIndex, &AssimpOpacityTextureFilename);

		FString TextureID;
		const bool TextureLoaded = LoadTexture(TextureID, AssimpScene, AssimpOpacityTextureFilename);
		if (TextureLoaded)
			OutTextureID = TextureID;
	}
}

void AFbxSceneLoader::LoadMaterial(const aiScene* AssimpScene, aiMaterial* Mat)
{
	aiString MatName;
	if (Mat->Get(AI_MATKEY_NAME, MatName) == AI_SUCCESS)
	{
		const char* CharMatName = MatName.C_Str();
		const FString MaterialName = UTF8_TO_TCHAR(CharMatName);
		if (SceneMaterials.Contains(MaterialName))
			return;

		FVector4 OutValue;
		FString OutTextureID;

		// Diffuse
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_COLOR_DIFFUSE, aiTextureType_DIFFUSE, false, FVector4(1.0f, 1.0f, 1.0f, 1.0f));
		const FColor DiffuseColor = FColor(255 * OutValue.X, 255 * OutValue.Y, 255 * OutValue.Z, 255 * OutValue.W);
		const FString DiffuseTextureID = OutTextureID;

		// Opacity
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_OPACITY, aiTextureType_OPACITY, true, FVector4(1.0f, 1.0f, 1.0f, 1.0f));
		const float OpacityValue = OutValue.X;
		const FString OpacityTextureID = OutTextureID;
		const bool IsTranslucent = OpacityValue < 0.9999f || !OpacityTextureID.IsEmpty();

		// Specular
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_COLOR_SPECULAR, aiTextureType_SPECULAR, false, FVector4(0.5f, 0.5f, 0.5f, 1.0f));
		const FColor SpecularColor = FColor(255 * OutValue.X, 255 * OutValue.Y, 255 * OutValue.Z, 255 * OutValue.W);
		const FString SpecularTextureID = OutTextureID;

		// Emissive
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_COLOR_EMISSIVE, aiTextureType_EMISSIVE, false, FVector4(0.0f, 0.0f, 0.0f, 1.0f));
		const FColor EmissiveColor = FColor(255 * OutValue.X, 255 * OutValue.Y, 255 * OutValue.Z, 255 * OutValue.W);
		const FString EmissiveTextureID = OutTextureID;

		// Normal
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_COLOR_DIFFUSE, aiTextureType_NORMALS, false, FVector4(1.0f, 1.0f, 1.0f, 1.0f));
		const FString NormalTextureID = OutTextureID;

		// Bump
		GetMaterialProperty(OutValue, OutTextureID, AssimpScene, Mat, AI_MATKEY_COLOR_DIFFUSE, aiTextureType_HEIGHT, false, FVector4(1.0f, 1.0f, 1.0f, 1.0f));
		const FString HeightmapTextureID = OutTextureID;


		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(IsTranslucent ? TranslucentMaterial : OpaqueMaterial, this, *MaterialName);
		Material->SetVectorParameterValue(MaterialParameter_DiffuseColor, DiffuseColor);
		SetTextureToMaterial(Material, MaterialParameter_DiffuseTexture, DiffuseTextureID);

		Material->SetVectorParameterValue(MaterialParameter_SpecularColor, SpecularColor);
		SetTextureToMaterial(Material, MaterialParameter_SpecularTexture, SpecularTextureID);

		Material->SetVectorParameterValue(MaterialParameter_EmissiveColor, EmissiveColor);
		SetTextureToMaterial(Material, MaterialParameter_EmissiveTexture, EmissiveTextureID);

		Material->SetScalarParameterValue(MaterialParameter_Opacity, OpacityValue);
		SetTextureToMaterial(Material, MaterialParameter_OpacityTexture, OpacityTextureID);

		Material->SetScalarParameterValue(MaterialParameter_IsNormal, HeightmapTextureID.IsEmpty() ? 0 : 1);

		SetTextureToMaterial(Material, MaterialParameter_NormalTexture, NormalTextureID);
		SetTextureToMaterial(Material, MaterialParameter_BumpTexture, HeightmapTextureID);

		SceneMaterials.Add(MaterialName, Material);
	}
}

void AFbxSceneLoader::SetTextureToMaterial(class UMaterialInstanceDynamic* Material, const FName& ParamName, const FString& TextureName)
{
	if (TextureName.IsEmpty() || !ModelTextures.Contains(TextureName))
		return;

	Material->SetTextureParameterValue(ParamName, ModelTextures[TextureName]);
}