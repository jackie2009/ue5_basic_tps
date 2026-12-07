#include "UnusedAssetCleaner.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserDataSubsystem.h"
#include "ContentBrowserModule.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IContentBrowserSingleton.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "ObjectTools.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

DEFINE_LOG_CATEGORY_STATIC(LogUnusedAssetCleaner, Log, All);

namespace
{
	bool IsBlueprintAsset(const FAssetData& Asset)
	{
		if (!Asset.IsValid())
		{
			return false;
		}
		if (Asset.IsInstanceOf<UBlueprint>(EResolveClass::Yes))
		{
			return true;
		}
		return Asset.AssetClassPath.GetAssetName().ToString().EndsWith(TEXT("Blueprint"));
	}

	bool ShouldWalkPackage(FName PackageName)
	{
		const FString Path = PackageName.ToString();
		return !Path.StartsWith(TEXT("/Script/")) && !Path.StartsWith(TEXT("/Engine/"));
	}

	bool IsPackageInDirectory(FName PackageName, const FString& Directory)
	{
		const FString PackagePath = FPackageName::GetLongPackagePath(PackageName.ToString());
		return PackagePath.Equals(Directory, ESearchCase::IgnoreCase)
			|| PackagePath.StartsWith(Directory + TEXT("/"), ESearchCase::IgnoreCase);
	}

	void AddPackageClosure(IAssetRegistry& Registry, FName Root, TSet<FName>& Keep)
	{
		if (Keep.Contains(Root))
		{
			return;
		}

		TArray<FName> Queue;
		Queue.Add(Root);
		Keep.Add(Root);

		for (int32 Index = 0; Index < Queue.Num(); ++Index)
		{
			TArray<FName> Dependencies;
			Registry.GetDependencies(Queue[Index], Dependencies, UE::AssetRegistry::EDependencyCategory::Package);
			for (const FName& Dependency : Dependencies)
			{
				if (Keep.Contains(Dependency))
				{
					continue;
				}
				Keep.Add(Dependency);
				if (ShouldWalkPackage(Dependency))
				{
					Queue.Add(Dependency);
				}
			}
		}
	}

	bool NormalizeContentDirectory(FString InPath, FString& OutDirectory, FString& OutError)
	{
		InPath.TrimStartAndEndInline();
		InPath.ReplaceInline(TEXT("\\"), TEXT("/"));
		while (InPath.Len() > 1 && InPath.EndsWith(TEXT("/")))
		{
			InPath.LeftChopInline(1);
		}
		if (InPath.StartsWith(TEXT("/All/")))
		{
			InPath.RightChopInline(4);
		}

		if (InPath.IsEmpty())
		{
			OutError = TEXT("请先填写要清理的目录。");
			return false;
		}

		if (!FPackageName::IsValidLongPackageName(InPath, false))
		{
			FString Converted;
			if (FPackageName::TryConvertFilenameToLongPackageName(InPath, Converted))
			{
				InPath = Converted;
			}
		}

		if (InPath.Contains(TEXT(".")))
		{
			InPath = FPackageName::GetLongPackagePath(FPackageName::ObjectPathToPackageName(InPath));
		}
		else if (FPackageName::DoesPackageExist(InPath))
		{
			InPath = FPackageName::GetLongPackagePath(InPath);
		}

		if (!FPackageName::IsValidLongPackageName(InPath, false))
		{
			OutError = TEXT("目录不是有效的内容路径。请使用类似 /Game/Effects 的路径。");
			return false;
		}

		const FString MountRoot = FString::Printf(TEXT("/%s"), *FPackageName::GetPackageMountPoint(InPath).ToString());
		if (InPath.Equals(MountRoot, ESearchCase::IgnoreCase))
		{
			OutError = TEXT("不能直接清理内容根目录，请选择具体子目录。");
			return false;
		}

		FString DirectoryOnDisk;
		if (!FPackageName::TryConvertLongPackageNameToFilename(InPath, DirectoryOnDisk)
			|| !IFileManager::Get().DirectoryExists(*DirectoryOnDisk))
		{
			OutError = FString::Printf(TEXT("找不到目录：%s"), *InPath);
			return false;
		}

		OutDirectory = InPath;
		return true;
	}

	FString ToInternalContentPath(const FString& InPath)
	{
		if (UContentBrowserDataSubsystem* ContentBrowserData = GEditor ? GEditor->GetEditorSubsystem<UContentBrowserDataSubsystem>() : nullptr)
		{
			FString Converted;
			if (ContentBrowserData->TryConvertVirtualPath(InPath, Converted) == EContentBrowserPathType::Internal)
			{
				return Converted;
			}
		}

		FString Path = InPath;
		if (Path.StartsWith(TEXT("/All/")))
		{
			Path.RightChopInline(4);
		}
		return Path;
	}

	struct FCleanReport
	{
		bool bCancelled = false;
		FString Message;
	};

	FCleanReport CleanUnusedAssets(const TArray<FAssetData>& BlueprintAssets, const FString& DirectoryInput)
	{
		FCleanReport Report;

		TArray<FAssetData> Blueprints;
		for (const FAssetData& Asset : BlueprintAssets)
		{
			if (!IsBlueprintAsset(Asset))
			{
				continue;
			}
			const bool bAlreadyAdded = Blueprints.ContainsByPredicate([&Asset](const FAssetData& Existing)
			{
				return Existing.PackageName == Asset.PackageName;
			});
			if (!bAlreadyAdded)
			{
				Blueprints.Add(Asset);
			}
		}
		if (Blueprints.Num() == 0)
		{
			Report.Message = TEXT("请至少添加一个蓝图。");
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		FString Directory;
		if (!NormalizeContentDirectory(DirectoryInput, Directory, Report.Message))
		{
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		IAssetRegistry& Registry = AssetRegistryModule.Get();
		if (Registry.IsLoadingAssets())
		{
			Report.Message = TEXT("资产注册表还在扫描，请稍后再清理。");
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		TSet<FName> Keep;
		TArray<FName> FolderPackages;
		{
			FScopedSlowTask SlowTask(1.f, FText::FromString(TEXT("正在统计蓝图引用...")));
			SlowTask.MakeDialog();

			for (const FAssetData& Blueprint : Blueprints)
			{
				AddPackageClosure(Registry, Blueprint.PackageName, Keep);
			}

			TArray<FAssetData> AssetsInDirectory;
			Registry.GetAssetsByPath(FName(*Directory), AssetsInDirectory, true);
			TSet<FName> SeenPackages;
			for (const FAssetData& Asset : AssetsInDirectory)
			{
				if (!IsPackageInDirectory(Asset.PackageName, Directory) || SeenPackages.Contains(Asset.PackageName))
				{
					continue;
				}
				SeenPackages.Add(Asset.PackageName);
				FolderPackages.Add(Asset.PackageName);
			}

			bool bPromoted = true;
			while (bPromoted)
			{
				bPromoted = false;
				for (const FName& FolderPackage : FolderPackages)
				{
					if (Keep.Contains(FolderPackage))
					{
						continue;
					}
					TArray<FName> Referencers;
					Registry.GetReferencers(FolderPackage, Referencers, UE::AssetRegistry::EDependencyCategory::Package);
					for (const FName& Referencer : Referencers)
					{
						if (!Keep.Contains(Referencer))
						{
							continue;
						}
						AddPackageClosure(Registry, FolderPackage, Keep);
						bPromoted = true;
						break;
					}
				}
			}
		}

		if (FolderPackages.Num() == 0)
		{
			Report.Message = FString::Printf(TEXT("目录里没有资源：%s"), *Directory);
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		TArray<FName> PackagesToDelete;
		for (const FName& FolderPackage : FolderPackages)
		{
			if (!Keep.Contains(FolderPackage))
			{
				PackagesToDelete.Add(FolderPackage);
			}
		}
		PackagesToDelete.Sort([](const FName& A, const FName& B)
		{
			return A.ToString() < B.ToString();
		});

		if (PackagesToDelete.Num() == 0)
		{
			Report.Message = FString::Printf(TEXT("没有需要删除的资源。%s 里的资源都已被这些蓝图引用。"), *Directory);
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		TSet<FName> DeleteSet;
		DeleteSet.Reserve(PackagesToDelete.Num());
		for (const FName& PackageName : PackagesToDelete)
		{
			DeleteSet.Add(PackageName);
		}
		int32 ExternallyReferencedCount = 0;
		TArray<FString> ExternalSamples;
		for (const FName& PackageName : PackagesToDelete)
		{
			TArray<FName> Referencers;
			Registry.GetReferencers(PackageName, Referencers, UE::AssetRegistry::EDependencyCategory::Package);
			FName ExternalReferencer = NAME_None;
			for (const FName& Referencer : Referencers)
			{
				if (Referencer == PackageName || DeleteSet.Contains(Referencer))
				{
					continue;
				}
				if (Referencer.ToString().StartsWith(TEXT("/Script/")))
				{
					continue;
				}
				ExternalReferencer = Referencer;
				break;
			}
			if (!ExternalReferencer.IsNone())
			{
				++ExternallyReferencedCount;
				if (ExternalSamples.Num() < 5)
				{
					ExternalSamples.Add(FString::Printf(
						TEXT("%s    ←    %s"),
						*PackageName.ToString(),
						*ExternalReferencer.ToString()));
				}
			}
		}

		bool bHasDirtyBlueprint = false;
		for (const FAssetData& Blueprint : Blueprints)
		{
			if (UPackage* Package = FindPackage(nullptr, *Blueprint.PackageName.ToString()))
			{
				if (Package->IsDirty())
				{
					bHasDirtyBlueprint = true;
					break;
				}
			}
		}

		FString ConfirmMessage;
		if (bHasDirtyBlueprint)
		{
			ConfirmMessage += TEXT("有蓝图还没保存。未保存的引用不会被计算，可能误删刚刚引用上的资源。\n\n");
		}
		ConfirmMessage += FString::Printf(TEXT("将删除 %d 个资源（%s 及其子目录）：\n\n"), PackagesToDelete.Num(), *Directory);
		const int32 ShownCount = FMath::Min(PackagesToDelete.Num(), 20);
		for (int32 Index = 0; Index < ShownCount; ++Index)
		{
			ConfirmMessage += PackagesToDelete[Index].ToString();
			ConfirmMessage += TEXT("\n");
		}
		if (PackagesToDelete.Num() > ShownCount)
		{
			ConfirmMessage += FString::Printf(TEXT("……还有 %d 个\n"), PackagesToDelete.Num() - ShownCount);
		}
		if (ExternallyReferencedCount > 0)
		{
			ConfirmMessage += FString::Printf(
				TEXT("\n其中 %d 个仍被目录外的资源引用。继续删除会清掉那些引用；如果删的是蓝图父类，目录外的子蓝图会被改挂到上一层父类。\n"),
				ExternallyReferencedCount);
			for (const FString& Sample : ExternalSamples)
			{
				ConfirmMessage += Sample;
				ConfirmMessage += TEXT("\n");
			}
		}
		ConfirmMessage += TEXT("\n确定删除？");

		const EAppReturnType::Type Choice = FMessageDialog::Open(
			EAppMsgType::YesNo,
			FText::FromString(ConfirmMessage),
			FText::FromString(TEXT("未引用资源清理")));
		if (Choice != EAppReturnType::Yes)
		{
			Report.bCancelled = true;
			Report.Message = TEXT("已取消清理。");
			return Report;
		}

		TArray<UObject*> ObjectsToDelete;
		TSet<UObject*> SeenObjects;
		for (const FName& PackageName : PackagesToDelete)
		{
			TArray<FAssetData> PackageAssets;
			Registry.GetAssetsByPackageName(PackageName, PackageAssets);
			bool bLoadedAny = false;
			for (const FAssetData& Asset : PackageAssets)
			{
				UObject* Object = Asset.GetAsset();
				if (!Object)
				{
					continue;
				}
				bLoadedAny = true;
				if (!SeenObjects.Contains(Object))
				{
					SeenObjects.Add(Object);
					ObjectsToDelete.Add(Object);
				}
			}
			if (!bLoadedAny)
			{
				UE_LOG(LogUnusedAssetCleaner, Warning, TEXT("无法加载：%s"), *PackageName.ToString());
			}
			else
			{
				UE_LOG(LogUnusedAssetCleaner, Log, TEXT("删除未引用资源：%s"), *PackageName.ToString());
			}
		}

		if (ObjectsToDelete.Num() == 0)
		{
			Report.Message = TEXT("这些资源都无法加载，没有删除任何文件。");
			FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
			return Report;
		}

		ObjectTools::ForceDeleteObjects(ObjectsToDelete, false);

		int32 DeletedCount = 0;
		int32 FailedCount = 0;
		for (const FName& PackageName : PackagesToDelete)
		{
			if (FPackageName::DoesPackageExist(PackageName.ToString()))
			{
				++FailedCount;
				UE_LOG(LogUnusedAssetCleaner, Warning, TEXT("删除失败，文件仍在：%s"), *PackageName.ToString());
			}
			else
			{
				++DeletedCount;
			}
		}

		Report.Message = FString::Printf(TEXT("已删除 %d 个资源。"), DeletedCount);
		if (FailedCount > 0)
		{
			Report.Message += FString::Printf(TEXT(" %d 个删除失败，详情见输出日志。"), FailedCount);
		}
		UE_LOG(LogUnusedAssetCleaner, Display, TEXT("%s 目录：%s"), *Report.Message, *Directory);
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Report.Message), FText::FromString(TEXT("未引用资源清理")));
		return Report;
	}
}

class SUnusedAssetCleaner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUnusedAssetCleaner) {}
	SLATE_END_ARGS()

	virtual ~SUnusedAssetCleaner() override
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		if (TSharedPtr<SWindow> Picker = BlueprintPickerWindow.Pin())
		{
			Picker->RequestDestroyWindow();
		}
		if (TSharedPtr<SWindow> Picker = DirectoryPickerWindow.Pin())
		{
			Picker->RequestDestroyWindow();
		}
	}

	void Construct(const FArguments& InArgs)
	{
		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(8.f)
			.Visibility(EVisibility::Visible)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(FText::FromString(TEXT("保留列表中蓝图直接或间接引用到的资源，例如蓝图用到的特效，以及特效再引用的材质和贴图。清理目录及其子目录里，这些蓝图都没引用到的资源会被删除。列表里的蓝图本身不会删。请先保存蓝图，未保存的引用不会被计算。")))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("蓝图")))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 4.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("添加选中蓝图")))
						.ToolTipText(FText::FromString(TEXT("把内容浏览器里当前选中的蓝图加进列表")))
						.OnClicked(this, &SUnusedAssetCleaner::AddSelectedBlueprints)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("浏览添加")))
						.OnClicked(this, &SUnusedAssetCleaner::BrowseAddBlueprint)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("清空列表")))
						.OnClicked(this, &SUnusedAssetCleaner::ClearBlueprints)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 4.f)
				[
					SAssignNew(BlueprintCountText, STextBlock)
					.Text(FText::FromString(TEXT("还没有蓝图。可以从内容浏览器把蓝图拖到下面的列表。")))
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				.Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
					.Padding(2.f)
					[
						SAssignNew(BlueprintList, SListView<TSharedPtr<FAssetData>>)
						.ListItemsSource(&Blueprints)
						.OnGenerateRow(this, &SUnusedAssetCleaner::GenerateBlueprintRow)
						.SelectionMode(ESelectionMode::None)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("要清理的目录")))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 4.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(0.f, 0.f, 4.f, 0.f)
					[
						SAssignNew(DirectoryText, SEditableTextBox)
						.HintText(FText::FromString(TEXT("/Game/Effects")))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("选择目录")))
						.OnClicked(this, &SUnusedAssetCleaner::BrowseDirectory)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(FText::FromString(TEXT("用选中文件夹")))
						.ToolTipText(FText::FromString(TEXT("使用内容浏览器左侧当前选中的文件夹")))
						.OnClicked(this, &SUnusedAssetCleaner::UseSelectedFolder)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(FText::FromString(TEXT("清理")))
					.ToolTipText(FText::FromString(TEXT("删除清理目录中、上面这些蓝图都没有引用到的资源")))
					.OnClicked(this, &SUnusedAssetCleaner::Clean)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(StatusText, STextBlock)
					.AutoWrapText(true)
					.Text(FText::GetEmpty())
				]
			]
		];
	}

	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
	{
		if (DragDropEvent.GetOperationAs<FAssetDragDropOp>().IsValid())
		{
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
	{
		const TSharedPtr<FAssetDragDropOp> DragDrop = DragDropEvent.GetOperationAs<FAssetDragDropOp>();
		if (!DragDrop.IsValid())
		{
			return FReply::Unhandled();
		}

		int32 AddedCount = 0;
		int32 SkippedCount = 0;
		for (const FAssetData& Asset : DragDrop->GetAssets())
		{
			if (AddBlueprint(Asset))
			{
				++AddedCount;
			}
			else if (!IsBlueprintAsset(Asset))
			{
				++SkippedCount;
			}
		}

		if (AddedCount == 0)
		{
			SetStatus(TEXT("拖入的内容里没有新的蓝图。"));
		}
		else if (SkippedCount > 0)
		{
			SetStatus(FString::Printf(TEXT("已加入 %d 个蓝图，跳过 %d 个非蓝图。"), AddedCount, SkippedCount));
		}
		else
		{
			SetStatus(FString::Printf(TEXT("已加入 %d 个蓝图。"), AddedCount));
		}
		return FReply::Handled();
	}

private:
	bool AddBlueprint(const FAssetData& Asset)
	{
		if (!IsBlueprintAsset(Asset))
		{
			return false;
		}
		for (const TSharedPtr<FAssetData>& Existing : Blueprints)
		{
			if (Existing.IsValid() && Existing->PackageName == Asset.PackageName)
			{
				return false;
			}
		}
		Blueprints.Add(MakeShared<FAssetData>(Asset));
		if (BlueprintList.IsValid())
		{
			BlueprintList->RequestListRefresh();
		}
		RefreshBlueprintCount();
		return true;
	}

	void RefreshBlueprintCount()
	{
		if (!BlueprintCountText.IsValid())
		{
			return;
		}
		if (Blueprints.Num() == 0)
		{
			BlueprintCountText->SetText(FText::FromString(TEXT("还没有蓝图。可以从内容浏览器把蓝图拖到下面的列表。")));
			return;
		}
		BlueprintCountText->SetText(FText::FromString(FString::Printf(TEXT("已添加 %d 个蓝图。"), Blueprints.Num())));
	}

	void SetStatus(const FString& Message)
	{
		if (StatusText.IsValid())
		{
			StatusText->SetText(FText::FromString(Message));
		}
	}

	void CloseWindow(TWeakPtr<SWindow>& Window)
	{
		if (TSharedPtr<SWindow> Pinned = Window.Pin())
		{
			Pinned->RequestDestroyWindow();
		}
		Window.Reset();
	}

	FReply AddSelectedBlueprints()
	{
		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		TArray<FAssetData> Selected;
		ContentBrowser.Get().GetSelectedAssets(Selected);

		int32 AddedCount = 0;
		for (const FAssetData& Asset : Selected)
		{
			if (AddBlueprint(Asset))
			{
				++AddedCount;
			}
		}
		if (AddedCount == 0)
		{
			SetStatus(TEXT("内容浏览器里没有新的蓝图被选中。"));
		}
		else
		{
			SetStatus(FString::Printf(TEXT("已加入 %d 个蓝图。"), AddedCount));
		}
		return FReply::Handled();
	}

	FReply BrowseAddBlueprint()
	{
		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		FAssetPickerConfig Config;
		Config.SelectionMode = ESelectionMode::Single;
		Config.Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
		Config.Filter.bRecursiveClasses = true;
		Config.InitialAssetViewType = EAssetViewType::List;
		Config.bShowBottomToolbar = false;
		Config.OnAssetSelected = FOnAssetSelected::CreateSP(this, &SUnusedAssetCleaner::HandleBlueprintPicked);

		TSharedRef<SWindow> PickerWindow = SNew(SWindow)
			.Title(FText::FromString(TEXT("选择蓝图")))
			.ClientSize(FVector2D(520.f, 640.f))
			.SupportsMinimize(false)
			.SupportsMaximize(false)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("Menu.Background"))
				[
					ContentBrowser.Get().CreateAssetPicker(Config)
				]
			];
		BlueprintPickerWindow = PickerWindow;
		FSlateApplication::Get().AddWindow(PickerWindow);
		return FReply::Handled();
	}

	void HandleBlueprintPicked(const FAssetData& Asset)
	{
		if (AddBlueprint(Asset))
		{
			SetStatus(FString::Printf(TEXT("已加入 %s"), *Asset.PackageName.ToString()));
		}
		CloseWindow(BlueprintPickerWindow);
	}

	FReply ClearBlueprints()
	{
		Blueprints.Reset();
		if (BlueprintList.IsValid())
		{
			BlueprintList->RequestListRefresh();
		}
		RefreshBlueprintCount();
		return FReply::Handled();
	}

	TSharedRef<ITableRow> GenerateBlueprintRow(TSharedPtr<FAssetData> Item, const TSharedRef<STableViewBase>& OwnerTable)
	{
		const FString Label = Item.IsValid() ? Item->PackageName.ToString() : FString();
		return SNew(STableRow<TSharedPtr<FAssetData>>, OwnerTable)
			.Padding(FMargin(4.f, 2.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(FText::FromString(TEXT("移除")))
					.OnClicked_Lambda([this, Item]()
					{
						Blueprints.RemoveAll([&Item](const TSharedPtr<FAssetData>& Existing)
						{
							return Existing.IsValid() && Item.IsValid() && Existing->PackageName == Item->PackageName;
						});
						if (BlueprintList.IsValid())
						{
							BlueprintList->RequestListRefresh();
						}
						RefreshBlueprintCount();
						return FReply::Handled();
					})
				]
			];
	}

	FReply BrowseDirectory()
	{
		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		FPathPickerConfig Config;
		const FString Current = DirectoryText.IsValid() ? DirectoryText->GetText().ToString() : FString();
		Config.DefaultPath = Current.IsEmpty() ? TEXT("/Game") : Current;
		Config.OnPathSelected = FOnPathSelected::CreateSP(this, &SUnusedAssetCleaner::HandleDirectoryPicked);
		Config.bAllowContextMenu = false;
		Config.bShowViewOptions = false;

		TSharedRef<SWindow> PickerWindow = SNew(SWindow)
			.Title(FText::FromString(TEXT("选择要清理的目录")))
			.ClientSize(FVector2D(420.f, 640.f))
			.SupportsMinimize(false)
			.SupportsMaximize(false)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("Menu.Background"))
				[
					ContentBrowser.Get().CreatePathPicker(Config)
				]
			];
		DirectoryPickerWindow = PickerWindow;
		FSlateApplication::Get().AddWindow(PickerWindow);
		return FReply::Handled();
	}

	void HandleDirectoryPicked(const FString& Path)
	{
		if (DirectoryText.IsValid())
		{
			DirectoryText->SetText(FText::FromString(ToInternalContentPath(Path)));
		}
		CloseWindow(DirectoryPickerWindow);
	}

	FReply UseSelectedFolder()
	{
		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		TArray<FString> Folders;
		ContentBrowser.Get().GetSelectedPathViewFolders(Folders);
		if (Folders.Num() == 0)
		{
			ContentBrowser.Get().GetSelectedFolders(Folders);
		}
		if (Folders.Num() == 0)
		{
			SetStatus(TEXT("内容浏览器里没有选中文件夹。"));
			return FReply::Handled();
		}

		const FString InternalPath = ToInternalContentPath(Folders[0]);
		if (DirectoryText.IsValid())
		{
			DirectoryText->SetText(FText::FromString(InternalPath));
		}
		SetStatus(FString::Printf(TEXT("清理目录：%s"), *InternalPath));
		return FReply::Handled();
	}

	FReply Clean()
	{
		TArray<FAssetData> Assets;
		Assets.Reserve(Blueprints.Num());
		for (const TSharedPtr<FAssetData>& Item : Blueprints)
		{
			if (Item.IsValid())
			{
				Assets.Add(*Item);
			}
		}
		const FString Directory = DirectoryText.IsValid() ? DirectoryText->GetText().ToString() : FString();
		const FCleanReport Report = CleanUnusedAssets(Assets, Directory);
		SetStatus(Report.Message);
		return FReply::Handled();
	}

	TArray<TSharedPtr<FAssetData>> Blueprints;
	TSharedPtr<SListView<TSharedPtr<FAssetData>>> BlueprintList;
	TSharedPtr<STextBlock> BlueprintCountText;
	TSharedPtr<SEditableTextBox> DirectoryText;
	TSharedPtr<STextBlock> StatusText;
	TWeakPtr<SWindow> BlueprintPickerWindow;
	TWeakPtr<SWindow> DirectoryPickerWindow;
};

void FUnusedAssetCleaner::Open()
{
	static TWeakPtr<SWindow> ExistingWindow;
	if (TSharedPtr<SWindow> Existing = ExistingWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}

	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(FText::FromString(TEXT("未引用资源清理")))
		.ClientSize(FVector2D(720.f, 760.f))
		.SupportsMinimize(true)
		.SupportsMaximize(true)
		[
			SNew(SUnusedAssetCleaner)
		];
	ExistingWindow = Window;
	FSlateApplication::Get().AddWindow(Window);
}

#endif
