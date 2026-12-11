// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;
using System.IO;

public class basic_tps : ModuleRules
{
	public basic_tps(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.AddRange(new string[] {
			Path.Combine(ModuleDirectory, "Core", "ItemSystem"),
			Path.Combine(ModuleDirectory, "Core", "ItemSystem", "UI")
		});

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput","Niagara","GameplayTags","AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"UMG",
			"Slate",
			"SlateCore",
			"DeveloperSettings" });

		PrivateDependencyModuleNames.AddRange(new string[] { "AIModule", "Json", "JsonUtilities", "RenderCore", "RHI", "MotionWarping" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] {
				"UnrealEd",
				"BlueprintGraph",
				"Kismet",
				"UMGEditor",
				"AssetTools",
				"ToolMenus",
				"ContentBrowser",
				"ContentBrowserData",
				"AssetRegistry"
			});
		}

		// ItemSystem 纯文本配置与 PNG 图标运行时直读，打包时随 NonUFS 一起分发
		string ProjectContentDir = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "Content", "ItemSystem"));
		foreach (string DirectoryName in new[] { "Data", "Icons" })
		{
			string DirectoryPath = Path.Combine(ProjectContentDir, DirectoryName);
			if (Directory.Exists(DirectoryPath))
			{
				foreach (string FilePath in Directory.GetFiles(DirectoryPath, "*", SearchOption.AllDirectories))
				{
					RuntimeDependencies.Add(FilePath, StagedFileType.NonUFS);
				}
			}
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
