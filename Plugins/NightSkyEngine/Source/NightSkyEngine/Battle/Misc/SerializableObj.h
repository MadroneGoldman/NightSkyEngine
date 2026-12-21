// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SerializableObj.generated.h"

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINE_API USerializableObj : public UObject
{
	GENERATED_BODY()
	
public:
	// Madrone change: virtual, for state that's saved faster than property by property (WitchTools' bullets). Append to
	// Data; return how many bytes of InBytes were read.
	virtual void SaveForRollback(TArray<uint8>& Data);
	virtual int64 LoadForRollback(const TArrayView<const uint8>& InBytes);
	void ResetToCDO();
};
