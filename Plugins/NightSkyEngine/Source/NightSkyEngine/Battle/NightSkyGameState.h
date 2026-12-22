// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Actors/AudioManager.h"
#include "Objects/PlayerObject.h"
#include "GameFramework/GameStateBase.h"
#include "include/ggponet.h"
#include "Misc/RandomManager.h"
#include "Script/NSECharacterExtension.h" // Madrone change
#include "Script/NSECharacterInteraction.h" // Madrone change
#include "NightSkyGameState.generated.h"

class UBattleExtensionData;
class UBattleExtension;
constexpr int32 MaxRollbackFrames = 1;
constexpr float OneFrame = 0.0166666666;

class ANightSkyBattleHudActor;
class ANightSkyGameState;

/** Madrone change: a round started and every pooled object was reset, so objects that should be there from the start of
 * each round (battle props) can be added now. Also fires for the first round, inside Init. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnNightSkyRoundInit, ANightSkyGameState*);
// Madrone change: a battle subtitle was shown (game state, speaker, line, the speaking fighter or other object, seconds).
// Presentation only, like the subtitle: never during a resimulation. WitchToolsBattle voices it (Witch Voices).
DECLARE_MULTICAST_DELEGATE_FiveParams(FOnNSEBattleSubtitleShown, class ANightSkyGameState*, const FText& /*Speaker*/, const FText& /*Line*/,
	const UObject* /*SpeakerObject*/, float /*Seconds*/);

// Battle data

UENUM(BlueprintType)
enum class EBattleFormat : uint8
{
	Rounds,
	Tag,
	KOF,
	NickTour,
};

enum EIntroSide
{
	INT_P1,
	INT_P2,
	INT_None,
};

UENUM(BlueprintType)
enum EWinSide 
{
	WIN_None,
	WIN_P1,
	WIN_P2,
	WIN_Draw,
};

UENUM()
enum class EBattlePhase
{
	Intro,
	Battle,
	RoundEnd,
	Fade,
	Outro,
	EndScreen,
};

USTRUCT()
struct FAudioChannel
{
	GENERATED_BODY()

	UPROPERTY()
	USoundBase* SoundWave;
	int StartingFrame;
	float MaxDuration = 1.0f;
	bool Finished = true;
};

USTRUCT()
struct FTeamData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	int TeamCount = 0;

	UPROPERTY(SaveGame)
	TArray<int32> CooldownTimer;
};

UENUM(Meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum EScreenFlag 
{
	SCR_None,
	SCR_Lock = 1 << 0,
	SCR_LockXPos = 1 << 1,
	SCR_LockYPos = 1 << 2,
	SCR_LockWidth = 1 << 3,
	SCR_DisableScreenSides = 1 << 4,
};

ENUM_CLASS_FLAGS(EScreenFlag);

USTRUCT(BlueprintType)
struct FScreenData 
{
	GENERATED_BODY()

	TEnumAsByte<EScreenFlag> Flags;
	bool bTouchingWorldSide;
	
	UPROPERTY(EditAnywhere)
	int DefaultMaxWidth = 1689;
	UPROPERTY(EditAnywhere)
	int DefaultWidth = 1280;

	int MaxZoomOutWidth = 1689;
	int ZoomOutBeginX = 1280;
	int ZoomOutBeginY = 180;
	int ZoomOutBeginH = 360;
	
	UPROPERTY(SaveGame)
	TArray<ABattleObject*> TargetObjects{};
	
	int ObjTop = 0;
	int ObjBottom = 0;
	int HigherObjBottom = 0;
	int ObjLeft = 0;
	int ObjRight = 0;
	int ObjLength = 0;
	int ObjHeight = 0;
	int ObjDistanceY = 0;

	int ScreenWorldCenterX = 0;
	int ScreenWorldCenterY = 0;
	int ScreenWorldWidth = 1280;

	int TargetCenterX = 0;
	int TargetCenterY = 0;
	int TargetWidth = 1280;

	int CenterXVelocity = 0;
	int CenterYVelocity = 0;
	int WidthVelocity = 0;

	int FinalScreenX = 0;
	int FinalScreenY = 0;
	int FinalScreenWidth = 1280;

	float ScreenYZoom = 0;
	
	int TargetOffsetY = 350;
	int TargetOffsetLandYMax = 250;
	int TargetOffsetLandYAdd = 6;
	int TargetOffsetAirYMax = 180;
	int TargetOffsetAirYAdd = 3;
	int TargetOffsetAirYPos = 400;
	int TargetOffsetAirYDist = 570;

	int ScreenBoundsLeft = -640;
	int ScreenBoundsRight = 640;
	int ScreenBoundsTop = 0;

	UPROPERTY(EditAnywhere)
	int StageBoundsLeft = -3200;
	UPROPERTY(EditAnywhere)
	int StageBoundsRight = 3200;
	UPROPERTY(EditAnywhere)
	int StageBoundsTop = 5400;

	/** Madrone change: a tall shot (a launcher that sends a fighter far up): while TallShotFrames > 0 the screen zooms out
	 * to keep every fighter in view up to TallShotMaxWidth, goes as high as they do (no stage top) and nobody is held
	 * under the top of the screen. Counts down by itself, and with TallShotUntilLanded it doesn't count down while anyone
	 * is in the air. Started by ABattleObject::HoldTallShot. Rollback state like the rest of the screen. */
	int TallShotFrames = 0;
	int TallShotMaxWidth = 0;
	int TallShotUntilLanded = 0;

	void HoldTallShot(const int Frames, const int MaxWidth, const bool bUntilLanded = false)
	{
		TallShotFrames = FMath::Max(TallShotFrames, Frames);
		TallShotMaxWidth = FMath::Max(TallShotMaxWidth, MaxWidth);
		if (bUntilLanded) TallShotUntilLanded = 1;
	}

	bool IsTallShot() const { return TallShotFrames > 0; }
};

USTRUCT(BlueprintType)
struct FBattleState
{
	GENERATED_BODY()

	char BattleStateSync;
	
	int32 FrameNumber = 0;
	int32 TimeUntilRoundStart = 0;

	/** Madrone change: used now. Frames before a fighter who tagged out can be tagged back in (the floor: a tag state can
	 * set a longer one). */
	UPROPERTY(EditAnywhere)
	int32 TagCooldown = 300;
	/** Madrone change: used now. The shortest cooldown a dedicated assist (P1Assist / P2Assist) gets after it's called, in
	 * frames: the assist states' own CooldownTime is in frames and the characters' values (1-5) made it almost nothing. */
	UPROPERTY(EditAnywhere)
	int32 AssistCooldown = 300;
	
	UPROPERTY(EditAnywhere)
	int32 RoundStartPos = 297500;

	UPROPERTY(EditAnywhere, SaveGame)
	FScreenData ScreenData;
	
	FVector CameraPosition = FVector();
	bool bHUDVisible = true;
	
	UPROPERTY(BlueprintReadOnly)
	int32 RoundTimer = 0;
	
	bool PauseTimer = false;
	bool PauseParticles = false;
	bool IsPlayingSequence = false;
	
	FRandomManager RandomManager;
	
	int32 Meter[2] {0, 0};
	int32 MaxMeter[2] {10000, 10000};

	int32 SuperFreezeDuration = 0;
	int32 SuperFreezeSelfDuration = 0;
	
	UPROPERTY()
	ABattleObject* SuperFreezeCaller = nullptr;
	UPROPERTY()
	APlayerObject* MainPlayer[2];
	
	int32 P1RoundsWon = 0;
	int32 P2RoundsWon = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 RoundCount = 0;
	int32 FadeTimer;

	EIntroSide CurrentIntroSide = INT_None;
	UPROPERTY(BlueprintReadOnly)
	TEnumAsByte<EWinSide> CurrentWinSide = WIN_None;
	EBattlePhase BattlePhase = EBattlePhase::Intro;
	
	int32 ActiveObjectCount = 0;
	int32 CurrentSequenceTime = -1;

	/** Madrone change: frames until each side's dedicated assist (P1Assist / P2Assist, outside the team) can be called
	 * again. Set by the assist's own SetTeamCooldown (ST_CommonAssist's exit), counted down like the team cooldowns. */
	int32 AssistCooldownTimer[2] {0, 0};
	
	FAudioChannel CommonAudioChannels[CommonAudioChannelCount];
	FAudioChannel CharaAudioChannels[CharaAudioChannelCount];
	FAudioChannel CharaVoiceChannels[CharaVoiceChannelCount];
	FAudioChannel AnnouncerVoiceChannel;
	FAudioChannel MusicChannel;
	
	UPROPERTY(BlueprintReadOnly)
	float OrthoBlendActive;

	char BattleStateSyncEnd;

	UPROPERTY(SaveGame)
	FTeamData TeamData[2];
	
	UPROPERTY(SaveGame)
	TArray<int32> GaugeP1;
	UPROPERTY(SaveGame)
	TArray<int32> GaugeP2;
	UPROPERTY(EditAnywhere, SaveGame)
	TArray<int32> MaxGauge;
	
	UPROPERTY(BlueprintReadOnly)
	EBattleFormat BattleFormat = EBattleFormat::Rounds;
	UPROPERTY(BlueprintReadOnly)
	int32 MaxRoundCount;
	UPROPERTY(BlueprintReadOnly)
	int32 MaxTimeUntilRoundStart;
	// Madrone change: fighters move freely (no attacks, no hits) during the round-start countdown. Constant for a match.
	UPROPERTY(BlueprintReadOnly)
	bool bFreeMoveCountdown = true;
	UPROPERTY(EditAnywhere)
	int32 MaxFadeTimer = 12;
};

constexpr size_t SizeOfBattleState = offsetof(FBattleState, BattleStateSyncEnd) - offsetof(
	FBattleState, BattleStateSync);

// Network

USTRUCT(BlueprintType)
struct FNetworkStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	int32 Ping;
	UPROPERTY(BlueprintReadOnly)
	int32 RollbackFrames;
};

// Main class

UCLASS()
class NIGHTSKYENGINE_API ANightSkyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	ANightSkyGameState();
	
	UPROPERTY(EditAnywhere, Category=Defaults)
	int MaxBattleObjects = 400;
	UPROPERTY(EditAnywhere, Category=Defaults)
	TSubclassOf<ABattleObject> BattleObjectClass = ABattleObject::StaticClass();
	UPROPERTY()
	TArray<ABattleObject*> Objects {};
	/** Madrone change: the most pooled battle objects active at once in the current battle, for sizing
	 * MaxBattleObjects (-1: no battle frame yet). Not battle state. Logged when the battle ends (LogPeakActiveObjects). */
	int32 PeakActiveObjects = -1;
	/** Madrone change: logs PeakActiveObjects (Verbose; Log with ns.Battle.LogPeakObjects 1) and clears it. */
	void LogPeakActiveObjects();
	UPROPERTY(BlueprintReadOnly)
	TArray<APlayerObject*> Players {};
	/** Madrone change: the side's dedicated assist (P1Assist / P2Assist), or null. */
	UFUNCTION(BlueprintPure, Category="Assist")
	APlayerObject* GetAssist(const bool IsP1) const { return IsP1 ? P1Assist : P2Assist; }

	/** Madrone change: the fighters rollback saves and checks: Players, then the dedicated assists (not in Players). */
	TArray<APlayerObject*, TInlineAllocator<8>> GetRollbackPlayers() const;
	/** Madrone change: the dedicated assists off screen and inactive at round start. */
	void ResetAssistsForRound();

	// Madrone change: UPROPERTYs (were raw pointers): GC clears them when the actors go, so IsValid checks are safe
	UPROPERTY(Transient)
	TObjectPtr<APlayerObject> P1Assist = nullptr;
	UPROPERTY(Transient)
	TObjectPtr<APlayerObject> P2Assist = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category=Battle)
	FBattleState BattleState {};

	/** Madrone change: Baroque Cancel looks (screen darkening, afterimages). Presentation only, not rollback state. */
	UPROPERTY(Transient)
	TObjectPtr<class UBaroqueCancelVisuals> BaroqueVisuals;

	/** Madrone change: holds the unbound post process that turns auto exposure off for the battle (Battle Rules > Camera). */
	UPROPERTY(Transient)
	TObjectPtr<AActor> ExposureLockActor;
	void ApplyBattleExposureLock();
	void RemoveBattleExposureLock();

	/** Madrone change: the game instance's fighter lists and format before Init gave a lone fighter its CHR_ Default Tag
	 * Partner (and made the battle Tag). EndPlay puts them back, so the next battle isn't left in tag format. Not rollback state. */
	bool bRestoreBattleDataAtEnd = false;
	TArray<TSoftObjectPtr<class UPrimaryCharaData>> SavedPlayerLists[2];
	TArray<int32> SavedColorIndices[2];
	EBattleFormat SavedBattleFormat = EBattleFormat::Rounds;

	UPROPERTY()
	TArray<ABattleObject*> SortedObjects {};
	/* Madrone change: SortedObjects as first built (players, assists, then the object pool), never reordered. SortObjects
	 * lays the active ones out in this order, so the order objects are processed in (which hit lands first) never depends
	 * on earlier frames: a frame re-run after a rollback load sees the same order as when it first ran. */
	UPROPERTY()
	TArray<ABattleObject*> ObjectSpawnOrder {};
	
	UPROPERTY(BlueprintReadWrite)
	FTransform BattleSceneTransform;
	
	UPROPERTY()
	TArray<UBattleExtension*> BattleExtensions = {};
	TArray<FGameplayTag> BattleExtensionNames = {};

	FOnNightSkyRoundInit OnRoundInit; //Madrone change
	/** Madrone change: hooks for game state subclasses (WitchTools' training game state). Empty here, so other modes
	 * pay nothing but the call. bShouldResimulate: a frame re-run after a rollback.
	 * After the main players' Inputs are set (pads or CPU), before anything updates: may change
	 * BattleState.MainPlayer[i]->Inputs (screen-relative: Left is left). */
	virtual void OnFighterInputs(bool bShouldResimulate) {}
	/** Madrone change: after every object updated this battle frame (before visuals, camera and HUD). */
	virtual void OnBattleFrameEnd(bool bShouldResimulate) {}
	/** Madrone change: whether a hit on Defender is a counter hit. Night Sky: the defender was attacking. */
	virtual bool ShouldCounterHit(const APlayerObject* Defender) const;
	/** Madrone change: true when the subclass drives the training dummy itself, so Night Sky's own training dummy
	 * (player 2 held neutral, A while stunned) stays out of the way. */
	virtual bool ControlsTrainingDummy() const { return false; }
	// Madrone change: true while the round-start countdown runs and fighters may move but not attack or hit.
	bool IsFreeMoveCountdown() const
	{
		return BattleState.bFreeMoveCountdown && BattleState.BattlePhase == EBattlePhase::Battle && BattleState.TimeUntilRoundStart > 0;
	}
	/** Madrone change: training "auto guard" (as Ikemen GO's training flag): true makes Defender's block check count back as
	 * held, standing or crouching to match the attack. The defender still needs a state that may block (ENB_Block). */
	virtual bool ShouldAutoGuard(const APlayerObject* Defender) const { return false; }
	/** Madrone change: true while frames are being re-run after a rollback. Skip anything that shouldn't happen twice. */
	bool IsResimulating() const { return bIsResimulating; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category=Assets)
	UBattleExtensionData* BattleExtensionData = {};

	// ---------------------------------------------------------------- Madrone change: character systems
	// Character extensions (per fighter) and character interactions (pairs on screen together). Docs:
	// Plugins/NightSkyEngine/Docs/10-Character-Systems.md.

	/** Pairs for battles with this game state, on top of Battle Rules' Interaction Sets and the CHR_ assets' own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Character Systems")
	TArray<TObjectPtr<class UNSECharacterInteractionData>> CharacterInteractionData;

	/** Every pair registered for this match (built at match start): Battle Rules', this game state's, the CHR_ assets'. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Character Systems")
	TArray<FNSECharacterInteractionPair> InteractionPairs;

	/** Character tag -> indices into InteractionPairs it takes part in (as A or B). Built at match start, constant. */
	TMap<FGameplayTag, TArray<int32>> InteractionPairsByCharacter;

	/** One event per pair of fighters in this match that matches a pair entry, in a fixed order (rollback layout).
	 * Each saves its SaveGame properties for rollback after the battle extensions. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Character Systems")
	TArray<TObjectPtr<class UNSECharacterInteractionEvent>> InteractionEvents;

	/** Triggers that happened and wait to be checked (ENSEInteractionTrigger flags). Rollback state. */
	UPROPERTY(SaveGame)
	int32 PendingInteractionTriggers = 0;

	/** Makes the fighters' extensions and the interaction events for this match. From MatchInit / MatchInitWt. */
	void InitCharacterSystems();
	/** Round start: stops running events, extensions' RoundInit, queues the RoundStart check. From RoundInit. */
	void RoundInitCharacterSystems();
	/** Every battle frame (not during a super freeze), after the inputs: extensions' Update, then triggers, then events. */
	void UpdateCharacterSystems();
	/** Something that can bring a pair together happened (checked on the next character systems update). */
	void QueueInteractionTrigger(ENSEInteractionTrigger Trigger) { PendingInteractionTriggers |= static_cast<int32>(Trigger); }
	/** Every fighter's extensions, in rollback order (Players, then the assists). */
	void ForEachCharacterExtension(TFunctionRef<void(class UNSECharacterExtension*)> Func) const;
	/** True while an interaction event holds the fighter (no player or CPU inputs). */
	UFUNCTION(BlueprintPure, Category="Character Systems")
	bool IsFighterHeld(const APlayerObject* Fighter) const;
	/** The state the CPU must enter now for this fighter (its extensions' GetCPUForcedState), or empty. */
	FGameplayTag GetCPUForcedState(APlayerObject* Fighter) const;
	/** The winner's win state: an extension's override, else Default. Then tells every extension (OnVictory). */
	void EnterWinState(bool bIsP1, FGameplayTag Default, bool bMatchWin);
	/** An extension's victory sequence is still playing (IsVictorySequenceRunning): the match / round waits. */
	UFUNCTION(BlueprintPure, Category="Character Systems")
	bool IsVictorySequenceRunning() const;
	/** The cooldown Fighter's extensions give it (ModifyCooldown). */
	int32 ModifyCooldownByExtensions(const APlayerObject* Fighter, int32 Frames) const;
	bool CanTagByExtensions(const APlayerObject* Out, const APlayerObject* In) const;

	/** Madrone change: the HUD's control lines for a side: ExtraHudControlPrompts, then the side's fighters'
	 * extensions' GetHudControlPrompts. */
	void GetHudControlPrompts(bool IsP1, TArray<struct FNSEHudControlPrompt>& OutPrompts) const;
	/** Madrone change: control lines set by the game for a side (e.g. a co-op fight's "2BD TAG" / "BD ASSIST"),
	 * presentation only. [0] = player 1. */
	TArray<struct FNSEHudControlPrompt> ExtraHudControlPrompts[2];
	bool CanCallAssistByExtensions(const APlayerObject* Caller, const APlayerObject* Assist) const;
	/** Extra teammate bars (and recoloured real ones) for a side, from its fighters' extensions. HUD only. */
	void GatherTeammateBars(bool bIsP1, TArray<FNSETeammateBar>& OutVirtual, TArray<FNSETeammateBar>& OutRealOverrides) const;

	/**
	 * Shows a line on the battle screen in the shared subtitle element (Battle Rules > Battle Subtitle Widget, styled like
	 * Narrative's dialogue subtitles). Presentation only: skipped while resimulating, and the same line isn't shown twice
	 * for one battle frame (a frame re-run after a rollback). Seconds of real time.
	 */
	UFUNCTION(BlueprintCallable, Category="Character Systems|Subtitles")
	void ShowBattleSubtitle(FText Speaker, FText Line, float Seconds = 3.f, const UObject* SpeakerObject = nullptr);
	/** A battle subtitle was shown (Madrone change; WitchToolsBattle voices it). SpeakerObject: who says it (a fighter), if known. */
	static FOnNSEBattleSubtitleShown OnBattleSubtitleShown;
	UFUNCTION(BlueprintCallable, Category="Character Systems|Subtitles")
	void HideBattleSubtitle();
	/** The subtitle element (made on first use). */
	UFUNCTION(BlueprintCallable, Category="Character Systems|Subtitles")
	class UNSEBattleSubtitleWidget* GetBattleSubtitleWidget();
	/** Subtitles shown this battle: speaker and line (tests). */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Character Systems|Subtitles")
	TArray<FString> SubtitleLog;
private:
	UPROPERTY(Transient)
	TObjectPtr<class UNSEBattleSubtitleWidget> BattleSubtitleWidget;
	/** Lines already shown, by round, frame and text (presentation). */
	TSet<uint32> ShownSubtitleKeys;
public:

	UPROPERTY()
	class UNightSkyGameInstance* GameInstance = nullptr;

	UPROPERTY()
	class AParticleManager* ParticleManager = nullptr;
	UPROPERTY()
	AAudioManager* AudioManager = nullptr;

	UPROPERTY(BlueprintReadWrite)
	class ALevelSequenceActor* SequenceActor = nullptr;
	UPROPERTY(BlueprintReadWrite)
	ACameraActor* CameraActor = nullptr;
	UPROPERTY(BlueprintReadWrite)
	ACameraActor* SequenceCameraActor = nullptr;
	UPROPERTY(EditDefaultsOnly, Category=Defaults)
	TSubclassOf<ACameraActor> SequenceCameraActorClass;
	UPROPERTY(BlueprintReadOnly)
	APlayerObject* SequenceTarget = nullptr;
	UPROPERTY(BlueprintReadOnly)
	APlayerObject* SequenceEnemy = nullptr;
	UPROPERTY(BlueprintGetter=GetPaused, BlueprintSetter=SetPaused)
	bool bPauseGame = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category=Debug)
	bool bViewCollision = false;

	UPROPERTY(BlueprintReadOnly)
	bool bIsPlayingSequence = false;

	/** Madrone change: the sequence frame the camera update last scrubbed to (-1 = none). It scrubs through every frame
	 * since, so event keys on frames a slow render frame would skip still fire. Presentation only, not rollback state. */
	int32 LastScrubbedSequenceTime = -1;

	/**
	 * Madrone change: sequence cameras (victory poses, cinematic supers) never go into the ground or through walls. Each
	 * frame the camera is pulled toward the fighter the sequence follows if anything solid is between them, then kept
	 * Clearance above the ground under it (ResolveCameraCollision). Docs: WitchTools Docs/BattleCamera.md (Sequence cameras).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence Camera Collision")
	bool bSequenceCameraAvoidCollision = true;

	/** Radius (cm) of the sphere swept from the fighter to the camera: how close the camera may come to a surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence Camera Collision", meta = (ClampMin = "1"))
	float SequenceCameraProbeRadius = 15.f;

	/** Height (cm) kept between the camera and the ground straight below it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence Camera Collision", meta = (ClampMin = "0"))
	float SequenceCameraGroundClearance = 35.f;

	/** The point on the fighter the sweep starts from: this high (cm) above its feet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence Camera Collision", meta = (ClampMin = "0"))
	float SequenceCameraFocusHeight = 90.f;

	/** How fast (per second) the camera goes back out to its keyed spot once nothing is in the way. Pulling in is instant,
	 * so it never shows the inside of the ground for a frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sequence Camera Collision", meta = (ClampMin = "0"))
	float SequenceCameraReleaseSpeed = 6.f;

	/**
	 * Madrone change: where a camera that wants to be at Desired, looking at Focus, can be without being inside or behind
	 * solid world geometry (static objects: landscape, walls, rocks). A sphere of ProbeRadius is swept from Focus to Desired
	 * and stops at the first hit; then the camera is raised to stay GroundClearance above the ground under it. Ignores
	 * the actors in Ignore (the fighters). Usable for any camera: see WitchTools Docs/BattleCamera.md (Sequence cameras).
	 */
	UFUNCTION(BlueprintCallable, Category = "Camera", meta = (WorldContext = "WorldContextObject", AutoCreateRefTerm = "Ignore"))
	static FVector ResolveCameraCollision(const UObject* WorldContextObject, const FVector& Focus, const FVector& Desired,
	                                      float ProbeRadius, float GroundClearance, const TArray<AActor*>& Ignore);

private:
	/** The sequence camera's current pull from its keyed spot (cm, world), eased back out. Presentation only. */
	FVector SequenceCameraPull = FVector::ZeroVector;
	void AvoidSequenceCameraCollision();
public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float CameraYaw = -2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float CameraYOffset = 105.0f;

	/** Madrone change: in a tall shot (FScreenData::HoldTallShot) the camera backs off at most this far (screen units,
	 * like the screen width: 1280 is the normal shot) and widens its field of view for the rest, so it stays in the
	 * stage's open lane instead of backing into the scenery behind it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Tall Shot")
	int32 TallShotMaxCameraDistance = 4500;

	/** Madrone change: the widest field of view a tall shot may use (degrees; the normal battle camera is 54). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Tall Shot", meta=(ClampMin="54", ClampMax="150"))
	float TallShotMaxFOV = 100.f;

	/** Madrone change: while a tall shot's camera is backed off, everything nearer to it than this far in front of the
	 * fighters (cm) is cut away (a near clip plane on the local view), so trees and walls between don't block it.
	 * 0: nothing is cut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera|Tall Shot", meta=(ClampMin="0"))
	float TallShotClearLane = 600.f;

	UPROPERTY(Transient)
	TObjectPtr<class UNSETallShotCameraModifier> TallShotModifier;

	UPROPERTY()
	class AFighterLocalRunner* FighterRunner = nullptr;;
	UPROPERTY(BlueprintReadWrite)
	ANightSkyBattleHudActor* BattleHudActor = nullptr;;
	// Madrone change: training skips the intro, whose end runs the HUD widgets' RoundInitImplementation (teammate health
	// bars, player names). UpdateHUD runs it once instead, when the widgets have been built. Presentation only.
	bool bHudRoundInitPending = false;

	/** Madrone change: start in the Battle phase without intros (a fight continuing an overworld moment, where the
	 * fighters finish their own animations instead). Set before Init. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Battle Start")
	bool bSkipIntros = false;
	/** Madrone change: applies the main players' StartCarryOver on round 1 (see FNSEStartCarryOver). */
	void ApplyStartCarryOver();

	/** Madrone change: the battle HUD style when no fighter asks for one (e.g. a boss arena's game state). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD")
	FNSEHudStyleRequest DefaultHudStyle;

	/** Madrone change: a fight-wide HUD style that wins over every fighter's (a scripted boss fight). Not rollback state;
	 * clear it when the fight ends (the overworld game state is reused). */
	UPROPERTY(Transient, BlueprintReadOnly, Category="HUD")
	FNSEHudStyleRequest HudStyleOverride;

	UFUNCTION(BlueprintCallable, Category="HUD")
	void SetHudStyleOverride(const FNSEHudStyleRequest& Request) { HudStyleOverride = Request; }

	UFUNCTION(BlueprintCallable, Category="HUD")
	void ClearHudStyleOverride() { HudStyleOverride = FNSEHudStyleRequest(); }

	/** Madrone change: the HUD style a side shows now (null: the HUD Blueprint's own look). Highest Priority among the
	 * override, the fighters' requests (CHR_ Battle Hud Style, or an encounter's) and DefaultHudStyle; ties go to player 2. */
	UFUNCTION(BlueprintCallable, Category="HUD")
	USlateWidgetStyleAsset* ResolveHudStyle(bool bIsP1);
	
	int32 LocalFrame = 0;
	int32 RemoteFrame = 0;

	/**
	 * The NSE game state for WorldContext's world: the world's own game state when it is an NSE one (regular
	 * battles), otherwise a battle game state spawned into a world that has another game state (for example a battle
	 * started from a Narrative overworld). Use this instead of Cast<ANightSkyGameState>(GetWorld()->GetGameState()).
	 */
	UFUNCTION(BlueprintPure, Category="NightSky", meta=(WorldContext="WorldContext"))
	static ANightSkyGameState* Get(const UObject* WorldContext);

	/**
	 * True when this game state was spawned into a world that already had a game state. The world keeps its own
	 * (AGameStateBase::PostInitializeComponents would otherwise replace it), so GetWorld()->GetGameState() is not
	 * this actor. Look it up with Get().
	 */
	UPROPERTY(BlueprintReadOnly, Category="NightSky")
	bool bIsSubGameState = false;

	/**
	 * Madrone change: this fight drives the local player's view (camera, shakes, super sequences' camera cuts). Off for
	 * a fight this machine only watches (WitchTools multiplayer): it plays in the world while the player keeps their
	 * own camera. Get() from outside any fight prefers the fight with this on.
	 */
	UPROPERTY(BlueprintReadWrite, Category="NightSky")
	bool bControlsLocalCamera = true;

	/** Madrone change: a battle is running on this game state (a reused overworld one isn't between fights). */
	virtual bool IsBattleRunning() const { return true; }

	virtual void PostInitializeComponents() override;

private:
	int32 LocalInputs[2] = {};
	int32 Checksum = 0;
	int32 OtherChecksum = 0;
	int32 OtherChecksumFrame = 0;
	int32 PrevOtherChecksumFrame = 0;
	FNetworkStats NetworkStats = FNetworkStats();
	bool bIsResimulating = false;
	
protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void Init();
	void PlayIntros();
	void UpdateLocalInput(); //updates local input
	void SortObjects();
	void HandlePushCollision() const; //for each active object, handle push collision
	void HandleHitCollision() const;
	void UpdateVisuals(bool bShouldResimulate) const;
	void HandleRoundWin();
	void NextRoundTransition(bool bIsP1);
	bool HandleMatchWin();
	/** Madrone change: who has won the match with the rounds / KOs counted so far (WIN_None: nobody yet). Pure. */
	EWinSide DecideMatchWinner() const;
	void CollisionView() const;
public:
	/** Whether this battle has a floor that isn't flat. Only WT battles can: see ANightSkyWTGameState. */
	virtual bool HasBattleFloor() const { return false; }
	/** Floor height at a position along the stage, in PosY units. */
	virtual int32 GetFloorHeightAt(int32 InPosX) const { return 0; }
	/** How far (cm) the battle camera rises at this world location. Display only. */
	virtual float GetCameraFloorOffset(const FVector& CameraLocation) { return 0.f; }
	/** Madrone change: degrees added to the battle camera's pitch (negative looks down). Called after GetCameraFloorOffset. */
	virtual float GetCameraPitchOffset() const { return 0.f; }
	/** Madrone change: called whenever the screen data is reset to the defaults (each round), so a stage can narrow its
	 * bounds (WT battles: walls in the level). Must give the same result every time: it's part of the fight's state. */
	virtual void ApplyStageWalls(FScreenData& Screen) const {}

	/** Madrone change: CreateChecksum for game runners (shared overworld fights compare it between machines). */
	int32 GetStateChecksum() { return CreateChecksum(); }

protected:
	int32 CreateChecksum();
	FGGPONetworkStats GetNetworkStats() const;
	void ResetTraining();
	
public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable)
	void MatchInit();
	void RoundInit();
	
	void MatchInitWt(int Team1Count = 1, int Team2Count = 1); // TODO::find non-hardcoded solution
	
	UFUNCTION(BlueprintCallable)
	TArray<FText> GetPlayerNames(); //For UI maybe change this

	void AssignEnemy();
	
	void UpdateGameState();
	void UpdateGameState(int32 Input1, int32 Input2, bool bShouldResimulate);

	void SetScreenCorners();
	void UpdateScreen();
	void SetScreenBounds() const; //forces wall collision
	// Madrone change: the wall object (ABattleObject::bActsAsWall) a fighter is pinned against, with it behind them, or null.
	// Reach: how far off it still counts (NSE units); 0 is flush, as for touching a wall.
	ABattleObject* GetObjectWallAgainst(const class APlayerObject* Player, int32 Reach = 0) const;
	// Madrone change: puts a fighter back out of any wall object they've moved into, to the side they're on.
	void PushOutOfObjectWalls(class APlayerObject* Player) const;
	void StartSuperFreeze(int32 Duration, int32 SelfDuration, ABattleObject* CallingObject);
	void ScreenPosToWorldPos(int32 X, int32 Y, int32& OutX, int32& OutY) const;
	void WorldPosToScreenPos(int32 X, int32 Y, int32& OutX, int32& OutY) const;
	ABattleObject* AddBattleObject(const UState* InState, int PosX, int PosY, EObjDir Dir, int32 ObjectStateIndex, bool bIsCommonState, APlayerObject* Parent, bool bIsNeutral = false, APlayerObject* SourcePlayer = nullptr) const;
	void SetDrawPriorityFront(ABattleObject* InObject) const;
	void SetDrawPriorityBack(ABattleObject* InObject) const;
	APlayerObject* SwitchMainPlayer(APlayerObject* InPlayer, int TeamIndex, bool bForce = false, bool bEvenOnScreen = false);
	APlayerObject* CallAssist(const bool IsP1, int AssistIndex, const FGameplayTag AssistName);
	void SetTeamCooldown(const bool IsP1, const int TeamIndex, const int Cooldown);
	bool CanTag(const APlayerObject* InPlayer, int TeamIndex) const;
	
	/** Appends the rollback state to RollbackBuffer. Madrone change: every section is written straight into
	 * RollbackBuffer (it was a temporary array per section), which is reserved from the last saved size. Same bytes. */
	void SaveGameState(TArray<uint8>& RollbackBuffer, int32* InChecksum); //saves game state
	/** Madrone change: takes a view (a TArray converts by itself), so GGPO's block is read in place, not copied. */
	void LoadGameState(TArrayView<const uint8> RollbackBuffer); //loads game state
	/** Madrone change: the size of the last state SaveGameState wrote, to reserve the next one. Not battle state. */
	int32 LastRollbackStateSize = 0;
#if !UE_BUILD_SHIPPING
	/** Madrone change: SaveGameState as it was written before (a temporary array per section, every property walked),
	 * for ns.Rollback.VerifySave to compare against. */
	void SaveGameStateReference(TArray<uint8>& RollbackBuffer);
#endif
	
	void SaveForRollback(TArray<uint8>& Data);
	int64 LoadForRollback(const TArrayView<const uint8>& InBytes);
	void EndMatch();

	void UpdateCamera();
	void PlayLevelSequence(APlayerObject* Target, APlayerObject* Enemy, ULevelSequence* Sequence);
	void StopLevelSequence();
	void CameraShake(const TSubclassOf<UCameraShakeBase>& Pattern, float Scale) const;

	void HUDInit() const;
	void UpdateHUD();
	/** Madrone change: applies each side's HUD style when it changed, and tells the HUD when the fighter on screen
	 * changed. From UpdateHUD: never while resimulating, and right again after a rollback. */
	void UpdateHudStyles();
	// What the HUD was last given (presentation only, reset by HUDInit for a new HUD or fight).
	mutable TWeakObjectPtr<USlateWidgetStyleAsset> AppliedHudStyle[2];
	mutable bool bHudStyleApplied[2] = {false, false};
	mutable TWeakObjectPtr<APlayerObject> HudMainPlayer[2];
	void BattleHudVisibility(bool Visible);
	
	void PlayCommonAudio(USoundBase* InSoundWave, float MaxDuration);
	void PlayCharaAudio(USoundBase* InSoundWave, float MaxDuration);
	void PlayVoiceLine(USoundBase* InSoundWave, float MaxDuration, int Player);
	void PlayAnnouncerVoice(USoundBase* InSoundWave, float MaxDuration);
	void PlayMusic(USoundBase* InSoundWave, float MaxDuration);
	void ManageAudio();
	void RollbackStartAudio(int32 InFrame);

	int GetLocalInputs(int Index) const; //get local inputs from player controller

	// Madrone change: test hook. While set, a local player's inputs (INP_* bits, screen directions) come from here instead
	// of their controller, and go through the runner (GGPO, synctest) like real input: scripted tests drive fighters
	// without injected keys (unreliable in a background editor) or state jumps outside the rollback frame.
	UFUNCTION(BlueprintCallable, Category="Testing")
	void SetTestInputs(int32 PlayerIndex, int32 Inputs, bool bOverride = true);

	int32 TestInputs[2] = { 0, 0 };
	bool bTestInputOverride[2] = { false, false };
	void SetOtherChecksum(uint32 RemoteChecksum, int32 InFrame);

	UFUNCTION(BlueprintCallable)
	void PlayAnnouncerVoice(const FGameplayTag Name);
	UFUNCTION(BlueprintCallable)
	void PlayMusic(const FGameplayTag Name);

	UFUNCTION(BlueprintCallable)
	TArray<APlayerObject*> GetTeam(bool IsP1) const;
	UFUNCTION(BlueprintCallable)
	APlayerObject* GetMainPlayer(bool IsP1) const;
	UFUNCTION(BlueprintCallable)
	void CallBattleExtension(FGameplayTag Name);
	/* Madrone change: every match init (InitCharacterSystems: a battle start, a VS rematch), before the first round init
	 * and before the first rollback save. Plugins find-or-add their battle extensions here (ground fields) and reset them
	 * in place, so the rollback layout never changes mid-session. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNSEOnInitBattleSystems, ANightSkyGameState*);
	static FNSEOnInitBattleSystems OnInitBattleSystems;
	// Madrone change: the C++ hooks every battle extension gets (UBattleExtension::OnBattleFrame and the rest).
	bool ExtensionsCanHitObject(ABattleObject* Attacker, ABattleObject* Target, bool bElemental) const;
	void ExtensionsOnHitConnected(ABattleObject* Attacker, ABattleObject* Target) const;
	void ExtensionsModifyLandingHit(ABattleObject* Attacker, ABattleObject* Target, FHitData& Data) const;
	bool ExtensionsIsInvulnerable(const APlayerObject* Player, const ABattleObject* Attacker) const;
	bool ExtensionsCanClash(const ABattleObject* One, const ABattleObject* Other) const;
	void ExtensionsOnProjectileReflected(ABattleObject* Original, ABattleObject* Reflected, bool bReplaced) const;
	bool ExtensionsReflectBullet(ABattleObject* Carrier, APlayerObject* Reflector, const FProjectileReflect& Settings) const;
	void ExtensionsOnElementContact(ABattleObject* Source, ABattleObject* Target, ESpecialHitAction Element) const;
	void ExtensionsOnElementTouch(ABattleObject* Source, ABattleObject* Target, ESpecialHitAction Element) const;
	UFUNCTION(BlueprintPure)
	int32 GetGauge(bool IsP1, int32 GaugeIndex) const;
	UFUNCTION(BlueprintCallable)
	void SetGauge(bool IsP1, int32 GaugeIndex, int32 Value);
	UFUNCTION(BlueprintCallable)
	void UseGauge(bool IsP1, int32 GaugeIndex, int32 Value);
	UFUNCTION(BlueprintPure)
	EScreenFlag GetScreenFlags() const;
	UFUNCTION(BlueprintCallable)
	void SetScreenFlags(UPARAM(meta = (Bitmask, BitmaskEnum = "/Script/NightSkyEngine.EScreenFlag")) int32 InFlags);
	UFUNCTION(BlueprintPure)
	bool IsTagBattle() const;
	UFUNCTION(BlueprintPure)
	int32 GetTeamCount(bool bIsP1) const;
	
	UFUNCTION(BlueprintPure)
	bool GetPaused() const;
	UFUNCTION(BlueprintCallable)
	void SetPaused(bool bPause);
	
	UFUNCTION(BlueprintImplementableEvent)
	void EndMatch_BP();
	UFUNCTION(BlueprintImplementableEvent)
	void UpdateHUD_BP();
	UFUNCTION(BlueprintImplementableEvent)
	void UpdateHUDAnimations_BP();
};
