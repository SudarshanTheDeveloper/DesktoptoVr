#include "FbxSceneLoader.h"

#include "Misc/Paths.h"
#include "ImageUtils.h"
#include "Engine/StaticMeshActor.h"


const FName AFbxSceneLoader::MaterialParameter_DiffuseColor = TEXT("DiffuseColor");
const FName AFbxSceneLoader::MaterialParameter_DiffuseTexture = TEXT("DiffuseTexture");

const FName AFbxSceneLoader::MaterialParameter_SpecularColor = TEXT("SpecularColor");
const FName AFbxSceneLoader::MaterialParameter_SpecularTexture = TEXT("SpecularTexture");

const FName AFbxSceneLoader::MaterialParameter_EmissiveColor = TEXT("EmissiveColor");
const FName AFbxSceneLoader::MaterialParameter_EmissiveTexture = TEXT("EmissiveTexture");

const FName AFbxSceneLoader::MaterialParameter_Opacity = TEXT("Opacity");
const FName AFbxSceneLoader::MaterialParameter_OpacityTexture = TEXT("OpacityTexture");

const FName AFbxSceneLoader::MaterialParameter_NormalTexture = TEXT("NormalTexture");
const FName AFbxSceneLoader::MaterialParameter_BumpTexture = TEXT("BumpTexture");

const FName AFbxSceneLoader::MaterialParameter_IsNormal = TEXT("IsNormal");


AFbxSceneLoader::AFbxSceneLoader()
{
	ConstructorHelpers::FObjectFinder<UMaterial> MaterialObject_Opaque(TEXT("Material'/Game/Materials/FBXLoader_Opaque_Material.FBXLoader_Opaque_Material'"));
	ConstructorHelpers::FObjectFinder<UMaterial> MaterialObject_Cutout(TEXT("Material'/Game/Materials/FBXLoader_Cutout_Material.FBXLoader_Cutout_Material'"));
	ConstructorHelpers::FObjectFinder<UMaterial> MaterialObject_Translucent(TEXT("Material'/Game/Materials/FBXLoader_Translucent_Material.FBXLoader_Translucent_Material'"));

	if (MaterialObject_Opaque.Succeeded())
		OpaqueMaterial = MaterialObject_Opaque.Object->GetMaterial();

	if (MaterialObject_Cutout.Succeeded())
		CutoutMaterial = MaterialObject_Cutout.Object->GetMaterial();

	if (MaterialObject_Translucent.Succeeded())
		TranslucentMaterial = MaterialObject_Translucent.Object->GetMaterial();
}

AFbxSceneLoader::~AFbxSceneLoader()
{

}

void AFbxSceneLoader::LoadFbxScene(const FString& FilePath)
{
	if (!FPaths::FileExists(FilePath) || SceneLoaded)
		return;

	DefaultMaterial = UMaterialInstanceDynamic::Create(OpaqueMaterial, this, TEXT("DefaultMaterial"));

	ModelFolder = FPaths::GetPath(FilePath);

	Assimp::Importer AssimpImporter;

	AssimpImporter.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);

	const aiScene* AssimpScene = AssimpImporter.ReadFile(TCHAR_TO_ANSI(*FilePath), aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_GenSmoothNormals | aiProcess_CalcTangentSpace
		| aiProcess_FindDegenerates | aiProcess_FixInfacingNormals | aiProcess_JoinIdenticalVertices | aiProcess_PopulateArmatureData);

	if (!AssimpScene)
	{
		const char* error = AssimpImporter.GetErrorString();

		UE_LOG(LogClass, Error, TEXT("Fbx file read error:  %s"), UTF8_TO_TCHAR(error));
		return;
	}

	LoadMaterials(AssimpScene);

	TMap<aiMesh*, UStaticMesh*> AllStaticMeshesMap;

	// For conversion from fbx to unreal
	const aiMatrix4x4 AxesConversionMat(	1.0f, 0.0f, 0.0f, 0.0f,
											0.0f, 0.0f, 1.0f, 0.0f,
											0.0f, 1.0f, 0.0f, 0.0f,
											0.0f, 0.0f, 0.0f, 1.0f);

	aiMatrix4x4 RootTransform = AssimpScene->mRootNode->mTransformation;
	//RootTransform.a1 *= ScaleFactFbx;
	//RootTransform.b2 *= ScaleFactFbx;
	//RootTransform.c3 *= ScaleFactFbx;
	RootTransform = AxesConversionMat * RootTransform;
	AssimpScene->mRootNode->mTransformation = RootTransform;

	ProcessAssimpNode(AllStaticMeshesMap, AssimpScene->mRootNode, AssimpScene, RootTransform);

	SceneLoaded = true;
}

void AFbxSceneLoader::UnloadFbxScene()
{
	SceneLoaded = false;

	for (auto a : AllActors)
	{
		a.Value->Destroy();
	}

	AllActors.Empty();
	AllStaticMeshes.Empty();
	SceneMaterials.Empty();
	ModelTextures.Empty();
	DefaultMaterial = nullptr;
}

AActor* AFbxSceneLoader::ProcessAssimpNode(TMap<aiMesh*, class UStaticMesh*>& InOutStaticMeshes, aiNode* AssimpNode, const aiScene* AssmpScn, const aiMatrix4x4& NodeTransform)
{
	if (AssimpNode == NULL || AssmpScn == NULL)
		return nullptr;

	const FTransform CurrentNodeTransform = GetAssimpNodeTransform(AssimpNode->mTransformation);
	const FString NodeName(AssimpNode->mName.C_Str());

	AActor* Actor = CreateANewActor(NodeName, CurrentNodeTransform);

	if (AssimpNode->mNumMeshes > 0)
	{
		for (uint32 i = 0; i < AssimpNode->mNumMeshes; i++)
		{
			UMaterialInstanceDynamic* MeshMaterial = DefaultMaterial;
			aiMesh* AssimpMesh = AssmpScn->mMeshes[AssimpNode->mMeshes[i]];

			aiMaterial* meshMat = AssmpScn->mMaterials[AssimpMesh->mMaterialIndex];
			aiString MatName;
			if (meshMat && meshMat->Get(AI_MATKEY_NAME, MatName) == AI_SUCCESS)
			{
				const FString MaterialID = UTF8_TO_TCHAR(MatName.C_Str());
				if (SceneMaterials.Contains(MaterialID))
				{
					MeshMaterial = SceneMaterials[MaterialID];
				}
			}

			UStaticMesh* NewMesh = nullptr;
			if (!InOutStaticMeshes.Contains(AssimpMesh))
			{
				FString MaterianlName;
				NewMesh = ProcessAssimpMesh(AssmpScn, AssimpMesh, MeshMaterial, MaterianlName);
				if (NewMesh)
				{
					InOutStaticMeshes.Add(AssimpMesh, NewMesh);
					AllStaticMeshes.Add(NewMesh);
				}
			}
			else
			{
				NewMesh = InOutStaticMeshes[AssimpMesh];
			}

			UStaticMeshComponent* NewStaticMesh = AddStaticMeshToActor(Actor, NewMesh);

			
		}
	}

	for (uint32 i = 0; i < AssimpNode->mNumChildren; i++)
	{
		const FName LocalChildName = UTF8_TO_TCHAR(AssimpNode->mChildren[i]->mName.C_Str());
		aiMatrix4x4 ChildTransform = AssimpNode->mChildren[i]->mTransformation;

		AActor* ChildNode = ProcessAssimpNode(InOutStaticMeshes, AssimpNode->mChildren[i], AssmpScn, ChildTransform);
		ChildNode->GetRootComponent()->AttachToComponent(Actor->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	}

	return Actor;
}

UStaticMesh* AFbxSceneLoader::ProcessAssimpMesh(const aiScene* AssmpScn, aiMesh* AssimpMesh, UMaterialInstanceDynamic* MeshMaterial, FString& OutMaterialName)
{
	OutMaterialName = TEXT("");

	if (AssimpMesh == NULL || AssmpScn == NULL)
		return nullptr;

	TArray<FVector> Vertices;
	TArray<int32> Indices;
	TArray<FVector> Normals;
	TArray<FVector> Tangents;
	TArray<FVector2D> UVs;

	for (unsigned int i = 0; i < AssimpMesh->mNumVertices; i++) {

		FVector vertex, normal;
		// process vertex positions, normals and UVs
		vertex.X = AssimpMesh->mVertices[i].x;	vertex.Y = AssimpMesh->mVertices[i].y;	vertex.Z = AssimpMesh->mVertices[i].z;

		if (AssimpMesh->mNormals)
		{
			normal.X = AssimpMesh->mNormals[i].x;	normal.Y = AssimpMesh->mNormals[i].y;	normal.Z = AssimpMesh->mNormals[i].z;
		}
		else
		{
			// No normals so calculating the normals
			FVector A, B, C;
			unsigned int a, b, c;
			a = i;
			b = i - 1;
			c = i + 1;

			if (a == 0)
			{
				b = ((i + 2) >= AssimpMesh->mNumVertices) ? AssimpMesh->mNumVertices - 1 : i + 2;
			}
			if (c >= AssimpMesh->mNumVertices)
			{
				c = ((i - 2) < 0) ? 0 : i - 2;
			}
		
			A = FVector(AssimpMesh->mVertices[a].x, AssimpMesh->mVertices[a].y, AssimpMesh->mVertices[a].z);
			B = FVector(AssimpMesh->mVertices[b].x, AssimpMesh->mVertices[b].y, AssimpMesh->mVertices[b].z);
			C = FVector(AssimpMesh->mVertices[c].x, AssimpMesh->mVertices[c].y, AssimpMesh->mVertices[c].z);

			FVector AB = B - A;
			FVector AC = C - A;

			AB.Normalize();
			AC.Normalize();

			normal = FVector::CrossProduct(AB, AC);

			normal.Normalize();
		}

		if (AssimpMesh->mTangents)
		{
			FVector tangent;
			tangent.X = AssimpMesh->mTangents[i].x;
			tangent.Y = AssimpMesh->mTangents[i].y;
			tangent.Z = AssimpMesh->mTangents[i].z;

			Tangents.Add(FVector(tangent.X, tangent.Y, tangent.Z));
		}

		Normals.Add(FVector(normal.X, normal.Y, normal.Z));

		if (AssimpMesh->mTextureCoords[0])
		{
			FVector2D uvs;
			uvs.X = AssimpMesh->mTextureCoords[0][i].x;
			uvs.Y = AssimpMesh->mTextureCoords[0][i].y;
			UVs.Add(FVector2D(uvs.X, uvs.Y));
		}
		else
		{
			UVs.Add(FVector2D(0.0f, 0.0f));
		}

		Vertices.Add(FVector(vertex.X, vertex.Y, vertex.Z));
	}

	// process indices
	for (uint32 i = 0; i < AssimpMesh->mNumFaces; i++)
	{
		aiFace Face = AssimpMesh->mFaces[i];
		Indices.Add(Face.mIndices[2]);
		Indices.Add(Face.mIndices[1]);
		Indices.Add(Face.mIndices[0]);
	}

	aiMaterial* meshMat = AssmpScn->mMaterials[AssimpMesh->mMaterialIndex];
	aiString MatName;
	if (meshMat->Get(AI_MATKEY_NAME, MatName) == AI_SUCCESS)
	{
		OutMaterialName = UTF8_TO_TCHAR(MatName.C_Str());
	}

	UStaticMesh* NewStaticMesh = CreateStaticMesh(Vertices, Normals, Tangents, UVs, Indices, MeshMaterial);


	return NewStaticMesh;
}

AActor* AFbxSceneLoader::CreateANewActor(const FString& UniqueID, const FTransform& Transform)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	// Pick a location and rotation
	FVector Location(0, 0, 100);
	FRotator Rotation = FRotator::ZeroRotator;

	FActorSpawnParameters Spawn;
	Spawn.Name = *UniqueID;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* MeshActor = World->SpawnActor<AActor>(AActor::StaticClass(), Transform, Spawn);
#if WITH_EDITOR
	MeshActor->SetActorLabel(UniqueID);
#endif
	if (MeshActor->GetRootComponent() == nullptr)
	{
		USceneComponent* SceneRoot = NewObject<USceneComponent>(MeshActor, TEXT("RootComponent"));
		SceneRoot->RegisterComponent();
		MeshActor->SetRootComponent(SceneRoot);
		MeshActor->SetActorRelativeTransform(Transform);
	}

	AllActors.Add(UniqueID, MeshActor);

	return MeshActor;
}

UStaticMeshComponent* AFbxSceneLoader::AddStaticMeshToActor(AActor* Actor, class UStaticMesh* StaticMesh)
{
	UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(Actor);

	MeshComp->RegisterComponent();
	MeshComp->AttachToComponent(Actor->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);

	if (StaticMesh)
		MeshComp->SetStaticMesh(StaticMesh);

	// Optional settings
	MeshComp->SetMobility(EComponentMobility::Movable);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MeshComp->SetRelativeTransform(FTransform::Identity);

#if WITH_EDITOR
	AddInstanceComponent(MeshComp);
#endif

	return MeshComp;
}

FTransform AFbxSceneLoader::GetAssimpNodeTransform(const aiMatrix4x4& AssimpNodeTransform) const
{
	aiVector3t<float> AssimpNodeScaling;
	aiQuaterniont<float> AssimpNodeRotation;
	aiVector3t<float> AssimpNodePosition;

	AssimpNodeTransform.Decompose(AssimpNodeScaling, AssimpNodeRotation, AssimpNodePosition);

	FVector CurrentNodeScaling(AssimpNodeScaling.x, AssimpNodeScaling.y, AssimpNodeScaling.z);
	FQuat CurrentNodeRotation(AssimpNodeRotation.x, AssimpNodeRotation.y, AssimpNodeRotation.z, AssimpNodeRotation.w);
	FVector CurrentNodePosition(AssimpNodePosition.x, AssimpNodePosition.y, AssimpNodePosition.z);

	CurrentNodeRotation.Normalize();
	FTransform CurrentNodeTransform(CurrentNodeRotation, CurrentNodePosition, CurrentNodeScaling);

	return CurrentNodeTransform;
}

void AFbxSceneLoader::LoadMaterials(const aiScene* AssimpScene)
{
	aiMaterial** AllMaterials = AssimpScene->mMaterials;
	const int NumMaterials = AssimpScene->mNumMaterials;
	for (int i = 0; i < NumMaterials; i++)
	{
		aiMaterial* CurrMat = AllMaterials[i];
		LoadMaterial(AssimpScene, CurrMat);
	}
}

bool AFbxSceneLoader::LoadTexture(FString& OutTextureID, const aiScene* AssimpScene, const aiString& aiTexturePath)
{
	OutTextureID = TEXT("");

	const FString OritinalFilePath = UTF8_TO_TCHAR(aiTexturePath.C_Str());
	const FString OnlyFileName = FPaths::GetCleanFilename(OritinalFilePath);

	const bool HasTextureName = !OnlyFileName.IsEmpty();
	bool TextureLoaded = false;
	if (HasTextureName)
	{
		TextureLoaded = LoadTextureFromPath(OritinalFilePath);
		if (TextureLoaded)
			OutTextureID = OritinalFilePath;
	}
	if (HasTextureName && !TextureLoaded)
	{
		const FString NewPath = FPaths::Combine(ModelFolder, OnlyFileName);
		TextureLoaded = LoadTextureFromPath(NewPath);
		if (TextureLoaded)
			OutTextureID = NewPath;
	}

	if (TextureLoaded)
		return true;

	// First try to copy files, if fails try embeded textures
	if (!HasTextureName || !TextureLoaded)
	{
		const std::string OritinalFilePath_Std = aiTexturePath.C_Str();
		static int EmptyTextureNameIndex = 0;
		const std::string std_index = HasTextureName ? OritinalFilePath_Std.substr(1, OritinalFilePath_Std.size()) : std::to_string(EmptyTextureNameIndex);
		if (!HasTextureName)
			EmptyTextureNameIndex++;

		const unsigned int TexIndex = atoi(std_index.c_str());

		if (AssimpScene != nullptr)
		{
			if (HasTextureName || (TexIndex < AssimpScene->mNumTextures && TexIndex >= 0))
			{
				// access the embedded texture using the texture index. AssimpScene->mTextures has the embedded textures
				aiTexture* EmTexture = HasTextureName ? GetTextureWithName(AssimpScene->mTextures, AssimpScene->mNumTextures, OritinalFilePath_Std) : AssimpScene->mTextures[TexIndex];

				if (EmTexture != nullptr)
				{
					aiTexel* EmTexels = EmTexture->pcData;
					unsigned int EmTexWidth = EmTexture->mWidth;
					unsigned int EmTexHeight = EmTexture->mHeight;
					char* EmTexFormatHint = EmTexture->achFormatHint;
					std::string texformat = EmTexFormatHint;

					if (EmTexHeight == 0) // compressed texture data ...as jpg/png, etc.
					{
						unsigned int BuffSize = EmTexWidth;
						unsigned char* EmTexData = reinterpret_cast<unsigned char*>(EmTexture->pcData);

						TArray<uint8> TexData(EmTexData, BuffSize);

						const std::string fileName = "Texture_" + std_index;
						const std::string fileNameWithExtension = fileName + "." + texformat;

						const FString FullFileName = FPaths::Combine(ModelFolder, UTF8_TO_TCHAR(fileNameWithExtension.c_str()));
						OutTextureID = FullFileName;
						return LoadTextureFromBuffer(FullFileName, TexData);
					}
				}
			}
		}
	}
	return false;
}

aiTexture* AFbxSceneLoader::GetTextureWithName(aiTexture** Textures, int Count, const std::string& Name)
{
	for (int i = 0; i < Count; i++)
	{
		aiTexture* Tex = Textures[i];
		if (Tex)
		{
			std::string texString = std::string(Tex->mFilename.C_Str());
			if (texString == Name)
				return Tex;
		}
	}

	return nullptr;
}

bool AFbxSceneLoader::LoadTextureFromPath(const FString& TexturePath)
{
	if (!FPaths::FileExists(TexturePath))
		return false;

	if (ModelTextures.Contains(TexturePath))
		return true;

	TArray<uint8> ImageFileData;
	if (!FFileHelper::LoadFileToArray(ImageFileData, *TexturePath))
		return false;

	if (ImageFileData.Num() == 0)
		return false;

	return LoadTextureFromBuffer(TexturePath, ImageFileData);
}

bool AFbxSceneLoader::LoadTextureFromBuffer(const FString& TexturePath, const TArray<uint8>& Buffer)
{
	if (ModelTextures.Contains(TexturePath))
		return true;

	UTexture2D* Texture = FImageUtils::ImportBufferAsTexture2D(Buffer);
	if (!Texture)
		return false;

	ModelTextures.Add(TexturePath, Texture);

	return true;
}
