// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerObject.h"
#include "NightSkyEngine/Battle/Script/TeamAssistState.h"
#include "NightSkyEngine/Battle/Script/CarryOverState.h" // Madrone change
#include "NightSkyEngine/Battle/CPU/NSECPUProfile.h" // Madrone change
#include "NightSkyEngine/Miscellaneous/NightSkyBattleRules.h"

#include "NightSkyEngine/Battle/NightSkyGameState.h"
#include "NightSkyEngine/Battle/Actors/LinkActor.h"
#include "NightSkyEngine/Battle/Misc/NightSkyBlueprintFunctionLibrary.h"
#include "NightSkyEngine/Battle/Script/Subroutine.h"
#include "NightSkyEngine/Data/LinkActorData.h"
#include "NightSkyEngine/Data/ParticleData.h"
#include "NightSkyEngine/Data/SubroutineData.h"
#include "NightSkyEngine/Miscellaneous/NightSkyGameInstance.h"
#include "NightSkyEngine/UI/NightSkyBattleHudActor.h"
#include "NightSkyEngine/UI/NightSkyBattleWidget.h"

#include "NightSkyEngine/Data/PrimaryCharaData.h" // Madrone change
#include "NightSkyEngine/Battle/CPU/NightSkyAIController.h" // Madrone change
#include UE_INLINE_GENERATED_CPP_BY_NAME(PlayerObject)

UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Blowback_1, "State.Label.Blowback.1", "Blowback Label 1");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Blowback_2, "State.Label.Blowback.2", "Blowback Label 2");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Blowback_3, "State.Label.Blowback.3", "Blowback Label 3");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Blowback_4, "State.Label.Blowback.4", "Blowback Label 4");

UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Block_PreGuard, "State.Label.Block.PreGuard", "Block Label Pre Guard");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Block_Level1, "State.Label.Block.Level1", "Block Label Level 1");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Block_Level2, "State.Label.Block.Level2", "Block Label Level 2");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Label_Block_Level3, "State.Label.Block.Level3", "Block Label Level 3");

UE_DEFINE_GAMEPLAY_TAG_COMMENT(Subroutine_Cmn_IsCorrectBlock, "Subroutine.Cmn.IsCorrectBlock", "Common Is Correct Block");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(Subroutine_Cmn_HitCollision, "Subroutine.Cmn.HitCollision", "Common Hit Collision");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(Subroutine_Cmn_OnBlock, "Subroutine.Cmn.OnBlock", "Common On Block");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(Subroutine_Cmn_OnHit, "Subroutine.Cmn.OnHit", "Common On Hit");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(Subroutine_Cmn_OnCounterHit, "Subroutine.Cmn.OnCounterHit", "Common On Counter Hit");
UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cel_Parry, "Cel.Parry", "3rd Strike parry pose, held for the parry freeze (a character's own Collision Data can map it to its own animation)"); // Madrone change

FOnNightSkyDamageTaken APlayerObject::OnDamageTaken; // Madrone change

APlayerObject::APlayerObject()
{
	PrimaryStateMachine.Parent = this;
	MiscFlags = MISC_PushCollisionActive | MISC_WallCollisionActive | MISC_FloorCollisionActive;
	CancelFlags = CNC_EnableKaraCancel | CNC_ChainCancelEnabled | CNC_EnableReverseBeat;
	PlayerFlags = PLF_DefaultLandingAction;
	FWalkSpeed = 7800;
	BWalkSpeed = 4800;
	FDashInitSpeed = 13000;
	FDashAccel = 600;
	FDashFriction = 95;
	FDashMaxSpeed = 38500;
	BDashSpeed = 14000;
	BDashHeight = 5200;
	BDashGravity = 700;
	JumpHeight = 35000;
	FJumpSpeed = 7900;
	BJumpSpeed = 5200;
	JumpGravity = 1900;
	SuperJumpHeight = 43700;
	FSuperJumpSpeed = 7900;
	BSuperJumpSpeed = 5200;
	SuperJumpGravity = 1900;
	AirDashMinimumHeight = 105000;
	FAirDashSpeed = 30000;
	BAirDashSpeed = 24500;
	FAirDashTime = 20;
	BAirDashTime = 12;
	FAirDashNoAttackTime = 5;
	BAirDashNoAttackTime = 5;
	AirJumpCount = 1;
	AirDashCount = 1;
	Stance = ACT_Standing;
	StandPushWidth = 110000;
	StandPushHeight = 240000;
	CrouchPushWidth = 120000;
	CrouchPushHeight = 180000;
	AirPushWidth = 100000;
	AirPushHeight = 275000;
	AirPushHeightLow = -135000;
	IsPlayer = true;
	IsActive = true;
	MaxHealth = 10000;
	ForwardWalkMeterGain = 12;
	ForwardJumpMeterGain = 10;
	ForwardDashMeterGain = 25;
	ForwardAirDashMeterGain = 25;
	PushWidth = StandPushWidth;
	PushHeight = StandPushHeight;
	PushHeightLow = 0;
	AttackFlags = 0;
	for (bool& Visible : ComponentVisible)
		Visible = true;

	PrimaryStateMachine.bPrimary = true;
	PrimaryStateMachine.StateMachineName = StateMachine_Primary;
	std::fill_n(StoredInputBuffer.InputBufferInternal, InputBufferSize, INP_Neutral);
}

void APlayerObject::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const FLinkedActorContainer& Container : StoredLinkActors)
	{
		if (IsValid(Container.StoredActor)) Container.StoredActor->Destroy();
	}
	StoredLinkActors.Empty();
	Super::EndPlay(EndPlayReason);
}

void APlayerObject::BeginPlay()
{
	Super::BeginPlay();

	if (CommonLinkActorData != nullptr)
	{
		for (FLinkActorStruct LinkedActorStruct : CommonLinkActorData->LinkedActorStructs)
		{
			for (int i = 0; i < LinkedActorStruct.MaxInstances; i++)
			{
				auto Actor = GetWorld()->SpawnActor<ALinkActor>(LinkedActorStruct.ActorClass);
				Actor->SetActorHiddenInGame(true);
				FLinkedActorContainer Container{Actor, LinkedActorStruct.Name, StoredLinkActors.Num(), false};
				StoredLinkActors.Add(Container);
			}
		}
	}

	if (LinkActorData != nullptr)
	{
		for (FLinkActorStruct LinkedActorStruct : LinkActorData->LinkedActorStructs)
		{
			for (int i = 0; i < LinkedActorStruct.MaxInstances; i++)
			{
				auto Actor = GetWorld()->SpawnActor<ALinkActor>(LinkedActorStruct.ActorClass);
				Actor->SetActorHiddenInGame(true);
				FLinkedActorContainer Container{Actor, LinkedActorStruct.Name, StoredLinkActors.Num(), false};
				StoredLinkActors.Add(Container);
			}
		}
	}

	InitPlayer();
	
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (const auto& Component : Components)
	{
		Component->AddTickPrerequisiteActor(this);
	}
}

void APlayerObject::HandleLanding()
{
	if (PosY <= GroundHeight && PrevPosY > GroundHeight) // trigger landing
	{
		PrevPosY = PosY;
		CurrentAirJumpCount = AirJumpCount;
		CurrentAirDashCount = AirDashCount;
		SpeedX = 0;
		if (PlayerFlags & PLF_DefaultLandingAction && PrimaryStateMachine.CurrentState->StateType !=
			EStateType::Hitstun)
		{
			JumpToStatePrimary(State_Universal_JumpLanding);
		}
		SetStance(ACT_Standing);
		TriggerEvent(EVT_Landing, StateMachine_Primary);
		CallSubroutine(Subroutine_Cmn_OnLanding);
		CallSubroutine(Subroutine_OnLanding);
		CreateCommonParticle(Particle_JumpSmoke_Land, POS_Player);
		if (PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun) PlayCommonSound(Sound_Land);
		BufferedStateName = FGameplayTag::EmptyTag;
	}
}

uint32 APlayerObject::FlipInput(uint32 Input)
{
	const unsigned int Bit1 = Input >> 2 & 1;
	const unsigned int Bit2 = Input >> 3 & 1;
	unsigned int x = Bit1 ^ Bit2;

	x = x << 2 | x << 3;

	return Input ^ x;
}

void APlayerObject::InitPlayer()
{
	Player = this;
	CurrentHealth = MaxHealth;
	EnableFlip(true);

	EmptyStateMachine();
	
	if (!CharaStateData) return;
	
	for (auto StateClass : CharaStateData->StateArray)
	{
		if (!IsValid(StateClass)) continue;
		auto State = NewObject<UState>(this, StateClass);
		AddState(State->Name, State, StateMachine_Primary);
	}
	// Madrone change: a fighter with no assist state of its own can still be called in by its benched teammate's player
	// (shared co-op fights): the generic team assist.
	{
		static const FGameplayTag AssistTag = FGameplayTag::RequestGameplayTag(TEXT("State.Universal.Assist"), false);
		if (AssistTag.IsValid() && !PrimaryStateMachine.StateNames.Contains(AssistTag))
		{
			UTeamAssistState* TeamAssist = NewObject<UTeamAssistState>(this);
			TeamAssist->Name = AssistTag;
			AddState(AssistTag, TeamAssist, StateMachine_Primary);
		}
	}
	// Madrone change: every fighter can start round 1 finishing an overworld animation (UCarryOverState).
	if (!PrimaryStateMachine.StateNames.Contains(State_Universal_CarryOver))
	{
		UCarryOverState* CarryOver = NewObject<UCarryOverState>(this);
		AddState(State_Universal_CarryOver, CarryOver, StateMachine_Primary);
	}
	for (auto SubStatePair : SubStateData)
	{
		for (auto StateClass : SubStatePair.Value->StateArray)
		{
			if (!IsValid(StateClass)) continue;
			auto State = NewObject<UState>(this, StateClass);
			AddState(State->Name, State, SubStatePair.Key);
		}
	}
	if (IsValid(CommonSubroutineData))
	{
		for (auto SubroutineClass : CommonSubroutineData->SubroutineArray)
		{
			if (!IsValid(SubroutineClass)) continue;
			
			if (Cast<USubroutine>(SubroutineClass->GetSuperClass()->GetDefaultObject())->Name != FGameplayTag::EmptyTag)
			{
				UE_LOGFMT(LogTemp, Error, "Subroutine class '{0}' inherits from non-generic subroutine '{1}'!", 
					SubroutineClass->GetName(), SubroutineClass->GetSuperClass()->GetName());
			}
			
			auto Subroutine = NewObject<USubroutine>(this, SubroutineClass);
			AddSubroutine(Subroutine->Name, Subroutine, true);
		}
	}
	if (IsValid(CharaSubroutineData))
	{
		for (auto SubroutineClass : CharaSubroutineData->SubroutineArray)
		{
			if (!IsValid(SubroutineClass)) continue;
			
			if (Cast<USubroutine>(SubroutineClass->GetSuperClass()->GetDefaultObject())->Name != FGameplayTag::EmptyTag)
			{
				UE_LOGFMT(LogTemp, Error, "Subroutine class '{0}' inherits from non-generic subroutine '{1}'!", 
					SubroutineClass->GetName(), SubroutineClass->GetSuperClass()->GetName());
			}

			auto Subroutine = NewObject<USubroutine>(this, SubroutineClass);
			AddSubroutine(Subroutine->Name, Subroutine, false);
		}
	}
	if (IsValid(CommonObjectStateData))
	{
		for (auto StateClass : CommonObjectStateData->StateArray)
		{
			if (!IsValid(StateClass)) continue;

			for (int i = 0; i < StateClass.GetDefaultObject()->MaxInstances; i++)
			{
				auto State = NewObject<UState>(this, StateClass);
				AddObjectState(State->Name, State, true);
			}
		}
	}
	if (IsValid(ObjectStateData))
	{
		for (auto StateClass : ObjectStateData->StateArray)
		{
			if (!IsValid(StateClass)) continue;

			for (int i = 0; i < StateClass.GetDefaultObject()->MaxInstances; i++)
			{
				auto State = NewObject<UState>(this, StateClass);
				AddObjectState(State->Name, State, false);
			}
		}
	}
}

void APlayerObject::HandleStateMachine(bool Buffer, FStateMachine& StateMachine)
{
	BufferedStateName = FGameplayTag::EmptyTag;
	for (int i = StateMachine.States.Num() - 1; i >= 0; i--)
	{
		if (CanEnterState(StateMachine.States[i], StateMachine.StateMachineName))
		{
			if (HandleAutoCombo(i, StateMachine)) return;
			if (HandleStateInputs(i, Buffer, StateMachine))
			{
				bIsAutoCombo = false;
				return;
			}
		}
		else
		{
			PlayerFlags &= ~PLF_DidKaraCancel;
		}
	}
}

bool APlayerObject::HandleAutoCombo(int32 StateIndex, FStateMachine& StateMachine)
{
	if (!FindAutoComboCancelOption(StateMachine.States[StateIndex]->Name, StateMachine)) return false;

	bool AutoComboSuccess = false;
	for (int i = 0; i < 8; i++)
	{
		const auto AutoComboCancel = AutoComboCancels[i];
		if (AutoComboCancel != StateIndex) continue;

		EInputFlags Button;
		switch (i)
		{
		case 0:
			Button = INP_A;
			break;
		case 1:
			Button = INP_A;
			break;
		case 2:
			Button = INP_A;
			break;
		case 3:
			Button = INP_A;
			break;
		case 4:
			Button = INP_A;
			break;
		case 5:
			Button = INP_A;
			break;
		case 6:
			Button = INP_A;
			break;
		case 7:
			Button = INP_A;
			break;
		default:
			Button = INP_A;
			break;
		}

		FInputCondition AutoComboCondition;
		AutoComboCondition.Sequence.Add(FInputBitmask(Button));
		AutoComboCondition.Sequence.Last().Lenience = 0;
		AutoComboCondition.Method = EInputMethod::PositiveEdge;

		if (CheckInput(AutoComboCondition))
		{
			AutoComboSuccess = true;
			break;
		}
	}

	if (!AutoComboSuccess) return false;

	bIsAutoCombo = HandleStateTransition(StateIndex, true, StateMachine);
	return bIsAutoCombo;
}

bool APlayerObject::HandleStateInputs(int32 StateIndex, bool Buffer, FStateMachine& StateMachine)
{
	for (FInputConditionList& List : StateMachine.States[StateIndex]->InputConditionLists)
	{
		for (int v = 0; v < List.InputConditions.Num(); v++) //iterate over input conditions
		{
			//check input condition against input buffer, if not met break.
			if (!StoredInputBuffer.CheckInputCondition(List.InputConditions[v]))
			{
				break;
			}
			if (v == List.InputConditions.Num() - 1) //have all conditions been met?
			{
				return HandleStateTransition(StateIndex, Buffer, StateMachine, List.bSimpleInput);
			}
		}
		if (List.InputConditions.Num() == 0) //if no input conditions, set state
		{
			return HandleStateTransition(StateIndex, Buffer, StateMachine);
		}
	}
	return false;
}

bool APlayerObject::HandleStateTransition(int32 StateIndex, bool Buffer, FStateMachine& StateMachine, bool bSimple)
{
	// Madrone change: remember whether the state comes from a simple input (damage reduction), through the buffer too.
	struct FSimpleScope
	{
		bool& Flag;
		FSimpleScope(bool& InFlag, const bool bValue) : Flag(InFlag) { Flag = bValue; }
		~FSimpleScope() { Flag = false; }
	} SimpleScope(bEnteringSimpleInput, bSimple);
	if (FindChainCancelOption(StateMachine.States[StateIndex]->Name, StateMachine)
		|| FindAutoComboCancelOption(StateMachine.States[StateIndex]->Name, StateMachine)
		|| FindWhiffCancelOption(StateMachine.States[StateIndex]->Name, StateMachine)
		|| CancelFlags & CNC_CancelIntoSelf
		|| FindBaroqueCancelOption(StateMachine.States[StateIndex], StateMachine) ) //if cancel option, allow resetting state
	{
		// Madrone change: a Baroque Cancel's kind comes from what the fighter is doing as it's pressed.
		if (StateMachine.States[StateIndex]->StateType == EStateType::BaroqueCancel)
		{
			BaroqueCancelType = WorkOutBaroqueCancelType();
			BaroqueDrift = WorkOutBaroqueDrift(StateMachine.States[StateIndex]);
		}
		if (Buffer)
		{
			BufferedStateName = StateMachine.States[StateIndex]->Name;
			BufferedSimpleStateName = bSimple ? BufferedStateName : FGameplayTag::EmptyTag;
			return true; //don't try to enter another state
		}
		if (StateMachine.ForceSetState(StateMachine.States[StateIndex]->Name)) //if state set successful...
		{
			GotoLabelActive = false;
			switch (StateMachine.States[StateIndex]->EntryStance)
			{
			case EEntryStance::Standing:
				Stance = ACT_Standing;
				break;
			case EEntryStance::Crouching:
				Stance = ACT_Crouching;
				break;
			case EEntryStance::Jumping:
				Stance = ACT_Jumping;
				break;
			default:
				break;
			}
			return true; //don't try to enter another state
		}
	}
	else
	{
		if (Buffer)
		{
			BufferedStateName = StateMachine.States[StateIndex]->Name;
			BufferedSimpleStateName = bSimple ? BufferedStateName : FGameplayTag::EmptyTag;
			return true; //don't try to enter another state
		}
		if (StateMachine.SetState(StateMachine.States[StateIndex]->Name)) //if state set successful...
		{
			GotoLabelActive = false;
			switch (StateMachine.States[StateIndex]->EntryStance)
			{
			case EEntryStance::Standing:
				Stance = ACT_Standing;
				break;
			case EEntryStance::Crouching:
				Stance = ACT_Crouching;
				break;
			case EEntryStance::Jumping:
				Stance = ACT_Jumping;
				break;
			default:
				break;
			}
			return true; //don't try to enter another state
		}
	}
	return false; //state couldn't be entered
}

void APlayerObject::CallPostUpdateDebugBps()
{
	CallSubroutine(Subroutine_Cmn_PostUpdateDebug);
	CallSubroutine(Subroutine_PostUpdateDebug);
}

void APlayerObject::Update()
{
	// Madrone change: a team assist leaves once its move is over (back to a neutral state) or when it's knocked down.
	if (bTeamAssisting && PrimaryStateMachine.CurrentState)
	{
		const EStateType Type = PrimaryStateMachine.CurrentState->StateType;
		const bool bMoveOver = Type == EStateType::Standing || Type == EStateType::Crouching || Type == EStateType::ForwardWalk
			|| Type == EStateType::BackwardWalk || Type == EStateType::Hitstun || CurrentHealth <= 0;
		if (bMoveOver && Type != EStateType::Assist) EndTeamAssist();
	}
	if ((PlayerFlags & PLF_IsOnScreen) == 0)
	{
		if ((PlayerFlags & PLF_IsDead) == 0)
		{
			RecoverHealth(RecoverableHealthRecoverySpeed);
		}
		return CallPostUpdateDebugBps();
	}

	if ((Inputs & INP_Directions) == 0) //if no direction, set neutral input
		Inputs |= INP_Neutral;
	else
		Inputs = Inputs & ~INP_Neutral; //remove neutral input if directional input

	if ((Inputs & INP_Buttons) != StoredInputBuffer.InputBufferInternal[InputBufferSize - 1] >> 5)
	{
		IntroEndFlag = true;
		if (RoundWinTimer <= 0 || (bIsCpu && Enemy->IntroEndFlag))
		{
			RoundEndFlag = true;
		}
	}

	// Madrone change: Baroque Cancel slowdown. Half speed: every other frame the fighter stands still (no movement, state,
	// stun or timers), but what's pressed is kept for its next frame. Not hitstop: a 1-frame hitstop is counted down in
	// ABattleObject::Update before it stops anything, and its last frame skips the object's timers and flip.
	if (SlowdownTimer > 0)
	{
		SlowdownTimer--;
		if (SlowdownTimer == 0) bSlowdownPersistent = false;
		else if ((SlowdownTimer & 1) && Hitstop == 0 && !(PlayerFlags & PLF_IsThrowLock))
		{
			if (!bIsCpu) StoredInputBuffer.Update(Inputs, true);
			return CallPostUpdateDebugBps();
		}
	}

	Super::Update();
	CallSubroutine(Subroutine_Cmn_OnUpdate);
	CallSubroutine(Subroutine_OnUpdate);
	CallSubroutines(Witch_Subroutine_OnUpdate); // Madrone change: stacking per-frame hooks

	if (GameState->GameInstance->IsTraining)
	{
		if ((PlayerFlags & PLF_IsStunned) == 0)
		{
			CurrentHealth = MaxHealth;
			RecoverableHealth = 0;
		}
		if ((AttackFlags & ATK_IsAttacking) == 0 && ComboTimer <= 0)
		{
			GameState->BattleState.Meter[PlayerIndex] = GameState->BattleState.MaxMeter[PlayerIndex];
			for (int i = 0; i < GameState->BattleState.MaxGauge.Num(); i++)
			{
				if (PlayerIndex == 0) GameState->BattleState.GaugeP1[i] = GameState->BattleState.MaxGauge[i];
				else GameState->BattleState.GaugeP2[i] = GameState->BattleState.MaxGauge[i];
			}
		}
		if (PlayerIndex == 1 && !GameState->ControlsTrainingDummy()) // Madrone change: a training game state may drive it
		{
			if (CheckIsStunned())
				Inputs = INP_A;
			else
				Inputs = INP_Neutral;
		}
	}

	// Madrone change: with the free-move countdown the inputs stay live and GetEnableFlags removes the attacks instead.
	if (GameState->BattleState.TimeUntilRoundStart > 0 && !GameState->IsFreeMoveCountdown())
		Inputs = INP_Neutral;

	HandleFlipInput();
	UpdateJustDefendInput(); // Madrone change
	UpdateParryInput(); // Madrone change

	if (ComboCounter > 0)
		ComboTimer++;

	if (CurrentHealth <= 0 && (PlayerFlags & PLF_IsDead) == 0)
	{
		HandleBufferedState(PrimaryStateMachine);
		for (auto& StateMachine : SubStateMachines)
		{
			HandleBufferedState(StateMachine);
		}

		PlayerFlags |= PLF_IsDead;
		RecoverableHealth = 0;
		if (Enemy->CurrentHealth > 0)
		{
			if (IsMainPlayer())
			{
				if (!(PlayerFlags & PLF_DeathCamOverride) && AttackOwner)
				{
					if (ReceivedHitCommon.AttackLevel < 2)
					{
						AddCommonBattleObject(State_BattleObject_KO_S);
					}
					else if (ReceivedHitCommon.AttackLevel < 4)
					{
						AddCommonBattleObject(State_BattleObject_KO_M);
					}
					else
					{
						AddCommonBattleObject(State_BattleObject_KO_L);
					}
					Hitstop = 1;
					AttackOwner->Hitstop = 1;
				}
			}
		}
		if (Enemy->CurrentHealth == 0 && (Enemy->PlayerFlags & PLF_IsDead) == 0 && AttackOwner)
		{
			AddCommonBattleObject(State_BattleObject_KO_Draw);
			Hitstop = 1;
			AttackOwner->Hitstop = 1;
		}
		else if (!IsMainPlayer())
		{
			PlayerFlags &= ~PLF_IsOnScreen;
		}
	}

	if (Hitstop > 0)
	{
		if (PlayerFlags & PLF_IsStunned)
		{
			HandleBufferedState(PrimaryStateMachine);

			for (auto& StateMachine : SubStateMachines)
			{
				HandleBufferedState(StateMachine);
			}
		}
		GetBoxes();
		if (!bIsCpu) StoredInputBuffer.Update(Inputs, IsStopped());
		HandleStateMachine(true, PrimaryStateMachine); //handle state transitions
		for (auto& StateMachine : SubStateMachines)
		{
			HandleStateMachine(false, StateMachine);
		}
		return CallPostUpdateDebugBps();
	}

	if (PlayerFlags & PLF_IsThrowLock)
	{
		if (!bIsCpu) StoredInputBuffer.Update(Inputs, IsStopped());

		HandleStateMachine(true, PrimaryStateMachine); //handle state transitions
		PrimaryStateMachine.Update();

		for (auto& StateMachine : SubStateMachines)
		{
			HandleStateMachine(false, StateMachine);
			StateMachine.Update();
		}

		UpdateCel();

		if (ActionTime < ThrowTechTimer)
		{
			if (PrimaryStateMachine.GetStateIndex(State_Universal_Throw) != INDEX_NONE)
			{
				bool IsTech = true;
				if (!CanProximityThrow)
				{
					const auto ThrowState = PrimaryStateMachine.States[PrimaryStateMachine.GetStateIndex(
						State_Universal_Throw)];
					for (auto InputConditionList : ThrowState->InputConditionLists)
					{
						IsTech = true;
						for (auto InputCondition : InputConditionList.InputConditions)
						{
							if (!CheckInput(InputCondition))
							{
								IsTech = false;
								break;
							}
						}
						if (IsTech == true) break;
					}
				}
				else
				{
					FInputCondition Left;
					FInputBitmask BitmaskLeft;
					BitmaskLeft.InputFlag = INP_Left;
					BitmaskLeft.Lenience = 1;
					Left.Sequence.Add(BitmaskLeft);
					Left.Method = EInputMethod::Strict;
					FInputCondition Right;
					FInputBitmask BitmaskRight;
					BitmaskRight.InputFlag = INP_Right;
					BitmaskRight.Lenience = 1;
					Right.Sequence.Add(BitmaskRight);
					Right.Method = EInputMethod::Strict;
					if (!CheckInput(ProximityThrowInput) || (!CheckInput(Left) && !CheckInput(Right)))
					{
						IsTech = false;
					}
				}
				if (IsTech)
				{
					PlayerFlags &= ~PLF_IsThrowLock;
					FaceOpponent();
					if (Enemy->Stance != ACT_Jumping)
					{
						// GuardBreak is a hitstun state which means you need an attack owner. The enemy is likely in a throw state and
						// so doesn't have an attack owner, assign them one.
						Enemy->AttackOwner = this;
						JumpToStatePrimary(State_Universal_GuardBreakStand);
						Enemy->JumpToStatePrimary(State_Universal_GuardBreakStand);
						InitEventHandler(EVT_Update, "ThrowTech", 0, FGameplayTag::EmptyTag);
						Enemy->InitEventHandler(EVT_Update, "ThrowTech", 0, FGameplayTag::EmptyTag);
					}
					else
					{
						Enemy->AttackOwner = this;
						JumpToStatePrimary(State_Universal_GuardBreakAir);
						Enemy->JumpToStatePrimary(State_Universal_GuardBreakAir);
						InitEventHandler(EVT_Update, "ThrowTechAir", 0, FGameplayTag::EmptyTag);
						Enemy->InitEventHandler(EVT_Update, "ThrowTechAir", 0, FGameplayTag::EmptyTag);
					}
					ColPosX = (PosX + Enemy->PosX) / 2;
					ColPosY = (PosY + Enemy->PosY) / 2 + 250000;
					CreateCommonParticle(Particle_ThrowTech, POS_Col);
					return CallPostUpdateDebugBps();
				}
			}
		}
		// Throw lock branch is terminating, however throw animations can induce motion so we invoke move here.
		Move();
		ActionTime++;
		return CallPostUpdateDebugBps();
	}

	//reset moves used in combo if not currently doing combo 
	if (PrimaryStateMachine.CurrentState->StateType != EStateType::NormalAttack
		&& PrimaryStateMachine.CurrentState->StateType != EStateType::SpecialAttack
		&& PrimaryStateMachine.CurrentState->StateType != EStateType::SuperAttack)
	{
		MovesUsedInCombo.Empty();
	}

	if (!(AttackFlags & ATK_IsAttacking)) //enable kara cancel when not attacking
		CancelFlags |= CNC_EnableKaraCancel;

	if (StrikeInvulnerableTimer > 0)
		StrikeInvulnerableTimer--;
	if (BaroqueRelockTimer > 0) // Madrone change: Baroque Cancel
		BaroqueRelockTimer--;
	if (ThrowInvulnerableTimer > 0)
		ThrowInvulnerableTimer--;
	if (ThrowResistTimer > 0)
		ThrowResistTimer--;

	if (MeterCooldownTimer > 0)
		MeterCooldownTimer--;

	if (!bIsCpu)
	{
		if (IsMainPlayer() && ((PlayerFlags & PLF_RoundWinInputLock) == 0
			|| GameState->BattleState.BattleFormat == EBattleFormat::Tag))
		{
			StoredInputBuffer.Update(Inputs, IsStopped());
		}
		else StoredInputBuffer.Update(INP_Neutral, IsStopped());
	}

	if (AirDashTimer == 1)
	{
		CallSubroutine(Subroutine_Cmn_AnyCancel_Air);
		SpeedX /= 2;
	}
	if (AirDashTimer > 0)
	{
		AirDashTimer--;
	}

	if (AirDashNoAttackTime > 0)
		AirDashNoAttackTime--;
	if (AirDashNoAttackTime == 1)
		EnableAttacks();

	if (PrimaryStateMachine.CurrentState->StateType == EStateType::Hitstun)
	{
		if (GetCurrentStateName(StateMachine_Primary) == State_Universal_FaceDownBounce
			|| GetCurrentStateName(StateMachine_Primary) == State_Universal_FaceUpBounce)
		{
			if (ReceivedHit.GroundBounce.GroundBounceCount > 0 && ActionTime == 3)
			{
				HandleGroundBounce();
				return;
			}
		}
	}

	if (StunTime <= 0 && !(PlayerFlags & PLF_IsDead) && CheckIsStunned())
	{
		if (PrimaryStateMachine.CurrentState->StateType == EStateType::Blockstun)
		{
			if (Stance == ACT_Standing)
			{
				JumpToStatePrimary(State_Universal_StandBlockEnd);
			}
			else if (Stance == ACT_Crouching)
			{
				JumpToStatePrimary(State_Universal_CrouchBlockEnd);
			}
			else
			{
				JumpToStatePrimary(State_Universal_AirBlockEnd);
			}
		}
		// Madrone change: on a battle floor that follows the ground, a fighter pushed down a slope in a ground hitstun is
		// lifted and landed again by the floor most frames, so its previous height is rarely the ground's. Hitstun then
		// ended "in the air": it stayed in hitstun with tech enabled, and a CPU ground-teched while standing.
		else if (PosY == GroundHeight
			&& (PrevPosY == GroundHeight || (GameState && GameState->HasBattleFloor() && Stance != ACT_Jumping))
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_Crumple
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceDownBounce
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceUpBounce
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceDownLoop 
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceUpLoop
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceDownWakeUp 
			&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FaceUpWakeUp
		&& !(PlayerFlags & PLF_IsKnockedDown))
		{
			if (Stance == ACT_Crouching)
			{
				JumpToStatePrimary(State_Universal_Crouch);
			}
			else
			{
				JumpToStatePrimary(State_Universal_Stand);
			}
		}
		else
		{
			if ((PlayerFlags & PLF_IsDead) == 0)
			{
				if ((PlayerFlags & PLF_IsKnockedDown) == 0)
					EnableState(ENB_Tech, StateMachine_Primary);
				else if ((PlayerFlags & PLF_IsHardKnockedDown) == 0 && ActionTime == 4)
				{
					EnableState(ENB_Tech, StateMachine_Primary);
				}
			}
		}
	}
	if (StunTime > 0)
		StunTime--;

	if (PlayerFlags & PLF_TouchingWall && Enemy->PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun &&
		Pushback != 0)
	{
		if (IsValid(AttackOwner) && AttackOwner->IsPlayer && AttackOwner->Player->Stance != EActionStance::ACT_Jumping)
			AttackOwner->Pushback = Pushback;
		Pushback = 0;
	}

	if (PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun)
	{
		PlayerFlags &= ~PLF_IsKnockedDown;
	}

	if (PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun
		&& PrimaryStateMachine.CurrentState->StateType != EStateType::Blockstun)
	{
		if (Enemy->PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun
			&& Enemy->PrimaryStateMachine.CurrentState->StateType != EStateType::Blockstun)
			Pushback = 0;
	}

	if ((GetCurrentStateName(StateMachine_Primary) == State_Universal_FaceDownLoop ||
			GetCurrentStateName(StateMachine_Primary) == State_Universal_FaceUpLoop)
		&& ActionTime >= ReceivedHit.KnockdownTime && (PlayerFlags & PLF_IsDead) == 0)
	{
		HandleEndCombo();
		if (PrimaryStateMachine.CurrentState->Name == State_Universal_FaceDownLoop)
			JumpToStatePrimary(State_Universal_FaceDownWakeUp);
		else if (PrimaryStateMachine.CurrentState->Name == State_Universal_FaceUpLoop)
			JumpToStatePrimary(State_Universal_FaceUpWakeUp);
		PlayerFlags &= ~PLF_IsKnockedDown;
		DisableState(ENB_Tech, StateMachine_Primary);
	}

	if (PlayerFlags & PLF_IsDead)
		DisableState(ENB_Tech, StateMachine_Primary);

	HandleProximityBlock();
	InstantBlockLockoutTimer--;

	if (Stance == ACT_Standing) //set pushbox values based on stance
	{
		PushWidth = StandPushWidth;
		PushHeight = StandPushHeight;
		PushHeightLow = 0;
	}
	else if (Stance == ACT_Crouching)
	{
		PushWidth = CrouchPushWidth;
		PushHeight = CrouchPushHeight;
		PushHeightLow = 0;
	}
	else if (Stance == ACT_Jumping)
	{
		PushWidth = AirPushWidth;
		PushHeight = AirPushHeight;
		PushHeightLow = AirPushHeightLow;
	}
	
	HandleLanding();
	Move();
	HandleLanding();
		
	GameState->SetScreenBounds();

	HandleBufferedState(PrimaryStateMachine);
	HandleStateMachine(true, PrimaryStateMachine);
	for (auto& StateMachine : SubStateMachines)
	{
		HandleBufferedState(StateMachine);
		HandleStateMachine(false, StateMachine);
	}
	
	Player->PrimaryStateMachine.Update();
	for (auto& StateMachine : SubStateMachines)
	{
		StateMachine.Update();
	}

	TriggerEvent(EVT_Update, StateMachine_Primary);
	
	UpdateCel();

	for (auto& Gauge : ExtraGauges)
	{
		Gauge.Value = FMath::Clamp(Gauge.Value, 0, Gauge.MaxValue);
	}

	if (PrimaryStateMachine.CurrentState->StateType == EStateType::Hitstun && ReceivedHit.WallBounce.WallBounceCount > 0
		&& PosY > GroundHeight)
		HandleWallBounce();

	if (PosY > GroundHeight) //set jumping if above ground
		Stance = ACT_Jumping;
	
	GetBoxes();

	HandleThrowCollision();
	
	if (CurrentHealth > MaxHealth) CurrentHealth = MaxHealth;

	ActionTime++;
	CallPostUpdateDebugBps();
}

void APlayerObject::UpdateNotBattle()
{
	Player->PrimaryStateMachine.Update();

	UpdateCel();
	GetBoxes();

	UpdateVisuals();
	UpdateVisualsNoRollback();
}

void APlayerObject::EditorUpdate_Implementation()
{
	Player = this;

	GetBoxes();
	UpdateVisuals();
	UpdateVisualsNoRollback();
}

void APlayerObject::HandleHitAction(EHitAction HACT)
{
	int32 FinalHitstop = ReceivedHit.Hitstop + ReceivedHit.EnemyHitstopModifier;

	Hitstop = FinalHitstop;

	// Madrone change: a hit that knocks a grounded fighter into the air (a launcher) plays Sound.Hit.Launch from the common
	// sound data, on top of the hit's own sound. Same grounded test as the callers use to pick the ground hit action.
	if (PosY == GroundHeight && !(PlayerFlags & PLF_IsKnockedDown)
		&& (HACT == HACT_AirNormal || HACT == HACT_AirFaceUp || HACT == HACT_AirVertical || HACT == HACT_AirFaceDown))
	{
		PlayCommonSound(Sound_Hit_Launch);
	}

	int32 Proration = ReceivedHit.ForcedProration;
	if (Enemy->ComboCounter == 0)
		Proration *= ReceivedHit.InitialProration;
	else
		Proration *= 100;
	if (Enemy->ComboCounter == 0)
		TotalProration = 10000;
	Proration = Proration * TotalProration / 10000;

	if ((AttackFlags & ATK_ProrateOnce) == 0 || (AttackFlags & ATK_ProrateOnce && Enemy->ComboCounter == 0))
		TotalProration = Proration;
	else
		Proration = TotalProration;

	Enemy->ComboCounter++;

	if (ReceivedHitCommon.DeathCamOverride)
		PlayerFlags |= PLF_DeathCamOverride;

	else
		PlayerFlags &= ~PLF_DeathCamOverride;

	if (PlayerFlags & PLF_IsKnockedDown)
	{
		if (PosY <= GroundHeight)
			PosY = GroundHeight + 1;

		if (!(AttackOwner->AttackFlags & ATK_IgnoreOTG))
			OTGCount++;
		PlayerFlags &= ~PLF_IsKnockedDown;
	}
	else if (PlayerFlags & PLF_IsDead && PosY <= GroundHeight)
	{
		PosY = GroundHeight + 1;
	}

	int FinalDamage;
	if (Enemy->ComboCounter == 1)
		FinalDamage = ReceivedHit.Damage;
	else
		FinalDamage = ReceivedHit.Damage * Proration * Enemy->ComboRate / 10000 / 100;

	if (FinalDamage < ReceivedHit.MinimumDamagePercent * ReceivedHit.Damage / 100)
		FinalDamage = ReceivedHit.Damage * ReceivedHit.MinimumDamagePercent / 100;

	if (MaxOTGCount >= 0 && OTGCount > MaxOTGCount && !(AttackOwner->AttackFlags & ATK_IgnoreOTG))
		FinalDamage = FinalDamage * OtgProration / 100;

	CurrentHealth -= FinalDamage;
	if (FinalDamage > 0 && !GameState->IsResimulating()) OnDamageTaken.Broadcast(this, AttackOwner, FinalDamage); // Madrone change
	
	//Nick change
	if (PlayerFlags & PLF_ReceivedCounterHit)
	{
		GameState->BattleHudActor->TopWidget->PlayTookDamageAnim(!TeamIndex);
	}

	if (CurrentHealth > 0)
	{
		if (IsMainPlayer())
		{
			RecoverableHealth += FinalDamage * ReceivedHit.RecoverableDamagePercent / 100;
		}
		else
		{
			RecoverableHealth += FinalDamage;
		}
	}
	else
	{
		if (!(PlayerFlags & PLF_IsDead))
		{
			Enemy->TriggerEvent(EVT_Kill, StateMachine_Primary);
			if (IsMainPlayer())
			{
				Enemy->TriggerEvent(EVT_KillMainPlayer, StateMachine_Primary);
			}
			else
			{
				if (PlayerIndex == 0)
				{
					GameState->BattleState.P2RoundsWon++;
				}
				else
				{
					GameState->BattleState.P1RoundsWon++;
				}
			}
		}
	}

	if (GameState->GameInstance->IsTraining && CurrentHealth < 1)
		CurrentHealth = 1;

	AddMeter(FinalDamage * MeterPercentOnReceiveHit / 100);
	Enemy->AddMeter(FinalDamage * Enemy->MeterPercentOnHit / 100);

	EnableCancelIntoSelf(true);

	switch (ReceivedHit.Position.Type)
	{
	case HPT_Rel:
		{
			PosX = Enemy->PosX;
			PosY = Enemy->PosY;
			Direction = Enemy->Direction == DIR_Right ? DIR_Left : DIR_Right;
			if (PlayerFlags & PLF_TouchingWall)
			{
				Enemy->AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			else
			{
				AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			PosY += ReceivedHit.Position.PosY;
			if (PosY < GroundHeight)
				PosY = GroundHeight;
		}
		break;
	case HPT_Abs:
		{
			PosX = ReceivedHit.Position.PosX;
			PosY = ReceivedHit.Position.PosY;
		}
		break;
	case HPT_Add:
		{
			if (PlayerFlags & PLF_TouchingWall)
			{
				Enemy->AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			else
			{
				AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			PosY += ReceivedHit.Position.PosY;
			if (PosY < GroundHeight)
				PosY = GroundHeight;
		}
		break;
	default:
		break;
	}

	for (int i = GameState->Players.Num(); i < GameState->BattleState.ActiveObjectCount; i++)
	{
		if (GameState->SortedObjects[i]->Player == this && GameState->SortedObjects[i]->MiscFlags &
			MISC_DeactivateOnReceiveHit)
			GameState->SortedObjects[i]->DeactivateObject();
	}
	if (CurrentHealth <= 0)
	{
		CurrentHealth = 0;
		
		if (ReceivedHit.CustomHitAction != FGameplayTag::EmptyTag)
		{
			BufferedStateName = ReceivedHit.CustomHitAction;
		}
		else if (PosY <= GroundHeight && !(PlayerFlags & PLF_IsKnockedDown))
		{
			if (HACT == HACT_AirVertical)
				BufferedStateName = State_Universal_Launch_V;
			else if (HACT == HACT_AirFaceDown)
				BufferedStateName = State_Universal_Launch_F;
			else if (HACT == HACT_Blowback)
				BufferedStateName = State_Universal_Blowback;
			else if (HACT == HACT_Tailspin)
				BufferedStateName = State_Universal_Tailspin;
			else if (HACT == HACT_Custom)
			{
				BufferedStateName = ReceivedHit.CustomHitAction;
			}
			else if (!(PlayerFlags & PLF_IsDead))
			{
				BufferedStateName = State_Universal_Crumple;
			}
			else
			{
				BufferedStateName = State_Universal_Launch_B;
			}
		}
		else
		{
			if (PosY <= GroundHeight)
				PosY = GroundHeight + 1;
			if (HACT == HACT_AirFaceUp || HACT == HACT_AirNormal)
				BufferedStateName = State_Universal_Launch_B;
			else if (HACT == HACT_AirVertical)
				BufferedStateName = State_Universal_Launch_V;
			else if (HACT == HACT_AirFaceDown)
				BufferedStateName = State_Universal_Launch_F;
			else if (HACT == HACT_Blowback)
				BufferedStateName = State_Universal_Blowback;
			else if (HACT == HACT_Tailspin)
				BufferedStateName = State_Universal_Tailspin;
			else if (HACT == HACT_Custom)
				BufferedStateName = ReceivedHit.CustomHitAction;
			else
				BufferedStateName = State_Universal_Launch_B;
		}
		return;
	}
	if (bLimitCrumple && bCrumpled && HACT == HACT_Crumple)
	{
		HACT = HACT_AirNormal;
	}
	switch (HACT)
	{
	case HACT_GroundNormal:
		switch (Stance)
		{
		case ACT_Standing:
		default:
			if (ReceivedHitCommon.AttackLevel == 0)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_0);
			else if (ReceivedHitCommon.AttackLevel == 1)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_1);
			else if (ReceivedHitCommon.AttackLevel == 2)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_2);
			else if (ReceivedHitCommon.AttackLevel == 3)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_3);
			else if (ReceivedHitCommon.AttackLevel == 4)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_4);
			else if (ReceivedHitCommon.AttackLevel == 5)
				BufferedStateName = FGameplayTag(State_Universal_Hitstun_5);
			break;
		case ACT_Crouching:
			if (ReceivedHitCommon.AttackLevel == 0)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_0);
			else if (ReceivedHitCommon.AttackLevel == 1)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_1);
			else if (ReceivedHitCommon.AttackLevel == 2)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_2);
			else if (ReceivedHitCommon.AttackLevel == 3)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_3);
			else if (ReceivedHitCommon.AttackLevel == 4)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_4);
			else if (ReceivedHitCommon.AttackLevel == 5)
				BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_5);
			StunTime += 1;
			StunTimeMax += 1;
		}
		break;
	case HACT_Crumple:
		BufferedStateName = FGameplayTag(State_Universal_Crumple);
		break;
	case HACT_ForceCrouch:
		Stance = ACT_Crouching;
		if (ReceivedHitCommon.AttackLevel == 0)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_0);
		else if (ReceivedHitCommon.AttackLevel == 1)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_1);
		else if (ReceivedHitCommon.AttackLevel == 2)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_2);
		else if (ReceivedHitCommon.AttackLevel == 3)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_3);
		else if (ReceivedHitCommon.AttackLevel == 4)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_4);
		else if (ReceivedHitCommon.AttackLevel == 5)
			BufferedStateName = FGameplayTag(State_Universal_CrouchHitstun_5);
		StunTime += 1;
		StunTimeMax += 1;
		break;
	case HACT_ForceStand:
		Stance = ACT_Standing;
		if (ReceivedHitCommon.AttackLevel == 0)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_0);
		else if (ReceivedHitCommon.AttackLevel == 1)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_1);
		else if (ReceivedHitCommon.AttackLevel == 2)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_2);
		else if (ReceivedHitCommon.AttackLevel == 3)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_3);
		else if (ReceivedHitCommon.AttackLevel == 4)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_4);
		else if (ReceivedHitCommon.AttackLevel == 5)
			BufferedStateName = FGameplayTag(State_Universal_Hitstun_5);
		break;
	case HACT_GuardBreakCrouch:
		BufferedStateName = State_Universal_GuardBreakCrouch;
		break;
	case HACT_GuardBreakStand:
		BufferedStateName = State_Universal_GuardBreakStand;
		break;
	case HACT_AirNormal:
	case HACT_AirFaceUp:
		BufferedStateName = State_Universal_Launch_B;
		break;
	case HACT_AirVertical:
		BufferedStateName = State_Universal_Launch_V;
		break;
	case HACT_AirFaceDown:
		BufferedStateName = State_Universal_Launch_F;
		break;
	case HACT_Blowback:
		BufferedStateName = State_Universal_Blowback;
		break;
	case HACT_Tailspin:
		BufferedStateName = State_Universal_Tailspin;
		break;
	case HACT_FloatingCrumple:
		if (ReceivedHit.FloatingCrumpleType == FLT_Body)
			BufferedStateName = State_Universal_FloatingCrumpleBody;
		else
			BufferedStateName = State_Universal_FloatingCrumpleHead;
		break;
	case HACT_Custom:
		BufferedStateName = ReceivedHit.CustomHitAction;
	case HACT_None: break;
	default: ;
	}
	// Madrone change: the shared fighters ship hitstun states for levels 0-4 only. A level 5 hit (Nick's Bed Slam) on a
	// fighter without State.Universal.Hitstun(.Crouch).5 uses its level 4 reaction instead of finding no state.
	if (BufferedStateName == State_Universal_Hitstun_5 && !PrimaryStateMachine.StateNames.Contains(State_Universal_Hitstun_5))
		BufferedStateName = State_Universal_Hitstun_4;
	else if (BufferedStateName == State_Universal_CrouchHitstun_5 && !PrimaryStateMachine.StateNames.Contains(State_Universal_CrouchHitstun_5))
		BufferedStateName = State_Universal_CrouchHitstun_4;
	DisableAll(StateMachine_Primary);
}

void APlayerObject::SetHitValuesOverTime()
{
	if (PrimaryStateMachine.CurrentState->StateType == EStateType::Hitstun && PosY > GroundHeight
		&& GetCurrentStateName(StateMachine_Primary) != State_Universal_FloatingCrumpleBody && GetCurrentStateName(
			StateMachine_Primary) !=
		State_Universal_FloatingCrumpleHead)
	{
		const int32 CurrentStunTime = StunTimeMax - StunTime;
		if (ReceivedHit.AirPushbackXOverTime.BeginFrame <= CurrentStunTime
			&& ReceivedHit.AirPushbackXOverTime.EndFrame > CurrentStunTime)
		{
			SpeedX = SpeedX * ReceivedHit.AirPushbackXOverTime.Value / 100;
		}
		if (ReceivedHit.AirPushbackYOverTime.BeginFrame <= CurrentStunTime
			&& ReceivedHit.AirPushbackYOverTime.EndFrame > CurrentStunTime
			&& SpeedY > 0)
		{
			SpeedY = SpeedY * ReceivedHit.AirPushbackYOverTime.Value / 100;
		}
		if (ReceivedHit.GravityOverTime.BeginFrame <= CurrentStunTime
			&& ReceivedHit.GravityOverTime.EndFrame > CurrentStunTime)
		{
			Gravity += ReceivedHit.GravityOverTime.Value;
		}
	}
}

void APlayerObject::SetHitValues(bool bCustomAir)
{
	if (!GameState) return;
	if (!Enemy->CheckIsStunned() && Enemy == AttackOwner)
		GameState->SetDrawPriorityFront(Enemy);

	DamageColor = ReceivedHitCommon.DamageColor;
	DamageColor2 = ReceivedHitCommon.DamageColor2;
	
	int32 FinalHitPushbackX;
	int32 FinalAirHitPushbackX;
	int32 FinalAirHitPushbackY;
	int32 FinalGravity;

	if (!(AttackOwner->AttackFlags & ATK_IgnorePushbackScaling))
	{
		FinalHitPushbackX = ReceivedHit.GroundPushbackX + MovesUsedInCombo.Num() * 500;
		FinalAirHitPushbackX = ReceivedHit.AirPushbackX + MovesUsedInCombo.Num() * 150;
		FinalAirHitPushbackY = ReceivedHit.AirPushbackY - MovesUsedInCombo.Num() * 150;
		FinalGravity = ReceivedHit.Gravity + MovesUsedInCombo.Num() * 10;
	}
	else
	{
		FinalHitPushbackX = ReceivedHit.GroundPushbackX;
		FinalAirHitPushbackX = ReceivedHit.AirPushbackX;
		FinalAirHitPushbackY = ReceivedHit.AirPushbackY;
		FinalGravity = ReceivedHit.Gravity;
	}

	EHitAction HACT;

	if (PosY == GroundHeight && !(PlayerFlags & PLF_IsKnockedDown))
		HACT = ReceivedHit.GroundHitAction;
	else
		HACT = ReceivedHit.AirHitAction;

	Pushback = -FinalHitPushbackX;

	switch (ReceivedHit.Position.Type)
	{
	case HPT_RelNextFrame:
		{
			PosX = Enemy->PosX;
			PosY = Enemy->PosY;
			Direction = Enemy->Direction == DIR_Right ? DIR_Left : DIR_Right;
			if (PlayerFlags & PLF_TouchingWall)
			{
				Enemy->AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			else
			{
				AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			PosY += ReceivedHit.Position.PosY;
			if (PosY < GroundHeight)
				PosY = GroundHeight;
		}
		break;
	case HPT_AbsNextFrame:
		{
			PosX = ReceivedHit.Position.PosX;
			PosY = ReceivedHit.Position.PosY;
		}
		break;
	case HPT_AddNextFrame:
		{
			if (PlayerFlags & PLF_TouchingWall)
			{
				Enemy->AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			else
			{
				AddPosXWithDir(-ReceivedHit.Position.PosX);
			}
			PosY += ReceivedHit.Position.PosY;
			if (PosY < GroundHeight)
				PosY = GroundHeight;
		}
		break;
	default:
		break;
	}

	int32 FinalHitstun = ReceivedHit.Hitstun;
	int32 FinalUntech = ReceivedHit.Untech;
	if (!(AttackOwner->AttackFlags & ATK_IgnoreHitstunScaling))
	{
		if (Enemy->ComboTimer >= 14 * 60)
		{
			FinalHitstun = FinalHitstun * 50 / 100;
			FinalUntech = FinalUntech * 50 / 100;
		}
		else if (Enemy->ComboTimer >= 12 * 60)
		{
			FinalHitstun = FinalHitstun * 80 / 100;
			FinalUntech = FinalUntech * 70 / 100;
		}
		else if (Enemy->ComboTimer >= 10 * 60)
		{
			FinalHitstun = FinalHitstun * 90 / 100;
			FinalUntech = FinalUntech * 80 / 100;
		}
		else if (Enemy->ComboTimer >= 7 * 60)
		{
			FinalUntech = FinalUntech * 85 / 100;
		}
		else if (Enemy->ComboTimer >= 5 * 60)
		{
			FinalUntech = FinalUntech * 90 / 100;
		}
	}
	if (FinalHitstun < 1) FinalHitstun = 1;
	if (FinalUntech < 1) FinalUntech = 1;

	if (bLimitCrumple && bCrumpled && HACT == HACT_Crumple)
	{
		HACT = HACT_AirNormal;
	}
	switch (HACT)
	{
	case HACT_GroundNormal:
	case HACT_ForceCrouch:
	case HACT_ForceStand:
	default:
		StunTime = FinalHitstun;
		StunTimeMax = FinalHitstun;
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
		break;
	case HACT_FloatingCrumple:
		if (CurrentHealth <= 0)
		{
			if (PosY <= GroundHeight)
				PosY = GroundHeight + 1;
			StunTime = FinalUntech;
			StunTimeMax = FinalUntech;
			SpeedX = -FinalAirHitPushbackX;
			SpeedY = FinalAirHitPushbackY;
			Gravity = FinalGravity;
			if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
			{
				AttackOwner->Pushback = -FinalHitPushbackX;
				Pushback = 0;
			}
			break;
		}
		StunTime = FinalUntech;
		StunTimeMax = FinalUntech;
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
		break;
	case HACT_AirNormal:
	case HACT_AirFaceUp:
	case HACT_AirVertical:
	case HACT_AirFaceDown:
	case HACT_Tailspin:
		if (PosY <= GroundHeight)
			PosY = GroundHeight + 1;
		StunTime = FinalUntech;
		StunTimeMax = FinalUntech;
		SpeedX = -FinalAirHitPushbackX;
		SpeedY = FinalAirHitPushbackY;
		Gravity = FinalGravity;
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
		break;
	case HACT_Crumple:
		StunTime = FinalUntech;
		StunTimeMax = FinalUntech;
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
		bCrumpled = true;
		break;
	case HACT_Blowback:
		switch (ReceivedHit.BlowbackLevel)
		{
		case 0:
		default:
			break;
		case 1:
			GotoLabel(State_Label_Blowback_1);
			break;
		case 2:
			GotoLabel(State_Label_Blowback_2);
			break;
		case 3:
			GotoLabel(State_Label_Blowback_3);
			break;
		case 4:
			GotoLabel(State_Label_Blowback_4);
			break;
		}
		if (PosY <= GroundHeight)
			PosY = GroundHeight + 1;
		StunTime = FinalUntech;
		StunTimeMax = FinalUntech;
		SpeedX = -FinalAirHitPushbackX;
		SpeedY = FinalAirHitPushbackY;
		Gravity = FinalGravity;
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
	case HACT_Custom:
		if (bCustomAir)
		{
			if (PosY <= GroundHeight)
				PosY = GroundHeight + 1;
			StunTime = FinalUntech;
			StunTimeMax = FinalUntech;
			SpeedX = -FinalAirHitPushbackX;
			SpeedY = FinalAirHitPushbackY;
			Gravity = FinalGravity;
		}			
		else
		{
			StunTime = FinalHitstun;
			StunTimeMax = FinalHitstun;
		}
		if (PlayerFlags & PLF_TouchingWall && FinalHitPushbackX != INT_MAX)
		{
			AttackOwner->Pushback = -FinalHitPushbackX;
			Pushback = 0;
		}
		break;
	}
	AirDashTimer = 0;
	AirDashNoAttackTime = 0;

	if (ReceivedHit.HardKnockdown)
		PlayerFlags |= PLF_IsHardKnockedDown;
	else
		PlayerFlags &= ~PLF_IsHardKnockedDown;

	if (MaxOTGCount >= 0 && OTGCount > MaxOTGCount && !(AttackOwner->AttackFlags & ATK_IgnoreOTG))
	{
		SpeedX = -30000;
		SpeedY = 8000;
		Gravity = 3500;
		StunTime = 5;
		ReceivedHit.AirPushbackXOverTime = FHitValueOverTime();
		ReceivedHit.AirPushbackYOverTime = FHitValueOverTime();
		ReceivedHit.GravityOverTime = FHitValueOverTime();
		ReceivedHit.KnockdownTime = 0;
		PlayerFlags &= ~PLF_IsHardKnockedDown;
	}
}

void APlayerObject::SetGuardValues()
{
	if (StunTime <= 0) return;
	HaltMomentum();
	Pushback = -ReceivedHitCommon.GroundGuardPushbackX;
	if (PlayerFlags & PLF_TouchingWall)
	{
		AttackOwner->Pushback = -ReceivedHitCommon.GroundGuardPushbackX;
		Pushback = 0;
	}
	if (Stance == ACT_Jumping)
	{
		SpeedX = -ReceivedHitCommon.AirGuardPushbackX;
		SpeedY = ReceivedHitCommon.AirGuardPushbackY;
		Gravity = ReceivedHitCommon.GuardGravity;
	}
}

void APlayerObject::ForceEnableFarNormal(bool Enable)
{
	if (Enable)
	{
		PlayerFlags |= PLF_ForceEnableFarNormal;
	}
	else
	{
		PlayerFlags &= ~PLF_ForceEnableFarNormal;
	}
}

void APlayerObject::SetHeadAttribute(bool Attribute)
{
	if (Attribute)
		AttackFlags |= ATK_AttackHeadAttribute;
	else
		AttackFlags &= ~ATK_AttackHeadAttribute;
}

void APlayerObject::SetThrowActive(bool Active)
{
	if (Active)
	{
		PlayerFlags |= PLF_ThrowActive;
	}
	else
	{
		PlayerFlags &= ~PLF_ThrowActive;
	}
}

void APlayerObject::ThrowEnd()
{
	if (!Enemy) return;
	Enemy->PlayerFlags &= ~PLF_IsThrowLock;
	// Clear stun flag in case the throw did damage via a normal hitbox/hurtbox interaction.
	// TODO: investigate how this will interact with comboable throws.
	Enemy->PlayerFlags &= ~PLF_IsStunned;
}

void APlayerObject::SetThrowRange(int32 InThrowRange)
{
	ThrowRange = InThrowRange;
}

void APlayerObject::SetThrowExeState(FGameplayTag ExeState)
{
	ExeStateName = ExeState;
}

void APlayerObject::SetThrowPosition(int32 ThrowPosX, int32 ThrowPosY)
{
	if (!Enemy) return;
	if (!(Enemy->PlayerFlags & PLF_IsThrowLock)) return;
	
	if (Direction == DIR_Right)
		Enemy->PosX = R + ThrowPosX;
	else
		Enemy->PosX = L - ThrowPosX;
	Enemy->PosY = PosY + ThrowPosY;
}

void APlayerObject::SetDamageReactionCel(FGameplayTag Type)
{
	if (!Enemy) return;
	if (!(Enemy->PlayerFlags & PLF_IsThrowLock)) return;
	
	if (Enemy->DamageReactionCels.Contains(Type))
	{
		Enemy->SetCelName(Enemy->DamageReactionCels[Type]);
		Enemy->GetBoxes();
	}
}

void APlayerObject::SetHitgrabActive(bool Active)
{
	if (Active)
	{
		PlayerFlags |= PLF_HitgrabActive;
	}
	else
	{
		PlayerFlags &= ~PLF_HitgrabActive;
	}
}

void APlayerObject::PlayVoiceLine(FGameplayTag Name)
{
	if (!IsValid(GameState))
		return;
	if (VoiceData != nullptr)
	{
		for (FSoundStruct SoundStruct : VoiceData->SoundDatas)
		{
			if (SoundStruct.Name == Name)
			{
				GameState->PlayVoiceLine(SoundStruct.SoundWave, SoundStruct.MaxDuration, ObjNumber - 400);
				break;
			}
		}
	}
}

void APlayerObject::PlayCommonLevelSequence(FGameplayTag Name)
{
	if (!GameState) return;
	if (CommonSequenceData != nullptr)
	{
		for (FSequenceStruct SequenceStruct : CommonSequenceData->SequenceStructs)
		{
			if (SequenceStruct.Name == Name)
			{
				GameState->PlayLevelSequence(this, Enemy, SequenceStruct.Sequence);
			}
		}
	}
}

void APlayerObject::PlayLevelSequence(FGameplayTag Name)
{
	if (!GameState) return;
	if (SequenceData != nullptr)
	{
		for (FSequenceStruct SequenceStruct : SequenceData->SequenceStructs)
		{
			if (SequenceStruct.Name == Name)
			{
				GameState->PlayLevelSequence(this, Enemy, SequenceStruct.Sequence);
			}
		}
	}
}

void APlayerObject::StopLevelSequence()
{
	if (!GameState) return;
	GameState->StopLevelSequence();
}

void APlayerObject::BattleHudVisibility(bool Visible)
{
	if (!GameState) return;
	// Madrone change: a fighter that isn't its side's main player any more can't hide the HUD. In a tag battle the next
	// teammate's round starts (RoundInit shows the HUD) while the KO'd one's KO object (ST_CommonKO*) is still about to
	// hide it for the KO, and nothing shows it again (Golden Boy swooning out after Boy Mom's tag: HUD gone for the fight).
	if (!Visible && !IsMainPlayer()) return;
	GameState->BattleHudVisibility(Visible);
}

void APlayerObject::EndRound() const
{
	if (!GameState) return;
	GameState->RoundInit();
}

void APlayerObject::EndMatch() const
{
	if (!GameState) return;
	GameState->EndMatch_BP();
}

void APlayerObject::PauseRoundTimer(bool Pause)
{
	if (!GameState) return;
	GameState->BattleState.PauseTimer = Pause;
}

void APlayerObject::AddBattleObjectToStorage(ABattleObject* InActor, int Index)
{
	if (Index < 16)
	{
		StoredBattleObjects[Index] = InActor;
	}
}

APlayerObject* APlayerObject::CallAssist(const int AssistIndex, const FGameplayTag AssistName)
{
	if (!GameState) return nullptr;
	return GameState->CallAssist(PlayerIndex == 0, AssistIndex, AssistName);
}

FGameplayTag APlayerObject::GetTeamAssistMove() const
{
	if (CharaData && CharaData->TeamAssistMove.IsValid() && PrimaryStateMachine.StateNames.Contains(CharaData->TeamAssistMove))
		return CharaData->TeamAssistMove;
	static const TCHAR* Fallbacks[] = {TEXT("Manny.Fireball.B"), TEXT("Manny.5C"), TEXT("Manny.5B")};
	for (const TCHAR* Name : Fallbacks)
	{
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(Name, false);
		if (Tag.IsValid() && PrimaryStateMachine.StateNames.Contains(Tag)) return Tag;
	}
	return FGameplayTag();
}

void APlayerObject::EndTeamAssist()
{
	bTeamAssisting = false;
	SetOnScreen(false);
	AssistExit();
}

void APlayerObject::AssistExit() //madrone change
{
	if (!GameState) return;
	//GameState->BattleState.ScreenData.TargetObjects.Remove(this);
	IsActive = false;
	SetActorHiddenInGame(true);
	//TODO:: Zoom in screen
	GameState->BattleState.ScreenData.DefaultMaxWidth -= 150;
	GameState->BattleState.ScreenData.DefaultWidth -= 150;
}

APlayerObject* APlayerObject::SwitchMainPlayer(int NewTeamIndex, bool bForce, bool bEvenOnScreen)
{
	if (!GameState) return nullptr;
	return GameState->SwitchMainPlayer(this, NewTeamIndex, bForce, bEvenOnScreen);
}

void APlayerObject::SetTeamCooldown(int NewTeamIndex, int Cooldown)
{
	if (!GameState) return;
	// Madrone change: a dedicated assist (outside the team) sets its side's assist cooldown, not a team member's.
	if (this == GameState->P1Assist || this == GameState->P2Assist)
	{
		GameState->BattleState.AssistCooldownTimer[this == GameState->P1Assist ? 0 : 1] = GameState->ModifyCooldownByExtensions(this,
			FMath::Max(Cooldown, GameState->BattleState.AssistCooldown)); // Madrone change: character extensions
		return;
	}
	return GameState->SetTeamCooldown(PlayerIndex == 0, NewTeamIndex, Cooldown);
}

// Madrone change: CPU in rollback. The AI controller only counts where one exists (the server), for fighters spawned
// some other way; the game state sets bCPUBrain on every machine.
bool APlayerObject::IsCPUDriven() const
{
	return bIsCpu && (bCPUBrain || Cast<ANightSkyAIController>(GetController()) != nullptr);
}

// Madrone change: character systems
FGameplayTag APlayerObject::GetCharacterTag() const
{
	if (CharaData)
	{
		const FGameplayTag Tag = CharaData->GetCharacterTag();
		if (Tag.IsValid()) return Tag;
	}
	return DefaultCharacterTag;
}

bool APlayerObject::IsMainPlayer() const
{
	if (!GameState) return true;
	return this == GameState->GetMainPlayer(PlayerIndex == 0);
}

APlayerObject* APlayerObject::GetMainPlayer() const
{
	if (!GameState) return nullptr;
	return GameState->GetMainPlayer(PlayerIndex == 0);
}

bool APlayerObject::IsOnScreen() const
{
	return (PlayerFlags & PLF_IsOnScreen) == PLF_IsOnScreen;
}

void APlayerObject::SetOnScreen(bool OnScreen)
{
	if (OnScreen)
		PlayerFlags |= PLF_IsOnScreen;
	else
		PlayerFlags &= ~PLF_IsOnScreen;
}

void APlayerObject::ToggleComponentVisibility(FName ComponentName, bool Visible)
{
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (int i = 0; i < Components.Num(); i++)
	{
		if (const auto Component = Components[i]; Component->GetName() == ComponentName)
		{
			ComponentVisible[i] = Visible;
		}
	}
}

bool APlayerObject::CanEnterState(UState* State, FGameplayTag StateMachineName)
{
	FStateMachine& StateMachine = GetStateMachine(StateMachineName);
	// Madrone change: no move (typed, CPU or Baroque Cancel) while this fighter holds the enemy in a throw. A throw's
	// damage before its release enables special cancels like a hit, and leaving the throw before the release left the
	// victim locked, ragdolled and pinned to the thrower for the rest of the round (Gas Attendant's OMF).
	if (StateMachineName == StateMachine_Primary && Enemy && Enemy->PlayerFlags & PLF_IsThrowLock && Enemy->AttackOwner == this)
	{
		return false;
	}
	const FGameplayTag MoveChainName = State->ShareChainName != FGameplayTag::EmptyTag
		                                   ? State->ShareChainName
		                                   : State->Name;
	if (!CheckMovesUsedInChain(MoveChainName, StateMachine) ||
		!((CheckStateEnabled(State->StateType, State->CustomStateType, StateMachineName) && !State->IsFollowupState)
			|| FindChainCancelOption(State->Name, StateMachine)
			|| FindAutoComboCancelOption(State->Name, StateMachine)
			|| FindWhiffCancelOption(State->Name, StateMachine)
			|| (CheckKaraCancel(State->StateType, State->CustomStateType, StateMachine)
				&& !State->IsFollowupState
				&& StateMachine.GetStateIndex(State->Name) > StateMachine.GetStateIndex(GetStateEntryName()))
		)) //check if the state is enabled
	{
		return false;
	}
	if (CheckObjectPreventingState(State->ObjectID)) //check if an object is preventing state entry
	{
		return false;
	}
	//check current character state against entry stance condition
	if (!StateMachine.CheckStateStanceCondition(State->EntryStance, Stance))
	{
		return false;
	}
	if (State->StateConditions.Num() != 0) //only check state conditions if there are any
	{
		for (int j = 0; j < State->StateConditions.Num(); j++) //iterate over state conditions
		{
			if (!HandleStateCondition(State->StateConditions[j])) //check state condition
			{
				return false;
			}
		}
	}
	if (!State->CanEnterState()) //check bp state condition
	{
		return false;
	}

	return true;
}

void APlayerObject::SetStateForCPU(FGameplayTag StateName, FGameplayTag StateMachineName)
{
	HandleStateTransition(GetStateMachine(StateMachineName).GetStateIndex(StateName), false,
	                      GetStateMachine(StateMachineName));
}

bool APlayerObject::CheckEnemyInRange(int32 XBegin, int32 XEnd, int32 YBegin, int32 YEnd) const
{
	// force x range to current direction
	XBegin *= Direction == DIR_Right ? 1 : -1;
	XEnd *= Direction == DIR_Right ? 1 : -1;

	if (Direction == DIR_Right)
	{
		return XBegin + PosX <= Enemy->PosX && XEnd + PosX >= Enemy->PosX && YBegin + PosY <= Enemy->PosY
			&& YEnd + PosY >= Enemy->PosY;
	}
	return XEnd + PosX <= Enemy->PosX && XBegin + PosX >= Enemy->PosX && YBegin + PosY <= Enemy->PosY
		&& YEnd + PosY >= Enemy->PosY;
}

bool APlayerObject::IsEnemyAttackState() const
{
	return Enemy->PrimaryStateMachine.CurrentState->StateType >= EStateType::NormalAttack
		&& Enemy->PrimaryStateMachine.CurrentState->StateType <= EStateType::SuperAttack;
}

bool APlayerObject::IsEnemyThrow() const
{
	return Enemy->PlayerFlags & PLF_ThrowActive;
}

bool APlayerObject::IsEnemyBlocking() const
{
	return Enemy->GetCurrentStateName(StateMachine_Primary) == State_Universal_StandBlock || Enemy->GetCurrentStateName(
			StateMachine_Primary) ==
		State_Universal_CrouchBlock || Enemy->GetCurrentStateName(StateMachine_Primary) == State_Universal_AirBlock;
}

EBlockType APlayerObject::GetAttackBlockType() const
{
	return HitCommon.BlockType;
}

#if WITH_EDITOR
void APlayerObject::WriteInputCondition(FInputCondition& Condition)
{
	StoredInputBuffer.WriteInputCondition(Condition);
}
#endif

// Madrone change: Just Defend
#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarForceJustDefend(
	TEXT("ns.JustDefend.Force"), 0,
	TEXT("Testing only: 1 makes every blocked hit a Just Defend (for previewing the effect with an auto-guard dummy). ")
	TEXT("Not rollback-safe online: leave it at 0 in matches."));
#endif

void APlayerObject::UpdateJustDefendInput()
{
	// Inputs are already flipped, so Left is back: 4, 1 or 7, but not with forward held.
	const bool bBackHeld = (Inputs & INP_Left) && !(Inputs & INP_Right);
	if (bBackHeld && !bBackHeldLastFrame)
		FramesSinceBackPress = 0;
	else if (FramesSinceBackPress < INT_MAX)
		FramesSinceBackPress++;
	bBackHeldLastFrame = bBackHeld;
}

bool APlayerObject::IsJustDefend() const
{
	const UNightSkyBattleRules* Rules = GetDefault<UNightSkyBattleRules>();
	if (!Rules->bEnableJustDefend) return false;
#if !UE_BUILD_SHIPPING
	if (CVarForceJustDefend.GetValueOnGameThread() != 0) return true;
#endif
	// The fighters update one after the other, so a press on the hit frame itself may or may not have been read yet:
	// either way the window covers GetJustDefendWindow() frames.
	return FramesSinceBackPress < GetJustDefendWindow();
}

// Madrone change: CPU profiles
const FNSECPUPersonality* APlayerObject::GetCPUPersonality() const
{
	const UNSECPUProfile* Profile = CPUProfile ? CPUProfile.Get() : (CharaData ? CharaData->CPUProfile.Get() : nullptr);
	return Profile && GameState ? Profile->ForRound(GameState->BattleState.RoundCount) : nullptr;
}

int32 APlayerObject::GetCPUDifficulty() const
{
	const FNSECPUPersonality* Personality = GetCPUPersonality();
	return FMath::Clamp(Personality && Personality->bOverrideDifficulty ? Personality->Difficulty : CPUDifficulty, 0, 100);
}

int32 APlayerObject::GetCPUPatience() const
{
	const FNSECPUPersonality* Personality = GetCPUPersonality();
	return FMath::Clamp(Personality && Personality->bOverridePatience ? Personality->Patience : CPUPatience, 0, 100);
}

int32 APlayerObject::GetJustDefendWindow() const
{
	const int32 Base = JustDefendWindowOverride > 0 ? JustDefendWindowOverride : GetDefault<UNightSkyBattleRules>()->JustDefendWindowFrames;
	return FMath::Max(1, Base + FMath::Max(0, JustDefendWindowBonus));
}

void APlayerObject::ApplyJustDefend()
{
	const UNightSkyBattleRules* Rules = GetDefault<UNightSkyBattleRules>();
	CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + FMath::Max(0, Rules->JustDefendHeal));
	const int32 Recover = FMath::Min(FMath::Max(0, Rules->JustDefendRecoverableHeal), FMath::Max(0, MaxHealth - CurrentHealth));
	RecoverHealth(Recover);
	// One Just Defend per press: the next hit of a string needs a new press.
	FramesSinceBackPress = INT_MAX;
	JustDefendCount++;
	PlayCommonSound(Sound_JustDefend);
	CallSubroutines(Witch_Subroutine_OnJustDefend);
}

// Madrone change: Street Fighter III: 3rd Strike parry (bThirdStrikeParry). Docs: WitchTools Docs/Parry.md.
void APlayerObject::UpdateParryInput()
{
	if (!bThirdStrikeParry) return;
	// The parry pose ends with the freeze: back to the cel it replaced, if it is still up.
	if (bParryPose && Hitstop <= 0)
	{
		bParryPose = false;
		if (CelName == Cel_Parry && ParryPoseLastCel.IsValid()) SetCelName(ParryPoseLastCel);
	}
	if (ParryCooldown > 0) ParryCooldown--;
	if (ParryAutoTimer > 0) ParryAutoTimer--;
	const bool bAir = PosY > GroundHeight;
	const bool bEnemyAir = IsValid(Enemy) && Enemy->PosY > Enemy->GroundHeight;
	// Inputs are already flipped: Right is forward. 6 or 9 for forward (not 3: that's down), 2 / 1 / 3 for down.
	const bool bForward = (Inputs & INP_Right) && !(Inputs & INP_Down);
	const bool bDown = (Inputs & INP_Down) != 0;
	auto Track = [&](const bool bHeld, bool& bHeldLast, int32& Age, bool& bReleased, bool& bInAir, const int32 Cooldown)
	{
		if (bHeld && !bHeldLast && ParryCooldown == 0)
		{
			Age = 0;
			bReleased = false;
			bInAir = bAir;
			ParryCooldown = Cooldown;
		}
		else if (Age < INT_MAX)
		{
			Age++;
			if (!bHeld) bReleased = true;
		}
		bHeldLast = bHeld;
	};
	Track(bForward, bParryForwardHeldLastFrame, ParryForwardAge, bParryForwardReleased, bParryForwardInAir,
	      bAir ? ParryAirCooldown : bEnemyAir ? ParryAntiAirCooldown : ParryGroundCooldown);
	Track(bDown, bParryDownHeldLastFrame, ParryDownAge, bParryDownReleased, bParryDownInAir,
	      bAir ? ParryAirCooldown : ParryGroundCooldown);
}

// Madrone change: sending projectiles back. Docs: WitchTools Docs/Parry.md, "Reflecting projectiles".
void APlayerObject::SetReflecting(const bool bOn, const FProjectileReflect Settings, const bool bBody, const bool bAttacks)
{
	bReflectBody = bOn && bBody;
	bReflectAttacks = bOn && bAttacks;
	ActiveReflect = Settings;
}

bool APlayerObject::TryReflect(ABattleObject* Attacker, const FProjectileReflect& Settings, const int32 HoldFrames)
{
	if (!Attacker || Attacker->IsPlayer || !GameState) return false;
	// A swarm's bullet: the extension that runs it sends that one bullet back.
	if (Attacker->bBulletCarrier)
	{
		if (!GameState->ExtensionsReflectBullet(Attacker, this, Settings)) return false;
		ReflectCount++;
		return true;
	}
	UState* State = Attacker->ObjectState;
	if (!State || !State->bReflectable) return false;
	State->Parent = Attacker; // the state may be shared with other objects since a rollback load
	if (State->GetProjectileHitsLeft() > 1)
	{
		State->UseProjectileHit();
		Attacker->AttackFlags &= ~ATK_HitActive; // until its state turns its hit on again: one hit per contact
		return true;
	}
	if (!ReflectProjectile(Attacker, this, Settings, HoldFrames)) return false;
	ReflectCount++;
	return true;
}

bool APlayerObject::TryThirdStrikeParry(ABattleObject* Attacker)
{
	if (!bThirdStrikeParry || !Attacker || !GameState) return false;
	if (PlayerFlags & (PLF_IsDead | PLF_IsKnockedDown)) return false;
	const FHitDataCommon& Hit = Attacker->HitCommon;
	if (Hit.BlockType == BLK_None) return false; // unblockable: no parry either

	// Only while free to act, or blocking (red parry). Not during your own attack, a hit, a tech...
	const EStateType State = PrimaryStateMachine.CurrentState ? PrimaryStateMachine.CurrentState->StateType : EStateType::Standing;
	const bool bRed = State == EStateType::Blockstun;
	switch (State)
	{
	case EStateType::Standing: case EStateType::Crouching:
	case EStateType::NeutralJump: case EStateType::ForwardJump: case EStateType::BackwardJump:
	case EStateType::ForwardWalk: case EStateType::BackwardWalk:
	case EStateType::ForwardDash: case EStateType::BackwardDash:
	case EStateType::ForwardAirDash: case EStateType::BackwardAirDash:
	case EStateType::Blockstun:
		break;
	default:
		if (ParryAutoTimer <= 0) return false;
	}

	const APlayerObject* AttackingPlayer = Attacker->IsPlayer ? Attacker->Player : nullptr;
	const bool bSpecial = !AttackingPlayer || (AttackingPlayer->PrimaryStateMachine.CurrentState
		&& (AttackingPlayer->PrimaryStateMachine.CurrentState->StateType == EStateType::SpecialAttack
			|| AttackingPlayer->PrimaryStateMachine.CurrentState->StateType == EStateType::SuperAttack));
	const bool bAttackerAir = AttackingPlayer && AttackingPlayer->PosY > AttackingPlayer->GroundHeight;
	const bool bAir = PosY > GroundHeight;

	auto InWindow = [&](const int32 Age, const bool bReleased, const bool bInAir, const bool bForwardTap)
	{
		if (Age == INT_MAX) return false;
		if (bRed) return Age < (bSpecial ? RedParrySpecialWindow : RedParryWindow);
		if (bInAir || bAir) return Age < (bReleased ? ParryAirWindow : FMath::Min(ParryAirWindow, ParryHeldWindow));
		if (bForwardTap && bAttackerAir) return Age < ParryAntiAirWindow;
		return Age < (bReleased ? ParryGroundWindow : ParryHeldWindow);
	};
	// Forward parries highs and mids (and anything in the air); down parries lows, and light ground mids.
	const bool bForwardOk = Hit.BlockType != BLK_Low || bAir;
	const bool bDownOk = !bAir && (Hit.BlockType == BLK_Low || (Hit.BlockType == BLK_Mid && Hit.AttackLevel <= 0 && !bAttackerAir));
	bool bParried = ParryAutoTimer > 0;
	bParried |= bForwardOk && InWindow(ParryForwardAge, bParryForwardReleased, bParryForwardInAir, true);
	bParried |= bDownOk && InWindow(ParryDownAge, bParryDownReleased, bParryDownInAir, false);
	// A CPU can't tap in time on its own: give it a chance scaled by its difficulty (no RNG: the same on every machine).
	if (!bParried && bIsCpu && CPUParryChance > 0 && (bForwardOk || bDownOk))
	{
		const uint32 Roll = HashCombine(GetTypeHash(GameState->BattleState.FrameNumber), GetTypeHash(Attacker->ActionTime)) % 100;
		bParried = static_cast<int32>(Roll) < CPUParryChance * GetCPUDifficulty() / 100;
	}
	if (!bParried) return false;

	// Parried: no damage or stun; both freeze, the attacker longer (a projectile freezes on its own).
	int32 Bonus = 0;
	if (AttackingPlayer && !bSpecial)
	{
		Bonus = Hit.AttackLevel <= 1 ? ParryLightBonus : Hit.AttackLevel == 2 ? ParryMediumBonus : ParryHeavyBonus;
	}
	// One of a swarm of bullets: a short freeze, or a stream of them would hold the parrier still.
	const bool bBullet = Attacker->bBulletCarrier;
	const int32 Freeze = bBullet ? ParryBulletFreeze : ParryFreeze;
	Hitstop = Freeze;
	Attacker->Hitstop = Freeze + Bonus;
	StunTime = 0;
	PlayerFlags &= ~PLF_IsStunned;
	if (bRed) JumpToStatePrimary(Stance == ACT_Crouching ? State_Universal_Crouch : State_Universal_Stand);
	// One parry per tap; any hit right after this one's freeze is parried too.
	// A bullet leaves the tap's window open for the others in it, and gives no free parries after it.
	if (!bBullet)
	{
		ParryForwardAge = INT_MAX;
		ParryDownAge = INT_MAX;
		ParryAutoTimer = ParryFreeze + ParryAutoFrames;
	}
	ParryCooldown = 0;
	ParryCount++;
	AddColor = FLinearColor(0.15f, 0.35f, 0.9f, 1);
	AddFadeSpeed = 0.06f;
	Attacker->CreateGuardParticle(Particle_Parry, this);
	PlayCommonSound(Sound_Parry);
	// The parry pose for the freeze (after a red parry's jump to neutral, so that state's cel is the one that comes back).
	const auto HasCel = [this](const FGameplayTag Cel)
	{
		for (const UCollisionData* Data : {CommonCollisionData, CollisionData})
		{
			if (!Data) continue;
			for (const FCollisionStruct& Frame : Data->CollisionFrames) if (Frame.CelName == Cel) return true;
		}
		return false;
	};
	if (HasCel(Cel_Parry))
	{
		if (CelName != Cel_Parry) ParryPoseLastCel = CelName;
		bParryPose = true;
		SetCelName(Cel_Parry);
	}
	Attacker->TriggerEvent(EVT_Parried, StateMachine_Primary);
	if (bParryReflects) TryReflect(Attacker, ParryReflect, Freeze); // Madrone change
	return true;
}

// Madrone change: Baroque Cancel (a Roman Cancel)
#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarBaroqueCancelFree(
	TEXT("ns.BaroqueCancel.Free"), 0,
	TEXT("Testing only: 1 lets Baroque Cancel start without recoverable health (as in training). Set it before a match ")
	TEXT("and leave it: changing it mid-match isn't rollback-safe."));
#endif

bool APlayerObject::CanBaroqueCancel() const
{
	if (PlayerFlags & (PLF_IsDead | PLF_IsThrowLock | PLF_IsKnockedDown)) return false;
	if (!PrimaryStateMachine.CurrentState) return false;
	if (BaroqueRelockTimer > 0) return false;
	const EStateType Current = PrimaryStateMachine.CurrentState->StateType;
	// Not while being hit (that's a burst's job), and not again while already in one.
	const bool bTraining = GameState && GameState->GameInstance && GameState->GameInstance->IsTraining; // free in training
	bool bFree = bTraining;
#if !UE_BUILD_SHIPPING
	bFree |= CVarBaroqueCancelFree.GetValueOnGameThread() != 0;
#endif
	return Current != EStateType::Hitstun && Current != EStateType::BaroqueCancel && (RecoverableHealth > 0 || bFree);
}

EBaroqueCancelType APlayerObject::WorkOutBaroqueCancelType() const
{
	const EStateType Current = PrimaryStateMachine.CurrentState ? PrimaryStateMachine.CurrentState->StateType : EStateType::Standing;
	if (Current == EStateType::Blockstun) return EBaroqueCancelType::Yellow;
	const bool bAttacking = (AttackFlags & ATK_IsAttacking)
		|| (Current >= EStateType::NormalAttack && Current <= EStateType::SuperAttack);
	// Kara: a normal in its first frames that hasn't hit was most likely the first button of a sloppy A+C+E.
	if (Current == EStateType::NormalAttack && !(AttackFlags & ATK_HasHit)
		&& ActionTime <= GetDefault<UNightSkyBattleRules>()->BaroqueKaraFrames)
	{
		const EStateType EnemyState = IsValid(Enemy) && Enemy->PrimaryStateMachine.CurrentState
			                              ? Enemy->PrimaryStateMachine.CurrentState->StateType : EStateType::Standing;
		return EnemyState == EStateType::Hitstun || EnemyState == EStateType::Blockstun
			       ? EBaroqueCancelType::Red : EBaroqueCancelType::Blue;
	}
	if (bAttacking) return (AttackFlags & ATK_HasHit) ? EBaroqueCancelType::Red : EBaroqueCancelType::Purple;
	return EBaroqueCancelType::Blue;
}

EBaroqueDrift APlayerObject::WorkOutBaroqueDrift(const UState* BaroqueState)
{
	const UBaroqueCancelState* Baroque = Cast<UBaroqueCancelState>(BaroqueState);
	if (!Baroque || BaroqueCancelType == EBaroqueCancelType::Yellow) return EBaroqueDrift::None;

	// Inputs here are facing-relative: right is forward.
	const int32 Lenience = FMath::Max(1, Baroque->DriftInputFrames);
	auto Pressed = [&](const int32 Flag, const EInputMethod Method, const int32 InLenience)
	{
		FInputCondition Condition;
		Condition.Method = Method;
		FInputBitmask Bitmask(static_cast<EInputFlags>(Flag));
		Bitmask.Lenience = InLenience;
		Condition.Sequence.Add(Bitmask);
		return CheckInput(Condition);
	};
	auto DoubleTap = [&](const int32 Dir)
	{
		FInputCondition Condition;
		FInputBitmask First(static_cast<EInputFlags>(Dir));
		FInputBitmask Gap(INP_Neutral);
		FInputBitmask Second(static_cast<EInputFlags>(Dir));
		Second.Lenience = Lenience;
		Condition.Sequence = {First, Gap, Second};
		return CheckInput(Condition);
	};
	auto FromDirection = [](const bool bUp, const bool bDown, const bool bBack, const bool bForward)
	{
		const bool bVertical = bUp != bDown;
		const bool bHorizontal = bBack != bForward;
		if (bVertical && bHorizontal) return EBaroqueDrift::None; // diagonals are ignored
		if (bVertical) return bUp ? EBaroqueDrift::Up : EBaroqueDrift::Down;
		if (bHorizontal) return bBack ? EBaroqueDrift::Back : EBaroqueDrift::Forward;
		return EBaroqueDrift::Forward; // neutral + dash
	};

	// The dash button pressed just before, or still held (running with it held, then the Baroque Cancel).
	if (Baroque->DriftDashButton != 0 && (Pressed(Baroque->DriftDashButton, EInputMethod::PositiveEdge, Lenience)
		|| Pressed(Baroque->DriftDashButton, EInputMethod::Normal, 1)))
	{
		// The direction held now, from the buffer (facing-relative).
		return FromDirection(Pressed(INP_Up, EInputMethod::Normal, 1), Pressed(INP_Down, EInputMethod::Normal, 1),
		                     Pressed(INP_Left, EInputMethod::Normal, 1), Pressed(INP_Right, EInputMethod::Normal, 1));
	}
	// Dashing, running or air dashing: drift that way (pressing it out of a run slides on, it doesn't stop dead).
	switch (PrimaryStateMachine.CurrentState ? PrimaryStateMachine.CurrentState->StateType : EStateType::Standing)
	{
	case EStateType::ForwardDash:
	case EStateType::ForwardAirDash: return EBaroqueDrift::Forward;
	case EStateType::BackwardDash:
	case EStateType::BackwardAirDash: return EBaroqueDrift::Back;
	default: break;
	}

	if (DoubleTap(INP_Right)) return EBaroqueDrift::Forward;
	if (DoubleTap(INP_Left)) return EBaroqueDrift::Back;
	if (DoubleTap(INP_Up)) return EBaroqueDrift::Up;
	if (DoubleTap(INP_Down)) return EBaroqueDrift::Down;
	return EBaroqueDrift::None;
}

void APlayerObject::StartSlowdown(const int32 Frames, const bool bPersistent, const EBaroqueCancelType Kind)
{
	if (Frames <= 0) return;
	if (Frames >= SlowdownTimer)
	{
		SlowdownTimer = Frames;
		bSlowdownPersistent = bPersistent;
		SlowdownType = Kind;
	}
	else
	{
		bSlowdownPersistent |= bPersistent;
	}
}

void APlayerObject::EndNonPersistentSlowdown()
{
	if (!bSlowdownPersistent) SlowdownTimer = 0;
}

bool APlayerObject::IsCorrectBlock(EBlockType BlockType)
{
	CallSubroutine(Subroutine_Cmn_IsCorrectBlock);
	if (SubroutineReturnVal2) return SubroutineReturnVal1;
	
	// Madrone change: training auto guard. Back counts as held; low attacks are blocked crouching, the rest standing.
	// Allowed where blocking is (ENB_Block) and in the guard states themselves (proximity guard may enter one first).
	const FGameplayTag CurrentState = GetCurrentStateName(StateMachine_Primary);
	const bool bInGuardState = CurrentState == State_Universal_StandBlock || CurrentState == State_Universal_CrouchBlock
		|| CurrentState == State_Universal_AirBlock;
	if (BlockType != BLK_None && GameState && GameState->ShouldAutoGuard(this)
		&& (bInGuardState || GetEnableFlags(StateMachine_Primary) & ENB_Block))
	{
		if (PosY > GroundHeight)
			return PrimaryStateMachine.StateNames.Contains(State_Universal_AirBlock);
		if (BlockType == BLK_Low || (BlockType == BLK_Mid && Stance == ACT_Crouching))
			return PrimaryStateMachine.StateNames.Contains(State_Universal_CrouchBlock);
		return PrimaryStateMachine.StateNames.Contains(State_Universal_StandBlock);
	}

	if (BlockType != BLK_None && GetEnableFlags(StateMachine_Primary) & ENB_Block)
	{
		FInputCondition Left;
		FInputBitmask BitmaskLeft;
		BitmaskLeft.InputFlag = INP_Left;
		BitmaskLeft.Lenience = 10;
		Left.Sequence.Add(BitmaskLeft);
		FInputCondition Right;
		FInputBitmask BitmaskRight;
		BitmaskRight.InputFlag = INP_Right;
		Right.Sequence.Add(BitmaskRight);
		if ((CheckInput(Left) && !CheckInput(Right) && PosY > GroundHeight) || GetCurrentStateName(StateMachine_Primary)
			==
			State_Universal_AirBlock)
		{
			if (PrimaryStateMachine.StateNames.Contains(State_Universal_AirBlock))
			{
				Left.Method = EInputMethod::PositiveEdge;
				return true;
			}
		}
		FInputCondition Input1;
		FInputBitmask BitmaskDownLeft;
		BitmaskDownLeft.InputFlag = INP_DownLeft;
		BitmaskDownLeft.Lenience = 12;
		Input1.Sequence.Add(BitmaskDownLeft);
		Input1.Method = EInputMethod::Strict;
		if ((CheckInput(Input1) || GetCurrentStateName(StateMachine_Primary) == State_Universal_CrouchBlock) &&
			BlockType != BLK_High && !
			CheckInput(Right))
		{
			if (PrimaryStateMachine.StateNames.Contains(State_Universal_CrouchBlock))
			{
				Input1.Method = EInputMethod::PositiveEdge;
				return true;
			}
		}
		FInputCondition Input4;
		Input4.Sequence.Add(BitmaskLeft);
		Input4.Method = EInputMethod::Strict;
		if ((CheckInput(Input4) || GetCurrentStateName(StateMachine_Primary) == State_Universal_StandBlock) && BlockType
			!= BLK_Low && !
			CheckInput(Right))
		{
			if (PrimaryStateMachine.StateNames.Contains(State_Universal_StandBlock))
			{
				Input4.Method = EInputMethod::PositiveEdge;
				return true;
			}
		}
	}
	return false;
}

void APlayerObject::HandleBlockAction()
{
	AttackOwner->Hitstop = ReceivedHit.Hitstop;
	Hitstop = ReceivedHit.Hitstop + ReceivedHitCommon.EnemyBlockstopModifier;
	StunTime = ReceivedHitCommon.Blockstun;
	StunTimeMax = ReceivedHitCommon.Blockstun;

	FInputCondition Input1;
	FInputBitmask BitmaskDownLeft;
	BitmaskDownLeft.InputFlag = INP_DownLeft;
	Input1.Sequence.Add(BitmaskDownLeft);
	Input1.Method = EInputMethod::Strict;
	switch (ReceivedHitCommon.AttackLevel)
	{
	case 0:
	default:
		GotoLabel(State_Label_Block_Level1);
		break;
	case 1:
		GotoLabel(State_Label_Block_Level1);
		break;
	case 2:
		GotoLabel(State_Label_Block_Level2);
		break;
	case 3:
		GotoLabel(State_Label_Block_Level2);
		break;
	case 4:
		GotoLabel(State_Label_Block_Level3);
		break;
	case 5:
		GotoLabel(State_Label_Block_Level3);
		break;
	}
	// Madrone change: training auto guard blocks by the rules: crouching against lows, standing against overheads, and
	// in its own stance against mids (no held inputs to read the pose from).
	const bool bAutoGuard = GameState && GameState->ShouldAutoGuard(this);
	const EBlockType AutoBlockType = ReceivedHitCommon.BlockType;
	const bool bAutoCrouch = AutoBlockType == BLK_Low || (AutoBlockType == BLK_Mid && Stance == ACT_Crouching);
	if (Stance == ACT_Jumping || GetCurrentStateName(StateMachine_Primary) == State_Universal_AirBlock)
	{
		BufferedStateName = State_Universal_AirBlock;
	}
	else if (bAutoGuard ? bAutoCrouch : (CheckInput(Input1) || GetCurrentStateName(StateMachine_Primary) == State_Universal_CrouchBlock))
	{
		PosY = GroundHeight;
		BufferedStateName = State_Universal_CrouchBlock;
	}
	else
	{
		PosY = GroundHeight;
		BufferedStateName = State_Universal_StandBlock;
	}
}

void APlayerObject::HandleProximityBlock()
{
	if (!(Enemy->AttackFlags & ATK_HitActive) || !IsCorrectBlock(Enemy->HitCommon.BlockType)
		|| (CalculateDistanceBetweenPoints(DIST_DistanceX, OBJ_Self, POS_Self, OBJ_Enemy, POS_Self) > Enemy->HitCommon.
			ProximityBlockDistanceX
			|| CalculateDistanceBetweenPoints(DIST_DistanceY, OBJ_Self, POS_Self, OBJ_Enemy, POS_Self) > Enemy->
			HitCommon.ProximityBlockDistanceY))
	{
		if (PrimaryStateMachine.CurrentState->StateType == EStateType::Blockstun && StunTime <= 0)
		{
			if (Stance == ACT_Standing)
			{
				JumpToStatePrimary(State_Universal_StandBlockEnd);
			}
			else if (Stance == ACT_Crouching)
			{
				JumpToStatePrimary(State_Universal_CrouchBlockEnd);
			}
			else
			{
				JumpToStatePrimary(State_Universal_AirBlockEnd);
			}
		}
		return;
	}
	if (!(GetEnableFlags(StateMachine_Primary) & ENB_ProximityBlock))
		return;
	// Madrone change: proximity guard is a battle rule, off by default (it entered the guard state, with its sound,
	// before hits that then whiffed or were blocked again on arrival).
	if (!GetDefault<UNightSkyBattleRules>()->bProximityGuard)
		return;
	// Madrone change: no proximity guard under training auto guard. The dummy blocks once, when the hit arrives (auto
	// guard picks the stance), instead of entering the guard state early and again on the hit (the block state's sound
	// played twice).
	if (GameState && GameState->ShouldAutoGuard(this))
		return;

	FInputCondition Input1;
	FInputBitmask BitmaskDownLeft;
	BitmaskDownLeft.InputFlag = INP_DownLeft;
	Input1.Sequence.Add(BitmaskDownLeft);
	Input1.Method = EInputMethod::Strict;
	GotoLabel(State_Label_Block_PreGuard);
	// Madrone change: training auto guard picks the guard by the attack (crouch for lows, stand for overheads).
	const EBlockType AutoBlockType = Enemy->HitCommon.BlockType;
	const bool bAutoGuard = GameState && GameState->ShouldAutoGuard(this);
	const bool bAutoCrouch = AutoBlockType == BLK_Low || (AutoBlockType == BLK_Mid && Stance == ACT_Crouching);
	if (PosY > GroundHeight)
	{
		JumpToStatePrimary(State_Universal_AirBlock, true);
		Stance = ACT_Jumping;
	}
	else if (bAutoGuard ? bAutoCrouch : CheckInput(Input1))
	{
		JumpToStatePrimary(State_Universal_CrouchBlock, true);
		Stance = ACT_Crouching;
	}
	else
	{
		JumpToStatePrimary(State_Universal_StandBlock, true);
		Stance = ACT_Standing;
	}
}

void APlayerObject::EmptyStateMachine()
{
	PrimaryStateMachine.States.Empty();
	PrimaryStateMachine.StateNames.Empty();
	PrimaryStateMachine.CurrentState = nullptr;
	for (auto& StateMachine : SubStateMachines)
	{
		StateMachine.States.Empty();
		StateMachine.StateNames.Empty();
		StateMachine.CurrentState = nullptr;
	}
	
	CommonSubroutineNames.Empty();
	CommonSubroutines.Empty();
	
	SubroutineNames.Empty();
	Subroutines.Empty();
	
	CommonObjectStates.Empty();
	CommonObjectStateNames.Empty();
	
	ObjectStates.Empty();
	ObjectStateNames.Empty();
}

void APlayerObject::HandleBufferedState()
{
	HandleBufferedState(PrimaryStateMachine);
}

void APlayerObject::HandleBufferedState(FStateMachine& StateMachine)
{
	if (BufferedStateName != FGameplayTag::EmptyTag)
	{
		// Madrone change: a buffered simple-input move keeps its reduced damage (hit reactions buffer other states)
		bEnteringSimpleInput = BufferedSimpleStateName.IsValid() && BufferedSimpleStateName == BufferedStateName;
		const bool bEntered = StateMachine.ForceSetState(BufferedStateName);
		bEnteringSimpleInput = false;
		if (bEntered)
		{
			BufferedSimpleStateName = FGameplayTag::EmptyTag;
			BufferedStateName = FGameplayTag::EmptyTag;
			GotoLabelActive = false;
			switch (StateMachine.CurrentState->EntryStance)
			{
			case EEntryStance::Standing:
				Stance = ACT_Standing;
				break;
			case EEntryStance::Crouching:
				Stance = ACT_Crouching;
				break;
			case EEntryStance::Jumping:
				Stance = ACT_Jumping;
				break;
			default:
				break;
			}
		}
	}
}

bool APlayerObject::HandleStateCondition(EStateCondition StateCondition) const
{
	switch (StateCondition)
	{
	case EStateCondition::None:
		return true;
	case EStateCondition::AirJumpOk:
		if (CurrentAirJumpCount > 0)
			return true;
		break;
	case EStateCondition::AirJumpMinimumHeight:
		if (SpeedY <= 0 || PosY >= 122500)
			return true;
		break;
	case EStateCondition::AirDashOk:
		if (CurrentAirDashCount > 0)
			return true;
		break;
	case EStateCondition::AirDashMinimumHeight:
		if (PosY > AirDashMinimumHeight && SpeedY > 0)
			return true;
		if (PosY > 70000 && SpeedY <= 0)
			return true;
		break;
	case EStateCondition::IsAttacking:
		return AttackFlags & ATK_IsAttacking;
	case EStateCondition::HitstopCancel:
		return Hitstop > 0 && AttackFlags & ATK_IsAttacking;
	case EStateCondition::IsStunned:
		return CheckIsStunned();
	case EStateCondition::CloseNormal:
		if (abs(PosX - Enemy->PosX) < CloseNormalRange && (PlayerFlags & PLF_ForceEnableFarNormal) == 0)
			return true;
		break;
	case EStateCondition::FarNormal:
		if (abs(PosX - Enemy->PosX) > CloseNormalRange || PlayerFlags & PLF_ForceEnableFarNormal)
			return true;
		break;
	case EStateCondition::CanTag2nd:
		if (GameState->CanTag(this, 1))
			return true;
		break;
	case EStateCondition::CanTag3rd:
		if (GameState->CanTag(this, 2))
			return true;
		break;
	case EStateCondition::MeterNotZero:
		if (GameState->BattleState.Meter[PlayerIndex] > 0)
			return true;
		break;
	case EStateCondition::MeterQuarterBar:
		if (GameState->BattleState.Meter[PlayerIndex] >= 2500)
			return true;
		break;
	case EStateCondition::MeterHalfBar:
		if (GameState->BattleState.Meter[PlayerIndex] >= 5000)
			return true;
		break;
	case EStateCondition::MeterOneBar:
		if (GameState->BattleState.Meter[PlayerIndex] >= 10000)
			return true;
		break;
	case EStateCondition::MeterTwoBars:
		if (GameState->BattleState.Meter[PlayerIndex] >= 20000)
			return true;
		break;
	case EStateCondition::MeterThreeBars:
		if (GameState->BattleState.Meter[PlayerIndex] >= 30000)
			return true;
		break;
	case EStateCondition::MeterFourBars:
		if (GameState->BattleState.Meter[PlayerIndex] >= 40000)
			return true;
		break;
	case EStateCondition::MeterFiveBars:
		if (GameState->BattleState.Meter[PlayerIndex] >= 50000)
			return true;
		break;
	case EStateCondition::RecoverableHealthNotZero:
		// Madrone change: training refills health (and empties recoverable health) every frame: Baroque Cancel is free there.
		if (RecoverableHealth > 0 || (GameState && GameState->GameInstance && GameState->GameInstance->IsTraining))
			return true;
#if !UE_BUILD_SHIPPING
		if (CVarBaroqueCancelFree.GetValueOnGameThread() != 0) return true;
#endif
		break;
	case EStateCondition::PlayerReg1True:
		return PlayerReg1 != 0;
	case EStateCondition::PlayerReg2True:
		return PlayerReg2 != 0;
	case EStateCondition::PlayerReg3True:
		return PlayerReg3 != 0;
	case EStateCondition::PlayerReg4True:
		return PlayerReg4 != 0;
	case EStateCondition::PlayerReg5True:
		return PlayerReg5 != 0;
	case EStateCondition::PlayerReg6True:
		return PlayerReg6 != 0;
	case EStateCondition::PlayerReg7True:
		return PlayerReg7 != 0;
	case EStateCondition::PlayerReg8True:
		return PlayerReg8 != 0;
	case EStateCondition::PlayerReg1False:
		return PlayerReg1 == 0;
	case EStateCondition::PlayerReg2False:
		return PlayerReg2 == 0;
	case EStateCondition::PlayerReg3False:
		return PlayerReg3 == 0;
	case EStateCondition::PlayerReg4False:
		return PlayerReg4 == 0;
	case EStateCondition::PlayerReg5False:
		return PlayerReg5 == 0;
	case EStateCondition::PlayerReg6False:
		return PlayerReg6 == 0;
	case EStateCondition::PlayerReg7False:
		return PlayerReg7 == 0;
	case EStateCondition::PlayerReg8False:
		return PlayerReg8 == 0;
	default:
		break;
	}
	return false;
}

bool APlayerObject::FindChainCancelOption(const FGameplayTag Name, FStateMachine& StateMachine)
{
	if (AttackFlags & ATK_HasHit && CancelFlags & CNC_ChainCancelEnabled)
	{
		if (CheckReverseBeat(Name, StateMachine))
			return true;
		for (int i = 0; i < ChainCancelOptions.Num(); i++)
		{
			if (ChainCancelOptions[i] == StateMachine.GetStateIndex(Name) && ChainCancelOptions[i] != INDEX_NONE)
			{
				return CheckMovesUsedInChain(Name, StateMachine);
			}
		}
	}
	return false;
}

bool APlayerObject::FindAutoComboCancelOption(const FGameplayTag Name, FStateMachine& StateMachine)
{
	if (AttackFlags & ATK_HasHit && CancelFlags & CNC_ChainCancelEnabled)
	{
		for (int i = 0; i < 8; i++)
		{
			if (AutoComboCancels[i] == StateMachine.GetStateIndex(Name) && AutoComboCancels[i] != INDEX_NONE)
			{
				return CheckMovesUsedInChain(Name, StateMachine);
			}
		}
	}
	return false;
}

bool APlayerObject::FindWhiffCancelOption(const FGameplayTag Name, FStateMachine& StateMachine)
{
	if (CancelFlags & CNC_WhiffCancelEnabled)
	{
		if (CheckReverseBeat(Name, StateMachine))
			return true;
		for (int i = 0; i < WhiffCancelOptions.Num(); i++)
		{
			if (WhiffCancelOptions[i] == StateMachine.GetStateIndex(Name) && WhiffCancelOptions[i] != INDEX_NONE)
			{
				return CheckMovesUsedInChain(Name, StateMachine);
			}
		}
	}
	return false;
}

bool APlayerObject::FindBaroqueCancelOption(const UState* State, FStateMachine& StateMachine)
{
	if (State->StateType == EStateType::BaroqueCancel)
	{
		return true;
	}
	return false;
}

bool APlayerObject::CheckReverseBeat(const FGameplayTag Name, FStateMachine& StateMachine)
{
	if (!CanReverseBeat || (CancelFlags & CNC_EnableReverseBeat) == 0)
		return false;
	
	const int32 Index = StateMachine.GetStateIndex(Name);
	if (!StateMachine.States[Index]->bEnableReverseBeat) return false;
	
	if (StateMachine.CurrentState->StateType == EStateType::NormalAttack
		&& Index != INDEX_NONE && StateMachine.States[Index]->StateType == EStateType::NormalAttack)
	{
		return CheckMovesUsedInChain(Name, StateMachine);
	}
	return false;
}

bool APlayerObject::CheckMovesUsedInChain(const FGameplayTag Name, FStateMachine& StateMachine)
{
	int32 Usages = 0;
	for (const int32 Index : MovesUsedInChain)
	{
		if (Index == StateMachine.GetStateIndex(Name) && Index != INDEX_NONE)
			Usages++;
	}
	if (CanReverseBeat && Usages)
	{
		auto LastMove = MovesUsedInChain.Last();
		if (LastMove != StateMachine.GetStateIndex(Name))
		{
			return false;
		}
	}

	const auto StateIndex = StateMachine.GetStateIndex(Name);
	if (StateIndex == INDEX_NONE) return false;
	const auto State = StateMachine.States[StateIndex];
	
	if (Usages < State->MaxChain || State->MaxChain == -1)
	{
		return true;
	}
	return false;
}

void APlayerObject::ThrowExe()
{
	JumpToStatePrimary(ExeStateName);
	PlayerFlags &= ~PLF_ThrowActive;
}

void APlayerObject::HandleThrowCollision()
{
	if ((Enemy->InvulnFlags & INV_ThrowInvulnerable) == 0 && !Enemy->ThrowInvulnerableTimer
		&& !Enemy->ThrowResistTimer && !Enemy->CheckIsStunned()
		&& ((Enemy->PosY <= Enemy->GroundHeight && PosY <= GroundHeight)
			|| (Enemy->PosY > Enemy->GroundHeight && PosY > GroundHeight)))
	{
		FInputCondition Left;
		FInputBitmask BitmaskLeft;
		BitmaskLeft.InputFlag = INP_Left;
		BitmaskLeft.Lenience = 1;
		Left.Sequence.Add(BitmaskLeft);
		Left.Method = EInputMethod::Strict;

		if (CanProximityThrow)
		{
			if (ActionTime == 0 && PrimaryStateMachine.CurrentState->StateType == EStateType::NormalAttack)
			{
				FInputCondition Right;
				FInputBitmask BitmaskRight;
				BitmaskRight.InputFlag = INP_Right;
				BitmaskRight.Lenience = 1;
				Right.Sequence.Add(BitmaskRight);
				Right.Method = EInputMethod::Strict;

				if (CheckInput(ProximityThrowInput) && (CheckInput(Left) || CheckInput(Right)))
				{
					if (PosY <= GroundHeight)
						CallSubroutine(Subroutine_ThrowParam_Ground);
					else
						CallSubroutine(Subroutine_ThrowParam_Air);
				}
			}
			else
			{
				SetThrowActive(false);
			}
		}

		int ThrowPosX;
		if (Direction == DIR_Right)
			ThrowPosX = R + ThrowRange;
		else
			ThrowPosX = L - ThrowRange;
		if (AttackFlags & ATK_IsAttacking && PlayerFlags & PLF_ThrowActive
			&& ((PosX <= Enemy->PosX && ThrowPosX >= Enemy->L)
				|| (PosX > Enemy->PosX && ThrowPosX <= Enemy->R))
			&& T >= Enemy->B && B <= Enemy->T)
		{
			Enemy->JumpToStatePrimary(State_Universal_ThrowLock);
			Enemy->PlayerFlags |= PLF_IsThrowLock;
			Enemy->StunTime = 0x7FFFFFFF;
			Enemy->ThrowTechTimer = ThrowTechWindow;
			Enemy->AttackOwner = this;
			ThrowExe();
		}
	}
}

bool APlayerObject::CheckKaraCancel(EStateType InStateType, const FGameplayTag& CustomStateType, const FStateMachine& StateMachine)
{
	if ((CancelFlags & CNC_EnableKaraCancel) == 0 || PlayerFlags & PLF_DidKaraCancel)
	{
		return false;
	}

	if (ActionTime >= 3)
		return false;

	if (InStateType == StateMachine.CurrentState->StateType && CustomStateType == StateMachine.CurrentState->CustomStateType)
	{
		PlayerFlags |= PLF_DidKaraCancel;
		return true;
	}
	if (InStateType == EStateType::SpecialAttack && StateMachine.CurrentState->StateType >=
		EStateType::NormalAttack && StateMachine.CurrentState->StateType < EStateType::SpecialAttack)
	{
		PlayerFlags |= PLF_DidKaraCancel;
		return true;
	}
	if (InStateType == EStateType::SuperAttack && StateMachine.CurrentState->StateType >=
		EStateType::NormalAttack && StateMachine.CurrentState->StateType < EStateType::SuperAttack)
	{
		PlayerFlags |= PLF_DidKaraCancel;
		return true;
	}

	return false;
}

bool APlayerObject::CheckObjectPreventingState(int InObjectID) const
{
	if (InObjectID != 0)
	{
		for (int i = GameState->Players.Num(); i < GameState->BattleState.ActiveObjectCount; i++)
		{
			if (GameState->SortedObjects[i]->Player == this && GameState->SortedObjects[i]->ObjectID == InObjectID)
				return true;
		}
	}
	return false;
}

// Madrone change: a ricochet wall bounce leaves with the speed the fighter hit the wall with (the bounce below turns x around
// and applies the rates). Read before HaltMomentum clears it.
void APlayerObject::ApplyRicochetWallBounceSpeed()
{
	if (!ReceivedHit.WallBounce.WallBounceRicochet) return;
	ReceivedHit.WallBounce.WallBounceXSpeed = FMath::Abs(SpeedX);
	ReceivedHit.WallBounce.WallBounceYSpeed = SpeedY;
}

// Madrone change: no character had a State.Universal.WallBounce state, so a wall bounce halted the fighter (speed and
// gravity zeroed) and left it in its launch state, stuck in the air. Without one, bounce into the face-down launch state
// (or Launch.B, all the Manny library has) like a ground bounce does: entering it applies the bounce's speed and gravity.
FGameplayTag APlayerObject::WallBounceStateName()
{
	if (PrimaryStateMachine.StateNames.Contains(State_Universal_WallBounce)) return State_Universal_WallBounce;
	EnableCancelIntoSelf(true); // re-entering the launch state it's already in
	if (PrimaryStateMachine.StateNames.Contains(State_Universal_Launch_F)) return State_Universal_Launch_F;
	return State_Universal_Launch_B; // the Manny library only has Launch.B
}

void APlayerObject::HandleWallBounce()
{
	if (ReceivedHit.WallBounce.WallBounceInCornerOnly)
	{
		if ((PlayerFlags & PLF_TouchingWall) && 
			(GameState->BattleState.ScreenData.ScreenWorldCenterX + GameState->BattleState.ScreenData.ScreenWorldWidth / 2
			>= GameState->BattleState.ScreenData.StageBoundsRight ||
			GameState->BattleState.ScreenData.ScreenWorldCenterX - GameState->BattleState.ScreenData.ScreenWorldWidth / 2
			<= GameState->BattleState.ScreenData.StageBoundsLeft))
		{
			if (ReceivedHit.WallBounce.WallBounceCount > 0)
			{
				PlayCommonSound(Sound_Landing_Crash);
				PlayCommonSound(Sound_WallBounce); // Madrone change
				CreateCommonParticle(Particle_WallBounce, POS_Self);
				ReceivedHit.GroundBounce.GroundBounceCount = 0;
				PlayerFlags &= ~PLF_TouchingWall;
				ReceivedHit.WallBounce.WallBounceCount--;
				ApplyRicochetWallBounceSpeed(); // Madrone change
				ReceivedHit.GroundPushbackX = 0;
				ReceivedHit.AirPushbackX = -ReceivedHit.WallBounce.WallBounceXSpeed * ReceivedHit.WallBounce.WallBounceXRate / 100;
				ReceivedHit.AirPushbackY = ReceivedHit.WallBounce.WallBounceYSpeed * ReceivedHit.WallBounce.
					WallBounceYRate / 100;
				ReceivedHit.Gravity = ReceivedHit.WallBounce.WallBounceGravity;
				if (ReceivedHit.WallBounce.WallBounceUntech > 0)
					ReceivedHit.Untech = ReceivedHit.WallBounce.WallBounceUntech;
				else
					ReceivedHit.Untech = StunTime;
				StunTime = INT_MAX;
				ReceivedHit.Hitstop = ReceivedHit.WallBounce.WallBounceStop;
				ReceivedHit.GroundHitAction = HACT_AirFaceDown;
				ReceivedHit.AirHitAction = HACT_AirFaceDown;
				ReceivedHit.Position = FHitPosition();
				ReceivedHit.AirPushbackXOverTime = FHitValueOverTime();
				ReceivedHit.AirPushbackYOverTime = FHitValueOverTime();
				ReceivedHit.GravityOverTime = FHitValueOverTime();
				HaltMomentum();
				BufferedStateName = WallBounceStateName(); // Madrone change

				int32 FinalHitstop = ReceivedHit.Hitstop;

				Hitstop = FinalHitstop;
				HandleBufferedState(PrimaryStateMachine);
			}
		}
		return;
	}
	if (PlayerFlags & PLF_TouchingWall)
	{
		if (ReceivedHit.WallBounce.WallBounceCount > 0)
		{
			PlayCommonSound(Sound_Landing_Crash);
			PlayCommonSound(Sound_WallBounce); // Madrone change
			CreateCommonParticle(Particle_WallBounce, POS_Self);
			ReceivedHit.GroundBounce.GroundBounceCount = 0;
			PlayerFlags &= ~PLF_TouchingWall;
			ReceivedHit.WallBounce.WallBounceCount--;
			ApplyRicochetWallBounceSpeed(); // Madrone change
			ReceivedHit.GroundPushbackX = 0;
			ReceivedHit.AirPushbackX = -ReceivedHit.WallBounce.WallBounceXSpeed * ReceivedHit.WallBounce.WallBounceXRate / 100;
			ReceivedHit.AirPushbackY = ReceivedHit.WallBounce.WallBounceYSpeed * ReceivedHit.WallBounce.WallBounceYRate
				/ 100;
			ReceivedHit.Gravity = ReceivedHit.WallBounce.WallBounceGravity;
			if (ReceivedHit.WallBounce.WallBounceUntech > 0)
				ReceivedHit.Untech = ReceivedHit.WallBounce.WallBounceUntech;
			else
				ReceivedHit.Untech = StunTime;
			StunTime = INT_MAX;
			ReceivedHit.Hitstop = ReceivedHit.WallBounce.WallBounceStop;
			ReceivedHit.GroundHitAction = HACT_AirFaceDown;
			ReceivedHit.AirHitAction = HACT_AirFaceDown;
			ReceivedHit.Position = FHitPosition();
			ReceivedHit.AirPushbackXOverTime = FHitValueOverTime();
			ReceivedHit.AirPushbackYOverTime = FHitValueOverTime();
			ReceivedHit.GravityOverTime = FHitValueOverTime();
			HaltMomentum();
			BufferedStateName = WallBounceStateName(); // Madrone change

			int32 FinalHitstop = ReceivedHit.Hitstop;

			Hitstop = FinalHitstop;
			HandleBufferedState(PrimaryStateMachine);
		}
	}
}

void APlayerObject::HandleGroundBounce()
{
	CreateCommonParticle(Particle_JumpSmoke_Land, POS_Player);
	PlayCommonSound(Sound_GroundBounce); // Madrone change
	ReceivedHit.GroundBounce.GroundBounceCount--;
	ReceivedHit.GroundPushbackX = 0;
	if (SpeedX > 0)
		ReceivedHit.AirPushbackX = -ReceivedHit.GroundBounce.GroundBounceXSpeed * ReceivedHit.GroundBounce.
			GroundBounceXRate / 100;
	else
		ReceivedHit.AirPushbackX = ReceivedHit.GroundBounce.GroundBounceXSpeed * ReceivedHit.GroundBounce.
			GroundBounceXRate / 100;
	ReceivedHit.AirPushbackY = ReceivedHit.GroundBounce.GroundBounceYSpeed * ReceivedHit.GroundBounce.GroundBounceYRate / 100;
	ReceivedHit.Gravity = ReceivedHit.GroundBounce.GroundBounceGravity;
	if (ReceivedHit.GroundBounce.GroundBounceUntech > 0)
		ReceivedHit.Untech = ReceivedHit.GroundBounce.GroundBounceUntech;
	else
		ReceivedHit.Untech = StunTime;
	ReceivedHit.Hitstop = ReceivedHit.GroundBounce.GroundBounceStop;
	ReceivedHit.GroundHitAction = HACT_AirFaceUp;
	ReceivedHit.AirHitAction = HACT_AirFaceUp;
	ReceivedHit.Position = FHitPosition();
	ReceivedHit.AirPushbackXOverTime = FHitValueOverTime();
	ReceivedHit.AirPushbackYOverTime = FHitValueOverTime();
	ReceivedHit.GravityOverTime = FHitValueOverTime();
	EnableCancelIntoSelf(true);
	PosY = GroundHeight + 1;
	switch (ReceivedHit.AirHitAction)
	{
	case HACT_AirFaceUp:
	default:
		BufferedStateName = State_Universal_Launch_B;
		break;
	case HACT_AirVertical:
		BufferedStateName = State_Universal_Launch_V;
		break;
	case HACT_AirFaceDown:
		BufferedStateName = State_Universal_Launch_F;
		break;
	}

	Hitstop = ReceivedHit.GroundBounce.GroundBounceStop;
}

void APlayerObject::SetComponentVisibility() const
{
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (int i = 0; i < Components.Num(); i++)
	{
		UPrimitiveComponent* Component = Components[i];
		Component->SetVisibility(ComponentVisible[i]);
	}
}

void APlayerObject::UpdateVisualsNoRollback()
{
	Super::UpdateVisualsNoRollback();

	for (const auto& LinkActor : StoredLinkActors)
	{
		if (!LinkActor.StoredActor) continue;
		LinkActor.StoredActor->SetActorHiddenInGame(!LinkActor.bIsActive);
	}
	SetComponentVisibility();
	
	TArray<USkeletalMeshComponent*> SkeletalMeshComponents;
	GetComponents(USkeletalMeshComponent::StaticClass(), SkeletalMeshComponents);

	for (auto SkeletalMeshComponent : SkeletalMeshComponents)
	{
		if (!SkeletalMeshComponent->IsVisible() || !IsValid(SkeletalMeshComponent->GetAnimInstance())) continue;
		SkeletalMeshComponent->GetAnimInstance()->UpdateAnimation(OneFrame, false); 
		SkeletalMeshComponent->TickAnimation(OneFrame, false); 
		SkeletalMeshComponent->TickPose(OneFrame, true);  
	}
}

void APlayerObject::AddState(FGameplayTag Name, UState* State, FGameplayTag StateMachineName)
{
	auto& StateMachine = GetStateMachine(StateMachineName);

	StateMachine.Parent = this;
	StateMachine.AddState(Name, State);
}

void APlayerObject::AddObjectState(FGameplayTag Name, UState* State, bool IsCommon)
{
	State->Parent = this;
	if (IsCommon)
	{
		CommonObjectStates.Add(State);
		CommonObjectStateNames.Add(Name);
	}
	else
	{
		ObjectStates.Add(State);
		ObjectStateNames.Add(Name);
	}
}

void APlayerObject::AddSubroutine(FGameplayTag Name, USubroutine* Subroutine, bool IsCommon)
{
	Subroutine->Parent = this;
	if (IsCommon)
	{
		CommonSubroutines.Add(Subroutine);
		CommonSubroutineNames.Add(Name);
	}
	else
	{
		Subroutines.Add(Subroutine);
		SubroutineNames.Add(Name);
	}
}

void APlayerObject::TakeDirectDamage(float Damage) //madrone change
{
	CurrentHealth -= Damage;
	GameState->BattleHudActor->TopWidget->PlayTookDamageAnim(!TeamIndex);
}

void APlayerObject::SetHealth(int Value)
{
	CurrentHealth = Value;
}

void APlayerObject::AddHealth(int Value)
{
	CurrentHealth += Value;
}

void APlayerObject::SetRecoverableHealth(int Value)
{
	RecoverableHealth = Value;
}

void APlayerObject::AddRecoverableHealth(int Value)
{
	RecoverableHealth += Value;
}

void APlayerObject::RecoverHealth(int Value)
{
	if (Value <= RecoverableHealth)
	{
		CurrentHealth += Value;
		RecoverableHealth -= Value;
	}
	else
	{
		CurrentHealth += RecoverableHealth;
		RecoverableHealth = 0;
	}
}

void APlayerObject::UseMeter(int Use)
{
	if (!GameState) return;
	GameState->BattleState.Meter[PlayerIndex] -= Use;
}

void APlayerObject::AddMeter(int Meter)
{
	if (!GameState) return;
	if (MeterCooldownTimer > 0)
		Meter /= 10;
	GameState->BattleState.Meter[PlayerIndex] += Meter;
}

void APlayerObject::SetMeterCooldownTimer(int Timer)
{
	MeterCooldownTimer = Timer;
}

void APlayerObject::SetStance(EActionStance InStance)
{
	Stance = InStance;
}

// Madrone change: foot IK flags for the live retarget (presentation only).
namespace
{
	uint8 FootIKBits(const EFootIKSide Foot)
	{
		switch (Foot)
		{
		case EFootIKSide::Left: return 1;
		case EFootIKSide::Right: return 2;
		default: return 3;
		}
	}
}

void APlayerObject::EnableFootIK(const EFootIKSide Foot)
{
	FootIKFlags |= FootIKBits(Foot);
}

void APlayerObject::DisableFootIK(const EFootIKSide Foot)
{
	FootIKFlags &= ~FootIKBits(Foot);
}

void APlayerObject::SetFootIK(const EFootIK Mode)
{
	switch (Mode)
	{
	case EFootIK::None: FootIKFlags = 0; break;
	case EFootIK::LeftFoot: FootIKFlags = 1; break;
	case EFootIK::RightFoot: FootIKFlags = 2; break;
	default: FootIKFlags = 3; break;
	}
}

bool APlayerObject::IsFootIKEnabled(const EFootIKSide Foot) const
{
	const uint8 Bits = FootIKBits(Foot);
	return (FootIKFlags & Bits) == Bits;
}

bool APlayerObject::JumpToStatePrimary(FGameplayTag NewName, bool IsLabel)
{
	return JumpToState(NewName, StateMachine_Primary, IsLabel);
}

bool APlayerObject::JumpToState(FGameplayTag NewName, FGameplayTag StateMachineName, bool IsLabel)
{
	if (!GameState && !CharaSelectGameState) return false;
	GotoLabelActive = IsLabel;
	FStateMachine& StateMachine = GetStateMachine(StateMachineName);
	// Madrone change: a Baroque Cancel jumped to (by a state, a sequence or a test) gets its kind like a pressed one.
	if (const int32 Index = StateMachine.GetStateIndex(NewName); !IsLabel && StateMachine.States.IsValidIndex(Index)
		&& StateMachine.States[Index]->StateType == EStateType::BaroqueCancel && StateMachine.CurrentState
		&& StateMachine.CurrentState->StateType != EStateType::BaroqueCancel)
	{
		BaroqueCancelType = WorkOutBaroqueCancelType();
		BaroqueDrift = WorkOutBaroqueDrift(StateMachine.States[Index]);
	}
	if (StateMachine.ForceSetState(NewName) && StateMachine.CurrentState != nullptr)
	{
		switch (StateMachine.CurrentState->EntryStance)
		{
		case EEntryStance::Standing:
			Stance = ACT_Standing;
			break;
		case EEntryStance::Crouching:
			Stance = ACT_Crouching;
			break;
		case EEntryStance::Jumping:
			Stance = ACT_Jumping;
			break;
		default:
			break;
		}
		return true;
	}
	return false;
}


bool APlayerObject::JumpToStateByClassPrimary(TSubclassOf<UState> Class, bool IsLabel)
{
	return JumpToStateByClass(Class, StateMachine_Primary, IsLabel);
}

bool APlayerObject::JumpToStateByClass(TSubclassOf<UState> Class, FGameplayTag StateMachineName, bool IsLabel)
{
	if (!GameState && !CharaSelectGameState) return false;
	GotoLabelActive = IsLabel;
	FStateMachine& StateMachine = GetStateMachine(StateMachineName);
	if (StateMachine.ForceSetState(Class) && StateMachine.CurrentState != nullptr)
	{
		switch (StateMachine.CurrentState->EntryStance)
		{
		case EEntryStance::Standing:
			Stance = ACT_Standing;
			break;
		case EEntryStance::Crouching:
			Stance = ACT_Crouching;
			break;
		case EEntryStance::Jumping:
			Stance = ACT_Jumping;
			break;
		default:
			break;
		}
		return true;
	}
	return false;
}

FGameplayTag APlayerObject::GetCurrentStateName(FGameplayTag StateMachineName)
{
	if (!GetStateMachine(StateMachineName).CurrentState) return FGameplayTag::EmptyTag;
	return GetStateMachine(StateMachineName).CurrentState->Name;
}

FGameplayTag APlayerObject::GetLastStateName() const
{
	return LastStateName;
}

FGameplayTag APlayerObject::GetStateEntryName() const
{
	return StateEntryName;
}

FStateMachine& APlayerObject::GetStateMachine(FGameplayTag StateMachineName)
{
	for (auto& StateMachine : SubStateMachines)
	{
		if (StateMachineName == StateMachine.StateMachineName)
		{
			return StateMachine;
		}
	}
	if (StateMachineName != StateMachine_Primary && StateMachineName != FGameplayTag::EmptyTag)
	{
		UE_LOGFMT(LogCore, Error, "State machine `{Name}` was not found, returning primary.",
		          ("Name", StateMachineName.ToString()));
	}
	return PrimaryStateMachine;
}

EStateType APlayerObject::GetStateType() const
{
	return PrimaryStateMachine.CurrentState->StateType;
}

bool APlayerObject::CheckStateEnabled(EStateType StateType, FGameplayTag CustomStateType, FGameplayTag StateMachineName)
{
	switch (StateType)
	{
	case EStateType::Standing:
		if (GetEnableFlags(StateMachineName) & ENB_Standing)
			return true;
		break;
	case EStateType::Crouching:
		if (GetEnableFlags(StateMachineName) & ENB_Crouching)
			return true;
		break;
	case EStateType::NeutralJump:
	case EStateType::ForwardJump:
	case EStateType::BackwardJump:
		if (GetEnableFlags(StateMachineName) & ENB_Jumping || (CancelFlags & CNC_JumpCancel && AttackFlags & ATK_HasHit
			&& AttackFlags &
			ATK_IsAttacking))
			return true;
		break;
	case EStateType::ForwardWalk:
		if (GetEnableFlags(StateMachineName) & ENB_ForwardWalk)
			return true;
		break;
	case EStateType::BackwardWalk:
		if (GetEnableFlags(StateMachineName) & ENB_BackWalk)
			return true;
		break;
	case EStateType::ForwardDash:
		if (GetEnableFlags(StateMachineName) & ENB_ForwardDash)
			return true;
		break;
	case EStateType::BackwardDash:
		if (GetEnableFlags(StateMachineName) & ENB_BackDash)
			return true;
		break;
	case EStateType::ForwardAirDash:
		if (GetEnableFlags(StateMachineName) & ENB_ForwardAirDash || (CancelFlags & CNC_FAirDashCancel && AttackFlags &
			ATK_HasHit &&
			AttackFlags & ATK_IsAttacking))
			return true;
		break;
	case EStateType::BackwardAirDash:
		if (GetEnableFlags(StateMachineName) & ENB_BackAirDash || (CancelFlags & CNC_BAirDashCancel && AttackFlags &
			ATK_HasHit &&
			AttackFlags & ATK_IsAttacking))
			return true;
		break;
	case EStateType::NormalAttack:
		if (GetEnableFlags(StateMachineName) & ENB_NormalAttack)
			return true;
		break;
	case EStateType::SpecialAttack:
		if (GetEnableFlags(StateMachineName) & ENB_SpecialAttack || (CancelFlags & CNC_SpecialCancel && AttackFlags &
			ATK_HasHit &&
			AttackFlags & ATK_IsAttacking))
			return true;
		break;
	case EStateType::SuperAttack:
		if (GetEnableFlags(StateMachineName) & ENB_SuperAttack || (CancelFlags & CNC_SuperCancel && AttackFlags &
			ATK_HasHit && AttackFlags &
			ATK_IsAttacking))
			return true;
		break;
	case EStateType::Tech:
		if (GetEnableFlags(StateMachineName) & ENB_Tech && CheckIsStunned())
			return true;
		break;
	case EStateType::Burst:
		if (GetEnableFlags(StateMachineName) & ENB_Burst && (Enemy->Player->PlayerFlags & PLF_LockOpponentBurst) == 0
			&& (PlayerFlags & PLF_IsDead) == 0)
			return true;
		break;
	case EStateType::Tag:
		if (GetEnableFlags(StateMachineName) & ENB_Tag)
			return true;
		break;
	case EStateType::Assist:
		if (GetEnableFlags(StateMachineName) & ENB_Assist)
			return true;
		break;
	case EStateType::BaroqueCancel:
		// Madrone change: universal, a Roman Cancel: from anything but being hit (see CanBaroqueCancel).
		return CanBaroqueCancel() && !(GameState && GameState->IsFreeMoveCountdown()); // Madrone change: not before "Fight"
	case EStateType::Custom:
		// Madrone change: custom state types may be attacks, so none before "Fight" in the free-move countdown.
		if (GameState && GameState->IsFreeMoveCountdown())
			return false;
		if (GetStateMachine(StateMachineName).EnabledCustomStateTypes.Contains(CustomStateType))
			return true;
		break;
	default:
		break;
	}
	return false;
}

void APlayerObject::OnStateChange()
{
	// Madrone change: every primary state change decides whether the new move counts as a simple input
	bSimpleInput = bEnteringSimpleInput;
	StateEntryCount++; // Madrone change: ground trails
	bReflectBody = false; // Madrone change: Set Reflecting lasts one state
	bReflectAttacks = false;
	if (!GameState) return;

	CallSubroutine(Subroutine_Cmn_OnStateChange);
	CallSubroutine(Subroutine_OnStateChange);

	// Deactivate all objects that need to be destroyed on state change.
	for (int i = GameState->Players.Num(); i < GameState->BattleState.ActiveObjectCount; i++)
	{
		if (GameState->SortedObjects[i]->Player == this && GameState->SortedObjects[i]->MiscFlags &
			MISC_DeactivateOnStateChange)
			GameState->SortedObjects[i]->DeactivateObject();
	}

	DisableAll(StateMachine_Primary);

	// Reset flags
	CancelFlags = CNC_ChainCancelEnabled | CNC_EnableReverseBeat;
	if (!(PlayerFlags & PLF_DidKaraCancel))
	{
		CancelFlags |= CNC_EnableKaraCancel;
	}
	else
	{
		PlayerFlags &= ~PLF_DidKaraCancel;
	}
	PlayerFlags &= ~PLF_ThrowActive;
	PlayerFlags &= ~PLF_HitgrabActive;
	PlayerFlags &= ~PLF_LockOpponentBurst;
	PlayerFlags &= ~PLF_ForceEnableFarNormal;
	PlayerFlags |= PLF_DefaultLandingAction;
	AttackFlags = 0;
	MiscFlags = 0;
	MiscFlags |= MISC_PushCollisionActive;
	MiscFlags |= MISC_WallCollisionActive;
	MiscFlags |= MISC_FloorCollisionActive;
	MiscFlags |= MISC_InertiaEnable;
	InvulnFlags = 0;
	GetStateMachine(StateMachine_Primary).EnableFlags = 0;

	// Reset offset, as the offset should be applied
	PrevOffsetX = 0;
	PrevOffsetY = 0;
	NextOffsetX = 0;
	NextOffsetY = 0;

	// Reset root motion params
	ApplyRootMotion();

	// Reset angle
	AnglePitch_x1000 = 0;
	AngleYaw_x1000 = 0;
	AngleRoll_x1000 = 0;
	
	PosZ = 0;

	// Reset speed modifiers
	Gravity = JumpGravity;
	SpeedXRate = 100;
	SpeedXRatePerFrame = 100;
	SpeedYRate = 100;
	SpeedYRatePerFrame = 100;

	// Reset action data
	ActionTime = 0;
	AnimFrame = 0;
	BlendAnimFrame = 0;
	CelIndex = 0;
	TimeUntilNextCel = 0;
	for (auto& Handler : EventHandlers)
		Handler = FEventHandler();

	// Reset action registers
	ActionReg1 = 0;
	ActionReg2 = 0;
	ActionReg3 = 0;
	ActionReg4 = 0;
	ActionReg5 = 0;
	ActionReg6 = 0;
	ActionReg7 = 0;
	ActionReg8 = 0;

	// Miscellaneous resets
	PushWidthExtend = 0;
	FlipInputs = false;
	for (int32& CancelOption : AutoComboCancels)
	{
		CancelOption = -1;
	}
	GetStateMachine(StateMachine_Primary).EnabledCustomStateTypes.Empty();
	for (auto& StateMachine : SubStateMachines)
	{
		StateMachine.EnabledCustomStateTypes.Empty();
	}
	ChainCancelOptions.Empty();
	WhiffCancelOptions.Empty();
	HitCommon = FHitDataCommon();
	NormalHit = FHitData();
	CounterHit = FHitData();
	CelName = FGameplayTag();
	BlendCelName = FGameplayTag();
	LastStateName = GetCurrentStateName(StateMachine_Primary);
	HomingParams = FHomingParams();
	SuperArmorData = FSuperArmorData();
	UpdateTime = 0;
	ObjectOffset = FVector::ZeroVector;
	ObjectRotation = FRotator::ZeroRotator;
	ObjectScale = FVector::OneVector;
	bRender = true;
	Transparency = 1;
	FadeTransparency = 1;
	TransparencySpeed = 0;
	DamageColor = FLinearColor(1, 1, 1, 1);
	DamageColor2 = FLinearColor(1, 1, 1, 1);
}

void APlayerObject::PostStateChange()
{
	// Madrone change: each state starts with its own foot IK (before the subroutines, which may change it).
	if (PrimaryStateMachine.CurrentState) SetFootIK(PrimaryStateMachine.CurrentState->FootIK);
	// Madrone change: the state's own start sound (UState::EnterSound), data instead of a PlaySound node in its graph.
	if (PrimaryStateMachine.CurrentState) PrimaryStateMachine.CurrentState->PlayEnterSound();

	CallSubroutine(Subroutine_Cmn_PostStateChange);
	CallSubroutine(Subroutine_PostStateChange);

	if (StunTime == 0 && PrimaryStateMachine.CurrentState->StateType != EStateType::Hitstun)
	{
		PlayerFlags &= ~PLF_IsStunned;
		DisableState(ENB_Tech, StateMachine_Primary);
	}
	
	if (!CheckIsStunned())
	{
		PlayerFlags &= ~PLF_ReceivedCounterHit;
	}
	AttackFlags &= ~ATK_HasHit;

	MovesUsedInCombo.Add(PrimaryStateMachine.GetStateIndex(GetCurrentStateName(StateMachine_Primary)));
	if (PrimaryStateMachine.CurrentState->StateType >= EStateType::NormalAttack
		&& PrimaryStateMachine.CurrentState->StateType <= EStateType::SuperAttack)
	{
		const FGameplayTag MoveChainName = PrimaryStateMachine.CurrentState->ShareChainName != FGameplayTag::EmptyTag
			                                   ? PrimaryStateMachine.CurrentState->ShareChainName
			                                   : PrimaryStateMachine.CurrentState->Name;
		MovesUsedInChain.Add(PrimaryStateMachine.GetStateIndex(MoveChainName));
	}
	else
	{
		MovesUsedInChain.Empty();
	}
	PrimaryStateMachine.CurrentState->ResetToCDO();
}

void APlayerObject::RoundInit(bool ResetHealth)
{
	StoredInputBuffer = FInputBuffer();
	CPUState = FNSECPUState(); // Madrone change: the CPU starts each round fresh (its target was a state of last round)
	bTeamAssisting = false; // Madrone change
	if (PlayerIndex == 0)
	{
		PosX = -GameState->BattleState.RoundStartPos;
	}
	else
	{
		PosX = GameState->BattleState.RoundStartPos;
	}
	PosY = 0;
	PosZ = 0;
	PrevPosX = 0;
	PrevPosY = 0;
	PrevPosZ = 0;
	SpeedX = 0;
	SpeedY = 0;
	SpeedZ = 0;
	Gravity = JumpGravity;
	Inertia = 0;
	GripLastPosX = MIN_int32; // Madrone change: a round start or reset doesn't count as movement on slippery ground
	GroundGrip = 100; // Madrone change
	Pushback = 0;
	ActionTime = 0;
	PushHeight = 0;
	PushHeightLow = 0;
	PushWidth = 0;
	PushWidthExtend = 0;
	Hitstop = 0;
	L = 0;
	R = 0;
	T = 0;
	B = 0;
	HitCommon = FHitDataCommon();
	NormalHit = FHitData();
	CounterHit = FHitData();
	ReceivedHitCommon = FHitDataCommon();
	ReceivedHit = FHitData();
	AttackFlags = 0;
	StunTime = 0;
	StunTimeMax = 0;
	Hitstop = 0;
	MiscFlags = 0;
	MiscFlags |= MISC_PushCollisionActive;
	MiscFlags |= MISC_WallCollisionActive;
	MiscFlags |= MISC_FloorCollisionActive;
	MiscFlags |= MISC_InertiaEnable;
	Direction = DIR_Right;
	SpeedXRate = 100;
	SpeedXRatePerFrame = 100;
	SpeedYRate = 100;
	SpeedYRatePerFrame = 100;
	SpeedZRate = 100;
	SpeedZRatePerFrame = 100;
	// Round start: on the floor under the start position (0 unless this battle's floor isn't flat).
	GroundHeight = GameState && GameState->HasBattleFloor() ? GameState->GetFloorHeightAt(PosX) : 0;
	PosY = GroundHeight;
	PrevPosY = GroundHeight;
	ActionReg1 = 0;
	ActionReg2 = 0;
	ActionReg3 = 0;
	ActionReg4 = 0;
	ActionReg5 = 0;
	ActionReg6 = 0;
	ActionReg7 = 0;
	ActionReg8 = 0;
	ObjectReg1 = 0;
	ObjectReg2 = 0;
	ObjectReg3 = 0;
	ObjectReg4 = 0;
	ObjectReg5 = 0;
	ObjectReg6 = 0;
	ObjectReg7 = 0;
	ObjectReg8 = 0;
	SubroutineReg1 = 0;
	SubroutineReg2 = 0;
	SubroutineReg3 = 0;
	SubroutineReg4 = 0;
	SubroutineReturnVal1 = 0;
	SubroutineReturnVal2 = 0;
	SubroutineReturnVal3 = 0;
	SubroutineReturnVal4 = 0;
	IsPlayer = true;
	AttackTarget = nullptr;
	AttackOwner = nullptr;
	StopLinkObj = nullptr;
	PositionLinkObj = nullptr;
	MaterialLinkObj = nullptr;
	Timer0 = 0;
	Timer1 = 0;
	HomingParams = FHomingParams();
	SuperArmorData = FSuperArmorData();
	UpdateTime = 0;
	ObjectOffset = FVector::ZeroVector;
	ObjectRotation = FRotator::ZeroRotator;
	ObjectScale = FVector::OneVector;
	CelName = FGameplayTag();
	BlendCelName = FGameplayTag();
	AnimFrame = 0;
	BlendAnimFrame = 0;
	FrameBlendPosition = 0;
	CelIndex = 0;
	TimeUntilNextCel = 0;
	for (auto& Handler : EventHandlers)
		Handler = FEventHandler();
	SocketName = FName();
	SocketObj = OBJ_Self;
	SocketOffset = FVector::ZeroVector;
	SocketRotationOffset = FVector::ZeroVector;
	ObjectScale = FVector::OneVector;
	AddColor = FLinearColor(0, 0, 0, 1);
	MulColor = FLinearColor(0, 0, 0, 1);
	AddFadeColor = FLinearColor(0, 0, 0, 1);
	MulFadeColor = FLinearColor(0, 0, 0, 1);
	AddFadeSpeed = 0;
	MulFadeSpeed = 0;
	Transparency = 1;
	FadeTransparency = 1;
	TransparencySpeed = 0;
	DamageColor = FLinearColor(1, 1, 1, 1);
	DamageColor2 = FLinearColor(1, 1, 1, 1);
	bRender = true;
	ObjectsToIgnoreHitsFrom.Empty();
	// Madrone change: emptied. Blank boxes were left in the list, and a blank box is a zero-size hurtbox: a reused object
	// could be hit at its origin until its first cel, and only in a rollback's re-run.
	Boxes.Empty();
	PlayerReg1 = 0;
	PlayerReg2 = 0;
	PlayerReg3 = 0;
	PlayerReg4 = 0;
	PlayerReg5 = 0;
	PlayerReg6 = 0;
	PlayerReg7 = 0;
	PlayerReg8 = 0;
	CmnPlayerReg1 = 0;
	CmnPlayerReg2 = 0;
	CmnPlayerReg3 = 0;
	CmnPlayerReg4 = 0;
	CmnPlayerReg5 = 0;
	CmnPlayerReg6 = 0;
	CmnPlayerReg7 = 0;
	CmnPlayerReg8 = 0;
	IntroEndFlag = false;
	RoundEndFlag = false;
	SubroutineReg1 = 0;
	SubroutineReg2 = 0;
	SubroutineReg3 = 0;
	SubroutineReg4 = 0;
	Inputs = 0;
	FlipInputs = false;
	Stance = ACT_Standing;
	if (ResetHealth)
	{
		CurrentHealth = MaxHealth;
		RecoverableHealth = 0;
	}
	TotalProration = 10000;
	ComboCounter = 0;
	ComboTimer = 0;
	ThrowTechWindow = 6;
	InvulnFlags = 0;
	PlayerFlags &= ~PLF_IsDead;
	PlayerFlags &= ~PLF_ThrowActive;
	PlayerFlags &= ~PLF_HitgrabActive;
	PlayerFlags &= ~PLF_IsStunned;
	PlayerFlags &= ~PLF_IsThrowLock;
	PlayerFlags &= ~PLF_DeathCamOverride;
	PlayerFlags &= ~PLF_IsKnockedDown;
	PlayerFlags &= ~PLF_RoundWinInputLock;
	PlayerFlags &= ~PLF_LockOpponentBurst;
	PlayerFlags &= ~PLF_ForceEnableFarNormal;
	PlayerFlags |= PLF_DefaultLandingAction;
	StrikeInvulnerableTimer = 0;
	ThrowInvulnerableTimer = 0;
	ThrowResistTimer = 0;
	for (auto& Gauge : ExtraGauges)
		Gauge.Value = Gauge.InitialValue;
	AirDashTimer = 0;
	OTGCount = 0;
	RoundWinTimer = 120;
	for (auto& StoredObj : StoredBattleObjects)
		StoredObj = nullptr;
	CurrentAirJumpCount = AirJumpCount;
	CurrentAirDashCount = AirDashCount;
	AirDashTimerMax = 0;
	CancelFlags = 0;
	GetStateMachine(StateMachine_Primary).EnableFlags = 0;
	for (auto& StateMachine : SubStateMachines)
	{
		if (!StateMachine.States.IsEmpty())
			StateMachine.CurrentState = StateMachine.States[0];
		StateMachine.EnableFlags = 0;
	}
	AirDashNoAttackTime = 0;
	InstantBlockLockoutTimer = 0;
	FramesSinceBackPress = INT_MAX; // Madrone change: Just Defend
	bBackHeldLastFrame = false;
	SlowdownTimer = 0; // Madrone change: Baroque Cancel
	bSlowdownPersistent = false;
	BaroqueRelockTimer = 0;
	MeterCooldownTimer = 0;
	for (auto& LinkActor : StoredLinkActors)
	{
		if (!LinkActor.StoredActor) continue;
		LinkActor.bIsActive = false;
		LinkActor.StoredActor->SetActorHiddenInGame(true);
	}
	for (int32& CancelOption : AutoComboCancels)
	{
		CancelOption = -1;
	}
	GetStateMachine(StateMachine_Primary).EnabledCustomStateTypes.Empty();
	for (auto& StateMachine : SubStateMachines)
	{
		StateMachine.EnabledCustomStateTypes.Empty();
	}
	ChainCancelOptions.Empty();
	WhiffCancelOptions.Empty();
	MovesUsedInCombo.Empty();
	LastStateName = FGameplayTag();
	ExeStateName = FGameplayTag();
	BufferedStateName = FGameplayTag();
	WallTouchTimer = 0;
	GameState->BattleState.MaxMeter[PlayerIndex] = MaxMeter;
	SetDefaultComponentVisibility();
	if (PlayerIndex == 1)
	{
		SetFacing(DIR_Left);
	}
	RoundInit_BP();
	ClearInputBuffer();

	CallSubroutine(Subroutine_Cmn_RoundInit);
	CallSubroutine(Subroutine_RoundInit);
}

void APlayerObject::HandleFlipInput()
{
	if ((Direction == DIR_Left && !FlipInputs) || (FlipInputs && Direction == DIR_Right))
		//flip inputs with direction
	{
		Inputs = FlipInput(Inputs);
	}
}

void APlayerObject::HandleEndCombo()
{
	if (!CheckIsStunned() && IsMainPlayer() && Enemy->ComboCounter)
	{
		Enemy->ComboCounter = 0;
		Enemy->ComboTimer = 0;
		Enemy->CallSubroutine(Subroutine_Cmn_OnComboEnd);
		Enemy->CallSubroutine(Subroutine_OnComboEnd);
		Enemy->CallSubroutines(Witch_Subroutine_OnComboEnd); // Madrone change: stacking item hooks
		ReceivedHitCommon = FHitDataCommon();
		ReceivedHit = FHitData();
		TotalProration = 10000;
		OTGCount = 0;
		bCrumpled = false;
	}
}

void APlayerObject::SaveForRollbackPlayer(unsigned char* Buffer) const
{
	FMemory::Memcpy(Buffer, &PlayerSync, SizeOfPlayerObject);
}

void APlayerObject::SaveForRollbackBP(TArray<uint8>& Data)
{
	UNightSkyBlueprintFunctionLibrary::SerializeBin(this, Data);
}

void APlayerObject::LoadForRollbackPlayer(const unsigned char* Buffer)
{
	FMemory::Memcpy(&PlayerSync, Buffer, SizeOfPlayerObject);
}

int64 APlayerObject::LoadForRollbackBP(const TArrayView<const uint8>& InBytes)
{
	return UNightSkyBlueprintFunctionLibrary::DeserializeBin(this, InBytes);
}

void APlayerObject::EnableState(int32 EnableType, FGameplayTag StateMachineName)
{
	GetStateMachine(StateMachineName).EnableFlags |= EnableType;
}

void APlayerObject::DisableState(int32 EnableType, FGameplayTag StateMachineName)
{
	GetStateMachine(StateMachineName).EnableFlags = GetStateMachine(StateMachineName).EnableFlags & ~EnableType;
}

int32 APlayerObject::GetEnableFlags(FGameplayTag StateMachineName)
{
	// Madrone change: free-move countdown. Movement, jumps, dashes and block stay; attacks, bursts, tags, assists and
	// Baroque Cancel wait for "Fight". Derived from the rolled-back countdown, so nothing new to save.
	if (GameState && GameState->IsFreeMoveCountdown())
		return GetStateMachine(StateMachineName).EnableFlags & ~(ENB_NormalAttack | ENB_SpecialAttack | ENB_SuperAttack
			| ENB_Burst | ENB_Tag | ENB_Assist | ENB_Baroque);
	return GetStateMachine(StateMachineName).EnableFlags;
}

void APlayerObject::EnableCustomState(FGameplayTag CustomStateType, FGameplayTag StateMachineName)
{
	GetStateMachine(StateMachineName).EnabledCustomStateTypes.AddUnique(CustomStateType);
}

void APlayerObject::DisableCustomState(FGameplayTag CustomStateType, FGameplayTag StateMachineName)
{
	GetStateMachine(StateMachineName).EnabledCustomStateTypes.Remove(CustomStateType);
}

void APlayerObject::EnableAttacks()
{
	EnableState(ENB_NormalAttack, StateMachine_Primary);
	EnableState(ENB_SpecialAttack, StateMachine_Primary);
	EnableState(ENB_SuperAttack, StateMachine_Primary);
}

void APlayerObject::EnableCancelIntoSelf(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_CancelIntoSelf;
	}
	else
	{
		CancelFlags &= ~CNC_CancelIntoSelf;
	}
}

void APlayerObject::EnableAll(FGameplayTag StateMachineName)
{
	EnableState(ENB_Standing, StateMachineName);
	EnableState(ENB_Crouching, StateMachineName);
	EnableState(ENB_Jumping, StateMachineName);
	EnableState(ENB_ForwardWalk, StateMachineName);
	EnableState(ENB_BackWalk, StateMachineName);
	EnableState(ENB_ForwardDash, StateMachineName);
	EnableState(ENB_BackDash, StateMachineName);
	EnableState(ENB_ForwardAirDash, StateMachineName);
	EnableState(ENB_BackAirDash, StateMachineName);
	EnableState(ENB_NormalAttack, StateMachineName);
	EnableState(ENB_SpecialAttack, StateMachineName);
	EnableState(ENB_SuperAttack, StateMachineName);
	EnableState(ENB_Block, StateMachineName);
	EnableState(ENB_ProximityBlock, StateMachineName);
	EnableState(ENB_Tech, StateMachineName);
	EnableState(ENB_Burst, StateMachineName);
	EnableState(ENB_Tag, StateMachineName);
	EnableState(ENB_Assist, StateMachineName);
	EnableState(ENB_Baroque, StateMachineName);
}

void APlayerObject::DisableAll(FGameplayTag StateMachineName)
{
	DisableState(ENB_Standing, StateMachineName);
	DisableState(ENB_Crouching, StateMachineName);
	DisableState(ENB_Jumping, StateMachineName);
	DisableState(ENB_ForwardWalk, StateMachineName);
	DisableState(ENB_BackWalk, StateMachineName);
	DisableState(ENB_ForwardDash, StateMachineName);
	DisableState(ENB_BackDash, StateMachineName);
	DisableState(ENB_ForwardAirDash, StateMachineName);
	DisableState(ENB_BackAirDash, StateMachineName);
	DisableState(ENB_NormalAttack, StateMachineName);
	DisableState(ENB_SpecialAttack, StateMachineName);
	DisableState(ENB_SuperAttack, StateMachineName);
	DisableState(ENB_Block, StateMachineName);
	DisableState(ENB_ProximityBlock, StateMachineName);
	DisableState(ENB_Tech, StateMachineName);
	DisableState(ENB_Burst, StateMachineName);
	DisableState(ENB_Tag, StateMachineName);
	DisableState(ENB_Assist, StateMachineName);
	DisableState(ENB_Baroque, StateMachineName);
}

bool APlayerObject::CheckInput(const FInputCondition& Input)
{
	return StoredInputBuffer.CheckInputCondition(Input);
}

void APlayerObject::ClearInputBuffer()
{
	StoredInputBuffer.ResetBuffer();
}

bool APlayerObject::CheckIsAttacking() const
{
	return AttackFlags & ATK_IsAttacking;
}

bool APlayerObject::CheckHasHit() const
{
	return AttackFlags & ATK_HasHit;
}

bool APlayerObject::CheckIsStunned() const
{
	return PlayerFlags & PLF_IsStunned || PlayerFlags & PLF_IsThrowLock || PlayerFlags & PLF_IsDead
		|| PrimaryStateMachine.CurrentState->StateType == EStateType::Hitstun
		|| PrimaryStateMachine.CurrentState->StateType == EStateType::Blockstun;
}

void APlayerObject::AddAirJump(int32 NewAirJump)
{
	CurrentAirJumpCount += NewAirJump;
}

void APlayerObject::ResetAirJump()
{
	CurrentAirJumpCount = AirJumpCount;
}

void APlayerObject::AddAirDash(int32 NewAirDash)
{
	CurrentAirDashCount += NewAirDash;
}

void APlayerObject::ResetAirDash()
{
	CurrentAirDashCount = AirDashCount;
}

void APlayerObject::SetAirDashTimer(bool IsForward)
{
	if (IsForward)
		AirDashTimer = FAirDashTime + 1;
	else
		AirDashTimer = BAirDashTime + 1;
}

void APlayerObject::SetAirDashNoAttackTimer(bool IsForward)
{
	if (IsForward)
		AirDashNoAttackTime = FAirDashNoAttackTime + 1;
	else
		AirDashNoAttackTime = BAirDashNoAttackTime + 1;
}

void APlayerObject::AddChainCancelOption(FGameplayTag Option)
{
	ChainCancelOptions.AddUnique(PrimaryStateMachine.GetStateIndex(Option));
}

void APlayerObject::AddAutoComboCancel(FGameplayTag Option, EInputFlags Button)
{
	int32 Index;
	switch (Button)
	{
	case INP_A:
	default:
		Index = 0;
		break;
	case INP_B:
		Index = 1;
		break;
	case INP_C:
		Index = 2;
		break;
	case INP_D:
		Index = 3;
		break;
	case INP_E:
		Index = 4;
		break;
	case INP_F:
		Index = 5;
		break;
	case INP_G:
		Index = 6;
		break;
	case INP_H:
		Index = 7;
		break;
	}

	AutoComboCancels[Index] = PrimaryStateMachine.GetStateIndex(Option);
}

void APlayerObject::AddWhiffCancelOption(FGameplayTag Option)
{
	WhiffCancelOptions.AddUnique(PrimaryStateMachine.GetStateIndex(Option));
}

void APlayerObject::RemoveChainCancelOption(FGameplayTag Option)
{
	ChainCancelOptions.Remove(PrimaryStateMachine.GetStateIndex(Option));
}

void APlayerObject::RemoveAutoComboCancel(EInputFlags Button)
{
	int32 Index;
	switch (Button)
	{
	case INP_A:
		Index = 0;
		break;
	case INP_B:
		Index = 1;
		break;
	case INP_C:
		Index = 2;
		break;
	case INP_D:
		Index = 3;
		break;
	case INP_E:
		Index = 4;
		break;
	case INP_F:
		Index = 5;
		break;
	case INP_G:
		Index = 6;
		break;
	case INP_H:
		Index = 7;
		break;
	default: return;
	}

	AutoComboCancels[Index] = -1;
}

void APlayerObject::RemoveWhiffCancelOption(FGameplayTag Option)
{
	WhiffCancelOptions.Remove(PrimaryStateMachine.GetStateIndex(Option));
}

void APlayerObject::ClearMovesUsedInChain()
{
	MovesUsedInChain.Empty();
}

void APlayerObject::EnableChainCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_ChainCancelEnabled;
	}
	else
	{
		CancelFlags &= ~CNC_ChainCancelEnabled;
	}
}

void APlayerObject::EnableWhiffCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_WhiffCancelEnabled;
	}
	else
	{
		CancelFlags &= ~CNC_WhiffCancelEnabled;
	}
}

void APlayerObject::EnableReverseBeat(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_EnableReverseBeat;
	}
	else
	{
		CancelFlags &= ~CNC_EnableReverseBeat;
	}
}

void APlayerObject::EnableJumpCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_JumpCancel;
	}
	else
	{
		CancelFlags &= ~CNC_JumpCancel;
	}
}

void APlayerObject::EnableSpecialCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_SpecialCancel;
		CancelFlags |= CNC_SuperCancel;
	}
	else
	{
		CancelFlags &= ~CNC_SpecialCancel;
		CancelFlags &= ~CNC_SuperCancel;
	}
}

void APlayerObject::EnableSuperCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_SuperCancel;
	}
	else
	{
		CancelFlags &= ~CNC_SuperCancel;
	}
}

void APlayerObject::EnableForwardAirdashCancel(bool Enable)
{
	if (Enable)
	{
		CancelFlags |= CNC_FAirDashCancel;
	}
	else
	{
		CancelFlags &= ~CNC_FAirDashCancel;
	}
}

void APlayerObject::SetDefaultLandingAction(bool Enable)
{
	if (Enable)
	{
		PlayerFlags |= PLF_DefaultLandingAction;
	}
	else
	{
		PlayerFlags &= ~PLF_DefaultLandingAction;
	}
}

void APlayerObject::SetKnockdownState()
{
	StunTime = 0;
	StunTimeMax = 0;
	if (ReceivedHit.GroundBounce.GroundBounceCount <= 0)
		PlayerFlags |= PLF_IsKnockedDown;
}

bool APlayerObject::IsTouchingWall() const
{
	return PlayerFlags & PLF_TouchingWall;
}

bool APlayerObject::IsInvulnerable(const ABattleObject* Attacker) const
{
	if (IsInvulnerable_BP()) return true;
	
	if (PlayerFlags & PLF_IsThrowLock && Attacker != Enemy) return true;
	if (Enemy->PlayerFlags & PLF_IsThrowLock) return true;
	if (InvulnFlags & INV_StrikeInvulnerable || StrikeInvulnerableTimer) return true;
	if (Attacker->AttackFlags & ATK_AttackHeadAttribute && InvulnFlags & INV_HeadInvulnerable) return true;
	if (Attacker->AttackFlags & ATK_AttackProjectileAttribute && InvulnFlags & INV_ProjectileInvulnerable) return true;
	if ((Attacker->AttackFlags & ATK_HitOTG) == 0 && PlayerFlags & PLF_IsKnockedDown) return true;
	if (GameState && GameState->ExtensionsIsInvulnerable(this, Attacker)) return true; // Madrone change
	
	return false;
}

void APlayerObject::SetStrikeInvulnerable(bool Invulnerable)
{
	if (Invulnerable)
	{
		InvulnFlags |= INV_StrikeInvulnerable;
	}
	else
	{
		InvulnFlags &= ~INV_StrikeInvulnerable;
	}
}

void APlayerObject::SetThrowInvulnerable(bool Invulnerable)
{
	if (Invulnerable)
	{
		InvulnFlags |= INV_ThrowInvulnerable;
	}
	else
	{
		InvulnFlags &= ~INV_ThrowInvulnerable;
	}
}

void APlayerObject::SetHeadInvulnerable(bool Invulnerable)
{
	if (Invulnerable)
	{
		InvulnFlags |= INV_HeadInvulnerable;
	}
	else
	{
		InvulnFlags &= ~INV_HeadInvulnerable;
	}
}

void APlayerObject::SetProjectileInvulnerable(bool Invulnerable)
{
	if (Invulnerable)
	{
		InvulnFlags |= INV_ProjectileInvulnerable;
	}
	else
	{
		InvulnFlags &= ~INV_ProjectileInvulnerable;
	}
}

void APlayerObject::SetStrikeInvulnerableForTime(int32 Timer)
{
	StrikeInvulnerableTimer = Timer;
}

void APlayerObject::SetThrowInvulnerableForTime(int32 Timer)
{
	ThrowInvulnerableTimer = Timer;
}

void APlayerObject::SetThrowResistForTime(int32 Timer)
{
	ThrowResistTimer = Timer;
}

void APlayerObject::SetStunTime(int32 NewTime)
{
	StunTime = NewTime;
}
