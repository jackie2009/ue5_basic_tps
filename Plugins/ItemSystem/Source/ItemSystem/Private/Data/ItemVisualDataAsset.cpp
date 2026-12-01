#include "Data/ItemVisualDataAsset.h"

#include "GameFramework/Actor.h"

UClass* UItemVisualDataAsset::ResolveWeaponClass(int32 ItemID) const
{
	const TSoftClassPtr<AActor>* Found = WeaponClassByItemID.Find(ItemID);
	if (!Found || Found->IsNull())
	{
		return nullptr;
	}
	return Found->LoadSynchronous();
}

bool UItemVisualDataAsset::IsRegisteredWeaponActor(const UObject* Obj) const
{
	if (!Obj)
	{
		return false;
	}

	const UClass* ObjClass = Obj->GetClass();
	const FSoftObjectPath ObjClassPath(ObjClass);

	for (const TPair<int32, TSoftClassPtr<AActor>>& Pair : WeaponClassByItemID)
	{
		if (Pair.Value.IsNull())
		{
			continue;
		}
		if (Pair.Value.ToSoftObjectPath() == ObjClassPath)
		{
			return true;
		}
		if (UClass* Loaded = Pair.Value.Get())
		{
			if (ObjClass == Loaded)
			{
				return true;
			}
		}
	}
	return false;
}

bool UItemVisualDataAsset::IsWeaponBaseSubclassActor(const UObject* Obj) const
{
	if (!Obj || WeaponBaseClass.IsNull())
	{
		return false;
	}

	if (UClass* BaseCls = WeaponBaseClass.LoadSynchronous())
	{
		return Obj->IsA(BaseCls);
	}
	return false;
}
