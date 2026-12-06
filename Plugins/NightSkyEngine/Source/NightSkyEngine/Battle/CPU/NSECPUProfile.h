// Madrone change: CPU personalities, per round, in a data asset.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "NSECPUProfile.generated.h"

/**
 * How a CPU fighter plays for one round (FNightSkyCPUBrain). Values left off keep the fighter's own (its Blueprint's, or
 * the NPC's Witch Battle component override).
 */
USTRUCT(BlueprintType)
struct NIGHTSKYENGINE_API FNSECPUPersonality
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(InlineEditConditionToggle))
	bool bOverrideDifficulty = false;

	/** How well it plays, 0-100: cancels more and sooner, parries more (APlayerObject::CPUDifficulty). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(EditCondition="bOverrideDifficulty", ClampMin="0", ClampMax="100"))
	int32 Difficulty = 50;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(InlineEditConditionToggle))
	bool bOverridePatience = false;

	/** 0-100. High: waits, walks back blocking, starts fewer attacks in neutral (defensive). Low: walks, dashes and jumps
	 * in, attacks in neutral (aggressive). 50 = stock NSE (APlayerObject::CPUPatience). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(EditCondition="bOverridePatience", ClampMin="0", ClampMax="100"))
	int32 Patience = 65;

	/** Percent of the usual weight for backdashing (on its own and to get away from an attack). 100 = stock; lower for
	 * a fighter that holds its ground, e.g. one that parries. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(ClampMin="0", ClampMax="300", Units="Percent"))
	int32 BackdashPercent = 100;

	/** Added to every attack it weighs in neutral (not cancels or defence): more aggression on top of a low Patience. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(ClampMin="-200", ClampMax="300"))
	int32 AttackBonus = 0;

	/** States (by name) it likes using: weight added whenever that state is an option (on top of the state's own CPU
	 * Data > Favor Weight). Around 50-150 makes it the usual pick among moves that fit the moment. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU")
	TMap<FGameplayTag, int32> FavoredMoves;
};

/**
 * A CPU fighter's personality, one entry per round: round 1 uses the first, round 2 the second, and later rounds the
 * last. Set it on a character data asset (CHR_ > CPU > CPU Profile), on the fighter Blueprint, or per NPC on its Witch
 * Battle component. Read every CPU frame, never changed during a fight, so it costs rollback nothing; every machine in a
 * shared fight must use the same profile.
 */
UCLASS(BlueprintType)
class NIGHTSKYENGINE_API UNSECPUProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="CPU", meta=(TitleProperty="Patience {Patience}, Backdash {BackdashPercent}%"))
	TArray<FNSECPUPersonality> Rounds;

	/** The entry for Round (1 = first round), or null when there are none. */
	const FNSECPUPersonality* ForRound(int32 Round) const
	{
		if (Rounds.IsEmpty()) return nullptr;
		return &Rounds[FMath::Clamp(Round - 1, 0, Rounds.Num() - 1)];
	}
};
