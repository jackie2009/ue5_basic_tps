#include "Equipment/HeroEquipmentAvatarController.h"

#include "Components/SkeletalMeshComponent.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "basic_tps/Core/Character/HeroCharacter.h"

DEFINE_LOG_CATEGORY_STATIC(LogHeroEquipmentAvatar, Log, All);

namespace HeroEquipmentAvatarInternal
{
	static const FName ShieldAttachSocket(TEXT("shield_l"));
	static const FName MainHandAttachSocket(TEXT("weapon_r"));
	static constexpr int64 EmptyWeaponType = 0;
	static constexpr int64 OneHandedWeaponType = 1;
	static constexpr int64 TwoHandedWeaponType = 4;

	int64 ReadInt(const FProperty* Prop, const void* Ptr)
	{
		if (const FEnumProperty* EP = CastField<FEnumProperty>(Prop))
			return EP->GetUnderlyingProperty()->GetSignedIntPropertyValue(Ptr);
		if (const FNumericProperty* NP = CastField<FNumericProperty>(Prop))
			return NP->GetSignedIntPropertyValue(Ptr);
		return -1;
	}

	void WriteInt(const FProperty* Prop, void* Ptr, int64 Value)
	{
		if (const FEnumProperty* EP = CastField<FEnumProperty>(Prop))
			EP->GetUnderlyingProperty()->SetIntPropertyValue(Ptr, Value);
		else if (const FNumericProperty* NP = CastField<FNumericProperty>(Prop))
			NP->SetIntPropertyValue(Ptr, Value);
	}

	/** 调用 BP_Hero 上的武器管理函数：类参数填 ClassArg，整数/枚举参数填 IntArg */
	bool CallBP(UObject* Target, FName FuncName, UClass* ClassArg, int64 IntArg)
	{
		UFunction* Func = Target ? Target->FindFunction(FuncName) : nullptr;
		if (!Func) return false;
		uint8* Params = static_cast<uint8*>(FMemory_Alloca(FMath::Max<int32>(1, Func->ParmsSize)));
		FMemory::Memzero(Params, FMath::Max<int32>(1, Func->ParmsSize));
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(Params);
			if (It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm)) continue;
			void* ValuePtr = It->ContainerPtrToValuePtr<void>(Params);
			if (const FClassProperty* CP = CastField<FClassProperty>(*It))
				CP->SetObjectPropertyValue(ValuePtr, ClassArg);
			else
				WriteInt(*It, ValuePtr, IntArg);
		}
		Target->ProcessEvent(Func, Params);
		for (TFieldIterator<FProperty> It(Func); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->DestroyValue_InContainer(Params);
		}
		return true;
	}
}

void UHeroEquipmentAvatarController::Bind(UEquipmentComponent* InEquipment, APlayerController* InPC)
{
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UHeroEquipmentAvatarController::HandleEquipmentChanged);
	}
	if (APlayerController* OldPC = PC.Get())
	{
		OldPC->OnPossessedPawnChanged.RemoveDynamic(this, &UHeroEquipmentAvatarController::HandlePossessedPawnChanged);
	}

	ClearWorldBeginPlayBinding();
	Equipment = InEquipment;
	PC = InPC;
	LastAppliedMainHandID = INDEX_NONE;
	LastAppliedSubHandID = INDEX_NONE;

	if (Equipment)
	{
		Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &UHeroEquipmentAvatarController::HandleEquipmentChanged);
	}
	if (InPC)
	{
		InPC->OnPossessedPawnChanged.AddUniqueDynamic(this, &UHeroEquipmentAvatarController::HandlePossessedPawnChanged);
	}

	SyncAllAvatars();
}

void UHeroEquipmentAvatarController::ClearWorldBeginPlayBinding()
{
	if (WorldBeginPlayHandle.IsValid())
	{
		if (UWorld* World = BoundWorld.Get())
		{
			World->OnWorldBeginPlay.Remove(WorldBeginPlayHandle);
		}
		WorldBeginPlayHandle.Reset();
	}
	BoundWorld.Reset();
}

void UHeroEquipmentAvatarController::EnsureDeferredBeginPlaySync()
{
	UWorld* World = PC.IsValid() ? PC->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	if (!World->HasBegunPlay())
	{
		if (BoundWorld.Get() != World || !WorldBeginPlayHandle.IsValid())
		{
			ClearWorldBeginPlayBinding();
			BoundWorld = World;
			WorldBeginPlayHandle = World->OnWorldBeginPlay.AddUObject(this, &UHeroEquipmentAvatarController::HandleWorldBeginPlay);
		}
		return;
	}

	// 若世界已 BeginPlay 但新 Pawn 尚未执行 BeginPlay（例如延迟生成），下一帧补同步
	World->GetTimerManager().SetTimerForNextTick(this, &UHeroEquipmentAvatarController::SyncAllAvatars);
}

void UHeroEquipmentAvatarController::HandleWorldBeginPlay()
{
	ClearWorldBeginPlayBinding();
	SyncAllAvatars();
}

void UHeroEquipmentAvatarController::SyncAllAvatars()
{
	APawn* Pawn = PC.IsValid() ? PC->GetPawn() : nullptr;
	if (!Equipment || !Pawn)
	{
		return;
	}

	// 关卡切换时 Possess 发生在 World::BeginPlay 之前，BP_Hero::ReceiveBeginPlay 还没初始化 EquippedWeapons；
	// 等 BeginPlay 完成后再统一同步主手/副手，避免被 BP_Hero 默认短剑覆盖。
	if (!Pawn->HasActorBegunPlay())
	{
		EnsureDeferredBeginPlaySync();
		return;
	}

	const int32 MainID = Equipment->GetItem(EEquipSlot::MainHand).BaseID;
	if (MainID != LastAppliedMainHandID)
	{
		ApplyMainHandAvatar(MainID);
	}

	const int32 SubID = Equipment->GetItem(EEquipSlot::SubHand).BaseID;
	if (SubID != LastAppliedSubHandID)
	{
		ApplySubHandAvatar(SubID);
	}
}

void UHeroEquipmentAvatarController::HandleEquipmentChanged()
{
	SyncAllAvatars();
}

void UHeroEquipmentAvatarController::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (AHeroCharacter* OldHero = Cast<AHeroCharacter>(OldPawn))
	{
		OldHero->EquippedShieldActor = nullptr;
	}
	DestroySpawnedShield();
	LastAppliedMainHandID = INDEX_NONE;
	LastAppliedSubHandID = INDEX_NONE;

	if (NewPawn)
	{
		SyncAllAvatars();
	}
}

void UHeroEquipmentAvatarController::ApplyMainHandAvatar(int32 MainID)
{
	if (MainID <= 0)
	{
		if (SetHeroMeleeWeaponHidden(true))
		{
			if (APawn* Hero = PC.IsValid() ? PC->GetPawn() : nullptr)
			{
				HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("ApplyWeaponAnimLayer"), nullptr, HeroEquipmentAvatarInternal::EmptyWeaponType);
			}
			LastAppliedMainHandID = 0;
		}
		return;
	}

	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Equipment);
	if (!DB) return;

	const FItemBaseRow* Row = DB->Find(MainID);
	const int64 TargetWeaponType = (Row && Row->IsTwoHandedWeapon())
		? HeroEquipmentAvatarInternal::TwoHandedWeaponType
		: HeroEquipmentAvatarInternal::OneHandedWeaponType;

	if (UClass* NewClass = DB->ResolveAvatarClass(MainID))
	{
		if (SwapHeroMeleeWeapon(NewClass, TargetWeaponType))
		{
			LastAppliedMainHandID = MainID;
		}
	}
	else
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("ItemBase.csv 中未找到主手道具 ID=%d 的有效武器 Avatar 蓝图"), MainID);
	}
}

void UHeroEquipmentAvatarController::ApplySubHandAvatar(int32 SubID)
{
	if (SubID <= 0)
	{
		DestroySpawnedShield();
		LastAppliedSubHandID = 0;
		return;
	}

	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Equipment);
	if (!DB) return;

	const FItemBaseRow* Row = DB->Find(SubID);
	if (!Row || Row->Avatar.IsEmpty())
	{
		DestroySpawnedShield();
		LastAppliedSubHandID = SubID;
		return;
	}

	if (UClass* NewShieldClass = DB->ResolveAvatarClass(SubID))
	{
		if (SwapHeroShield(NewShieldClass))
		{
			LastAppliedSubHandID = SubID;
		}
	}
	else
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("ItemBase.csv 中未找到盾牌道具 ID=%d 的有效 Avatar 蓝图"), SubID);
	}
}

bool UHeroEquipmentAvatarController::FindHeroMeleeWeapon(APawn* Hero, UClass* HintWeaponClass, int64& OutWeaponType, AActor*& OutWeapon) const
{
	OutWeaponType = -1;
	OutWeapon = nullptr;

	FMapProperty* MapProp = Hero ? FindFProperty<FMapProperty>(Hero->GetClass(), TEXT("EquippedWeapons")) : nullptr;
	if (!MapProp)
	{
		return false;
	}

	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Hero);
	FScriptMapHelper Map(MapProp, MapProp->ContainerPtrToValuePtr<void>(Hero));

	if (DB)
	{
		for (FScriptMapHelper::FIterator It(Map); It; ++It)
		{
			UObject* Value = CastField<FObjectPropertyBase>(Map.GetValueProperty())->GetObjectPropertyValue(Map.GetValuePtr(It));
			if (DB->IsRegisteredWeaponAvatarActor(Value))
			{
				OutWeaponType = HeroEquipmentAvatarInternal::ReadInt(Map.GetKeyProperty(), Map.GetKeyPtr(It));
				OutWeapon = Cast<AActor>(Value);
				return OutWeapon != nullptr && OutWeaponType >= 0;
			}
		}
	}

	if (HintWeaponClass)
	{
		UClass* CommonWeaponBase = HintWeaponClass;
		while (CommonWeaponBase->GetSuperClass() && CommonWeaponBase->GetSuperClass() != AActor::StaticClass())
		{
			CommonWeaponBase = CommonWeaponBase->GetSuperClass();
		}
		for (FScriptMapHelper::FIterator It(Map); It; ++It)
		{
			UObject* Value = CastField<FObjectPropertyBase>(Map.GetValueProperty())->GetObjectPropertyValue(Map.GetValuePtr(It));
			if (Value && Value->IsA(CommonWeaponBase))
			{
				OutWeaponType = HeroEquipmentAvatarInternal::ReadInt(Map.GetKeyProperty(), Map.GetKeyPtr(It));
				OutWeapon = Cast<AActor>(Value);
				return OutWeapon != nullptr && OutWeaponType >= 0;
			}
		}
	}

	return false;
}

bool UHeroEquipmentAvatarController::SetHeroMeleeWeaponHidden(bool bHidden)
{
	APawn* Hero = PC.IsValid() ? PC->GetPawn() : nullptr;
	if (!Hero)
	{
		return false;
	}

	int64 WeaponType = -1;
	AActor* WeaponActor = nullptr;
	if (!FindHeroMeleeWeapon(Hero, nullptr, WeaponType, WeaponActor))
	{
		return false;
	}

	WeaponActor->SetActorHiddenInGame(bHidden);
	return true;
}

bool UHeroEquipmentAvatarController::SwapHeroMeleeWeapon(UClass* NewClass, int64 TargetWeaponType)
{
	APawn* Hero = PC.IsValid() ? PC->GetPawn() : nullptr;
	FMapProperty* MapProp = Hero ? FindFProperty<FMapProperty>(Hero->GetClass(), TEXT("EquippedWeapons")) : nullptr;
	if (!MapProp)
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("英雄没有 EquippedWeapons，跳过主手武器切换"));
		return false;
	}

	int64 OldWeaponType = -1;
	AActor* OldWeapon = nullptr;
	if (!FindHeroMeleeWeapon(Hero, NewClass, OldWeaponType, OldWeapon))
	{
		if (!Hero->HasActorBegunPlay())
		{
			EnsureDeferredBeginPlaySync();
			return false;
		}

		// Pawn 已 BeginPlay 但 EquippedWeapons 中没有近战武器时，直接 Equip + DrawWeapon 到目标槽位
		if (!HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("Equip"), NewClass, TargetWeaponType))
		{
			UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("没找到英雄当前的近战武器且没有 Equip 函数，跳过主手武器切换"));
			return false;
		}

		FScriptMapHelper Map(MapProp, MapProp->ContainerPtrToValuePtr<void>(Hero));
		for (FScriptMapHelper::FIterator It(Map); It; ++It)
		{
			if (HeroEquipmentAvatarInternal::ReadInt(Map.GetKeyProperty(), Map.GetKeyPtr(It)) == TargetWeaponType)
			{
				if (AActor* NewWeapon = Cast<AActor>(CastField<FObjectPropertyBase>(Map.GetValueProperty())->GetObjectPropertyValue(Map.GetValuePtr(It))))
				{
					NewWeapon->SetActorHiddenInGame(false);
				}
			}
		}

		HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("UpdateCurrentWeapon"), nullptr, TargetWeaponType);
		HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("ApplyWeaponAnimLayer"), nullptr, TargetWeaponType);
		UE_LOG(LogHeroEquipmentAvatar, Log, TEXT("英雄近战武器已初始化并装备为 %s (WeaponType=%lld)"), *NewClass->GetName(), TargetWeaponType);
		return true;
	}

	if (OldWeapon->GetClass() == NewClass && OldWeaponType == TargetWeaponType)
	{
		OldWeapon->SetActorHiddenInGame(false);
		HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("UpdateCurrentWeapon"), nullptr, TargetWeaponType);
		HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("ApplyWeaponAnimLayer"), nullptr, TargetWeaponType);
		return true;
	}

	ACharacter* HeroChar = Cast<ACharacter>(Hero);
	USceneComponent* AttachParent = OldWeapon->GetRootComponent() ? OldWeapon->GetRootComponent()->GetAttachParent() : nullptr;
	FName AttachSocket = OldWeapon->GetAttachParentSocketName();
	if (!AttachParent)
	{
		AttachParent = HeroChar ? static_cast<USceneComponent*>(HeroChar->GetMesh()) : Hero->GetRootComponent();
		AttachSocket = HeroEquipmentAvatarInternal::MainHandAttachSocket;
	}

	if (OldWeaponType != TargetWeaponType)
	{
		FScriptMapHelper RemoveMap(MapProp, MapProp->ContainerPtrToValuePtr<void>(Hero));
		for (FScriptMapHelper::FIterator It(RemoveMap); It; ++It)
		{
			if (HeroEquipmentAvatarInternal::ReadInt(RemoveMap.GetKeyProperty(), RemoveMap.GetKeyPtr(It)) == OldWeaponType)
			{
				RemoveMap.RemoveAt(It.GetInternalIndex());
				RemoveMap.Rehash();
				break;
			}
		}
	}

	if (!HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("Equip"), NewClass, TargetWeaponType))
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("英雄没有 Equip 函数，跳过主手武器切换"));
		return false;
	}

	FScriptMapHelper Map(MapProp, MapProp->ContainerPtrToValuePtr<void>(Hero));
	AActor* NewWeapon = nullptr;
	for (FScriptMapHelper::FIterator It(Map); It; ++It)
	{
		if (HeroEquipmentAvatarInternal::ReadInt(Map.GetKeyProperty(), Map.GetKeyPtr(It)) == TargetWeaponType)
		{
			NewWeapon = Cast<AActor>(CastField<FObjectPropertyBase>(Map.GetValueProperty())->GetObjectPropertyValue(Map.GetValuePtr(It)));
		}
	}
	if (NewWeapon && NewWeapon != OldWeapon && AttachParent)
	{
		NewWeapon->AttachToComponent(AttachParent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocket);
	}
	if (NewWeapon)
	{
		NewWeapon->SetActorHiddenInGame(false);
	}
	if (NewWeapon != OldWeapon)
	{
		OldWeapon->Destroy();
	}

	HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("UpdateCurrentWeapon"), nullptr, TargetWeaponType);
	HeroEquipmentAvatarInternal::CallBP(Hero, TEXT("ApplyWeaponAnimLayer"), nullptr, TargetWeaponType);

	UE_LOG(LogHeroEquipmentAvatar, Log, TEXT("英雄近战武器已换成 %s (WeaponType=%lld -> %lld)"), *NewClass->GetName(), OldWeaponType, TargetWeaponType);
	return true;
}

void UHeroEquipmentAvatarController::DestroySpawnedShield()
{
	if (SpawnedShieldActor.IsValid())
	{
		SpawnedShieldActor->Destroy();
		SpawnedShieldActor.Reset();
	}

	if (AHeroCharacter* Hero = PC.IsValid() ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr)
	{
		Hero->EquippedShieldActor = nullptr;
	}
}

bool UHeroEquipmentAvatarController::SwapHeroShield(UClass* NewClass)
{
	APawn* Hero = PC.IsValid() ? PC->GetPawn() : nullptr;
	UWorld* World = Hero ? Hero->GetWorld() : nullptr;
	if (!Hero || !World || !NewClass)
	{
		return false;
	}

	if (SpawnedShieldActor.IsValid() && SpawnedShieldActor->GetClass() == NewClass && SpawnedShieldActor->GetAttachParentActor() == Hero)
	{
		return true;
	}

	ACharacter* Char = Cast<ACharacter>(Hero);
	USkeletalMeshComponent* MeshComp = Char ? Char->GetMesh() : Hero->FindComponentByClass<USkeletalMeshComponent>();
	USceneComponent* AttachParent = MeshComp ? static_cast<USceneComponent*>(MeshComp) : Hero->GetRootComponent();
	if (!AttachParent)
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("英雄没有可用的盾牌挂载组件，跳过"));
		return false;
	}

	FName AttachSocket = HeroEquipmentAvatarInternal::ShieldAttachSocket;
	if (MeshComp && !MeshComp->DoesSocketExist(AttachSocket))
	{
		AttachSocket = NAME_None;
	}

	DestroySpawnedShield();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Hero;
	SpawnParams.Instigator = Hero;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* NewShield = World->SpawnActor<AActor>(NewClass, FTransform::Identity, SpawnParams);
	if (!NewShield)
	{
		UE_LOG(LogHeroEquipmentAvatar, Warning, TEXT("生成盾牌 Avatar 失败：%s"), *NewClass->GetName());
		return false;
	}

	NewShield->SetActorEnableCollision(false);
	NewShield->AttachToComponent(AttachParent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocket);
	SpawnedShieldActor = NewShield;

	if (AHeroCharacter* HeroChar = Cast<AHeroCharacter>(Hero))
	{
		HeroChar->EquippedShieldActor = NewShield;
	}

	UE_LOG(LogHeroEquipmentAvatar, Log, TEXT("英雄盾牌已换成 %s（插槽 %s）"), *NewClass->GetName(), *AttachSocket.ToString());
	return true;
}
