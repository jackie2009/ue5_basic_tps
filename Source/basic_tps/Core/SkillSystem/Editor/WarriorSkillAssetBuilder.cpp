#include "WarriorSkillAssetBuilder.h"

#if WITH_EDITOR
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "Animation/AnimNotifies/AnimNotifyState_DisableRootMotion.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Factories/AnimMontageFactory.h"
#include "Factories/BlueprintFactory.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/ANS_CombatActionLock.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/SkillSystem/Notifies/AN_SkillAreaHit.h"
#include "basic_tps/Core/SkillSystem/Notifies/ANS_LeapToAim.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"

namespace WarriorSkillBuild
{
	static const TCHAR* Folder = TEXT("/Game/TableDataExtra/Skills/Warrior");
	static const TCHAR* SwordAttackClassPath = TEXT("/Game/TableDataExtra/WeaponVisualCollections/Mannequins_Weapons/BP_SKLG_Sword_Attack.BP_SKLG_Sword_Attack_C");
	static const TCHAR* SeqDir = TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/");
	static const TCHAR* SwingSoundPath = TEXT("/Game/Mediveal_Fight_Sounds_HD_Remake/Cues/Light_Sword_Swing_1_Cue.Light_Sword_Swing_1_Cue");
	constexpr int32 LeapStrikeID = 100010;
	constexpr int32 WhirlwindID = 100011;
	// 第一次生成时误用的 ID（和 12 号文档规划的 掠影突刺 100005 / 圣盾招架 100006 撞号），生成时清理掉
	constexpr int32 OldLeapStrikeID = 100005;
	constexpr int32 OldWhirlwindID = 100006;

	static TArray<FString> Log;
	static void L(const FString& S) { Log.Add(S); UE_LOG(LogTemp, Display, TEXT("[WarriorSkillBuild] %s"), *S); }

	static bool SaveAsset(UObject* Asset)
	{
		if (!Asset) return false;
		UPackage* Pkg = Asset->GetOutermost();
		Pkg->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Pkg, Asset, *Filename, Args);
	}

	static UAnimSequence* LoadSeq(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s%s.%s"), SeqDir, Name, Name);
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Path);
		if (!Seq) L(FString::Printf(TEXT("缺动画 %s"), *Path));
		return Seq;
	}

	/** 创建或取回蒙太奇，清空片段、段落和通知，留 4 条通知轨（0 技能锁 / 1 根运动 / 2 移动锁 / 3 音效和命中） */
	static UAnimMontage* PrepareMontage(const FString& Name, UAnimSequence* FirstSeq)
	{
		const FString PkgName = FString(Folder) / Name;
		UPackage* Pkg = CreatePackage(*PkgName);
		UAnimMontage* M = FindObject<UAnimMontage>(Pkg, *Name);
		if (!M) M = LoadObject<UAnimMontage>(nullptr, *FString::Printf(TEXT("%s.%s"), *PkgName, *Name));
		if (!M)
		{
			UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
			Factory->TargetSkeleton = FirstSeq->GetSkeleton();
			Factory->SourceAnimation = FirstSeq;
			M = Cast<UAnimMontage>(Factory->FactoryCreateNew(UAnimMontage::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, GWarn));
		}
		if (!M) return nullptr;
		M->Modify();
		M->BlendIn.SetBlendTime(0.12f);
		M->BlendOut.SetBlendTime(0.25f);
		if (M->SlotAnimTracks.Num() == 0) M->SlotAnimTracks.AddDefaulted();
		M->SlotAnimTracks.SetNum(1);
		M->SlotAnimTracks[0].SlotName = TEXT("DefaultSlot");
		M->SlotAnimTracks[0].AnimTrack.AnimSegments.Reset();
		M->CompositeSections.Reset();
		M->Notifies.Reset();
		M->AnimNotifyTracks.Reset();
		for (int32 i = 0; i < 4; ++i)
		{
			FAnimNotifyTrack T;
			T.TrackName = FName(*FString::Printf(TEXT("%d"), i + 1));
			T.TrackColor = FLinearColor::White;
			M->AnimNotifyTracks.Add(T);
		}
		return M;
	}

	struct FSeg
	{
		UAnimSequence* Seq = nullptr;
		float EndTime = -1.0f; // < 0 表示整段
	};

	/** 依次接上动画片段（可只取前 EndTime 秒），返回总长度 */
	static float AddSegments(UAnimMontage* M, const TArray<FSeg>& Segs)
	{
		float T = 0.0f;
		for (const FSeg& S : Segs)
		{
			const float End = S.EndTime > 0.0f ? FMath::Min(S.EndTime, S.Seq->GetPlayLength()) : S.Seq->GetPlayLength();
			FAnimSegment Seg;
			Seg.SetAnimReference(S.Seq, true);
			Seg.StartPos = T;
			Seg.AnimStartTime = 0.0f;
			Seg.AnimEndTime = End;
			Seg.AnimPlayRate = 1.0f;
			Seg.LoopingCount = 1;
			M->SlotAnimTracks[0].AnimTrack.AnimSegments.Add(Seg);
			T += End;
		}
		M->SetCompositeLength(T);
		return T;
	}

	static void AddSection(UAnimMontage* M, FName Name, float Time, FName Next)
	{
		FCompositeSection Sec;
		Sec.SectionName = Name;
		Sec.NextSectionName = Next;
		Sec.Link(M, Time);
		M->CompositeSections.Add(Sec);
	}

	static void AddState(UAnimMontage* M, int32 Track, UAnimNotifyState* State, float Start, float Duration)
	{
		FAnimNotifyEvent E;
		E.Guid = FGuid::NewGuid();
		E.TrackIndex = Track;
		E.NotifyName = State->GetClass()->GetFName();
		E.NotifyStateClass = State;
		E.Link(M, Start);
		E.TriggerTimeOffset = (Start <= KINDA_SMALL_NUMBER) ? 0.0001f : 0.0f;
		E.SetDuration(Duration);
		E.EndLink.Link(M, Start + Duration);
		E.EndTriggerTimeOffset = (Start + Duration >= M->GetPlayLength() - 0.001f) ? -0.0001f : 0.0f;
		M->Notifies.Add(E);
	}

	static void AddNotify(UAnimMontage* M, int32 Track, UAnimNotify* Notify, float Time)
	{
		FAnimNotifyEvent E;
		E.Guid = FGuid::NewGuid();
		E.TrackIndex = Track;
		E.NotifyName = Notify->GetClass()->GetFName();
		E.Notify = Notify;
		E.Link(M, Time);
		E.SetDuration(0.0f);
		M->Notifies.Add(E);
	}

	static UANS_CombatActionLock* Lock(UAnimMontage* M, const FGameplayTag& Tag)
	{
		UANS_CombatActionLock* L2 = NewObject<UANS_CombatActionLock>(M, NAME_None, RF_Transactional);
		L2->LockTag = Tag;
		return L2;
	}

	static bool FinishMontage(UAnimMontage* M)
	{
		M->RefreshCacheData();
		M->PostEditChange();
		const bool bOk = SaveAsset(M);
		L(FString::Printf(TEXT("%s 蒙太奇 %s 长 %.2fs，段落 %d，通知 %d"), bOk ? TEXT("保存") : TEXT("保存失败"),
			*M->GetPathName(), M->GetPlayLength(), M->CompositeSections.Num(), M->Notifies.Num()));
		return bOk;
	}

	static UAnimSequence* LoadSeqAt(const TCHAR* SubPath)
	{
		const FString Name = FPaths::GetBaseFilename(SubPath);
		const FString Path = FString::Printf(TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/%s.%s"), SubPath, *Name);
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Path);
		if (!Seq) L(FString::Printf(TEXT("缺动画 %s"), *Path));
		return Seq;
	}

	/**
	 * 跳斩：剑盾包自带的起跳 + 空中下劈 + 落地动作
	 *   SSH_Jump_Begin → SSH_Attack_Plunge_01_Begin → Plunge_01_Loop（只取 0.3 秒）→ Plunge_01_Landing
	 * 起跳中段开始沿弧线飞向准星落点，落地那一刻范围命中。
	 */
	static UAnimMontage* BuildLeapMontage()
	{
		UAnimSequence* Jump = LoadSeqAt(TEXT("SSH/Jump/SSH_Jump_Begin_Seq"));
		UAnimSequence* PBegin = LoadSeqAt(TEXT("SSH/Attack_Plunge/SSH_Attack_Plunge_01_Begin_Seq"));
		UAnimSequence* PLoop = LoadSeqAt(TEXT("SSH/Attack_Plunge/SSH_Attack_Plunge_01_Loop_Seq"));
		UAnimSequence* PLand = LoadSeqAt(TEXT("SSH/Attack_Plunge/SSH_Attack_Plunge_01_Landing_Seq"));
		if (!Jump || !PBegin || !PLoop || !PLand) return nullptr;
		UAnimMontage* M = PrepareMontage(TEXT("AM_Warrior_LeapStrike"), Jump);
		if (!M) return nullptr;
		const float LoopPart = 0.3f;
		const float Len = AddSegments(M, { { Jump }, { PBegin }, { PLoop, LoopPart }, { PLand } });
		const float TakeOff = Jump->GetPlayLength() * 0.16f; // 蹬地帧（之后骨盆开始上升），在这里弹射，避免原地先升高
		const float Land = Jump->GetPlayLength() + PBegin->GetPlayLength() + FMath::Min(LoopPart, PLoop->GetPlayLength());
		AddSection(M, TEXT("Default"), 0.0f, NAME_None);
		AddState(M, 0, Lock(M, FCombatTags::State_LockSkill), 0.0f, FMath::Min(Land + 0.9f, Len));
		AddState(M, 1, NewObject<UAnimNotifyState_DisableRootMotion>(M, NAME_None, RF_Transactional), 0.0f, Len);
		AddState(M, 2, Lock(M, FCombatTags::State_LockMove), 0.0f, FMath::Min(Land + 0.7f, Len));
		UANS_LeapToAim* Leap = NewObject<UANS_LeapToAim>(M, NAME_None, RF_Transactional);
		AddState(M, 3, Leap, TakeOff, Land - TakeOff);
		if (USoundBase* Swing = LoadObject<USoundBase>(nullptr, SwingSoundPath))
		{
			UAnimNotify_PlaySound* Sound = NewObject<UAnimNotify_PlaySound>(M, NAME_None, RF_Transactional);
			Sound->Sound = Swing;
			Sound->PitchMultiplier = 0.75f;
			Sound->VolumeMultiplier = 1.2f;
			AddNotify(M, 3, Sound, FMath::Max(0.0f, Land - 0.1f));
		}
		UAN_SkillAreaHit* Hit = NewObject<UAN_SkillAreaHit>(M, NAME_None, RF_Transactional);
		Hit->Radius = 200.0f;
		Hit->ForwardOffset = 60.0f;
		Hit->RageOnHit = 0.0f;
		AddNotify(M, 3, Hit, Land + 0.03f);
		L(FString::Printf(TEXT("跳斩：起跳 %.2fs，落地 %.2fs（滞空 %.2fs）"), TakeOff, Land, Land - TakeOff));
		return FinishMontage(M) ? M : nullptr;
	}

	/** 旋风斩：Charge_Begin / Loop / End 三段做占位（循环段自己接自己，模型原地转圈），按住期间每 0.5 秒范围命中 */
	static UAnimMontage* BuildWhirlwindMontage()
	{
		UAnimSequence* Begin = LoadSeq(TEXT("SSH_Attack_Charge_Begin_Seq"));
		UAnimSequence* Loop = LoadSeq(TEXT("SSH_Attack_Charge_Loop_Seq"));
		UAnimSequence* End = LoadSeq(TEXT("SSH_Attack_Charge_End_Seq"));
		if (!Begin || !Loop || !End) return nullptr;
		UAnimMontage* M = PrepareMontage(TEXT("AM_Warrior_Whirlwind"), Begin);
		if (!M) return nullptr;
		const float LenB = Begin->GetPlayLength();
		const float LenL = Loop->GetPlayLength();
		const float Len = AddSegments(M, { { Begin }, { Loop }, { End } });
		AddSection(M, TEXT("Default"), 0.0f, TEXT("Loop"));
		AddSection(M, TEXT("Loop"), LenB, TEXT("Loop"));
		AddSection(M, TEXT("End"), LenB + LenL, NAME_None);
		// 整个技能期间锁技能（普攻、其他技能不能插进来），不锁移动：转的时候可以走，并用 NoMoveCancel 供 BP_Hero 移动时不打断蒙太奇
		AddState(M, 0, Lock(M, FCombatTags::State_LockSkill), 0.0f, Len);
		AddState(M, 1, NewObject<UAnimNotifyState_DisableRootMotion>(M, NAME_None, RF_Transactional), 0.0f, Len);
		AddState(M, 2, Lock(M, FCombatTags::State_NoMoveCancel), 0.0f, LenB + LenL);
		return FinishMontage(M) ? M : nullptr;
	}

	/** 继承 BP_SKLG_Sword_Attack 的技能逻辑蓝图：倍率、蒙太奇（AnimList 只放这一个，随机选也只会选它） */
	static UBlueprint* BuildSkillLogic(const FString& Name, int32 DamagePercent, UAnimMontage* Montage)
	{
		UClass* Parent = LoadClass<USkillLogicBase>(nullptr, SwordAttackClassPath);
		if (!Parent)
		{
			L(TEXT("找不到 BP_SKLG_Sword_Attack"));
			return nullptr;
		}
		const FString PkgName = FString(Folder) / Name;
		UPackage* Pkg = CreatePackage(*PkgName);
		UBlueprint* BP = FindObject<UBlueprint>(Pkg, *Name);
		if (!BP) BP = LoadObject<UBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), *PkgName, *Name));
		if (!BP)
		{
			UBlueprintFactory* F = NewObject<UBlueprintFactory>();
			F->ParentClass = Parent;
			BP = Cast<UBlueprint>(F->FactoryCreateNew(UBlueprint::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, GWarn));
		}
		if (!BP) return nullptr;
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		USkillLogicBase* CDO = BP->GeneratedClass ? Cast<USkillLogicBase>(BP->GeneratedClass->GetDefaultObject()) : nullptr;
		if (!CDO) return nullptr;
		CDO->DamagePercent = DamagePercent;
		CDO->BaseHarm = 0;
		CDO->bUseGearElements = true;
		CDO->SkillMontage = Montage;
		CDO->MagicEffectEmitterClass = nullptr;
		CDO->MagicEffectClassList.Reset();
		UClass* C = CDO->GetClass();
		if (FArrayProperty* P = FindFProperty<FArrayProperty>(C, TEXT("AnimList")))
		{
			FScriptArrayHelper H(P, P->ContainerPtrToValuePtr<void>(CDO));
			H.EmptyValues();
			const int32 Idx = H.AddValue();
			if (FObjectPropertyBase* Inner = CastField<FObjectPropertyBase>(P->Inner))
			{
				Inner->SetObjectPropertyValue(H.GetRawPtr(Idx), Montage);
			}
		}
		if (FBoolProperty* B = FindFProperty<FBoolProperty>(C, TEXT("EnableRandomAnim"))) B->SetPropertyValue_InContainer(CDO, true);
		if (FIntProperty* I = FindFProperty<FIntProperty>(C, TEXT("LastAnim"))) I->SetPropertyValue_InContainer(CDO, -1);
		FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		const bool bOk = BP->Status != BS_Error && SaveAsset(BP);
		const USkillLogicBase* After = Cast<USkillLogicBase>(BP->GeneratedClass->GetDefaultObject());
		L(FString::Printf(TEXT("%s %s：父类 %s，倍率 %d%%，蒙太奇 %s"), bOk ? TEXT("保存") : TEXT("保存失败"), *BP->GetPathName(),
			*Parent->GetName(), After ? After->DamagePercent : -1, After && After->SkillMontage ? *After->SkillMontage->GetName() : TEXT("空")));
		return bOk ? BP : nullptr;
	}

	static void PutSkillRow(UDataTable* Table, FName RowName, int32 ID, const FString& Name, const FString& Visual, int32 Stamina,
		int32 Distance, int32 CD, const FString& Desc)
	{
		FSkillBaseVo Row;
		Row.ID = ID;
		Row.MagName = Name;
		Row.skillVisualDataID = Visual;
		Row.level = 1;
		Row.effectLevel = 1;
		Row.TargetType = 0;
		Row.GroupTargets = 0;
		Row.allowMiss = 0;
		Row.EffectType = 1;   // 物理（跟随武器）
		Row.Spell = Stamina;  // 体力消耗
		Row.needLevel = 1;
		Row.needExp = 0;
		Row.distanceTarget = Distance;
		Row.CD = CD;
		Row.MaxCharges = 1;
		Row.desc = Desc;
		// 同一 ID 可能用别的行名存在：先删掉
		TArray<FName> ToRemove;
		Table->ForeachRow<FSkillBaseVo>(TEXT("WarriorSkillBuild"), [&](const FName& Key, const FSkillBaseVo& V) { if (V.ID == ID) ToRemove.Add(Key); });
		for (const FName& K : ToRemove) Table->RemoveRow(K);
		Table->AddRow(RowName, Row);
		L(FString::Printf(TEXT("技能表 %s ID %d %s → %s，体力 %d，CD %dms"), *RowName.ToString(), ID, *Name, *Visual, Stamina, CD));
	}

	static void PutSlotEntry(USkillSystemConfigDataAsset* Config, int32 SlotIndex, int32 SkillID, int32 ReplaceSkillID,
		const TCHAR* Name, const TCHAR* Desc, int32 Cost, int32 Tier)
	{
		if (!Config->SlotCatalogs.IsValidIndex(SlotIndex))
		{
			L(FString::Printf(TEXT("槽位 %d 不存在"), SlotIndex));
			return;
		}
		TArray<FSkillUnlockEntry>& Skills = Config->SlotCatalogs[SlotIndex].Skills;
		FSkillUnlockEntry* Entry = Skills.FindByPredicate([&](const FSkillUnlockEntry& E) { return E.SkillID == SkillID; });
		if (!Entry && ReplaceSkillID > 0) Entry = Skills.FindByPredicate([&](const FSkillUnlockEntry& E) { return E.SkillID == ReplaceSkillID; });
		if (!Entry && SkillID == LeapStrikeID) Entry = Skills.FindByPredicate([&](const FSkillUnlockEntry& E) { return E.SkillID == 200004; }); // 原疾风突进
		if (!Entry) Entry = &Skills.AddDefaulted_GetRef();
		Entry->SkillID = SkillID;
		Entry->DisplayNameOverride = FText::FromString(Name);
		Entry->DescriptionOverride = FText::FromString(Desc);
		Entry->PointCost = Cost;
		Entry->Tier = Tier;
		Entry->bUnlockedByDefault = false;
		FString Ids;
		for (const FSkillUnlockEntry& E : Skills) Ids += FString::Printf(TEXT("%d "), E.SkillID);
		L(FString::Printf(TEXT("槽位 %d 技能：%s"), SlotIndex, *Ids));
	}

	static int32 RageOverride(const AHeroCharacter* Hero, int32 SkillID)
	{
		const int32* V = Hero ? Hero->SkillRageCostOverrides.Find(SkillID) : nullptr;
		return V ? *V : -1;
	}

	/** 跳斩 0 怒气、旋风斩起手至少 1 怒气（写进英雄蓝图的怒气消耗覆盖） */
	static void PutRageOverrides(const TCHAR* BPPath)
	{
		UBlueprint* BP = LoadObject<UBlueprint>(nullptr, BPPath);
		AHeroCharacter* CDO = BP && BP->GeneratedClass ? Cast<AHeroCharacter>(BP->GeneratedClass->GetDefaultObject()) : nullptr;
		if (!CDO)
		{
			L(FString::Printf(TEXT("找不到英雄蓝图 %s"), BPPath));
			return;
		}
		if (RageOverride(CDO, LeapStrikeID) == 0 && RageOverride(CDO, WhirlwindID) == 1
			&& !CDO->SkillRageCostOverrides.Contains(OldLeapStrikeID) && !CDO->SkillRageCostOverrides.Contains(OldWhirlwindID))
		{
			L(FString::Printf(TEXT("%s 怒气覆盖已经是 跳斩0/旋风斩1，不改"), BPPath));
			return;
		}
		CDO->Modify();
		CDO->SkillRageCostOverrides.Remove(OldLeapStrikeID);
		CDO->SkillRageCostOverrides.Remove(OldWhirlwindID);
		CDO->SkillRageCostOverrides.Add(LeapStrikeID, 0);
		CDO->SkillRageCostOverrides.Add(WhirlwindID, 1);
		FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		const AHeroCharacter* After = Cast<AHeroCharacter>(BP->GeneratedClass->GetDefaultObject());
		L(FString::Printf(TEXT("%s 怒气覆盖 跳斩 %d 旋风斩 %d，保存 %s"), BPPath,
			RageOverride(After, LeapStrikeID), RageOverride(After, WhirlwindID),
			SaveAsset(BP) ? TEXT("成功") : TEXT("失败")));
	}
}
#endif

bool UWarriorSkillAssetBuilder::BuildLeapAndWhirlwindAssets()
{
#if WITH_EDITOR
	using namespace WarriorSkillBuild;
	Log.Reset();
	bool bOk = true;

	UAnimMontage* LeapMontage = BuildLeapMontage();
	UAnimMontage* WhirlMontage = BuildWhirlwindMontage();
	bOk &= LeapMontage && WhirlMontage;

	if (LeapMontage) bOk &= BuildSkillLogic(TEXT("BP_SKLG_LeapStrike"), 200, LeapMontage) != nullptr;
	if (WhirlMontage) bOk &= BuildSkillLogic(TEXT("BP_SKLG_Whirlwind"), 60, WhirlMontage) != nullptr;

	if (UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/TableData/SkillBaseVo.SkillBaseVo")))
	{
		Table->Modify();
		{
			TArray<FName> Stale;
			Table->ForeachRow<FSkillBaseVo>(TEXT("WarriorSkillBuild"), [&](const FName& Key, const FSkillBaseVo& V)
			{
				if ((V.ID == OldLeapStrikeID || V.ID == OldWhirlwindID) && V.skillVisualDataID.StartsWith(TEXT("Warrior/"))) Stale.Add(Key);
			});
			for (const FName& K : Stale) { Table->RemoveRow(K); L(FString::Printf(TEXT("技能表删掉旧行 %s"), *K.ToString())); }
		}
		PutSkillRow(Table, TEXT("LeapStrike"), LeapStrikeID, TEXT("跳斩"), TEXT("Warrior/BP_SKLG_LeapStrike"), 25, 1000, 2000,
			TEXT("跳向准星落点，滞空不受伤害，落地对周围敌人造成 200% 武器伤害，打中获得 0.5 怒气。只耗体力。"));
		PutSkillRow(Table, TEXT("Whirlwind"), WhirlwindID, TEXT("旋风斩"), TEXT("Warrior/BP_SKLG_Whirlwind"), 0, 250, 500,
			TEXT("不耗体力，至少 1 点怒气可用，至少转 4 圈（约 1 秒）；每消耗 1 怒气转 4 圈（每圈 0.25 怒气、60% 武器伤害），中途停转保留剩余小数怒气，期间可 WASD 移动。"));
		bOk &= SaveAsset(Table);
	}
	else
	{
		L(TEXT("找不到技能表 SkillBaseVo"));
		bOk = false;
	}

	PutRageOverrides(TEXT("/Game/Characters/BP_Hero.BP_Hero"));
	PutRageOverrides(TEXT("/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword.BP_Hero_Sword"));

	if (USkillSystemConfigDataAsset* Config = LoadObject<USkillSystemConfigDataAsset>(nullptr, TEXT("/Game/Data/Skill/DA_SkillSystemConfig.DA_SkillSystemConfig")))
	{
		Config->Modify();
		PutSlotEntry(Config, 0, WhirlwindID, OldWhirlwindID, TEXT("旋风斩"),
			TEXT("不耗体力，需至少 1 点怒气启动；一旦转动至少持续 4 圈（1 怒气、约 1 秒），按住可继续旋转，每圈消耗 0.25 怒气并对周围造成 60% 武器伤害（带武器元素），松手或怒气不足 0.25 时收招并保留剩余怒气；期间可 WASD 移动。"), 2, 2);
		PutSlotEntry(Config, 1, LeapStrikeID, OldLeapStrikeID, TEXT("跳斩"),
			TEXT("跳向准星落点（最远 10 米，也可以跳向空地撤离），滞空时不受伤害，落地对周围敌人造成 200% 武器伤害，打中获得 0.5 怒气。只耗体力。"), 2, 2);
		bOk &= SaveAsset(Config);
	}
	else
	{
		L(TEXT("找不到 DA_SkillSystemConfig"));
		bOk = false;
	}

	L(bOk ? TEXT("OK") : TEXT("有失败项"));
	FFileHelper::SaveStringArrayToFile(Log, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("WarriorSkillBuild.txt")), FFileHelper::EEncodingOptions::ForceUTF8);
	return bOk;
#else
	return false;
#endif
}

bool UWarriorSkillAssetBuilder::SetMontageAreaHitRageOnHit(const FString& MontagePath, float NewRageOnHit)
{
#if WITH_EDITOR
	using namespace WarriorSkillBuild;
	UAnimMontage* M = LoadObject<UAnimMontage>(nullptr, *MontagePath);
	if (!M)
	{
		return false;
	}
	bool bModified = false;
	M->Modify();
	for (FAnimNotifyEvent& Event : M->Notifies)
	{
		if (UAN_SkillAreaHit* Hit = Cast<UAN_SkillAreaHit>(Event.Notify))
		{
			Hit->Modify();
			Hit->RageOnHit = FMath::Max(0.0f, NewRageOnHit);
			bModified = true;
		}
	}
	if (!bModified)
	{
		return false;
	}
	M->RefreshCacheData();
	M->PostEditChange();
	return SaveAsset(M);
#else
	return false;
#endif
}
