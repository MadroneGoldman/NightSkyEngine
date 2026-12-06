// Madrone change: round 1 of a fight that continues an overworld moment (WitchTools Docs/SeamlessBattleStart.md).
// Added at InitPlayer to every fighter as State.Universal.CarryOver.

#pragma once

#include "CoreMinimal.h"
#include "State.h"
#include "CarryOverState.generated.h"

/**
 * Finishes the animation the fighter's overworld character was playing when the fight started (a finisher, a stab, a
 * hit react), from the same time, then stands. Reads APlayerObject::StartCarryOver, which is constant for the match,
 * and the frame in the state (ActionTime), so it replays the same after a rollback.
 *
 * Nothing about the animation goes through rollback: the state writes no cels, anim structs or boxes (it clears the
 * cel once when entered, so the fighter has no boxes while it plays). The battle state only holds the frame in the
 * state and the root motion's PosX, both derived from constant data. The drawn mesh plays the animation itself:
 * UNightSkyAnimInstance asks GetPresentation each tick. ANightSkyGameState::ApplyStartCarryOver makes the round-start
 * countdown outlast the animation (and the wake-up after it), and nothing hits during the countdown anyway.
 *
 * When the animation ends lying down (pelvis low), the fighter gets up through State.Universal.FaceUp.WakeUp or
 * FaceDown.WakeUp, picked from the last pose, when it has that state.
 */
UCLASS()
class NIGHTSKYENGINE_API UCarryOverState : public UState
{
	GENERATED_BODY()

public:
	UCarryOverState();
	virtual void CallExec() override;

	/** The sequence playing at montage/sequence time Time, and the time within it. */
	static UAnimSequenceBase* ResolveAnim(UAnimSequenceBase* Anim, float Time, float& OutSequenceTime);
	/** Forward root motion (battle units) of Anim from StartTime to Time; forward is the animation's +Y (mannequin). */
	static int32 ForwardRootMotion(UAnimSequenceBase* Anim, float StartTime, float Time);

	/** Whether Anim's pose at Time has the pelvis low (lying down), and if so whether the front faces up. */
	static bool IsLyingAt(UAnimSequenceBase* Anim, float Time, bool& bOutFaceUp);
	/** The wake-up state Player goes to after its carry-over animation (empty: stand). */
	static FGameplayTag GetEndState(const APlayerObject* Player);
	/** Battle frames the end state adds before the fighter can act (for the round-start countdown). */
	static int32 GetEndStateFrames(const APlayerObject* Player);

	/** For the drawn mesh: the carry-over animation Player shows now and the time in it. False when not carrying over. */
	static bool GetPresentation(const APlayerObject* Player, UAnimSequenceBase*& OutAnim, float& OutTime);

	/** A carried-over hit drawn on Victim (FNSEStartCarryOver::HitTimes), from the opponent. Where = the victim's chest.
	 * Fired by the presentation, once per hit, never during a rollback resim. Cosmetic only. */
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnCarryOverHit, APlayerObject* /*Victim*/, APlayerObject* /*Attacker*/, const FVector& /*Where*/);
	static FOnCarryOverHit OnCarryOverHit;
};
