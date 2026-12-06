// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NightSkyEngine/Battle/Script/State.h"
#include "Runtime/AIModule/Classes/AIController.h"
#include "NightSkyAIController.generated.h"

class ANightSkyGameState;
class UState;
class APlayerObject;
class FNightSkyCPUBrain; // Madrone change

UCLASS()
class NIGHTSKYENGINE_API ANightSkyAIController : public AAIController
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	ANightSkyAIController();

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<APlayerObject> Player = nullptr;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ANightSkyGameState> GameState = nullptr;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

private:
	// Madrone change: the CPU's state (target state, wait and input counts, block) moved to the fighter's CPUState
	// (FNSECPUState, rolled back) and its decisions to FNightSkyCPUBrain, which the game state runs every frame.
	FNightSkyCPUBrain MakeBrain() const;

public:
	// Called every frame
	void Update();
	void ResetParams();
	bool SetInputs();
	
	UFUNCTION(BlueprintCallable)
	int32 GetEnemyDistanceX() const;
	UFUNCTION(BlueprintCallable)
	int32 GetEnemyDistanceY() const;

	UFUNCTION(BlueprintCallable)
	int32 CheckBasicWeight(const UState* State) const;
	UFUNCTION(BlueprintCallable)
	int32 CheckAttackWeight(const UState* State) const;
	// Madrone change: weight added to waiting / backing off (taken from approaching / neutral attacks) for the fighter's CPU Patience.
	int32 PatienceShift() const;
	// Madrone change: weight for a Baroque Cancel (0 or a lot), see Battle Rules > CPU Baroque Chance.
	int32 BaroqueCancelWeight() const;
	UFUNCTION(BlueprintCallable)
	int32 CheckDefenseWeight(const UState* State);
};
