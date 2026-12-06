// Madrone change: see TeamAssistState.h.

#include "TeamAssistState.h"

#include "NightSkyEngine/Battle/Objects/PlayerObject.h"
#include "NightSkyEngine/Battle/NightSkyGameState.h"

UTeamAssistState::UTeamAssistState()
{
	StateType = EStateType::Assist;
}

void UTeamAssistState::CallExec()
{
	APlayerObject* Self = Parent && Parent->IsPlayer ? Parent->Player : nullptr;
	if (!Self) return;
	const FGameplayTag Move = Self->GetTeamAssistMove();
	if (!Move.IsValid())
	{
		Self->EndTeamAssist();
		return;
	}
	Self->bTeamAssisting = true;
	// Like NSE's own assist states: the side waits its assist cooldown before calling this fighter again.
	// By its place in the team (TeamIndex isn't always that in overworld battles).
	if (ANightSkyGameState* GameState = Self->GameState)
	{
		const int32 Place = GameState->GetTeam(Self->PlayerIndex == 0).IndexOfByKey(Self);
		if (Place > 0) GameState->SetTeamCooldown(Self->PlayerIndex == 0, Place, GameState->BattleState.AssistCooldown);
	}
	Self->JumpToStatePrimary(Move);
}
