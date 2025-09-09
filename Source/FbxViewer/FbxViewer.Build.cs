// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class FbxViewer : ModuleRules
{
    private string AssimpPath
    {
        get
        {
            return Path.GetFullPath(Path.Combine(ModuleDirectory, @"..\..\assimp-5.2.5"));
        }
    }
    public FbxViewer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "StaticMeshDescription", "MeshDescription" });

		PrivateDependencyModuleNames.AddRange(new string[] {  });

        PublicAdditionalLibraries.Add(Path.Combine(AssimpPath, "lib", "assimp-vc143-mt.lib"));
        PublicIncludePaths.Add(Path.Combine(AssimpPath, "include"));
    }
}
