#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "assimp/scene.h"
#include "assimp/postprocess.h"
#include "assimp/Importer.hpp"
#include "Assimp/defs.h"
#include "assimp/matrix4x4.h"
#include "FbxSceneLoader.generated.h"

UCLASS(Blueprintable, BlueprintType)
class FBXVIEWER_API AFbxSceneLoader : public AActor
{
	GENERATED_BODY()
public:

	static const FName MaterialParameter_DiffuseColor;
	static const FName MaterialParameter_DiffuseTexture;

	static const FName MaterialParameter_SpecularColor;
	static const FName MaterialParameter_SpecularTexture;

	static const FName MaterialParameter_EmissiveColor;
	static const FName MaterialParameter_EmissiveTexture;

	static const FName MaterialParameter_Opacity;
	static const FName MaterialParameter_OpacityTexture;

	static const FName MaterialParameter_NormalTexture;
	static const FName MaterialParameter_BumpTexture;

	static const FName MaterialParameter_IsNormal;

	AFbxSceneLoader();
	virtual ~AFbxSceneLoader();

	UFUNCTION(BlueprintCallable, Category = "FbxSceneLoader")
	void LoadFbxScene(const FString& FilePath);

	UFUNCTION(BlueprintCallable, Category = "FbxSceneLoader")
	void UnloadFbxScene();

private:

	AActor* ProcessAssimpNode(TMap<aiMesh*, class UStaticMesh*>& InOutStaticMeshes, aiNode* AssimpNode, const aiScene* AssmpScn, const aiMatrix4x4& NodeTransform);
	class AActor* CreateANewActor(const FString& UniqueID, const FTransform& Transform);
	class UStaticMeshComponent* AddStaticMeshToActor(AActor* Actor, class UStaticMesh* StaticMesh);
	FTransform GetAssimpNodeTransform(const aiMatrix4x4& AssimpNodeTransform) const;
	class UStaticMesh* ProcessAssimpMesh(const aiScene* AssmpScn, aiMesh* AssimpMesh, UMaterialInstanceDynamic* MeshMaterial, FString& OutMaterialName);
	class UStaticMesh* CreateStaticMesh(const TArray<FVector>& Vertices, const TArray<FVector>& Normals, const TArray<FVector>& Tangents, const TArray<FVector2D>& UV, const TArray<int>& Indices, UMaterialInstanceDynamic* MeshMaterial);

	void LoadMaterials(const aiScene* AssimpScene);
	void LoadMaterial(const aiScene* AssimpScene, aiMaterial* Mat);
	bool LoadTexture(FString& OutTextureID, const aiScene* AssimpScene, const aiString& aiTexturePath);
	bool LoadTextureFromPath(const FString& TexturePath);
	bool LoadTextureFromBuffer(const FString& TexturePath, const TArray<uint8>& Buffer);
	aiTexture* GetTextureWithName(aiTexture** Textures, int Count, const std::string& Name);

	void GetMaterialProperty(FVector4& OutVal, FString& OutTextureID, const aiScene* AssimpScene, aiMaterial* Mat, const std::string& property_id
		, int type, int idx, aiTextureType textype, bool IsFloatType, const FVector4& DefaultValue);

	void SetTextureToMaterial(class UMaterialInstanceDynamic* Material, const FName& ParamName, const FString& TextureName);

	bool SceneLoaded = false;
	FString ModelFolder;

	UPROPERTY()
	UMaterial* OpaqueMaterial;

	UPROPERTY()
	UMaterial* CutoutMaterial;

	UPROPERTY()
	UMaterial* TranslucentMaterial;

	UPROPERTY()
	TMap<FString, class AActor*> AllActors;

	UPROPERTY()
	TArray<UStaticMesh*> AllStaticMeshes;

	UPROPERTY()
	TMap<FString, UMaterialInstanceDynamic*> SceneMaterials;

	UPROPERTY()
	TMap<FString, UTexture2D*> ModelTextures;

	UPROPERTY()
	UMaterialInstanceDynamic* DefaultMaterial;
};