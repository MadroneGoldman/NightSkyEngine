// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
class UPrimaryCharaData;
class UTexture2D;

#include "NightSkyEditorBlueprintLibrary.generated.h"

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINEEDITOR_API UNightSkyEditorBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Gameplay Tags")
	static FGameplayTag GetGameplayTagFromName(FName Name);

	/** Madrone change: renders the character's drawn mesh (head and shoulders, standing pose, transparent background)
	 * into T_<CharaName>_Portrait next to the character data and uses it as Chara Splash Icon (the versus screen's
	 * picture), and as the select and HUD icons when those are empty. The "Generate Character Portrait" button at the top
	 * of a Primary Chara Data asset calls this. Returns the texture, or null (the log says why). */
	UFUNCTION(BlueprintCallable, Category = "Night Sky|Editor")
	static UTexture2D* GenerateCharacterPortrait(UPrimaryCharaData* CharaData, int32 Size = 1024, float FrameHeightCm = 75.f);
};
