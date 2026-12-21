// Fill out your copyright notice in the Description page of Project Settings.


#include "TableDataManagerSubsystem.h"

#include "BuffBaseVo.h"
#include "SkillBaseVo.h"
#include "RoleBaseVo.h"
#include "RoleLevelBaseVo.h"
#include "WeaponTypeBaseVo.h"
#include "MonsterBaseVo.h"
#include "MapBaseVo.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
 


// 声明固定路径常量
 

static const FString RoleBasePath = TEXT("/Game/TableData/RoleBaseVo.RoleBaseVo");
static const FString RoleLevelBasePath = TEXT("/Game/TableData/RoleLevelBaseVo.RoleLevelBaseVo");
static const FString MonsterBasePath = TEXT("/Game/TableData/MonsterBaseVo.MonsterBaseVo");
static const FString BuffBasePath = TEXT("/Game/TableData/BuffBaseVo.BuffBaseVo");
 static const FString WeaponTypeBasePath = TEXT("/Game/TableData/WeaponTypeBaseVo.WeaponTypeBaseVo");
 
static const FString SkillBasePath = TEXT("/Game/TableData/SkillBaseVo.SkillBaseVo");
static const FString MapBasePath = TEXT("/Game/TableData/MapBaseVo.MapBaseVo");
// 初始化静态指针，这行代码负责为 Instance 分配内存
UTableDataManagerSubsystem* UTableDataManagerSubsystem::Instance = nullptr;
void UTableDataManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Instance = this;
    UE_LOG(LogTemp, Verbose, TEXT("Initializing UTableDataManagerSubsystem"));
    // 同步加载所有表格

    LoadTableToMap<FRoleBaseVo>(RoleBasePath, RoleBaseMap);
    LoadTableToMap<FRoleLevelBaseVo>(RoleLevelBasePath, RoleLevelBaseMap);
    LoadTableToMap<FMonsterBaseVo>(MonsterBasePath, MonsterBaseMap);
    LoadTableToMap<FMapBaseVo>(MapBasePath, MapBaseMap);
    MapByLevelNameMap.Reset();
    for (const TPair<int32, FMapBaseVo*>& Pair : MapBaseMap)
    {
        if (FMapBaseVo* Row = Pair.Value; Row && !Row->Level.IsNull())
        {
            const FString AssetName = Row->Level.GetAssetName();
            if (!AssetName.IsEmpty())
            {
                MapByLevelNameMap.Add(FName(*AssetName), Row);
            }
        }
    }

    LoadTableToMap<FWeaponTypeBaseVo>(WeaponTypeBasePath, WeaponTypeBaseMap);


    LoadTableToGroupMap<FSkillBaseVo>(SkillBasePath, SkillBaseMap);
}

void UTableDataManagerSubsystem::Deinitialize()
{
    MapBaseMap.Reset();
    MapByLevelNameMap.Reset();
    Instance = nullptr;
    
    Super::Deinitialize();
}

UTableDataManagerSubsystem* UTableDataManagerSubsystem::GetFromWorld(const UObject* WorldContext)
{
    if (WorldContext)
    {
        if (const UWorld* World = WorldContext->GetWorld())
        {
            if (UGameInstance* GI = World->GetGameInstance())
            {
                if (UTableDataManagerSubsystem* Sub = GI->GetSubsystem<UTableDataManagerSubsystem>())
                {
                    return Sub;
                }
            }
        }
    }
    return Instance;
}

const FMapBaseVo* UTableDataManagerSubsystem::FindMapByID(int32 MapID) const
{
    if (FMapBaseVo* const* Found = MapBaseMap.Find(MapID))
    {
        return *Found;
    }
    return nullptr;
}

const FMapBaseVo* UTableDataManagerSubsystem::FindMapByLevelName(const FString& LevelAssetName) const
{
    if (LevelAssetName.IsEmpty())
    {
        return nullptr;
    }
    if (FMapBaseVo* const* Found = MapByLevelNameMap.Find(FName(*LevelAssetName)))
    {
        return *Found;
    }
    return nullptr;
}

const FMapBaseVo* UTableDataManagerSubsystem::FindMapForWorld(const UObject* WorldContext) const
{
    if (!WorldContext)
    {
        return nullptr;
    }
    const FString LevelName = UGameplayStatics::GetCurrentLevelName(WorldContext, true);
    return FindMapByLevelName(LevelName);
}

const FMapBaseVo* UTableDataManagerSubsystem::FindDefaultCampMap() const
{
    const FMapBaseVo* FirstCamp = nullptr;
    for (const TPair<int32, FMapBaseVo*>& Pair : MapBaseMap)
    {
        const FMapBaseVo* Row = Pair.Value;
        if (!Row || Row->MapType != EMapType::Camp || Row->Level.IsNull())
        {
            continue;
        }
        if (Row->bIsDefaultCamp)
        {
            return Row;
        }
        if (!FirstCamp || Row->ID < FirstCamp->ID)
        {
            FirstCamp = Row;
        }
    }
    return FirstCamp;
}

TSoftObjectPtr<UWorld> UTableDataManagerSubsystem::GetDefaultCampLevel() const
{
    const FMapBaseVo* Camp = FindDefaultCampMap();
    return Camp ? Camp->Level : TSoftObjectPtr<UWorld>();
}

bool UTableDataManagerSubsystem::IsCampWorld(const UObject* WorldContext) const
{
    const FMapBaseVo* Row = FindMapForWorld(WorldContext);
    return Row && Row->MapType == EMapType::Camp;
}

bool UTableDataManagerSubsystem::IsCampLevel(const TSoftObjectPtr<UWorld>& LevelPtr) const
{
    if (LevelPtr.IsNull())
    {
        return false;
    }
    const FMapBaseVo* Row = FindMapByLevelName(LevelPtr.GetAssetName());
    return Row && Row->MapType == EMapType::Camp;
}

bool UTableDataManagerSubsystem::IsMenuWorld(const UObject* WorldContext) const
{
    const FMapBaseVo* Row = FindMapForWorld(WorldContext);
    return Row && Row->MapType == EMapType::Menu;
}


template<typename TVo>
void UTableDataManagerSubsystem::LoadTableToMap(const FString& Path, TMap<int32, TVo*>& OutMap)
{
    if (UDataTable* Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, *Path)))
    {
        LoadedTables.Add(Table);
        TArray<TVo*> AllRows;
        Table->GetAllRows<TVo>(TEXT("LoadTable"), AllRows);
        for (TVo* Row : AllRows)
        {
            if (Row) OutMap.Add(Row->ID, Row);
        }
    }
}

template<typename TVo>
void UTableDataManagerSubsystem::LoadTableToStringMap(const FString& Path, TMap<FString, TVo*>& OutMap)
{
    if (UDataTable* Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, *Path)))
    {
        LoadedTables.Add(Table);
        TArray<TVo*> AllRows;
        Table->GetAllRows<TVo>(TEXT("LoadTable"), AllRows);
        for (TVo* Row : AllRows)
        {
            if (Row) OutMap.Add(Row->ID, Row); // 这里的 ID 字段应为 FString 类型
        }
    }
}

template<typename TVo>
void UTableDataManagerSubsystem::LoadTableToGroupMap(const FString& Path, TMap<int32, TArray<TVo*>>& OutGroupMap)
{
    if (UDataTable* Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, *Path)))
    {
        LoadedTables.Add(Table);
        TArray<TVo*> AllRows;
        Table->GetAllRows<TVo>(TEXT("LoadTable"), AllRows);
        for (TVo* Row : AllRows)
        {
            if (Row) OutGroupMap.FindOrAdd(Row->ID).Add(Row);
        }
    }
}
