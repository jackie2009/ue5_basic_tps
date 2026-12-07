// Fill out your copyright notice in the Description page of Project Settings.

#include "basic_tps.h"
#include "Modules/ModuleManager.h"

#if WITH_EDITOR
#include "Core/Editor/UnusedAssetCleaner.h"
#include "ToolMenus.h"
#endif

class FBasicTpsModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

#if WITH_EDITOR
private:
	void RegisterMenus();
#endif
};

void FBasicTpsModule::StartupModule()
{
	FDefaultGameModuleImpl::StartupModule();
#if WITH_EDITOR
	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FBasicTpsModule::RegisterMenus));
#endif
}

void FBasicTpsModule::ShutdownModule()
{
#if WITH_EDITOR
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
#endif
	FDefaultGameModuleImpl::ShutdownModule();
}

#if WITH_EDITOR
void FBasicTpsModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->FindOrAddSection(
		"BasicTpsTools",
		FText::FromString(TEXT("basic_tps")));
	Section.AddMenuEntry(
		"UnusedAssetCleaner",
		FText::FromString(TEXT("未引用资源清理")),
		FText::FromString(TEXT("删除指定目录中、所选蓝图没有引用到的资源")),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateStatic(&FUnusedAssetCleaner::Open)));
}
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FBasicTpsModule, basic_tps, "basic_tps");
