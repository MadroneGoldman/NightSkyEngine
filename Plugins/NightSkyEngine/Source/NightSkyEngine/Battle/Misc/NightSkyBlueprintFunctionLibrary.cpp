// Fill out your copyright notice in the Description page of Project Settings.


#include "NightSkyBlueprintFunctionLibrary.h"

#include "Globals.h"

#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/WeakObjectPtrTemplates.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NightSkyBlueprintFunctionLibrary)

// ------------------------------------------------------------------------------- Madrone change: SaveGame property lists
// SerializeBin / DeserializeBin run for the game state, every fighter, active object, state, extension and HUD widget on
// every saved and loaded rollback frame, and walked the class's whole PropertyLink each time to find the few CPF_SaveGame
// properties. The list is now built once per class (and per native struct), in PropertyLink order, so the bytes written
// are the ones the walk wrote.
//
// A list is used only while its class is alive (weak pointer: a collected class whose address is reused never matches) and
// its PropertyLink still starts with the property it started with. A Blueprint compile reuses the UClass object with new
// FProperties, so in the editor every list is dropped when a Blueprint CDO is compiled, objects are reinstanced or a
// hot reload completes; a battle start drops them too (ANightSkyGameState::Init). Game thread only.
// ns.Rollback.CacheSaveGameProperties 0 goes back to the walk.

static int32 GCacheSaveGameProperties = 1;
static FAutoConsoleVariableRef CVarCacheSaveGameProperties(TEXT("ns.Rollback.CacheSaveGameProperties"), GCacheSaveGameProperties,
	TEXT("1: rollback serialization uses a per-class list of SaveGame properties (built on first use). 0: walk every property each time, as before."));

static bool GForcePropertyWalk = false;

namespace
{
	struct FNSESaveGamePropertyList
	{
		TWeakObjectPtr<const UStruct> Owner;
		const FProperty* FirstLink = nullptr;
		TArray<FProperty*> Properties;
	};

	// Unique pointers: a list stays where it is while a nested struct adds its own list to the map.
	TMap<const UStruct*, TUniquePtr<FNSESaveGamePropertyList>> GSaveGamePropertyLists;

	void HookSaveGamePropertyListInvalidation()
	{
#if WITH_EDITOR
		static bool bHooked = false;
		if (bHooked) return;
		bHooked = true;
		FCoreUObjectDelegates::OnObjectPostCDOCompiled.AddLambda([](UObject*, const FObjectPostCDOCompiledContext&)
		{
			UNightSkyBlueprintFunctionLibrary::ClearSaveGamePropertyCache();
		});
		FCoreUObjectDelegates::OnObjectsReinstanced.AddLambda([](const FCoreUObjectDelegates::FReplacementObjectMap&)
		{
			UNightSkyBlueprintFunctionLibrary::ClearSaveGamePropertyCache();
		});
		FCoreUObjectDelegates::ReloadCompleteDelegate.AddLambda([](EReloadCompleteReason)
		{
			UNightSkyBlueprintFunctionLibrary::ClearSaveGamePropertyCache();
		});
#endif
	}

	/** The CPF_SaveGame properties of Struct in PropertyLink order, or null when the walk should be used. */
	const TArray<FProperty*>* FindSaveGameProperties(const UStruct* Struct)
	{
		if (!GCacheSaveGameProperties || GForcePropertyWalk) return nullptr;
		if (const TUniquePtr<FNSESaveGamePropertyList>* Found = GSaveGamePropertyLists.Find(Struct))
		{
			const FNSESaveGamePropertyList& List = **Found;
			if (List.Owner.Get() == Struct && List.FirstLink == Struct->PropertyLink) return &List.Properties;
		}
		HookSaveGamePropertyListInvalidation();
		TUniquePtr<FNSESaveGamePropertyList> List = MakeUnique<FNSESaveGamePropertyList>();
		List->Owner = Struct;
		List->FirstLink = Struct->PropertyLink;
		for (FProperty* Property = Struct->PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
		{
			if ((Property->PropertyFlags & CPF_SaveGame) != 0) List->Properties.Add(Property);
		}
		const TArray<FProperty*>* Result = &List->Properties;
		GSaveGamePropertyLists.Add(Struct, MoveTemp(List));
		return Result;
	}
}

void UNightSkyBlueprintFunctionLibrary::ClearSaveGamePropertyCache()
{
	GSaveGamePropertyLists.Reset();
}

void UNightSkyBlueprintFunctionLibrary::ForcePropertyWalk(const bool bForce)
{
	GForcePropertyWalk = bForce;
}

void UNightSkyBlueprintFunctionLibrary::SerializeProperty(void* Ptr, FProperty* Property, TArray<uint8>& Data,
                                                          bool bForce)
{
	if ((Property->PropertyFlags & CPF_SaveGame) == 0 && !bForce) return;
	Data.Append((uint8*)&Property->ArrayDim, 4);
	for (int Idx = 0; Idx < Property->ArrayDim; Idx++)
	{
		if (Property->IsA(FStructProperty::StaticClass()))
		{
			// Madrone change: element Idx (was 0: a static array of structs, BattleState.TeamData[2], saved element 0
			// twice and never rolled back P2's team assist cooldowns: desync in shared tag fights)
			SerializeBinStruct(Property->ContainerPtrToValuePtr<void>(Ptr, Idx), ((FStructProperty*)Property)->Struct,
			                   Data);
		}
		else if (Property->IsA(FArrayProperty::StaticClass()))
		{
			void* ScriptArray = Property->ContainerPtrToValuePtr<void>(Ptr, Idx);
			FScriptArrayHelper ArrayHelper((FArrayProperty*)Property, ScriptArray);
			int32 Length = ArrayHelper.Num();

			Data.Append((uint8*)&Length, 4);

			for (int ArrIdx = 0; ArrIdx < Length; ArrIdx++)
			{
				if (((FArrayProperty*)Property)->Inner->IsA(FStructProperty::StaticClass()))
				{
					SerializeBinStruct(ArrayHelper.GetRawPtr(ArrIdx), ((FStructProperty*)((FArrayProperty*)Property)->Inner)->Struct,
					                  Data, true);
				}
				else
				{
					Data.Append(ArrayHelper.GetRawPtr(ArrIdx), ((FArrayProperty*)Property)->Inner->GetElementSize());
				}
			}
		}
		else
		{
			Data.Append(Property->ContainerPtrToValuePtr<uint8>(Ptr, Idx), Property->GetElementSize());
		}
	}
}

int64 UNightSkyBlueprintFunctionLibrary::DeserializeProperty(void* Ptr, FProperty* Property,
                                                             const TArrayView<const uint8>& Data,
                                                             int64& DataIdx, bool bForce)
{
	if ((Property->PropertyFlags & CPF_SaveGame) == 0 && !bForce) return DataIdx;
	// Madrone change: this wrote the saved count back into the FProperty, which every object of the class shares. A buffer
	// is always loaded into the class that saved it, so the count read is the property's own and the write did nothing; with
	// a buffer that doesn't match it would have corrupted the class (and then read and written past the property).
	int32 SavedArrayDim;
	FMemory::Memcpy(&SavedArrayDim, &Data[DataIdx], 4);
	ensureMsgf(SavedArrayDim == Property->ArrayDim, TEXT("Rollback buffer doesn't match %s: saved ArrayDim %d, property has %d"),
		*Property->GetName(), SavedArrayDim, Property->ArrayDim);
	DataIdx += 4;
	for (int Idx = 0; Idx < Property->ArrayDim; Idx++)
	{
		if (Property->IsA(FStructProperty::StaticClass()))
		{
			DeserializeBinStruct(Property->ContainerPtrToValuePtr<void>(Ptr, Idx), // Madrone change: was 0 (see SerializeProperty)
			                     ((FStructProperty*)Property)->Struct, Data, DataIdx);
		}
		else if (Property->IsA(FArrayProperty::StaticClass()))
		{
			int32 Length = *(int32*)&Data[DataIdx];
			DataIdx += 4;
			void* ScriptArray = Property->ContainerPtrToValuePtr<void>(Ptr, Idx);
			FScriptArrayHelper ArrayHelper((FArrayProperty*)Property, ScriptArray);

			ArrayHelper.Resize(Length);
			for (int ArrIdx = 0; ArrIdx < Length; ArrIdx++)
			{
				if (((FArrayProperty*)Property)->Inner->IsA(FStructProperty::StaticClass()))
				{
					DeserializeBinStruct(ArrayHelper.GetRawPtr(ArrIdx),
					                     ((FStructProperty*)((FArrayProperty*)Property)->Inner)->Struct,
					                     Data, DataIdx, true);
				}
				else
				{
					FMemory::Memcpy(ArrayHelper.GetRawPtr(ArrIdx), &Data[DataIdx],
					                ((FArrayProperty*)Property)->Inner->GetElementSize());
					DataIdx += ((FArrayProperty*)Property)->Inner->GetElementSize();
				}
			}
		}
		else
		{
			FMemory::Memcpy(Property->ContainerPtrToValuePtr<uint8>(Ptr, Idx), &Data[DataIdx],
			                Property->GetElementSize());
			DataIdx += Property->GetElementSize();
		}
	}
	return DataIdx;
}

void UNightSkyBlueprintFunctionLibrary::SerializeBinStruct(void* Ptr, UScriptStruct* Struct, TArray<uint8>& Data, bool bForce)
{
	// Madrone change: the cached SaveGame list (native structs only: a user-defined struct can be recompiled in place)
	if (!bForce && Struct->IsNative())
	{
		if (const TArray<FProperty*>* Properties = FindSaveGameProperties(Struct))
		{
			for (FProperty* Property : *Properties) SerializeProperty(Ptr, Property, Data, true);
			return;
		}
	}
	for (FProperty* Property = Struct->PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
	{
		SerializeProperty(Ptr, Property, Data, bForce);
	}
}

int64 UNightSkyBlueprintFunctionLibrary::DeserializeBinStruct(void* Ptr, UScriptStruct* Struct,
                                                              const TArrayView<const uint8>& Data, int64& DataIdx, bool bForce)
{
	if (!bForce && Struct->IsNative()) // Madrone change: see SerializeBinStruct
	{
		if (const TArray<FProperty*>* Properties = FindSaveGameProperties(Struct))
		{
			for (FProperty* Property : *Properties) DeserializeProperty(Ptr, Property, Data, DataIdx, true);
			return DataIdx;
		}
	}
	for (FProperty* Property = Struct->PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
	{
		DeserializeProperty(Ptr, Property, Data, DataIdx, bForce);
	}
	return DataIdx;
}

void UNightSkyBlueprintFunctionLibrary::SerializeBin(UObject* Obj, TArray<uint8>& Data)
{
	const UClass* Class = Obj->GetClass();
	if (const TArray<FProperty*>* Properties = FindSaveGameProperties(Class)) // Madrone change
	{
		for (FProperty* Property : *Properties) SerializeProperty(Obj, Property, Data, true);
		return;
	}
	for (FProperty* Property = Class->PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
	{
		SerializeProperty(Obj, Property, Data);
	}
}

int64 UNightSkyBlueprintFunctionLibrary::DeserializeBin(UObject* Obj, const TArrayView<const uint8>& Data)
{
	const UClass* Class = Obj->GetClass();
	int64 DataIdx = 0;
	if (const TArray<FProperty*>* Properties = FindSaveGameProperties(Class)) // Madrone change
	{
		for (FProperty* Property : *Properties) DeserializeProperty(Obj, Property, Data, DataIdx, true);
		return DataIdx;
	}
	for (FProperty* Property = Class->PropertyLink; Property != nullptr; Property = Property->PropertyLinkNext)
	{
		DeserializeProperty(Obj, Property, Data, DataIdx);
	}
	return DataIdx;
}

int32 UNightSkyBlueprintFunctionLibrary::Vec2Angle_x1000(int32 x, int32 y)
{
	int32 Angle = static_cast<int>(atan2(y, x) * 57295.77791868204) % 360000;
	if (Angle < 0)
		Angle += 360000;
	return Angle;
}

int32 UNightSkyBlueprintFunctionLibrary::Cos_x1000(int32 Deg_x10)
{
	int32 Tmp1 = (Deg_x10 + 900) % 3600;
	int32 Tmp2 = Deg_x10 + 3600;
	if (Tmp1 >= 0)
		Tmp2 = Tmp1;
	if (Tmp2 < 900)
		return gSinTable[Tmp2];
	if (Tmp2 < 1800)
		return gSinTable[1799 - Tmp2];
	if (Tmp2 >= 2700)
		return -gSinTable[3599 - Tmp2];
	return -gSinTable[Tmp2 - 1800];
}

int32 UNightSkyBlueprintFunctionLibrary::Sin_x1000(int32 Deg_x10)
{
	int32 Tmp1 = Deg_x10 % 3600;
	int32 Tmp2 = Deg_x10 + 3600;
	if (Tmp1 >= 0)
		Tmp2 = Tmp1;
	if (Tmp2 < 900)
		return gSinTable[Tmp2];
	if (Tmp2 < 1800)
		return gSinTable[1799 - Tmp2];
	if (Tmp2 >= 2700)
		return -gSinTable[3599 - Tmp2];
	return -gSinTable[Tmp2 - 1800];
}

bool UNightSkyBlueprintFunctionLibrary::GetMirroredSocketTransform(USkeletalMeshComponent* Mesh, FName SocketName,
	FTransform ObjectOffset, bool bMirrored, UMirrorDataTable* MirrorTable, ESocketMirrorSymmetryAxis SymmetryAxis,
	FTransform& OutComponentSpace)
{
	return FSocketMirror::GetComponentSpaceTransform(Mesh, SocketName, ObjectOffset, bMirrored, MirrorTable, EAxis::X,
		SymmetryAxis, OutComponentSpace);
}
