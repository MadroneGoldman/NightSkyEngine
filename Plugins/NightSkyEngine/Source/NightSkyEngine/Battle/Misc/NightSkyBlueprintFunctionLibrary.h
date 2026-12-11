// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NightSkyEngine/Battle/Objects/SocketMirror.h"
#include "NightSkyBlueprintFunctionLibrary.generated.h"

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINE_API UNightSkyBlueprintFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

private:
	static void SerializeProperty(void* Ptr, FProperty* Property, TArray<uint8>& Data, bool bForce = false);
	static int64 DeserializeProperty(void* Ptr, FProperty* Property, const TArrayView<const uint8>& Data, int64& DataIdx, bool bForce = false);
	
public:
	static void SerializeBinStruct(void* Ptr, UScriptStruct* Struct, TArray<uint8>& Data, bool bForce = false);
	static int64 DeserializeBinStruct(void* Ptr, UScriptStruct* Struct, const TArrayView<const uint8>& Data, int64& DataIdx, bool bForce = false);

	static void SerializeBin(UObject* Obj, TArray<uint8>& Data);
	static int64 DeserializeBin(UObject* Obj, const TArrayView<const uint8>& Data);

	/** Madrone change. Drops the per-class lists of SaveGame properties SerializeBin / DeserializeBin build on first use
	 * (see the .cpp). Called at battle start, and in the editor whenever a Blueprint is compiled or code is reloaded. */
	static void ClearSaveGamePropertyCache();
	/** Madrone change. While true, SerializeBin / DeserializeBin walk every property as they did before the lists
	 * (ns.Rollback.VerifySave uses it for its reference save). */
	static void ForcePropertyWalk(bool bForce);
	
	UFUNCTION(BlueprintPure)
	static int32 Vec2Angle_x1000(int32 x, int32 y);
	UFUNCTION(BlueprintPure)
	static int32 Cos_x1000(int32 Deg_x10);
	UFUNCTION(BlueprintPure)
	static int32 Sin_x1000(int32 Deg_x10);

	/** Madrone change. FSocketMirror for tests and tools: where an object offset by ObjectOffset from SocketName sits on
	 * Mesh, in Mesh's component space, mirrored (the object's left-side placement) when bMirrored. MirrorTable may be
	 * null (naming rules, axis X). Battle objects use this through ABattleObject::GetSocketFollowTransform. */
	UFUNCTION(BlueprintCallable, Category="NightSky|Socket Mirror")
	static bool GetMirroredSocketTransform(USkeletalMeshComponent* Mesh, FName SocketName, FTransform ObjectOffset,
	                                       bool bMirrored, class UMirrorDataTable* MirrorTable,
	                                       ESocketMirrorSymmetryAxis SymmetryAxis, FTransform& OutComponentSpace);
};
