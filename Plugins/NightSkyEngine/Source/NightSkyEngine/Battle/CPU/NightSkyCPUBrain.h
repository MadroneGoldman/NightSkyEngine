// Madrone change: the CPU opponent's decisions, without an AI controller, inside rollback.

#pragma once

#include "CoreMinimal.h"

class ANightSkyGameState;
class APlayerObject;
class UState;

/**
 * The NSE CPU (formerly all in ANightSkyAIController). Works on one fighter for one call: everything it keeps between
 * frames is in the fighter's CPUState (FNSECPUState, rolled back), and every random number comes from the battle's
 * RandomManager. So the game state runs it every frame, resimulated ones included, on every machine (clients have no
 * AI controller), and a rollback replays the same choices.
 */
class NIGHTSKYENGINE_API FNightSkyCPUBrain
{
public:
	FNightSkyCPUBrain(APlayerObject* InPlayer, ANightSkyGameState* InGameState, bool bInAllowLog = false)
		: Player(InPlayer), GameState(InGameState), bAllowLog(bInAllowLog) {}

	/** One frame of decisions and inputs for Player. bAllowLog: ns.CPU.LogChoices may log (false while resimulating). */
	static void Run(APlayerObject* Player, ANightSkyGameState* GameState, bool bAllowLog);

	void Update();
	void ResetParams();
	bool SetInputs();
	/** What the CPU holds this frame: the direction of the state it's in (UState::CPUHoldFrames), or neutral. */
	int32 HeldStateInput() const;

	int32 GetEnemyDistanceX() const;
	int32 GetEnemyDistanceY() const;
	int32 CheckBasicWeight(const UState* State) const;
	int32 CheckAttackWeight(const UState* State) const;
	// Madrone change: weight added to waiting / backing off (taken from approaching / neutral attacks) for the fighter's CPU Patience.
	int32 PatienceShift() const;
	// Madrone change: weight for a Baroque Cancel (0 or a lot), see Battle Rules > CPU Baroque Chance.
	int32 BaroqueCancelWeight() const;
	int32 CheckDefenseWeight(const UState* State);
	// Madrone change: CPU Profile > Backdash Percent applied to a backdash's weight.
	int32 ScaleBackdash(int32 Weight) const;
	// Madrone change: weight for a move the CPU favors (CPU Data > Favor Weight + CPU Profile > Favored Moves).
	int32 FavorBonus(const UState* State) const;

private:
	static constexpr int InputCountLimit = 2;

	UState* GetTargetState() const;
	void SetTargetState(const UState* State);

	APlayerObject* Player = nullptr;
	ANightSkyGameState* GameState = nullptr;
	bool bAllowLog = false;
};
