// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NightSkyEngine/Battle/Misc/Bitflags.h"
#include "GameplayTagContainer.h"
#include "NightSkyEngine/Battle/Misc/SerializableObj.h"
#include "NightSkyEngine/Battle/Objects/BattleObject.h"
#include "State.generated.h"

class APlayerObject;
class ABattleObject;
class USoundBase;

/**
 * What stance the character must be in to enter this state.
 * Upon entering the state, the character will take this stance.
 */
UENUM(BlueprintType)
enum class EEntryStance : uint8
{
	/**
	 * No stance requirement; any state can enter.
	 */
	None,
	/**
	 * Must be grounded, and forces standing.
	 */
	Standing,
	/**
	 * Must be grounded, and forces crouching.
	 */
	Crouching,
	/**
	 * Must be airborne, and forces jumping.
	 */
	Jumping,
};

/**
 * The type of state. 
 * State types can have the ability to enter them toggled on and off.
 */
UENUM(BlueprintType)
enum class EStateType : uint8
{
	Standing,
	Crouching,
	NeutralJump,
	ForwardJump,
	BackwardJump,
	ForwardWalk,
	BackwardWalk,
	ForwardDash,
	BackwardDash,
	ForwardAirDash,
	BackwardAirDash,
	NormalAttack,
	SpecialAttack,
	SuperAttack,
	Hitstun,
	Blockstun,
	Tech,
	Burst,
	Tag,
	Assist,
	BaroqueCancel,
	Custom,
};

/**
 * A condition to enter the state.
 * 
 * @see APlayerObject::HandleStateCondition
 */
UENUM(BlueprintType)
enum class EStateCondition : uint8
{
	None,
	AirJumpOk,
	AirJumpMinimumHeight,
	AirDashOk,
	AirDashMinimumHeight,
	IsAttacking,
	HitstopCancel,
	IsStunned,
	CloseNormal,
	FarNormal,
	CanTag2nd,
	CanTag3rd,
	MeterNotZero,
	MeterQuarterBar,
	MeterHalfBar,
	MeterOneBar,
	MeterTwoBars,
	MeterThreeBars,
	MeterFourBars,
	MeterFiveBars,
	RecoverableHealthNotZero,
	PlayerReg1True,
	PlayerReg2True,
	PlayerReg3True,
	PlayerReg4True,
	PlayerReg5True,
	PlayerReg6True,
	PlayerReg7True,
	PlayerReg8True,
	PlayerReg1False,
	PlayerReg2False,
	PlayerReg3False,
	PlayerReg4False,
	PlayerReg5False,
	PlayerReg6False,
	PlayerReg7False,
	PlayerReg8False,
};

/**
 * Madrone change: which feet the character's live retarget keeps on the source's foot positions (leg IK) while in a
 * state. Presentation only: a retargeted battle mesh reads it, the fight never does.
 */
UENUM(BlueprintType)
enum class EFootIK : uint8
{
	BothFeet UMETA(DisplayName = "Both Feet"),
	None,
	LeftFoot UMETA(DisplayName = "Left Foot"),
	RightFoot UMETA(DisplayName = "Right Foot"),
};

/** Madrone change: a foot, or both, for the foot IK functions on APlayerObject. */
UENUM(BlueprintType)
enum class EFootIKSide : uint8
{
	Left,
	Right,
	Both,
};

/**
 * Determines the method of which the input will be read.
 */
UENUM()
enum class EInputMethod : uint8
{
	/*
	 * The button may be held indefinitely. We do not need to find a 
	 * positive edge in the buffer.
	 * Diagonal directions are counted as both of the cardinal directions it represents.
	 * Motion and button input should not share a sequence.
	 */
	Normal,
	/*
	 * The button may be held indefinitely. We do not need to find a 
	 * positive edge in the buffer.
	 * Diagonal directions are not counted as either of the cardinal directions it represents.
	 * Motion and button input should not share a sequence.
	 */
	Strict,
	/*
	 * The button will only be counted when the positive edge of the button
	 * is in the input buffer.
	 * No directional inputs should be present in the sequence, this will cause an error.
	 * Only one button should be present in the sequence, TODO: this will cause an error.
	 */
	PositiveEdge,
	/*
	 * The button will only be counted when first pressed, then released.
	 * Both positive and negative edges need to be present in input buffer
	 * No directional inputs should be present in the sequence, this will cause an error.
	 * Only one button should be present in the sequence, TODO: this will cause an error.
	 */
	PressAndRelease,
	/*
	 * The button will only be counted at the moment of release.
	 * No directional inputs should be present in the sequence, this will cause an error.
	 * Only one button should be present in the sequence, TODO: this will cause an error.
	 */
	NegativeEdge,
	/*
	 * Will return true if the button is up at some point in the lenience buffer.
	 * Only one button or direction should be present in the sequence, TODO: this will cause an error.
	 */
	IsUp,
	/*
	 * Will return true if the button is up at some point in the lenience buffer.
	 * Only one button or direction should be present in the sequence, TODO: this will cause an error.
	 */
	IsUpStrict,
};

/**
 * A container struct for input bitmasks.
 */
USTRUCT(BlueprintType)
struct FInputBitmask
{
	GENERATED_BODY()

	FInputBitmask()
	{
		InputFlag = INP_None;
	};
	FInputBitmask(EInputFlags Input)
	{
		InputFlag = Input;
	};

	/**
	 * The input flag.
	 *
	 * @see EInputFlags
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EInputFlags"))
	int InputFlag;
	
	/**
	 * How much buffer time there is for the input.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Lenience = 3;
	
	/**
	 * How long the input must be held for. Unless you're creating a charge/hold input, leave as zero.
	 * Does not work with the Negative or Negative Strict input methods.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Hold = 0;
	
	/**
	 * Disallowed inputs. If any inputs in this array are detected, this input is invalidated.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<TEnumAsByte<EInputFlags>> DisallowedInputs;
	
	/**
	 * Disallowed inputs. If any inputs in this array are detected, this input is invalidated.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EInputFlags"))
	int DisallowedInputsMask = 0;
};

/**
 * Contains an input condition.
 */
USTRUCT(BlueprintType)
struct FInputCondition
{
	GENERATED_BODY()
	
	/**
	 * A sequence of input bitmasks.
	 * Depending on lenience, the amount of time between inputs is increased or decreased.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FInputBitmask> Sequence;
	
	/**
	 * Disallowed inputs. If any inputs in this array are detected, the entire condition is invalidated.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<TEnumAsByte<EInputFlags>> DisallowedInputs;

	/**
	 * Disallowed inputs. If any inputs in this array are detected, this input is invalidated.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EInputFlags"))
	int DisallowedInputsMask = 0; // Madrone change: was uninitialized, so input conditions built in code (block checks, throw tech) failed at random

	/**
	 * This value determines how many imprecise inputs are allowed in this condition.
	 * An imprecise input is a diagonal input that matches the cardinal direction.
	 * For use with the Strict input method.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int ImpreciseInputCount = 0;
	
	/**
	 * The input method used for this condition. 
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EInputMethod Method = EInputMethod::Normal;
};

/**
 * A list of input conditions.
 * Every condition in this list must be met for the state to be entered.
 */
USTRUCT(BlueprintType)
struct FInputConditionList
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere)
	TArray<FInputCondition> InputConditions;

	/**
	 * Madrone change: this list is the simple input (E + a direction + a button) for a move that also has a motion input.
	 * A move entered through it deals less damage (Project Settings > Night Sky Engine > Battle Rules).
	 */
	UPROPERTY(EditAnywhere)
	bool bSimpleInput = false;
};

/**
 * A range used for CPU behavior.
 */
UENUM()
enum ERangeType
{
	RAN_Near,
	RAN_Mid,
	RAN_Far,
};

/**
 * Attack speed used for CPU behavior.
 */
UENUM()
enum EAttackSpeed
{
	ASPD_Fast,
	ASPD_Medium,
	ASPD_Slow,
};

/**
 * Data for the CPU to use when deciding which state to enter.
 */
USTRUCT()
struct FStateCPUData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 AttackXBeginRange = 0;
	UPROPERTY(EditAnywhere)
	int32 AttackXEndRange = 300000;
	UPROPERTY(EditAnywhere)
	int32 AttackYBeginRange = 120000;
	UPROPERTY(EditAnywhere)
	int32 AttackYEndRange = 360000;
	UPROPERTY(EditAnywhere)
	bool bAttack;
	UPROPERTY(EditAnywhere)
	bool bCombo;
	UPROPERTY(EditAnywhere)
	bool bNoCombo;
	UPROPERTY(EditAnywhere)
	bool bBlockstring;
	UPROPERTY(EditAnywhere)
	bool bPunish;
	UPROPERTY(EditAnywhere)
	bool bAntiAir;
	UPROPERTY(EditAnywhere)
	bool bThrow;
	UPROPERTY(EditAnywhere)
	bool bProjectile;
	UPROPERTY(EditAnywhere)
	TEnumAsByte<ERangeType> PunishRange;
	UPROPERTY(EditAnywhere)
	TEnumAsByte<EBlockType> BlockType;
	UPROPERTY(EditAnywhere)
	TEnumAsByte<EAttackSpeed> AttackSpeed;
	UPROPERTY(EditAnywhere)
	bool bBigDamage;
	UPROPERTY(EditAnywhere)
	bool bUsesResource;
	UPROPERTY(EditAnywhere)
	bool bInvuln;
	/**
	 * Madrone change: how much the CPU likes this move. Added (between half and one and a half times this) to its weight
	 * whenever it's an option, so it wins over other moves that fit the moment. 0 = no preference; 50-150 = usually picked.
	 * A CPU Profile can favor moves per fight and round on top of this.
	 */
	UPROPERTY(EditAnywhere)
	int32 FavorWeight = 0;

	/** Madrone change: while the CPU is in this state, it only cancels into the state's chain cancel options (Add Chain
	 * Cancel Option), not supers or other specials: a launcher whose follow-ups should come out, not a super that fits
	 * sooner. */
	UPROPERTY(EditAnywhere)
	bool bOnlyChainCancels = false;
};

/**
 * @brief A character state that determines behavior.
 *
 * Provides functionality for the current character behavior, such as frame data, animations, and more.
 */
UCLASS(BlueprintType, Blueprintable)
class NIGHTSKYENGINE_API UState : public USerializableObj // Madrone change: exported, so other modules can make states in C++
{
	GENERATED_BODY()

public:
	/**
	 * The object that owns this state instance.
	 * For player states, this will always be the owning player.
	 * For object states, this value will change when a new object is activated and takes over this state.
	 */
	UPROPERTY(BlueprintReadOnly)
	ABattleObject* Parent;
	/**
	 * The current cel index.
	 * Used in Blueprint macros to determine which code to execute.
	 */
	UPROPERTY(BlueprintReadWrite)
	int32 CelIndex;
	/**
	 * The name of this state.
	 * For player states, this is used to jump to states directly.
	 * For object states, this is used to create an object by name.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FGameplayTag Name;
	/**
	 * Madrone change: the move's name for players (move lists, the move wiki, training). Presentation only: never read it
	 * in gameplay. It lives on the state, which rollback doesn't save, so it costs nothing online.
	 */
	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category = "Display")
	FText DisplayName;
	/** DisplayName, or one made from the state's tag when it has none (Manny.Fireball.A -> "Fireball A"). */
	UFUNCTION(BlueprintPure, Category = "Display")
	FText GetDisplayName() const;
	/**
	 * The state name to share a max chain with.
	 */
	UPROPERTY(EditAnywhere)
	FGameplayTag ShareChainName;
	/**
	 * The required stance to enter this state.
	 * Only used on player states.
	 */
	UPROPERTY(EditAnywhere)
	EEntryStance EntryStance;
	/**
	 * An array of input condition lists.
	 * Only the success of one input condition list is required to enter the state.
	 */
	UPROPERTY(EditAnywhere)
	TArray<FInputConditionList> InputConditionLists;
	/**
	 * The type of this state.
	 */
	UPROPERTY(EditAnywhere)
	EStateType StateType;
	/**
	 * The custom state type. Only used if the base state type is set to Custom.
	 */
	UPROPERTY(EditAnywhere)
	FGameplayTag CustomStateType;
	/**
	 * An array of state conditions.
	 * All state conditions must be successful to enter this state.
	 */
	UPROPERTY(EditAnywhere)
	TArray<EStateCondition> StateConditions;
	/**
	 * A value that determines if this state can be entered directly, or must be canceled into. 
	 */
	UPROPERTY(EditAnywhere)
	bool IsFollowupState;
	/**
	 * A value that's set to match with spawned objects.
	 * If an owned object with this ID is active, this state can't be entered.
	 * For use with states that you do not wish to enter while the projectile is active.
	 * Only used on player states.
	 */
	UPROPERTY(EditAnywhere)
	int32 ObjectID;
	/**
	 * The maximum number of times this state can be used in a chain.
	 * For use with moves used in a combo that you wish to prevent cancelling into multiple times in sequence. 
	 */
	UPROPERTY(EditAnywhere)
	int32 MaxChain = -1;
	/**
	 * The maximum number of times this state can be used in a reverse beat chain.
	 * For use with normal attacks that you don't want to use in reverse beat. 
	 */
	UPROPERTY(EditAnywhere)
	bool bEnableReverseBeat = true;
	/**
	 * Determines how many of this state will be spawned.
	 * Only used on object states. Player states will ignore this value and always spawn one instance.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 MaxInstances = 1;
	/**
	 * Data for the CPU to determine when to enter the state.
	 */
	UPROPERTY(EditAnywhere)
	FStateCPUData CPUData;
	/**
	 * If a human player should be able to enter the state. Not used with object states.
	 */
	UPROPERTY(EditAnywhere)
	bool bHumanUsable = true;
	/**
	 * If a CPU player should be able to enter the state. Not used with object states.
	 */
	UPROPERTY(EditAnywhere)
	bool bCPUUsable = true;
	/**
	 * Madrone change: for a state that lasts as long as its direction is held (a walk, a crawl): how many frames a CPU
	 * keeps holding it on average (each time half to one and a half times this), unless it picks an attack, has to
	 * defend or the ground ahead is dangerous. 0: it only taps it, and the state ends at once.
	 */
	UPROPERTY(EditAnywhere, meta = (ClampMin = 0))
	int32 CPUHoldFrames = 0;
	/**
	 * Madrone change: the feet kept on the source's foot positions (leg IK) when this state starts. The state can change
	 * it frame by frame with the player's Enable Foot IK / Disable Foot IK / Set Foot IK. Presentation only.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	EFootIK FootIK = EFootIK::BothFeet;
	/**
	 * Madrone change: a sound played when this state starts: a player state when the fighter enters it, an object state
	 * when its object is spawned. It goes through the game state's character audio channels (2D, like PlayCharaSound), so
	 * a rollback doesn't play it twice. Optional; a SoundCue with a Random node gives a different take each time.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> EnterSound;
	/** Madrone change: seconds after which Enter Sound is cut and its channel freed. 0: the sound's own length. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ClampMin = "0", Units = "s"))
	float EnterSoundMaxDuration = 0.f;
	/** Madrone change: plays Enter Sound for Parent. NSE calls it on entering the state (player) or spawning (object). */
	void PlayEnterSound() const;

	UFUNCTION(BlueprintImplementableEvent)
	void Init();
	
	/**
	 * Wrapper for Exec function that sets CelIndex to zero.
	 */
	virtual void CallExec();

	/** Madrone change: after a rollback load of an object running this state (Parent is that object). Rebuild anything
	 * the state keeps outside the saved bytes, such as boxes it makes itself. */
	virtual void OnRollbackLoaded() {}

	/**
	 * Madrone change: for a projectile (object state): a parry or a move that reflects can send it back (WitchTools
	 * Docs/Parry.md). It needs its speed in ObjectReg1, read in Init, and its hits left in ObjectReg2, as the shared fireballs
	 * have; one that counts its hits another way overrides the two functions below.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	bool bReflectable = false;

	/** Madrone change: how many hits this projectile has left, the one landing now included. Only the last is reflected. */
	UFUNCTION(BlueprintNativeEvent, Category = "Projectile")
	int32 GetProjectileHitsLeft() const;

	/** Madrone change: a parried hit that wasn't the last uses up one hit. */
	UFUNCTION(BlueprintNativeEvent, Category = "Projectile")
	void UseProjectileHit();

	/**
	 * Called every frame to update the state.
	 */
	UFUNCTION(BlueprintNativeEvent)
	void Exec();
	
	/**
	 * Called to check if the state may be entered.
	 */
	UFUNCTION(BlueprintNativeEvent)
	bool CanEnterState();
};
