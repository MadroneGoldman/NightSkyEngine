// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BattleObject.h"
#include "NativeGameplayTags.h"
#include "NightSkyEngine/Battle/Misc/InputBuffer.h"
#include "NightSkyEngine/Battle/CPU/NSECPUState.h" // Madrone change
#include "NightSkyEngine/Battle/Script/State.h"
#include "NightSkyEngine/Battle/Script/BaroqueCancelState.h" // Madrone change
#include "NightSkyEngine/Battle/Script/StateMachine.h"
#include "NightSkyEngine/Data/CollisionData.h"
#include "NightSkyEngine/Data/SequenceData.h"
#include "NightSkyEngine/Data/SoundData.h"
#include "NightSkyEngine/Data/StateData.h"
#include "Components/SkeletalMeshComponent.h"
#include "NightSkyEngine/UI/NSEStyle.h"
#include "PlayerObject.generated.h"

class ULinkActorData;
class USubroutine;
class UCameraShakeData;
constexpr int32 MaxComponentCount = 64;

class USubroutineData;
class UStateData;
class UParticleData;
class UMaterialData;

UENUM(BlueprintType)
enum EActionStance
{
	ACT_Standing,
	ACT_Crouching,
	ACT_Jumping,
};

/**
 * Madrone change: round 1 of a fight that continues an overworld moment (WitchTools Docs/SeamlessBattleStart.md).
 * Applied by ANightSkyGameState::RoundInit on the first round only; the same on every machine.
 */
USTRUCT(BlueprintType)
struct FNSEStartCarryOver
{
	GENERATED_BODY()

	/** Start at PosX instead of the default round start spot. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	bool bUsePosX = false;
	/** Battle units (COORD_SCALE per cm), along the battle line. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	int32 PosX = 0;
	/** Start facing away from the opponent (e.g. a finisher's victim stabbed from behind). Turns round when the
	 * animation is over. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	bool bFaceAway = false;
	/** An animation (sequence or montage) to finish first, in State.Universal.CarryOver. None = start standing. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	TObjectPtr<UAnimSequenceBase> Anim = nullptr;
	/** Where to start in Anim, in seconds (montage time for a montage). */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	float AnimStartTime = 0.f;
	/** Where to stop, in seconds. 0 or less = the end. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	float AnimEndTime = 0.f;
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	float PlayRate = 1.f;
	/** Move along the battle line by the animation's own root motion, like the overworld character would have. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	bool bApplyRootMotion = true;
	/** When Anim ends with the fighter lying down, get up through the face up / face down wake-up state (when the
	 * character has it) instead of popping straight to standing. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	bool bWakeUpWhenLying = true;
	/** Times in Anim (seconds) where this fighter is struck, e.g. a finisher's blows. Cosmetic: when the drawn
	 * animation passes one, UCarryOverState::OnCarryOverHit fires (jelly wobble, blood). Never touches battle state. */
	UPROPERTY(BlueprintReadWrite, Category="Battle Start")
	TArray<float> HitTimes;

	bool HasAnim() const { return Anim != nullptr; }
	bool IsSet() const { return bUsePosX || bFaceAway || HasAnim(); }
	/** Battle frames (60 per second) the animation plays for. */
	int32 GetAnimFrames() const;
};

USTRUCT(BlueprintType)
struct FExtraGauge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame)
	int32 Value;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame)
	int32 InitialValue;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame)
	int32 MaxValue;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame)
	int32 Sections;
};

UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Blowback_1);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Blowback_2);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Blowback_3);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cel_Parry); // Madrone change: the 3rd Strike parry's pose
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Blowback_4);

UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Block_PreGuard);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Block_Level1);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Block_Level2);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Label_Block_Level3);

UE_DECLARE_GAMEPLAY_TAG_EXTERN(Subroutine_Cmn_IsCorrectBlock);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(Subroutine_Cmn_HitCollision);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(Subroutine_Cmn_OnBlock);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(Subroutine_Cmn_OnHit);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(Subroutine_Cmn_OnCounterHit);

/** Madrone change: a hit took health from a fighter: victim, attacker (may be null), the damage after proration and the
 * combo rate. Throws too. Never during rollback resimulation, so it is safe for visuals only. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnNightSkyDamageTaken, class APlayerObject* /*Victim*/, ABattleObject* /*Attacker*/, int32 /*Damage*/);

/**
 * 
 */
UCLASS()
class NIGHTSKYENGINE_API APlayerObject : public ABattleObject
{
	GENERATED_BODY()

public:
	APlayerObject();

	/** Madrone change: see FOnNightSkyDamageTaken (WitchToolsBattle shows damage numbers with it). */
	static FOnNightSkyDamageTaken OnDamageTaken;

	//Starting from this until PlayerSyncEnd, everything is saved/loaded for rollback.
	uint32 PlayerSync;

	/*
	 * Default values
	 */

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FWalkSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BWalkSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FDashInitSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FDashAccel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FDashMaxSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FDashFriction;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BDashSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BDashHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BDashGravity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 JumpHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FJumpSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BJumpSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 JumpGravity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 SuperJumpHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FSuperJumpSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BSuperJumpSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 SuperJumpGravity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirDashMinimumHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FAirDashSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BAirDashSpeed;
	// Time until forward air dash properties stop applying.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FAirDashTime;
	// Time until backward air dash properties stop applying.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BAirDashTime;
	// Time until forward air dash can be cancelled.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 FAirDashNoAttackTime;
	// Time until backward air dash can be cancelled.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 BAirDashNoAttackTime;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirJumpCount;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirDashCount;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 StandPushWidth;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 StandPushHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 CrouchPushWidth;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 CrouchPushHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirPushWidth;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirPushHeight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 AirPushHeightLow;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 CloseNormalRange;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 RecoverableHealthRecoverySpeed = 1 ;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MaxHealth;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MaxMeter = 10000;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ComboRate = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 OtgProration = 80;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ForwardWalkMeterGain;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ForwardJumpMeterGain;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ForwardDashMeterGain;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ForwardAirDashMeterGain;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MeterPercentOnHit = 72;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MeterPercentOnHitGuard = 18;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MeterPercentOnReceiveHitGuard = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 MeterPercentOnReceiveHit = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	bool CanReverseBeat;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	bool CanProximityThrow;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	FInputCondition ProximityThrowInput;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ThrowTechWindow = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Defaults)
	int32 ThrowResistAfterWakeUp = 5;

	/*
	 * Player registers. These are only touched by the engine to reset per round.
	 * Use these to keep track of values (timers, toggles, counters, etc) that are character-specific.
	 */
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg1 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg2 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg3 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg4 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg5 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg6 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg7 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 PlayerReg8 = 0;

	/*
	 * Common player registers. These are only touched by the engine to reset per round.
	 * These are meant to be used by any character.
	 */
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg1 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg2 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg3 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg4 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg5 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg6 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg7 = 0;
	UPROPERTY(BlueprintReadWrite)
	int32 CmnPlayerReg8 = 0;

	UPROPERTY(BlueprintReadWrite)
	bool IntroEndFlag = false;
	UPROPERTY(BlueprintReadWrite)
	bool RoundEndFlag = false;

	/*
	 * Input data.
	 */
	uint32 Inputs;

	FInputBuffer StoredInputBuffer;

	/** Madrone change: the CPU's decision state (FNightSkyCPUBrain), rolled back with the fighter. */
	FNSECPUState CPUState;

	/** Madrone change: called in as a team assist (UTeamAssistState) and playing its move; leaves the screen when the
	 * move is over. Rolled back. */
	bool bTeamAssisting = false;

	/*
	 * Miscellaneous values.
	 */

	// If true, inputs will operate as if the character is facing the opposite direction.
	UPROPERTY(BlueprintReadWrite)
	bool FlipInputs;
	UPROPERTY(EditAnywhere, Category=Defaults)
	int32 MaxOTGCount;
	UPROPERTY(EditAnywhere, Category=Defaults)
	bool bLimitCrumple = true;

	UPROPERTY(BlueprintReadOnly)
	int32 PlayerIndex;
	UPROPERTY(BlueprintReadOnly)
	int32 TeamIndex;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TEnumAsByte<EActionStance> Stance;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	int32 CurrentHealth;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	int32 RecoverableHealth;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	int32 ComboCounter;
	/** Madrone change: Just Defends this fighter made this match (for tests and HUDs). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	int32 JustDefendCount = 0;

	int32 TotalProration = 10000;
	int32 ComboTimer;
	uint32 InvulnFlags = 0;
	uint32 PlayerFlags = 0;
	uint32 StrikeInvulnerableTimer = 0;
	uint32 ThrowInvulnerableTimer = 0;
	uint32 ThrowResistTimer = 0;
	uint32 AirDashTimer = 0;
	int32 OTGCount;
	bool bCrumpled;
	int32 RoundWinTimer = 120;
	int32 WallTouchTimer;

	/*
	 * Object pointers.
	 */

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	APlayerObject* Enemy;
	UPROPERTY()
	ABattleObject* StoredBattleObjects[16];

	bool ComponentVisible[MaxComponentCount];

	FGameplayTag StateEntryName;
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category=Intro)
	FGameplayTag IntroName;

	// Madrone change: which cancels are open right now (ECancelFlags), for tools that read moves (the move wiki).
	uint32 GetCancelFlags() const { return CancelFlags; }

protected:
	/*
	 * Internal values.
	 */
	uint32 CurrentAirJumpCount = 0;
	uint32 CurrentAirDashCount = 0;
	uint32 AirDashTimerMax = 0;
	uint32 CancelFlags = 0;
	uint32 AirDashNoAttackTime = 0;
	uint32 InstantBlockLockoutTimer = 0;
	// Madrone change: Just Defend. Frames since back was last pressed (INT_MAX = not pressed yet), and whether back was
	// held on the last update (to find the press).
	int32 FramesSinceBackPress = INT_MAX;
	bool bBackHeldLastFrame = false;
	// Madrone change: 3rd Strike parry (bThirdStrikeParry). Frames since forward / down was tapped (INT_MAX = no tap),
	// whether it was let go since, whether it was tapped in the air, last frame's held state, the lockout after a tap,
	// and the auto-parry time after a parry.
	int32 ParryForwardAge = INT_MAX;
	int32 ParryDownAge = INT_MAX;
	bool bParryForwardReleased = false;
	bool bParryDownReleased = false;
	bool bParryForwardInAir = false;
	bool bParryDownInAir = false;
	bool bParryForwardHeldLastFrame = false;
	bool bParryDownHeldLastFrame = false;
	int32 ParryCooldown = 0;
	int32 ParryAutoTimer = 0;
	// Madrone change: the parry pose (Cel.Parry in the collision data) is up for the parry's freeze; the cel it replaced
	// comes back after, unless something else set a cel meanwhile.
	bool bParryPose = false;
	FGameplayTag ParryPoseLastCel;
	// Madrone change: this move sends projectiles back (SetReflecting): the ones that hit its body, and the ones its hit
	// boxes meet. Off again at the next state change.
public:
	bool bReflectBody = false;
	bool bReflectAttacks = false;
	FProjectileReflect ActiveReflect;
protected:
	// Madrone change: Baroque Cancel. The kind picked when it was pressed, and slowdown (half speed) from an opponent's.
	EBaroqueCancelType BaroqueCancelType = EBaroqueCancelType::Blue;
	int32 SlowdownTimer = 0;
	bool bSlowdownPersistent = false;
	// Madrone change: the kind of Baroque Cancel that slowed this fighter (the colour of its slowdown effect).
	EBaroqueCancelType SlowdownType = EBaroqueCancelType::Blue;
	// Madrone change: the Baroque Cancel's drift direction, picked with its kind.
	EBaroqueDrift BaroqueDrift = EBaroqueDrift::None;
	// Madrone change: frames after a Baroque Cancel before another (its buffered button would start a second one).
	int32 BaroqueRelockTimer = 0;
	uint32 MeterCooldownTimer = 0;
	int32 ThrowRange = 0;
	int32 ThrowTechTimer = 0;

	//Auto combo cancels
	int32 AutoComboCancels[8] = {};

	UPROPERTY(BlueprintReadOnly)
	bool bIsAutoCombo = false;
	FGameplayTag LastStateName;
	FGameplayTag ExeStateName;
	FGameplayTag BufferedStateName;
	/** Madrone change: BufferedStateName when it was buffered through a simple input list (else empty). */
	FGameplayTag BufferedSimpleStateName;

public:
	// Anything past here isn't saved or loaded for rollback, unless it has the SaveGame tag.
	// Madrone change: counts primary state changes (same-state cancels too). A ground trail closes when it changes.
	UPROPERTY(BlueprintReadOnly)
	int32 StateEntryCount = 0;

	uint32 PlayerSyncEnd;
	/** Madrone change: set only while a state is being entered through a simple input list (read by OnStateChange). */
	bool bEnteringSimpleInput = false;

protected:
	/** Madrone change: feet using leg IK in the live retarget (bit 0 left, bit 1 right). Set from each state's FootIK on
	 * state change, then by EnableFootIK / DisableFootIK. Visual only, so not saved for rollback: resimulating after a
	 * rollback runs the same state changes and calls again, which set it back. */
	uint8 FootIKFlags = 3;

public:
	/**
	 * Madrone change: this character's Just Defend window in frames. 0 uses Battle Rules > Just Defend Window Frames.
	 * Set before the match starts (character default, loadout, spawner): not rollback state, so don't change it mid-match.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Just Defend", meta=(ClampMin="0", ClampMax="30"))
	int32 JustDefendWindowOverride = 0;
	/** Madrone change: frames added to the Just Defend window (battle equipment adds its bonus here). Same rule: set before the match. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Just Defend", meta=(ClampMin="0", ClampMax="30"))
	int32 JustDefendWindowBonus = 0;
	/**
	 * Madrone change: how well this fighter plays when a CPU controls it, 0-100. Higher cancels attacks into their cancel
	 * options (chains, specials, supers) more often and sooner. 0 plays like the stock NSE CPU. Set on the character
	 * Blueprint, or per NPC on its Witch Battle component (CPU Difficulty override). Not rollback state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CPU", meta=(ClampMin="0", ClampMax="100"))
	int32 CPUDifficulty = 50;

	/**
	 * Madrone change: Street Fighter III: 3rd Strike parry. Tap forward just before a high or mid attack (or an air attack),
	 * or down just before a low one: no damage, no blockstun, both fighters freeze and the attacker stays frozen a few
	 * frames longer, so the parrier gets the first move. Works in the air, and from blockstun with a tighter window (red
	 * parry). Character setting, set on the Blueprint (Milkman); not rollback state. Docs: WitchTools Docs/Parry.md.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry")
	bool bThirdStrikeParry = false;

	/** Parry windows in frames (3rd Strike): a ground parry tapped and let go; held (still holding forward / down). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 ParryGroundWindow = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 ParryHeldWindow = 6;
	/** Standing, tapping forward against an attacker in the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 ParryAntiAirWindow = 5;
	/** Tapped in the air (6 if held, like the ground). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 ParryAirWindow = 7;
	/** Red parry (from blockstun): against normals, and against specials and supers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 RedParryWindow = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="1"))
	int32 RedParrySpecialWindow = 2;
	/** After a tap, no new parry can start for this long (ground 23, against an air attacker 18, in the air 20). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryGroundCooldown = 23;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryAntiAirCooldown = 18;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryAirCooldown = 20;
	/** Both fighters (or the parried projectile) freeze this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryFreeze = 16;
	/** The attacker stays frozen this much longer, by attack level: light (0-1), medium (2), heavy (3+). Specials,
	 * supers and projectiles get nothing extra. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryLightBonus = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryMediumBonus = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryHeavyBonus = 2;
	/** After a parry's freeze, any hit in this many frames is parried too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryAutoFrames = 2;
	/** When a CPU controls this fighter: percent of parryable hits it parries at CPU Difficulty 100 (scaled down). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0", ClampMax="100"))
	int32 CPUParryChance = 30;

	/** A parried projectile on its last hit is sent back, as Parry Reflect says (needs its state's Reflectable). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry")
	bool bParryReflects = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(EditCondition="bParryReflects"))
	FProjectileReflect ParryReflect;
	/** Parrying one of a swarm of bullets (WitchTools Docs/Bullets.md) freezes this long, and one tap parries every bullet
	 * that arrives inside its window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Parry", meta=(ClampMin="0"))
	int32 ParryBulletFreeze = 3;

	/**
	 * Madrone change: for a move: until its state ends (or On is false), projectiles are sent back as Settings says. Body: the ones
	 * that would hit this fighter. Attacks: the ones its active hit boxes meet. Projectiles with more than one hit left lose a hit.
	 */
	UFUNCTION(BlueprintCallable, Category = "Reflect")
	void SetReflecting(bool bOn, FProjectileReflect Settings, bool bBody = true, bool bAttacks = true);

	/** Madrone change: Attacker's projectile meets something that reflects: its last hit flies back, an earlier one is used up.
	 * False: not a projectile that can be reflected, nothing happened. */
	bool TryReflect(ABattleObject* Attacker, const FProjectileReflect& Settings, int32 HoldFrames);

	/** Madrone change: projectiles sent back this match (tests). */
	UPROPERTY(BlueprintReadOnly, Category="Parry")
	int32 ReflectCount = 0;

	/** Madrone change: parries this match (tests). */
	UPROPERTY(BlueprintReadOnly, Category="Parry")
	int32 ParryCount = 0;

	/** Madrone change: whether the hit from Attacker (a fighter or its projectile) is parried; if so, applies it (freezes,
	 * effect, out of blockstun) and the caller drops the hit. */
	bool TryThirdStrikeParry(ABattleObject* Attacker);
	void UpdateParryInput();

	/**
	 * Madrone change: how patient this fighter is when a CPU controls it, 0-100. Above 50 it waits, walks back (blocking)
	 * and backdashes for space more, and approaches and starts attacks in neutral less; below 50 the other way round.
	 * 50 plays like the stock NSE CPU; the default, 65, is a little more patient. Combos, cancels, punishes and defending aren't affected. Strength: Battle Rules >
	 * CPU Patience Strength. Set on the character Blueprint, or per NPC on its Witch Battle component. Not rollback state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CPU", meta=(ClampMin="0", ClampMax="100"))
	int32 CPUPatience = 65;

	/**
	 * Madrone change: this fighter's CPU personality per round (difficulty, patience, backdashing, aggression, favored
	 * moves). Empty: its character data's CPU Profile. Set per NPC by its Witch Battle component. Not rollback state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="CPU")
	TObjectPtr<class UNSECPUProfile> CPUProfile;

	/** Madrone change: the CPU Profile entry for the current round (CPUProfile, else the character data's), or null. */
	const struct FNSECPUPersonality* GetCPUPersonality() const;
	/** Madrone change: CPUDifficulty, or the current round's CPU Profile value. */
	UFUNCTION(BlueprintPure, Category="CPU")
	int32 GetCPUDifficulty() const;
	/** Madrone change: CPUPatience, or the current round's CPU Profile value. */
	UFUNCTION(BlueprintPure, Category="CPU")
	int32 GetCPUPatience() const;

	/** Madrone change: the Just Defend window this fighter gets: its override (or the Battle Rules one) plus its bonus. */
	UFUNCTION(BlueprintPure, Category="Just Defend")
	int32 GetJustDefendWindow() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	FText CharacterName;

	/** Madrone change: the character data this fighter was spawned from (HUD portraits), when its spawner sets it.
	 * Presentation only, not rollback state. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="HUD")
	TObjectPtr<class UPrimaryCharaData> CharaData;

	/** Madrone change: HUD elements above the super meter on top of the character data's Battle Hud Elements, e.g. an
	 * equipped item's stocks. Set before the match starts. Presentation only, not rollback state. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="HUD")
	TArray<TSubclassOf<class UNSEFighterHudElement>> ExtraHudElements;

	/** Madrone change: unique battle systems for this fighter Blueprint, on top of its CHR_ asset's Character
	 * Extensions (for fighters spawned without character data). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Character Systems")
	TArray<TSubclassOf<class UNSECharacterExtension>> CharacterExtensionClasses;

	/** Madrone change: extensions with settings, set on this fighter before the match starts (e.g. by the game that
	 * spawned it, for one fight): each is copied into a new instance at match start, after the classes' ones. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Character Systems")
	TArray<TObjectPtr<class UNSECharacterExtension>> CharacterExtensionTemplates;

	/** Madrone change: this fighter's character tag when it has no character data (see UPrimaryCharaData). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Character Systems", meta=(Categories="Character"))
	FGameplayTag DefaultCharacterTag;

	/** Madrone change: the extension instances (made at match start by the game state; saved for rollback with the
	 * fighter, after its state). */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Character Systems")
	TArray<TObjectPtr<class UNSECharacterExtension>> CharacterExtensions;

	/** Madrone change: CharaData's character tag, else DefaultCharacterTag. */
	UFUNCTION(BlueprintPure, Category="Character Systems")
	FGameplayTag GetCharacterTag() const;

	/** Madrone change: the battle HUD style this fighter asks for (its CHR_ asset's, or an encounter's). Presentation
	 * only, after PlayerSyncEnd: not rollback state. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="HUD")
	FNSEHudStyleRequest HudStyleRequest;

	/** Madrone change: how this fighter starts round 1 when the fight continues an overworld moment (start spot, facing,
	 * an animation to finish). Set before the game state's Init; constant for the match, so not rollback state. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Battle Start")
	FNSEStartCarryOver StartCarryOver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	bool bIsCpu = false;

	/**
	 * Madrone change: the CPU brain (FNightSkyCPUBrain) plays this fighter while bIsCpu is set. Set by the game state on
	 * every machine where it used to spawn an AI controller (clients never get one), so the CPU runs inside rollback
	 * everywhere. bIsCpu without this = a dummy (no inputs). Not rollback state: set before the match.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	bool bCPUBrain = false;

	/** Madrone change: whether the CPU brain plays this fighter now (bIsCpu, and bCPUBrain or an NSE AI controller). */
	bool IsCPUDriven() const;

	/*
	 * These properties are saved and loaded for rollback, as they have the SaveGame tag.
	 */
	
	UPROPERTY(SaveGame)
	FStateMachine PrimaryStateMachine;

	UPROPERTY(EditDefaultsOnly, SaveGame)
	TArray<FStateMachine> SubStateMachines;

	// All instances of actors needed for link actors.
	UPROPERTY(SaveGame)
	TArray<FLinkedActorContainer> StoredLinkActors;

	// Extra gauges.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category=Defaults)
	TArray<FExtraGauge> ExtraGauges;

	//options to whiff cancel into
	UPROPERTY(SaveGame)
	TArray<int32> ChainCancelOptions;
	//options to chain cancel into
	UPROPERTY(SaveGame)
	TArray<int32> WhiffCancelOptions;
	//checks state indices for moves used in current combo
	UPROPERTY(SaveGame)
	TArray<int32> MovesUsedInCombo = {};
	//checks state indices for moves used in current combo
	UPROPERTY(SaveGame)
	TArray<int32> MovesUsedInChain = {};

	/*
	 * Defaults
	 */

	UPROPERTY(EditAnywhere, Category=Defaults)
	TMap<FGameplayTag, FGameplayTag> DamageReactionCels;
	//UPROPERTY(EditAnywhere, Category=Defaults)
	//bool bMirrorWhenFlip;
	UPROPERTY(EditAnywhere, Category=Defaults)// delete this leave above
	bool bMirrorAnimationsWhenFlip;
	/** Madrone change. The mirror table this fighter's anim graph mirrors with (e.g. MDT_SK_Manny). Socket-following
	 * objects use it to find mirror partner bones and the mirror axis (FSocketMirror). Optional: without it the
	 * table's own _l/_r naming rules and axis X are used, which match MDT_SK_Manny. */
	UPROPERTY(EditAnywhere, Category=Defaults)
	TObjectPtr<class UMirrorDataTable> AnimationMirrorTable;

	/*
	 * States and subroutines
	*/

	UPROPERTY()
	TArray<USubroutine*> CommonSubroutines;
	TArray<FGameplayTag> CommonSubroutineNames;
	UPROPERTY()
	TArray<USubroutine*> Subroutines;
	TArray<FGameplayTag> SubroutineNames;

	UPROPERTY()
	TArray<UState*> CommonObjectStates;
	TArray<FGameplayTag> CommonObjectStateNames;
	UPROPERTY()
	TArray<UState*> ObjectStates;
	TArray<FGameplayTag> ObjectStateNames;

	/*
	 * Data assets
	 */

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UCollisionData* CommonCollisionData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UCollisionData* CollisionData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	USubroutineData* CommonSubroutineData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	USubroutineData* CharaSubroutineData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UStateData* CommonObjectStateData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UStateData* ObjectStateData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UStateData* CharaStateData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	TMap<FGameplayTag, UStateData*> SubStateData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Assets)
	UMaterialData* MaterialData;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Assets)
	int32 ColorIndex = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	int32 MaxColorIndex = 2;
	
	UPROPERTY(EditAnywhere, Category=Assets)
	ULinkActorData* CommonLinkActorData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	ULinkActorData* LinkActorData;

	UPROPERTY(EditAnywhere, Category=Assets)
	UParticleData* CommonParticleData;
	UPROPERTY(EditAnywhere, Category=Assets)
	UParticleData* CharaParticleData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	USequenceData* CommonSequenceData;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	USequenceData* SequenceData;
	UPROPERTY(EditAnywhere, Category=Assets)
	UCameraShakeData* CameraShakeData;

	UPROPERTY(EditAnywhere, Category=Assets)
	USoundData* CommonSoundData;
	UPROPERTY(EditAnywhere, Category=Assets)
	USoundData* SoundData;
	UPROPERTY(EditAnywhere, Category=Assets)
	USoundData* VoiceData;

private:
	virtual void BeginPlay() override;
	/** Madrone change: destroys this fighter's link actors (spawned per fighter in BeginPlay; they outlived it). */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void HandleLanding();
	//check state conditions
	bool HandleStateCondition(EStateCondition StateCondition) const;
	//check if chain cancel option exists
	bool FindChainCancelOption(const FGameplayTag Name, FStateMachine& StateMachine);
	//check if chain cancel option exists
	bool FindAutoComboCancelOption(const FGameplayTag Name, FStateMachine& StateMachine);
	//check if whiff cancel option exists
	bool FindWhiffCancelOption(const FGameplayTag Name, FStateMachine& StateMachine);
	//check if baroque cancel option exists  Madrone Change
	bool FindBaroqueCancelOption(const UState* State, FStateMachine& StateMachine);
	//check reverse beat
	bool CheckReverseBeat(const FGameplayTag Name, FStateMachine& StateMachine);
	//checks moves used in combo
	bool CheckMovesUsedInChain(const FGameplayTag Name, FStateMachine& StateMachine);
	//handles throwing objects
	void HandleThrowCollision();
	//checks kara cancel
	bool CheckKaraCancel(EStateType InStateType, const FGameplayTag& CustomStateType, const FStateMachine& StateMachine);
	//checks if a child object with a corresponding object id exists. if so, do not enter state 
	bool CheckObjectPreventingState(int InObjectID) const;
	//handles wall bounce
	void HandleWallBounce();
	void ApplyRicochetWallBounceSpeed(); // Madrone change
	FGameplayTag WallBounceStateName(); // Madrone change
	//handles ground bounce
	void HandleGroundBounce();
	void SetComponentVisibility() const;
	virtual void UpdateVisualsNoRollback() override;
	//call debug blueprints on exit from Update() function
	void CallPostUpdateDebugBps();

public:
	//initialize player for match/round start
	void InitPlayer();
	//update object
	virtual void Update() override;
	// handle state machine
	void HandleStateMachine(bool Buffer, FStateMachine& StateMachine);
	// handle auto combos for state transition
	bool HandleAutoCombo(int32 StateIndex, FStateMachine& StateMachine);
	// handle input conditions for state transition
	bool HandleStateInputs(int32 StateIndex, bool Buffer, FStateMachine& StateMachine);
	// handle state transition
	bool HandleStateTransition(int32 StateIndex, bool Buffer, FStateMachine& StateMachine, bool bSimple = false);
	//buffer state
	void HandleBufferedState();
	void HandleBufferedState(FStateMachine& StateMachine);
	//update object for non-battle modes (like character select)
	void UpdateNotBattle();
	//update object (editor only, compiled out otherwise)
	UFUNCTION(BlueprintNativeEvent)
	void EditorUpdate();
	//based on received hit action, choose state
	void HandleHitAction(EHitAction HACT);
	//upon successful throw, jump to state
	void ThrowExe();
	//set hit values over time
	void SetHitValuesOverTime();
	//check attack against block stance
	bool IsCorrectBlock(EBlockType BlockType);
	//jump to correct block state
	void HandleBlockAction();
	// Madrone change: Just Defend. True when back was pressed within the Battle Rules window before this hit.
	bool IsJustDefend() const;
	// Madrone change: Just Defend rewards (heal, recoverable health back) and hooks. Call when a Just Defend blocks a hit.
	void ApplyJustDefend();
	// Madrone change: tracks back presses for Just Defend. Call once per update, after the inputs are flipped.
	void UpdateJustDefendInput();
	// Madrone change: Baroque Cancel (a Roman Cancel). Whether one can start now: not while hit, knocked down, thrown or
	// already in one. Its cost (recoverable health) is the state's Recoverable Health Not Zero condition.
	bool CanBaroqueCancel() const;
	// Madrone change: which Baroque Cancel this fighter gets from what it's doing now (see EBaroqueCancelType).
	EBaroqueCancelType WorkOutBaroqueCancelType() const;
	/** Madrone change: the kind of the Baroque Cancel this fighter is in (or did last). */
	UFUNCTION(BlueprintPure, Category = "Baroque Cancel")
	EBaroqueCancelType GetBaroqueCancelType() const { return BaroqueCancelType; }
	// Madrone change: the drift for a Baroque Cancel starting now: a dash (the state's dash button or a double tap) just
	// before it, in a cardinal direction. None for Yellow and diagonals.
	EBaroqueDrift WorkOutBaroqueDrift(const UState* BaroqueState);
	/** Madrone change: the drift of the Baroque Cancel this fighter is in (or did last). */
	UFUNCTION(BlueprintPure, Category = "Baroque Cancel")
	EBaroqueDrift GetBaroqueDrift() const { return BaroqueDrift; }
	/** Madrone change: run at half speed for Frames. Persistent slowdown lasts through hits and blocks; otherwise either
	 * fighter's next hit or block ends it. A longer slowdown already running is kept. */
	UFUNCTION(BlueprintCallable, Category = "Baroque Cancel")
	void StartSlowdown(int32 Frames, bool bPersistent, EBaroqueCancelType Kind = EBaroqueCancelType::Blue);
	/** Madrone change: frames of slowdown left (0 = not slowed), and the kind of Baroque Cancel that caused it. */
	UFUNCTION(BlueprintPure, Category = "Baroque Cancel")
	int32 GetSlowdownTimer() const { return SlowdownTimer; }
	UFUNCTION(BlueprintPure, Category = "Baroque Cancel")
	EBaroqueCancelType GetSlowdownType() const { return SlowdownType; }
	// Madrone change: a hit or block ends non-persistent slowdown.
	void EndNonPersistentSlowdown();

	/** Madrone change: no new Baroque Cancel for this many frames (one just ended). */
	void StartBaroqueRelock(const int32 Frames) { BaroqueRelockTimer = FMath::Max(BaroqueRelockTimer, Frames); }
	//handles proximity blocking
	void HandleProximityBlock();
	//called right before state changes
	void OnStateChange();
	//called right after state changes
	void PostStateChange();
	//resets object for next round
	void RoundInit(bool ResetHealth);
	void HandleFlipInput();
	void HandleEndCombo();
	static uint32 FlipInput(uint32 Input);
	
	
	void SaveForRollbackPlayer(unsigned char* Buffer) const;
	void SaveForRollbackBP(TArray<uint8>& Data);
	void LoadForRollbackPlayer(const unsigned char* Buffer);
	int64 LoadForRollbackBP(const TArrayView<const uint8>& InBytes);
	void EmptyStateMachine();

	// Only call when initializing the match.
	UFUNCTION(BlueprintImplementableEvent)
	void InitBP();
	// Only call when resetting player object for round.
	UFUNCTION(BlueprintImplementableEvent)
	void RoundInit_BP();

	/*
	 * Blueprint callable functions.
	 */
	//add state to state machine
	UFUNCTION(BlueprintCallable)
	void AddState(FGameplayTag Name, UState* State, FGameplayTag StateMachineName);
	//add object state
	UFUNCTION(BlueprintCallable)
	void AddObjectState(FGameplayTag Name, UState* State, bool IsCommon);
	//add subroutine to state machine
	UFUNCTION(BlueprintCallable)
	void AddSubroutine(FGameplayTag Name, USubroutine* Subroutine, bool IsCommon);
	//madrone change
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent)
	USkeletalMeshComponent* GetBodyMesh(); 
	UFUNCTION(BlueprintCallable)
	void TakeDirectDamage(float Damage);
	UFUNCTION(BlueprintCallable)
	void SetHealth(int Value);
	UFUNCTION(BlueprintCallable)
	void AddHealth(int Value);
	UFUNCTION(BlueprintCallable)
	void SetRecoverableHealth(int Value);
	UFUNCTION(BlueprintCallable)
	void AddRecoverableHealth(int Value);
	UFUNCTION(BlueprintCallable)
	void RecoverHealth(int Value);
	//check if state can be entered
	UFUNCTION(BlueprintCallable)
	bool CanEnterState(UState* State, FGameplayTag StateMachineName);
	//use meter
	UFUNCTION(BlueprintCallable)
	void UseMeter(int Use);
	//add meter
	UFUNCTION(BlueprintCallable)
	void AddMeter(int Meter);
	//sets meter gain cooldown timer
	UFUNCTION(BlueprintCallable)
	void SetMeterCooldownTimer(int Timer);
	//set stance
	UFUNCTION(BlueprintCallable)
	void SetStance(EActionStance InStance);
	/** Madrone change: keeps a foot (or both) on the source's foot positions in the live retarget (leg IK). Each state
	 * starts with its own Foot IK setting; these change it until the next state. Presentation only, not saved for rollback. */
	UFUNCTION(BlueprintCallable, Category = "Foot IK")
	void EnableFootIK(EFootIKSide Foot);
	/** Madrone change: lets a foot (or both) follow the animation alone, without leg IK, until the next state. */
	UFUNCTION(BlueprintCallable, Category = "Foot IK")
	void DisableFootIK(EFootIKSide Foot);
	/** Madrone change: sets which feet use leg IK, like a state's Foot IK setting. */
	UFUNCTION(BlueprintCallable, Category = "Foot IK")
	void SetFootIK(EFootIK Mode);
	/** Madrone change: true if that foot uses leg IK now (Both: both feet do). */
	UFUNCTION(BlueprintPure, Category = "Foot IK")
	bool IsFootIKEnabled(EFootIKSide Foot) const;
	//force set state
	bool JumpToStatePrimary	(FGameplayTag NewName, bool IsLabel = false);
	//force set state
	UFUNCTION(BlueprintCallable, CallInEditor)
	bool JumpToState(FGameplayTag NewName, FGameplayTag StateMachineName, bool IsLabel = false);
	//force set state
	bool JumpToStateByClassPrimary(TSubclassOf<UState> Class, bool IsLabel = false);
	//force set state
	UFUNCTION(BlueprintCallable, CallInEditor)
	bool JumpToStateByClass(TSubclassOf<UState> Class, FGameplayTag StateMachineName, bool IsLabel = false);
	//gets current state name
	UFUNCTION(BlueprintPure)
	FGameplayTag GetCurrentStateName(FGameplayTag StateMachineName);
	//gets last state name
	UFUNCTION(BlueprintPure)
	FGameplayTag GetLastStateName() const;
	//gets state entry name
	UFUNCTION(BlueprintPure)
	FGameplayTag GetStateEntryName() const;
	// Get state machine by name.
	UFUNCTION(BlueprintPure)
	FStateMachine& GetStateMachine(FGameplayTag StateMachineName);
	//Gets the state type of the current state.
	UFUNCTION(BlueprintPure)
	EStateType GetStateType() const;
	// Get enable flags.
	UFUNCTION(BlueprintPure)
	int32 GetEnableFlags(FGameplayTag StateMachineName);
	// check if state can be entered
	UFUNCTION(BlueprintPure)
	bool CheckStateEnabled(EStateType StateType, FGameplayTag CustomStateType, FGameplayTag StateMachineName);
	//enable state type
	UFUNCTION(BlueprintCallable)
	void EnableState(UPARAM(meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EEnableFlags"))
		int32 Bitmask, FGameplayTag StateMachineName);
	//disables state type
	UFUNCTION(BlueprintCallable)
	void DisableState(UPARAM(meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EEnableFlags"))
		int32 Bitmask, FGameplayTag StateMachineName);
	//enable custom state type
	UFUNCTION(BlueprintCallable)
	void EnableCustomState(FGameplayTag CustomStateType, FGameplayTag StateMachineName);
	//disable custom state type
	UFUNCTION(BlueprintCallable)
	void DisableCustomState(FGameplayTag CustomStateType, FGameplayTag StateMachineName);
	//enable all attacks only
	UFUNCTION(BlueprintCallable)
	void EnableAttacks();
	//enable cancelling into same state
	UFUNCTION(BlueprintCallable)
	void EnableCancelIntoSelf(bool Enable);
	//enables all state types
	UFUNCTION(BlueprintCallable)
	void EnableAll(FGameplayTag StateMachineName);
	//disable all state types
	UFUNCTION(BlueprintCallable)
	void DisableAll(FGameplayTag StateMachineName);
	//checks input condition
	UFUNCTION(BlueprintPure)
	bool CheckInput(const FInputCondition& Input);
	/** Madrone change: the state entered next frame (empty: none). The CPU holds a walk's direction from its first frame. */
	const FGameplayTag& GetBufferedStateName() const { return BufferedStateName; }
	//clear input buffer
	UFUNCTION(BlueprintCallable)
	void ClearInputBuffer();
	//is attacking
	UFUNCTION(BlueprintPure)
	bool CheckIsAttacking() const;
	//has hit
	UFUNCTION(BlueprintPure)
	bool CheckHasHit() const;
	UFUNCTION(BlueprintPure)
	bool CheckIsStunned() const;
	//temporarily adds air jump
	UFUNCTION(BlueprintCallable)
	void AddAirJump(int32 NewAirJump);
	//reset air jump
	UFUNCTION(BlueprintCallable)
	void ResetAirJump();
	//temporarily adds air dash
	UFUNCTION(BlueprintCallable)
	void AddAirDash(int32 NewAirDash);
	//reset air jump
	UFUNCTION(BlueprintCallable)
	void ResetAirDash();
	//set air dash timer (set is forward for forward airdashes)
	UFUNCTION(BlueprintCallable)
	void SetAirDashTimer(bool IsForward);
	//set air dash timer (set is forward for forward airdashes)
	UFUNCTION(BlueprintCallable)
	void SetAirDashNoAttackTimer(bool IsForward);
	//add chain cancel option, use this in Init
	UFUNCTION(BlueprintCallable)
	void AddChainCancelOption(FGameplayTag Option);
	//add auto combo option, use this in Init
	UFUNCTION(BlueprintCallable)
	void AddAutoComboCancel(FGameplayTag Option, EInputFlags Button);
	//add whiff cancel option, use this in Init
	UFUNCTION(BlueprintCallable)
	void AddWhiffCancelOption(FGameplayTag Option);
	//remove chain cancel option
	UFUNCTION(BlueprintCallable)
	void RemoveChainCancelOption(FGameplayTag Option);
	//remove auto combo cancel
	UFUNCTION(BlueprintCallable)
	void RemoveAutoComboCancel(EInputFlags Button);
	//remove whiff cancel option
	UFUNCTION(BlueprintCallable)
	void RemoveWhiffCancelOption(FGameplayTag Option);
	UFUNCTION(BlueprintCallable)
	void ClearMovesUsedInChain();
	UFUNCTION(BlueprintCallable)
	void EnableChainCancel(bool Enable);
	//sets whiff cancel options enabled. off by default
	UFUNCTION(BlueprintCallable)
	void EnableWhiffCancel(bool Enable);
	//enables reverse beat
	UFUNCTION(BlueprintCallable)
	void EnableReverseBeat(bool Enable);
	//enables jump cnacel
	UFUNCTION(BlueprintCallable)
	void EnableJumpCancel(bool Enable);
	//sets special cancel enabled. off by default
	UFUNCTION(BlueprintCallable)
	void EnableSpecialCancel(bool Enable);
	//sets super cancel enabled. off by default
	UFUNCTION(BlueprintCallable)
	void EnableSuperCancel(bool Enable);
	//enables forward airdash cnacel
	UFUNCTION(BlueprintCallable)
	void EnableForwardAirdashCancel(bool Enable);
	//toggles default landing action. if true, landing will go to JumpLanding state. if false, define your own landing.
	UFUNCTION(BlueprintCallable)
	void SetDefaultLandingAction(bool Enable);
	UFUNCTION(BlueprintCallable)
	void SetKnockdownState();
	// check if touching wall
	UFUNCTION(BlueprintCallable)
	bool IsTouchingWall() const;
	//checks if invulnerable
	UFUNCTION(BlueprintPure)
	bool IsInvulnerable(const ABattleObject* Attacker) const;
	//sets strike invulnerable enabled
	UFUNCTION(BlueprintCallable)
	void SetStrikeInvulnerable(bool Invulnerable);
	//sets throw invulnerable enabled
	UFUNCTION(BlueprintCallable)
	void SetThrowInvulnerable(bool Invulnerable);
	UFUNCTION(BlueprintCallable)
	void SetHeadInvulnerable(bool Invulnerable);
	UFUNCTION(BlueprintCallable)
	void SetProjectileInvulnerable(bool Invulnerable);
	//sets strike invulnerable enabled for time
	UFUNCTION(BlueprintCallable)
	void SetStrikeInvulnerableForTime(int32 Timer);
	//sets throw invulnerable enabled for time
	UFUNCTION(BlueprintCallable)
	void SetThrowInvulnerableForTime(int32 Timer);
	//sets throw resist enabled for time
	UFUNCTION(BlueprintCallable)
	void SetThrowResistForTime(int32 Timer);
	//sets projectile invulnerable enabled
	//set stun time
	UFUNCTION(BlueprintCallable)
	void SetStunTime(int32 NewTime);
	//based on received hit data, set values
	UFUNCTION(BlueprintCallable)
	void SetHitValues(bool bCustomAir = false);
	//based on received guard data, set values
	UFUNCTION(BlueprintCallable)
	void SetGuardValues();
	//force enables far proximity normals
	UFUNCTION(BlueprintCallable)
	void ForceEnableFarNormal(bool Enable);
	UFUNCTION(BlueprintCallable)
	void SetHeadAttribute(bool Attribute);
	//initiate throw
	UFUNCTION(BlueprintCallable)
	void SetThrowActive(bool Active);
	//end throw
	UFUNCTION(BlueprintCallable)
	void ThrowEnd();
	//initiate throw range
	UFUNCTION(BlueprintCallable)
	void SetThrowRange(int32 InThrowRange);
	//sets throw execution state
	UFUNCTION(BlueprintCallable)
	void SetThrowExeState(FGameplayTag ExeState);
	//sets grip position for throw
	UFUNCTION(BlueprintCallable)
	void SetThrowPosition(int32 ThrowPosX, int32 ThrowPosY);
	//sets grip position for throw
	UFUNCTION(BlueprintCallable)
	void SetDamageReactionCel(FGameplayTag Type);
	// initiate hitgrab
	UFUNCTION(BlueprintCallable)
	void SetHitgrabActive(bool Active);
	//plays voice line
	UFUNCTION(BlueprintCallable)
	void PlayVoiceLine(FGameplayTag Name);
	//plays common level sequence
	UFUNCTION(BlueprintCallable)
	void PlayCommonLevelSequence(FGameplayTag Name);
	//plays character level sequence
	UFUNCTION(BlueprintCallable)
	void PlayLevelSequence(FGameplayTag Name);
	//stop level sequence
	UFUNCTION(BlueprintCallable)
	void StopLevelSequence();
	//toggles hud visibility
	UFUNCTION(BlueprintCallable)
	void BattleHudVisibility(bool Visible);
	//ends round
	UFUNCTION(BlueprintCallable)
	void EndRound() const;
	//match round
	UFUNCTION(BlueprintCallable)
	void EndMatch() const;
	//pauses round timer
	UFUNCTION(BlueprintCallable)
	void PauseRoundTimer(bool Pause);
	//stores battle actor in slot
	UFUNCTION(BlueprintCallable)
	void AddBattleObjectToStorage(ABattleObject* InActor, int Index);
	UFUNCTION(BlueprintCallable)
	APlayerObject* CallAssist(int AssistIndex, FGameplayTag AssistName);
	UFUNCTION(BlueprintCallable) //Madrone Change
	void AssistExit();

	/** Madrone change: the move this fighter plays when a benched teammate is called in as an assist (UTeamAssistState):
	 * its CHR_'s Team Assist Move, else the first of Manny.Fireball.B, Manny.5C, Manny.5B it has. Empty if none. */
	FGameplayTag GetTeamAssistMove() const;

	/** Madrone change: a team assist is over: off screen and inactive again. */
	void EndTeamAssist();
	UFUNCTION(BlueprintCallable)
	APlayerObject* SwitchMainPlayer(int NewTeamIndex, bool bForce = false, bool bEvenOnScreen = false);
	UFUNCTION(BlueprintCallable)
	void SetTeamCooldown(int NewTeamIndex, int Cooldown);
	UFUNCTION(BlueprintPure)
	bool IsMainPlayer() const;
	UFUNCTION(BlueprintPure)
	APlayerObject* GetMainPlayer() const;
	UFUNCTION(BlueprintPure)
	bool IsOnScreen() const;
	UFUNCTION(BlueprintCallable)
	void SetOnScreen(bool OnScreen);
	UFUNCTION(BlueprintCallable)
	void ToggleComponentVisibility(FName ComponentName, bool Visible);
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable)
	void SetDefaultComponentVisibility();
	UFUNCTION(BlueprintImplementableEvent)
	bool IsInvulnerable_BP() const;
	
	// Intended for CPU opponents
	void SetStateForCPU(FGameplayTag StateName, FGameplayTag StateMachineName);
	bool CheckEnemyInRange(int32 XBegin, int32 XEnd, int32 YBegin, int32 YEnd) const;
	bool IsEnemyAttackState() const;
	bool IsEnemyThrow() const;
	bool IsEnemyBlocking() const;
	EBlockType GetAttackBlockType() const;
#if WITH_EDITOR
	UFUNCTION(BlueprintCallable)
	void WriteInputCondition(FInputCondition& Condition);
#endif
};

constexpr size_t SizeOfPlayerObject = offsetof(APlayerObject, PlayerSyncEnd) - offsetof(APlayerObject, PlayerSync);
