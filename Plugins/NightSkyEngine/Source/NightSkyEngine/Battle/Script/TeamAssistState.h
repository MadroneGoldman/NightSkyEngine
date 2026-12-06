// Madrone change: the assist a benched tag partner plays when it's called in (shared co-op fights, WitchTools
// Docs/Multiplayer.md M5). Added at InitPlayer to every fighter that has no State.Universal.Assist of its own.

#pragma once

#include "CoreMinimal.h"
#include "State.h"
#include "TeamAssistState.generated.h"

/**
 * Plays the fighter's Team Assist Move (its CHR_'s setting, else the first of Manny.Fireball.B, Manny.5C, Manny.5B it
 * has), then leaves the screen when the move is over (APlayerObject::bTeamAssisting, checked every frame in Update).
 */
UCLASS()
class NIGHTSKYENGINE_API UTeamAssistState : public UState
{
	GENERATED_BODY()

public:
	UTeamAssistState();
	virtual void CallExec() override;
};
