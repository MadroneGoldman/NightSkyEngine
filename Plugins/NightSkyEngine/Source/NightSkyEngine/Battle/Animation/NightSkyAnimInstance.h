// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "NightSkyAnimInstance.generated.h"

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINE_API UNightSkyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual void Montage_Advance(float DeltaSeconds) override;

	// Madrone change: plays the owner's round-start carry-over animation (UCarryOverState::GetPresentation), which
	// doesn't go through the cel fields. False when the owner isn't carrying over.
	bool UpdateCarryOver();
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CarryMontage;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> CarrySequence;
	// The carry-over time already drawn (hits fire once when passed); -1 = not carrying over.
	float CarryDrawnTime = -1.f;
	
public:
	UPROPERTY(BlueprintReadWrite)
	UAnimMontage* RootMontage;
	
	UPROPERTY(BlueprintReadWrite)
	float CurrentAnimTime;

	UFUNCTION(BlueprintCallable, meta = (BlueprintThreadSafe))
	void CreateRootMontage(UAnimSequenceBase* Asset, const FAlphaBlendArgs& BlendIn, const FAlphaBlendArgs& BlendOut);
};
