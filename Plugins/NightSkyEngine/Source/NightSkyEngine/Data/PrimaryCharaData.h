// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NightSkyEngine/UI/NSEStyle.h"
#include "GameplayTagContainer.h"
#include "NightSkyEngine/Battle/Script/NSECharacterInteraction.h" // Madrone change
#include "PrimaryCharaData.generated.h"

class APlayerObject;
class UNSECharacterExtension;
struct FStreamableHandle;

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINE_API UPrimaryCharaData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId("PrimaryCharaData", GetFName());
	}

	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	FName CharaName;
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	FText CharaFriendlyName;
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	FText CharaDescription;
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	UTexture2D* CharaHUDIcon;
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	UTexture2D* CharaSelectIcon;
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	UTexture2D* CharaSplashIcon;
	/** The fighter Blueprint. Madrone change: a soft reference (was TSubclassOf), so loading this data asset for a name,
	 * an icon or Is Assist no longer loads the fighter, its meshes, states, animations and sounds. Battles load it
	 * (LoadPlayerClass) when they spawn the fighter; FNSEFighterPreload loads it in the background before that. Old
	 * assets load unchanged (the saved object reference converts); re-save them to drop the hard import. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	TSoftClassPtr<APlayerObject> PlayerClass;

	/** Madrone change: the fighter class, loaded now if it isn't yet (blocks; instant when it was preloaded). */
	UFUNCTION(BlueprintCallable, Category="Character")
	TSubclassOf<APlayerObject> LoadPlayerClass() const;

	/** Madrone change: the fighter class if it's loaded already, else none (never loads). */
	UFUNCTION(BlueprintPure, Category="Character")
	TSubclassOf<APlayerObject> GetPlayerClass() const;

	/** Madrone change: a fighter class is set (loaded or not). */
	UFUNCTION(BlueprintPure, Category="Character")
	bool HasPlayerClass() const { return !PlayerClass.IsNull(); }

	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	bool IsAssist = false;

	/** Madrone change: the battle HUD look whenever this character fights (e.g. a boss): an NSE Battle Hud Style asset,
	 * its priority, whole HUD or own side, and whether only while on screen. An overworld encounter can set its own. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="HUD")
	FNSEHudStyleRequest BattleHudStyle;

	/** Madrone change: what this character adds to the battle HUD above its super meter while it's on screen (stocks,
	 * special meters), e.g. the witch's potions. Nick Battle Hud Bottom places them. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="HUD")
	TArray<TSubclassOf<class UNSEFighterHudElement>> BattleHudElements;

	/** Madrone change: who this character is, for character interactions (pairs of characters on screen together) and
	 * extensions that look for a character. Empty: Character.<CharaName> when that tag exists (GetCharacterTag). */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Character Systems", meta=(Categories="Character"))
	FGameplayTag CharacterTag;

	/** Madrone change: this character's unique battle systems, one instance per fighter for the whole match. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Character Systems")
	TArray<TSubclassOf<UNSECharacterExtension>> CharacterExtensions;

	/** Madrone change: how this character plays as a CPU, per round (difficulty, patience, backdashing, aggression,
	 * favored moves). The fighter Blueprint's or an NPC's own CPU Profile wins over it. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="CPU")
	TObjectPtr<class UNSECPUProfile> CPUProfile;

	/** Madrone change: pairs this character takes part in (an empty Character A means this character). Merged with
	 * Battle Rules > Character Interactions and the game state's at match start. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Character Systems")
	TArray<FNSECharacterInteractionPair> CharacterInteractions;

	/** Madrone change: a partner this character always fights with: when it's alone on its side in a battle started
	 * from Battle Data (VS, training, PIE stages), this character is added as its tag partner and the battle becomes a
	 * tag battle. Overworld battles pick their teams themselves. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Character Systems")
	TSoftObjectPtr<UPrimaryCharaData> DefaultTagPartner;

	/** Madrone change: the move this character plays when its benched teammate's player calls it in as an assist
	 * (shared co-op fights; UTeamAssistState). Empty: the first of Manny.Fireball.B, Manny.5C, Manny.5B it has. Only
	 * used when the character has no State.Universal.Assist of its own. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Character Systems")
	FGameplayTag TeamAssistMove;

	/** Madrone change: show the versus screen for Versus Screen Seconds before an overworld (WT) battle against this
	 * character, as an NPC definition's Show Versus Screen does (an NPC definition or Witch Battle component that sets
	 * its own wins). VS and training battles show NSE's own screen as always. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Versus Screen")
	bool bShowVersusScreenInWorldBattles = false;

	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Versus Screen", meta=(EditCondition="bShowVersusScreenInWorldBattles", ClampMin="0.5", Units="s"))
	float VersusScreenSeconds = 3.f;

	/** Madrone change: this character's line on the versus screen (e.g. "He studied the blade"). Empty: its name. */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category="Versus Screen")
	FText VersusQuote;

	/** Madrone change: CharacterTag, or Character.<CharaName> when that tag is registered, else empty. */
	UFUNCTION(BlueprintPure, Category="Character Systems")
	FGameplayTag GetCharacterTag() const
	{
		if (CharacterTag.IsValid()) return CharacterTag;
		if (CharaName.IsNone()) return FGameplayTag();
		return FGameplayTag::RequestGameplayTag(FName(*(TEXT("Character.") + CharaName.ToString())), false);
	}
};

/**
 * Madrone change: loads fighters in the background before a battle needs them: each character's data asset, then its
 * fighter class (and its Default Tag Partner's), so the blocking loads at battle start find them in memory. Keep it
 * alive until the fighters are spawned (the handles keep the classes loaded); Reset or destroy it to let go.
 * Game thread only.
 */
struct NIGHTSKYENGINE_API FNSEFighterPreload
{
	/** Starts loading this character (nothing if it's null or already requested). */
	void Request(const TSoftObjectPtr<UPrimaryCharaData>& CharaData);
	/** Drops the handles: what nothing else references can be unloaded again. Loads still running are not cancelled. */
	void Reset();
	bool IsEmpty() const { return Requested.IsEmpty(); }
	/** Any requested load still running. */
	bool IsLoading() const;

private:
	struct FShared
	{
		TArray<TSharedPtr<FStreamableHandle>> Handles;
	};
	TSharedPtr<FShared> Shared;
	TSet<FSoftObjectPath> Requested;

	static void RequestClass(const TSharedPtr<FShared>& To, const TSoftObjectPtr<UPrimaryCharaData>& CharaData, int32 Depth);
};
