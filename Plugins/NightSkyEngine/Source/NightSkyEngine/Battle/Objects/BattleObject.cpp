// Fill out your copyright notice in the Description page of Project Settings.


#include "BattleObject.h"
#include "NightSkyEngine/Miscellaneous/NightSkyBattleRules.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NightSkyEngine/Battle/Misc/NightSkyBlueprintFunctionLibrary.h"
#include "NightSkyEngine/Battle/NightSkyGameState.h"
#include "NightSkyEngine/Battle/Actors/ParticleManager.h"
#include "PlayerObject.h"
#include "NightSkyEngine/Battle/Actors/LinkActor.h"
#include "NightSkyEngine/Battle/Animation/NightSkyAnimMetaData.h"
#include "NightSkyEngine/Battle/Animation/NightSkyAnimSequenceUserData.h"
#include "NightSkyEngine/Battle/Misc/Bitflags.h"
#include "NightSkyEngine/Battle/Misc/Globals.h"
#include "NightSkyEngine/Battle/Script/Subroutine.h"
#include "NightSkyEngine/Data/CameraShakeData.h"
#include "NightSkyEngine/Data/ParticleData.h"
#include "NightSkyEngine/Data/SubroutineData.h" // Madrone change: Witch hooks
#include "NightSkyEngine/Battle/Misc/RandomManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BattleObject)

// Sets default values
FOnNightSkyHitLanded ABattleObject::OnHitLanded; // Madrone change

// Madrone change: the world position CreateCommonParticle uses for a PosType.
FVector ABattleObject::PosTypeToWorld(EPosType Type) const
{
	int32 X = 0, Y = 0;
	PosTypeToPosition(Type, X, Y);
	const FVector Local(X / COORD_SCALE, 0, Y / COORD_SCALE);
	if (!GameState) return Local;
	return GameState->BattleSceneTransform.GetRotation().RotateVector(Local) + GameState->BattleSceneTransform.GetLocation();
}

ABattleObject::ABattleObject()
{
	// Set this pawn to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>("RootComponent");

	bReplicates = false;
}

// Called when the game starts or when spawned
void ABattleObject::BeginPlay()
{
	Super::BeginPlay();
	if (IsPlayer)
	{
		Player = Cast<APlayerObject>(this);
	}
}

void ABattleObject::FollowBattleFloor(const bool bWasOnFloor, const bool bRootMotionMove, const int32 PosYBeforeMove)
{
	GroundHeight = GameState->GetFloorHeightAt(PosX);
	if (!(MiscFlags & MISC_FloorCollisionActive) || PositionLinkObj) return;
	// A thrown fighter is placed by the thrower, and isn't on the floor even if it was when the throw started.
	if (IsPlayer && Player && Player->PlayerFlags & PLF_IsThrowLock) return;
	const bool bInAir = IsPlayer && Player && Player->Stance == ACT_Jumping;

	// A state that only exists on the ground (walk, dash, stand, crouch). On a slope its root motion and the floor's
	// steps can leave it a little above the ground, and then NSE calls it airborne: it slid down the hill in a falling
	// state that never landed, because root motion moves skip gravity. Up to this far, it's put back on the floor.
	constexpr int32 GroundStateStepDown = static_cast<int32>(30 * COORD_SCALE);
	constexpr int32 LandTolerance = static_cast<int32>(3 * COORD_SCALE);
	const UState* State = IsPlayer && Player ? Player->PrimaryStateMachine.CurrentState : nullptr;
	const bool bGroundState = State && (State->EntryStance == EEntryStance::Standing || State->EntryStance == EEntryStance::Crouching);
	// Coming down (any height up to the step) or resting a hair above the floor (a walk's bob). Not at the top of a hop:
	// that comes down by itself, or by the gravity below, and then lands.
	const int32 Above = PosY - GroundHeight;
	const bool bSnapGroundState = bGroundState && ((SpeedY < 0 && Above <= GroundStateStepDown) || (SpeedY == 0 && Above <= LandTolerance));

	if ((bWasOnFloor && !bInAir) || bSnapGroundState)
	{
		PosY = GroundHeight;
		if (bInAir && SpeedY < 0)
		{
			// Coming down from a hop that belongs to a ground state, like a backdash: that's a landing, which is what
			// ends the state. Without it the backdash never finished.
			PrevPosY = FMath::Max(PrevPosY, GroundHeight + 1);
		}
		else
		{
			// Walking along a slope is not jumping or landing, so the previous height moves with it.
			PrevPosY = GroundHeight;
			if (bInAir && bGroundState)
			{
				Player->Stance = State->EntryStance == EEntryStance::Crouching ? ACT_Crouching : ACT_Standing;
			}
		}
	}
	else if (PosY <= GroundHeight || (IsPlayer && SpeedY <= 0 && PosY <= PosYBeforeMove && PosY - GroundHeight <= LandTolerance))
	{
		// In the air and the ground rose to meet it. That is a landing, or the fighter would slide along the slope in its
		// jump state: landing checks for a previous height above the ground. A fighter coming down a hair above the floor
		// lands too: on a slope it was otherwise left a fraction of a centimetre up every frame and never landed.
		PosY = GroundHeight;
		PrevPosY = FMath::Max(PrevPosY, GroundHeight + 1);
		SpeedY = FMath::Min(SpeedY, 0);
	}
	else if (IsPlayer && bRootMotionMove && PosY == PosYBeforeMove && SpeedY <= 0)
	{
		// In the air in a root-motion state that isn't moving it up or down: it would hover there for good. It falls.
		SpeedY -= Gravity;
		PosY = FMath::Max(PosY + SpeedY, GroundHeight);
		if (PosY == GroundHeight) PrevPosY = FMath::Max(PrevPosY, GroundHeight + 1);
	}
}

void ABattleObject::ApplyGroundGrip(const int32 PosXBeforeMove, const bool bWasGrounded)
{
	// MIN_int32: no last move yet (a fresh object, a round start or training reset that placed a fighter).
	const bool bHadLast = GripLastPosX != MIN_int32;
	const int32 LastMove = bHadLast ? PosXBeforeMove - GripLastPosX : 0;
	GripLastPosX = PosXBeforeMove;
	const int32 Grip = FMath::Clamp(GroundGrip, 1, 100);
	GroundGrip = 100;
	if (!bHadLast || Grip >= 100 || !bWasGrounded || PosY > GroundHeight) return;
	if (IsPlayer && Player->PlayerFlags & PLF_IsThrowLock) return;
	// Last frame's movement after walls and pushes. A warp (far more than any run) starts the slide fresh.
	constexpr int32 MaxSlidePerFrame = 100000;
	if (LastMove > MaxSlidePerFrame || LastMove < -MaxSlidePerFrame) return;
	const int32 Wanted = PosX - PosXBeforeMove;
	// Only slowing down or stopping slides. Speeding up keeps full control, and so does turning: a hit's pushback against
	// the slide, or walking back, takes over at once (a hit on ice still pushes, and its pushback then slides on).
	if (Wanted != 0 && (Wanted > 0) != (LastMove > 0)) return;
	if (FMath::Abs(Wanted) >= FMath::Abs(LastMove)) return;
	int32 Moved = LastMove + (Wanted - LastMove) * Grip / 100;
	// Integer division can leave it at LastMove for good: always at least one unit toward what was wanted.
	if (Moved == LastMove) Moved += Wanted > LastMove ? 1 : -1;
	PosX = PosXBeforeMove + Moved;
}

void ABattleObject::Move()
{
	const bool bHasBattleFloor = GameState && GameState->HasBattleFloor();
	const bool bWasGrounded = PosY <= GroundHeight && SpeedY <= 0;
	const int32 PosYBeforeMove = PosY;
	const int32 PosXBeforeMove = PosX; // Madrone change: GroundGrip
	bool bRootMotionMove = false;
	ON_SCOPE_EXIT
	{
		// Only a battle with a floor gets here. Something that moved this object upwards (root motion) has left the floor,
		// but not a walk animation's few centimetres of bob.
		constexpr int32 RootMotionBob = static_cast<int32>(3 * COORD_SCALE);
		if (bHasBattleFloor) FollowBattleFloor(bWasGrounded && PosY <= PosYBeforeMove + RootMotionBob, bRootMotionMove, PosYBeforeMove);
	};
	ON_SCOPE_EXIT
	{
		// Madrone change: slippery ground (runs before the floor follow above). Integers only, so it rolls back alike.
		ApplyGroundGrip(PosXBeforeMove, bWasGrounded);
	};

	if (!IsPlayer)
	{
		PositionLinkUpdate();
	}

	// Set previous pos values
	PrevPosX = PosX;
	PrevPosY = PosY;
	CalculateHoming();

	if (BlendOffset && BlendCelName != FGameplayTag::EmptyTag && MaxCelTime)
	{
		const int32 TmpOffsetX = (NextOffsetX - PrevOffsetX) * (MaxCelTime - TimeUntilNextCel) / MaxCelTime;
		const int32 TmpOffsetY = (NextOffsetY - PrevOffsetY) * (MaxCelTime - TimeUntilNextCel) / MaxCelTime;

		AddPosXWithDir(TmpOffsetX);
		PosY += TmpOffsetY;
	}

	// Root motion
	// Only take the root motion path (which skips normal speed/gravity integration below) when the body
	// animation actually contains root motion. Previously any animation with NightSkyAnimSequenceUserData
	// attached took this path and returned early, even in-place animations whose root translation is all
	// zero, so walk/jump states that rely on SpeedX/SpeedY did not move the character.
	const auto BodyAnimUserData = GetAnimSequenceUserData("Body");
	if (BodyAnimUserData && BodyAnimUserData->HasRootMotion())
	{
		bRootMotionMove = true;
		if (!MaxCelTime) return;
		
		const auto FrameAnim = AnimFrame + (BlendAnimFrame - AnimFrame) * (MaxCelTime - TimeUntilNextCel) / MaxCelTime;
		const auto [X, Y, Z] = BodyAnimUserData->GetRootTranslationAtFrame60(FrameAnim);
		FVector3d vec_in = FVector3d(X, Y, Z);
		FVector3d vec_out = GameState->BattleSceneTransform.GetRotation().UnrotateVector(vec_in);
		// RootTranslation data is incremental relative to the last frame.
		AddPosXWithDir(vec_out.X);
		PosY += vec_out.Z;
		PosZ += vec_out.Y;
		return;
	}

	if (IsPlayer)
	{
		if (Player->PlayerFlags & PLF_IsThrowLock)
			return;
		Player->SetHitValuesOverTime();
		// This return was added in the root motion change
		// (https://github.com/WistfulHopes/NightSkyEngine/commit/71a7350694ee37b12517601d4e9a516de5b30bab).
		// It runs for every player on every frame, so players never reach the speed, gravity, inertia,
		// pushback and position integration below. Walk animations played but PosX never changed, and
		// jumps never applied SpeedY/gravity, so players never landed and stayed in the falling loop.
		// Before that commit this block had no return and fell through to the code below.
		// return;
	}

	SpeedX = SpeedX * SpeedXRatePerFrame / 100;
	SpeedY = SpeedY * SpeedYRatePerFrame / 100;
	SpeedZ = SpeedZ * SpeedZRatePerFrame / 100;
	SpeedX = SpeedX * SpeedXRate / 100;
	SpeedY = SpeedY * SpeedYRate / 100;
	SpeedZ = SpeedZ * SpeedZRate / 100;

	SpeedXRate = SpeedYRate = SpeedZRate = 100;

	if (MiscFlags & MISC_InertiaEnable) //only use inertia if enabled
	{
		if (PosY <= GroundHeight && MiscFlags & MISC_FloorCollisionActive) //only decrease inertia if grounded
		{
			Inertia = Inertia - Inertia / 10;
		}
		if (Inertia > -875 && Inertia < 875) //if inertia small enough, set to zero
		{
			Inertia = 0;
		}
		AddPosXWithDir(Inertia);
	}

	if (IsPlayer)
	{
		int32 ModifiedPushback;
		if (PosY > GroundHeight)
			ModifiedPushback = Player->Pushback * 84;
		else if (Player->Stance == ACT_Crouching)
			ModifiedPushback = Player->Pushback * 86;
		else
			ModifiedPushback = Player->Pushback * 88;

		Player->Pushback = ModifiedPushback / 100;

		if (PosY <= GroundHeight || !(Player->PlayerFlags & PLF_IsStunned))
			AddPosXWithDir(Player->Pushback);
	}

	AddPosXWithDir(SpeedX); //apply speed

	if (IsPlayer && Player != nullptr)
	{
		if (Player->AirDashTimer == 0 || (SpeedY > 0 && ActionTime < 5))
		// only set y speed if not airdashing/airdash startup not done
		{
			PosY += SpeedY;
			if (PosY > GroundHeight || !(MiscFlags & MISC_FloorCollisionActive))
				SpeedY -= Gravity;
		}
		else
		{
			SpeedY = 0;
		}
	}
	else
	{
		PosY += SpeedY;
		if (PosY > GroundHeight || !(MiscFlags & MISC_FloorCollisionActive))
			SpeedY -= Gravity;
	}

	if (PosY < GroundHeight && MiscFlags & MISC_FloorCollisionActive) //if on ground, force y values to zero
	{
		PosY = GroundHeight;
	}

	PosZ += SpeedZ;
}

void ABattleObject::PositionLinkUpdate()
{
	if (PositionLinkObj)
	{
		PrevPosX = PositionLinkObj->PrevPosX;
		PrevPosY = PositionLinkObj->PrevPosY;
		PosX = PositionLinkObj->PosX;
		PosY = PositionLinkObj->PosY;
	}
}

void ABattleObject::CalculateHoming()
{
	if (HomingParams.Target != OBJ_Null)
	{
		ABattleObject* Target = GetBattleObject(HomingParams.Target);

		if (Target != nullptr)
		{
			int32 TargetPosX = 0;
			int32 TargetPosY = 0;

			Target->PosTypeToPosition(HomingParams.Pos, TargetPosX, TargetPosY);

			const bool TargetFacingRight = Target->Direction == DIR_Right;
			int32 HomingOffsetX = -HomingParams.OffsetX;
			if (!TargetFacingRight)
				HomingOffsetX = HomingParams.OffsetX;

			if (HomingParams.Type == HOMING_DistanceAccel)
			{
				int32 TmpPosY = TargetPosY + HomingParams.OffsetY - PosY;
				int32 TmpPosX = TargetPosX + HomingOffsetX - PosX;
				if (Direction == DIR_Left) TmpPosX *= -1;
				SpeedXRatePerFrame = HomingParams.ParamB;
				SpeedYRatePerFrame = HomingParams.ParamB;
				SpeedX += HomingParams.ParamA * TmpPosX / 100;
				SpeedY += HomingParams.ParamA * TmpPosY / 100;
			}
			else if (HomingParams.Type == HOMING_FixAccel)
			{
				int32 TmpPosY = TargetPosY + HomingParams.OffsetY - PosY;
				int32 TmpPosX = TargetPosX + HomingOffsetX - PosX;
				if (Direction == DIR_Left) TmpPosX *= -1;
				int32 Angle = UNightSkyBlueprintFunctionLibrary::Vec2Angle_x1000(TmpPosX, TmpPosY) / 100;
				SpeedXRate = HomingParams.ParamB;
				SpeedYRate = HomingParams.ParamB;
				int32 CosParamA = HomingParams.ParamA * UNightSkyBlueprintFunctionLibrary::Cos_x1000(Angle) / 1000;
				int32 SinParamA = HomingParams.ParamA * UNightSkyBlueprintFunctionLibrary::Sin_x1000(Angle) / 1000;
				SpeedX += CosParamA;
				SpeedY += SinParamA;
			}
			else if (HomingParams.Type == HOMING_ToSpeed)
			{
				int32 TmpPosY = TargetPosY + HomingParams.OffsetY - PosY;
				int32 TmpPosX = TargetPosX + HomingOffsetX - PosX;
				if (Direction == DIR_Left) TmpPosX *= -1;
				int32 Angle = UNightSkyBlueprintFunctionLibrary::Vec2Angle_x1000(TmpPosX, TmpPosY) / 100;
				int32 CosParamA = HomingParams.ParamA * UNightSkyBlueprintFunctionLibrary::Cos_x1000(Angle) / 1000;
				int32 SinParamA = HomingParams.ParamA * UNightSkyBlueprintFunctionLibrary::Sin_x1000(Angle) / 1000;
				int32 TmpParamB = HomingParams.ParamB;
				int32 TmpSpeedX = SpeedX;
				if (TmpParamB <= 0)
				{
					if (TmpParamB >= 0)
					{
						CosParamA = TmpSpeedX;
					}
					else if (TmpSpeedX < CosParamA && -TmpSpeedX > CosParamA)
					{
						CosParamA = TmpParamB + TmpSpeedX;
					}
					while (TmpSpeedX - CosParamA <= TmpParamB || -TmpSpeedX + CosParamA >= TmpParamB)
					{
						SpeedX = -CosParamA;
						if (HomingParams.ParamB <= 0)
						{
							if (HomingParams.ParamB >= 0)
							{
								return;
							}
							if (SpeedY < SinParamA)
							{
								SinParamA = SpeedY + HomingParams.ParamB;
							}
							SpeedY = SinParamA;
							return;
						}
						if (SpeedY < SinParamA)
						{
							if (SinParamA - SpeedY > HomingParams.ParamB)
							{
								SinParamA = SpeedY + HomingParams.ParamB;
							}
						}
						if (SpeedY - SinParamA <= HomingParams.ParamB)
						{
							SpeedY = SinParamA;
							return;
						}
						SinParamA = SpeedY - HomingParams.ParamB;
						SpeedY = SinParamA;
						return;
					}
				}
				else
				{
					if (TmpSpeedX < CosParamA)
					{
						if (CosParamA - TmpSpeedX > TmpParamB)
						{
							CosParamA = TmpParamB + TmpSpeedX;
						}
						while (TmpSpeedX - CosParamA <= TmpParamB || -TmpSpeedX + CosParamA >= TmpParamB)
						{
							SpeedX = CosParamA;
							if (HomingParams.ParamB <= 0)
							{
								if (HomingParams.ParamB >= 0)
								{
									SinParamA = SpeedY;
								}
								if (SpeedY < SinParamA)
								{
									SinParamA = SpeedY + HomingParams.ParamB;
								}
								SpeedY = SinParamA;
								return;
							}
							if (SpeedY < SinParamA)
							{
								if (SinParamA - SpeedY > HomingParams.ParamB)
								{
									SinParamA = SpeedY + HomingParams.ParamB;
								}
							}
							if (SpeedY - SinParamA <= HomingParams.ParamB)
							{
								SpeedY = SinParamA;
								return;
							}
							SinParamA = SpeedY - HomingParams.ParamB;
							SpeedY = SinParamA;
							return;
						}
					}
					if (TmpSpeedX - CosParamA <= TmpParamB)
					{
						while (TmpSpeedX - CosParamA <= TmpParamB || -TmpSpeedX + CosParamA >= TmpParamB)
						{
							SpeedX = CosParamA;
							if (HomingParams.ParamB <= 0)
							{
								if (HomingParams.ParamB >= 0)
								{
									SinParamA = SpeedY;
								}
								if (SpeedY < SinParamA)
								{
									SinParamA = SpeedY + HomingParams.ParamB;
								}
								SpeedY = SinParamA;
								return;
							}
							if (SpeedY < SinParamA)
							{
								if (SinParamA - SpeedY > HomingParams.ParamB)
								{
									SinParamA = SpeedY + HomingParams.ParamB;
								}
							}
							if (SpeedY - SinParamA <= HomingParams.ParamB)
							{
								SpeedY = SinParamA;
								return;
							}
							SinParamA = SpeedY - HomingParams.ParamB;
							SpeedY = SinParamA;
							return;
						}
					}
				}
				while (TmpSpeedX - CosParamA <= TmpParamB || -TmpSpeedX + CosParamA >= TmpParamB)
				{
					SpeedX = CosParamA;
					if (HomingParams.ParamB <= 0)
					{
						if (HomingParams.ParamB >= 0)
						{
							SinParamA = SpeedY;
						}
						if (SpeedY < SinParamA)
						{
							SinParamA = SpeedY + HomingParams.ParamB;
						}
						SpeedY = SinParamA;
						return;
					}
					if (SpeedY < SinParamA)
					{
						if (SinParamA - SpeedY > HomingParams.ParamB)
						{
							SinParamA = SpeedY + HomingParams.ParamB;
						}
					}
					if (SpeedY - SinParamA <= HomingParams.ParamB)
					{
						SpeedY = SinParamA;
						return;
					}
					SinParamA = SpeedY - HomingParams.ParamB;
					SpeedY = SinParamA;
					return;
				}
			}
		}
	}
}

bool ABattleObject::SuperArmorSuccess(const ABattleObject* Attacker) const
{
	if (SuperArmorData.Type == ARM_None) return false;
	if (SuperArmorData.ArmorHits == 0) return false;

	if (SuperArmorData.bArmorMid && Attacker->HitCommon.BlockType == BLK_Mid) return true;
	if (SuperArmorData.bArmorOverhead && Attacker->HitCommon.BlockType == BLK_High) return true;
	if (SuperArmorData.bArmorLow && Attacker->HitCommon.BlockType == BLK_Low) return true;
	if (SuperArmorData.bArmorStrike && Attacker->AttackFlags & ATK_HitActive && !(Attacker->AttackFlags &
		ATK_AttackProjectileAttribute))
		return true;
	if (SuperArmorData.bArmorThrow && Attacker->IsPlayer && Attacker->Player->PlayerFlags & PLF_ThrowActive)
		return
			true;
	if (SuperArmorData.bArmorHead && Attacker->AttackFlags & ATK_HitActive && Attacker->AttackFlags &
		ATK_AttackHeadAttribute)
		return true;
	if (SuperArmorData.bArmorProjectile && Attacker->AttackFlags & ATK_HitActive && Attacker->AttackFlags &
		ATK_AttackProjectileAttribute)
		return true;

	return false;
}

// Called every frame
void ABattleObject::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GameState)
	{
		ScreenSpaceDepthOffset = 0;
	}
}

void ABattleObject::CalculatePushbox()
{
	if (Direction == DIR_Right)
	{
		R = PosX + (PushWidth / 2 + PushWidthExtend);
		L = PosX - PushWidth / 2;
	}
	else
	{
		R = PosX + PushWidth / 2;
		L = PosX - (PushWidth / 2 + PushWidthExtend);
	}
	T = PosY + PushHeight;
	B = PosY - PushHeightLow;
}

void ABattleObject::HandlePushCollision(ABattleObject* OtherObj)
{
	CalculatePushbox();
	OtherObj->CalculatePushbox();
	
	if (GameState->BattleState.SuperFreezeDuration && this != GameState->BattleState.SuperFreezeCaller) return;
	if (GameState->BattleState.SuperFreezeSelfDuration && this == GameState->BattleState.SuperFreezeCaller) return;

	if (MiscFlags & MISC_PushCollisionActive && OtherObj->MiscFlags & MISC_PushCollisionActive)
	{
		if (Hitstop <= 0 && ((!OtherObj->IsPlayer || OtherObj->Player->PlayerFlags & PLF_IsThrowLock) == 0 || (!IsPlayer
			|| Player->PlayerFlags & PLF_IsThrowLock) == 0))
		{
			if (T >= OtherObj->B && B <= OtherObj->T && R >= OtherObj->L && L <= OtherObj->R)
			{
				bool IsPushLeft;
				int32 CollisionDepth;

				GameState->SetScreenBounds();

				if (PosX == OtherObj->PosX)
				{
					if (PrevPosX == OtherObj->PrevPosX)
					{
						if (IsPlayer == OtherObj->IsPlayer)
						{
							if (Player->WallTouchTimer == OtherObj->Player->WallTouchTimer)
							{
								IsPushLeft = Player->PlayerIndex > 0;
							}
							else
							{
								IsPushLeft = Player->WallTouchTimer > OtherObj->Player->WallTouchTimer;
								if (PosX > 0)
								{
									IsPushLeft = Player->WallTouchTimer <= OtherObj->Player->WallTouchTimer;
								}
							}
						}
						else
						{
							IsPushLeft = IsPlayer > OtherObj->IsPlayer;
						}
					}
					else
					{
						IsPushLeft = PrevPosX < OtherObj->PrevPosX;
					}
				}
				else
				{
					IsPushLeft = PosX < OtherObj->PosX;
				}
				if (IsPushLeft)
				{
					CollisionDepth = OtherObj->L - R;
				}
				else
				{
					CollisionDepth = OtherObj->R - L;
				}

				//Madrone change: an immovable object stays put and the other takes the whole push.
				if (OtherObj->bPushImmovable && !bPushImmovable)
				{
					PosX += CollisionDepth;
				}
				else if (bPushImmovable && !OtherObj->bPushImmovable)
				{
					OtherObj->PosX -= CollisionDepth;
				}
				else if ((IsPlayer && Player->PlayerFlags & PLF_TouchingWall)
					|| (OtherObj->IsPlayer && OtherObj->Player->PlayerFlags & PLF_TouchingWall))
				{
					OtherObj->PosX -= CollisionDepth;
					PosX += CollisionDepth;
				}
				else
				{
					OtherObj->PosX -= CollisionDepth / 2;
					PosX += CollisionDepth / 2;
				}

				CalculatePushbox();
				OtherObj->CalculatePushbox();
			}
		}
	}
}

void ABattleObject::HandleHitCollision(ABattleObject* AttackedObj)
{
	// Madrone change: a neutral object (a battle prop) isn't invulnerable just because the player that owns it is.
	const bool bAttackedInvulnerable = AttackedObj->bIsNeutral && !AttackedObj->IsPlayer
		                                   ? false
		                                   : AttackedObj->Player->IsInvulnerable(this);
	// Madrone change: an environment attacker (a burning ground field cell) uses no ignore list: its extension keeps one
	// burn lock per victim instead (CanHitObject), so several cells under one fighter hit once.
	// Environment objects (ground field cells) are never hit by normal hits: only elements reach them.
	if (AttackedObj->bEnvironment) return;
	if (AttackFlags & ATK_IsAttacking && AttackFlags & ATK_HitActive
		&& (bEnvironment || AttackedObj->ObjectsToIgnoreHitsFrom.Find(this) == INDEX_NONE) && !bAttackedInvulnerable
		&& (!bEnvironment || GameState->ExtensionsCanHitObject(this, AttackedObj, false)))
	{
		auto AttackedPlayer = Cast<APlayerObject>(AttackedObj);
		if (!AttackedPlayer)
		{
			if (CheckBoxOverlap(AttackedObj, BOX_Hit, FGameplayTag::EmptyTag, BOX_Hurt, FGameplayTag::EmptyTag))
			{
				AttackedObj->AttackOwner = this;
				if (!bEnvironment) AttackedObj->ObjectsToIgnoreHitsFrom.AddUnique(this); // Madrone change
				AttackFlags |= ATK_HasHit;
				if (AttackFlags & ATK_SetPlayerHit) Player->AttackFlags |= ATK_HasHit;
				AttackTarget = AttackedObj;
				GameState->ExtensionsOnHitConnected(this, AttackedObj); // Madrone change

				if (AttackedObj->SuperArmorSuccess(this))
				{
					TriggerEvent(EVT_Hit, StateMachine_Primary);

					if (AttackedObj->SuperArmorData.ArmorHits > 0)
						AttackedObj->SuperArmorData.ArmorHits--;

					switch (AttackedObj->SuperArmorData.Type)
					{
					case ARM_Guard:
						{
							const FHitData Data = InitHitDataByAttackLevel(false);
							AttackedObj->ReceivedHitCommon = HitCommon;
							AttackedObj->ReceivedHit = Data;

							Hitstop = Data.Hitstop;
							AttackedObj->Hitstop = Data.Hitstop;
						}
						break;
					case ARM_Dodge:
					default:
						break;
					}

					if (AttackedObj->SuperArmorData.bArmorDisableIncomingHit)
						EnableHit(false);
					return;
				}
				
				CallSubroutine(Subroutine_Cmn_OnHit);

				TriggerEvent(EVT_Hit, StateMachine_Primary);
				AttackedObj->TriggerEvent(EVT_ReceiveHit, StateMachine_Primary);

				if (IsPlayer && Player->PlayerFlags & PLF_HitgrabActive)
				{
					return;
				}

				const FHitData Data = InitHitDataByAttackLevel(false);
				CreateCommonParticle(HitCommon.HitVFX, POS_Col,
									 FVector(0, 0, 0),
									 FRotator(HitCommon.HitAngle, 0, 0));
				PlayCommonSound(HitCommon.HitSFX);
				
				AttackedObj->Hitstop = Data.Hitstop;
				Hitstop = Data.Hitstop;
			}
			return;
		}
		if (CheckBoxOverlap(AttackedObj, BOX_Hit, FGameplayTag::EmptyTag, BOX_Hurt, FGameplayTag::EmptyTag))
		{
			AttackedPlayer->AttackOwner = this;
			if (!bEnvironment) AttackedPlayer->ObjectsToIgnoreHitsFrom.AddUnique(this); // Madrone change
			AttackedPlayer->FaceOpponent();
			AttackedPlayer->HaltMomentum();
			AttackFlags |= ATK_HasHit;
			if (AttackFlags & ATK_SetPlayerHit) Player->AttackFlags |= ATK_HasHit;
			AttackTarget = AttackedPlayer;
			GameState->ExtensionsOnHitConnected(this, AttackedPlayer); // Madrone change

			// Madrone change: a move that sends projectiles back with its body (Set Reflecting).
			if (!bEnvironment && AttackedPlayer->bReflectBody && AttackedPlayer->TryReflect(this, AttackedPlayer->ActiveReflect, 0)) return;
			// Madrone change: environment hits (burning ground) are never parried.
			if (!bEnvironment && AttackedPlayer->MiscFlags & MISC_Parrying)
			{
				AttackedPlayer->CallSubroutine(AttackedPlayer->HandleParrySubroutineName);
				// 1 on successful parry, 0 else.
				if (AttackedPlayer->SubroutineReturnVal1)
				{
					TriggerEvent(EVT_Parried, StateMachine_Primary);
					const FHitData Data = InitHitDataByAttackLevel(false);
					// Strictly speaking, handling hitstop should be user (and thus blueprint) configurable...
					Hitstop = Data.Hitstop;
					AttackedPlayer->Hitstop = Data.Hitstop;
					PlayCommonSound(Sound_Parry);
					return;
				}
			}
			// Madrone change: 3rd Strike parry (a fighter with bThirdStrikeParry tapped toward the hit in time).
			if (!bEnvironment && AttackedPlayer->TryThirdStrikeParry(this)) return;
			// flag set here because hitting a parrying opponent doesn't stun them.
			AttackedPlayer->PlayerFlags |= PLF_IsStunned;			TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
			// Madrone change: Baroque Cancel slowdown that isn't persistent ends on either fighter's hit or block.
			AttackedPlayer->EndNonPersistentSlowdown();
			if (Player) Player->EndNonPersistentSlowdown();
			if (AttackedPlayer->IsMainPlayer())
			{
				TriggerEvent(EVT_HitOrBlockMainPlayer, StateMachine_Primary);
			}

			AttackedPlayer->CallSubroutine(Subroutine_Cmn_HitCollision);
			if (AttackedPlayer->SubroutineReturnVal1) return;

			// Madrone change: a hit or block on a fighter pinned against a wall object (a wall battle prop) wears it down. Up to
			// 25 cm off it counts: between a combo's hits the fighter is often just off the wall.
			if (ABattleObject* Wall = GameState->GetObjectWallAgainst(AttackedPlayer, static_cast<int32>(25 * COORD_SCALE)))
			{
				InitHitDataByAttackLevel(false);
				if (NormalHit.Damage != INT_MAX && NormalHit.Damage > 0) Wall->WallPressure += NormalHit.Damage;
			}

			if (AttackedPlayer->IsCorrectBlock(HitCommon.BlockType)) //check blocking
			{
				CallSubroutine(Subroutine_Cmn_OnBlock);

				// Madrone change: Just Defend (back pressed just before the hit): no chip damage, a little health back,
				// its own effect. Guard effects are mirrored by side (CreateGuardParticle).
				// Madrone change: an environment hit (burning ground) gives no Just Defend, no chip and no meter.
				const bool bJustDefend = !bEnvironment && AttackedPlayer->IsJustDefend();
				CreateGuardParticle(bJustDefend ? Particle_JustDefend : Particle_Guard, AttackedPlayer);
				TriggerEvent(EVT_Block, StateMachine_Primary);
				if (AttackedPlayer->IsMainPlayer())
				{
					TriggerEvent(EVT_BlockMainPlayer, StateMachine_Primary);
				}

				int32 ChipDamage = NormalHit.Damage * HitCommon.ChipDamagePercent / 100;
				if (bSimpleInput) ChipDamage = UNightSkyBattleRules::ScaleSimpleInputDamage(ChipDamage); // Madrone change
				ChipDamage = static_cast<int32>(static_cast<int64>(ChipDamage) * ReflectDamagePercent / 100); // Madrone change
				if (bJustDefend || bEnvironment) ChipDamage = 0; // Madrone change
				AttackedPlayer->CurrentHealth -= ChipDamage;
				if (bJustDefend) AttackedPlayer->ApplyJustDefend(); // Madrone change

				const FHitData Data = InitHitDataByAttackLevel(false);
				AttackedPlayer->ReceivedHitCommon = HitCommon;
				AttackedPlayer->ReceivedHit = Data;

				if (AttackedPlayer->CurrentHealth <= 0)
				{
					EHitAction HACT;

					if (AttackedPlayer->PosY == AttackedPlayer->GroundHeight && !(AttackedPlayer->
						PlayerFlags & PLF_IsKnockedDown))
						HACT = NormalHit.GroundHitAction;
					else
						HACT = NormalHit.AirHitAction;

					AttackedPlayer->HandleHitAction(HACT);
				}
				else
				{
					AttackedPlayer->HandleBlockAction();
					AttackedPlayer->AirDashTimer = 0;
					if (AttackedPlayer->PlayerFlags & PLF_TouchingWall)
					{
						Pushback = AttackedPlayer->Pushback;
						AttackedPlayer->Pushback = 0;
					}
				}
				if (!bEnvironment) // Madrone change
				{
					AttackedPlayer->AddMeter(
						NormalHit.Damage * AttackedPlayer->MeterPercentOnReceiveHitGuard / 100);
					Player->AddMeter(NormalHit.Damage * Player->MeterPercentOnHitGuard / 100);
				}
			}
			else if (AttackedPlayer->SuperArmorSuccess(this))
			{
				AttackedPlayer->PlayerFlags &= ~PLF_IsStunned;
				TriggerEvent(EVT_Hit, StateMachine_Primary);
				if (AttackedPlayer->IsMainPlayer())
				{
					TriggerEvent(EVT_HitMainPlayer, StateMachine_Primary);
				}

				if (AttackedPlayer->SuperArmorData.ArmorHits > 0)
					AttackedPlayer->SuperArmorData.ArmorHits--;

				switch (AttackedPlayer->SuperArmorData.Type)
				{
				case ARM_Guard:
					{
						if (AttackedPlayer->SuperArmorData.bArmorTakeChipDamage && !bEnvironment) // Madrone change
						{
							int32 ChipDamage = NormalHit.Damage * HitCommon.ChipDamagePercent /
								100;
							if (bSimpleInput) ChipDamage = UNightSkyBattleRules::ScaleSimpleInputDamage(ChipDamage); // Madrone change
							ChipDamage = static_cast<int32>(static_cast<int64>(ChipDamage) * ReflectDamagePercent / 100); // Madrone change
							AttackedPlayer->CurrentHealth -= ChipDamage;
							AttackedPlayer->AddMeter(
								NormalHit.Damage * AttackedPlayer->MeterPercentOnReceiveHitGuard / 100);
							Player->AddMeter(NormalHit.Damage * Player->MeterPercentOnHitGuard / 100);
						}
						if (AttackedPlayer->SuperArmorData.ArmorDamagePercent)
						{
							int32 ArmorDamage = NormalHit.Damage * AttackedPlayer->SuperArmorData.
								ArmorDamagePercent / 100;
							if (bSimpleInput) ArmorDamage = UNightSkyBattleRules::ScaleSimpleInputDamage(ArmorDamage); // Madrone change
							AttackedPlayer->CurrentHealth -= ArmorDamage;
							AttackedPlayer->AddMeter(
								NormalHit.Damage * AttackedPlayer->MeterPercentOnReceiveHit *
								AttackedPlayer->
								SuperArmorData.ArmorDamagePercent / 10000);
							Player->AddMeter(
								NormalHit.Damage * Player->MeterPercentOnHit * AttackedPlayer->
								                                               SuperArmorData.ArmorDamagePercent /
								10000);
						}
						else
						{
							CreateGuardParticle(Particle_Guard, AttackedPlayer); // Madrone change: mirrored by side
						}

						const FHitData Data = InitHitDataByAttackLevel(false);
						AttackedPlayer->ReceivedHitCommon = HitCommon;
						AttackedPlayer->ReceivedHit = Data;

						if (AttackedPlayer->CurrentHealth <= 0)
						{
							EHitAction HACT;

							if (AttackedPlayer->PosY == AttackedPlayer->GroundHeight && !(AttackedPlayer
								->PlayerFlags & PLF_IsKnockedDown))
								HACT = NormalHit.GroundHitAction;
							else
								HACT = NormalHit.AirHitAction;

							AttackedPlayer->HandleHitAction(HACT);
						}
						else
						{
							Hitstop = Data.Hitstop;
							AttackedPlayer->Hitstop = Data.Hitstop;
						}
					}
					break;
				case ARM_Dodge:
				default:
					break;
				}

				if (AttackedPlayer->SuperArmorData.bArmorDisableIncomingHit)
					EnableHit(false);
			}
			// Madrone change: training can force counter hits; environment hits never counter.
			else if (bEnvironment || !GameState->ShouldCounterHit(AttackedPlayer))
			{
				AttackedPlayer->PlayerFlags &= ~PLF_ReceivedCounterHit;

				CallSubroutine(Subroutine_Cmn_OnHit);

				TriggerEvent(EVT_Hit, StateMachine_Primary);
				AttackedPlayer->TriggerEvent(EVT_ReceiveHit, StateMachine_Primary);
				if (AttackedPlayer->IsMainPlayer())
				{
					TriggerEvent(EVT_HitMainPlayer, StateMachine_Primary);
					AttackedPlayer->TriggerEvent(EVT_ReceiveHitMainPlayer, StateMachine_Primary);
				}

				if (IsPlayer && Player->PlayerFlags & PLF_HitgrabActive)
				{
					AttackedPlayer->JumpToStatePrimary(State_Universal_ThrowLock);
					AttackedPlayer->PlayerFlags |= PLF_IsThrowLock;
					AttackedPlayer->StunTime = 0x7FFFFFFF;
					AttackedPlayer->AttackOwner = Player;
					Player->ThrowExe();
					return;
				}

				FHitData Data = InitHitDataByAttackLevel(false);
				GameState->ExtensionsModifyLandingHit(this, AttackedPlayer, Data); // Madrone change: element rules (Wet)
				CreateCommonParticle(HitCommon.HitVFX, POS_Col,
				                     FVector(0, 0, 0),
				                     FRotator(HitCommon.HitAngle, 0, 0));
				PlayCommonSound(HitCommon.HitSFX);
				if (!GameState->IsResimulating()) OnHitLanded.Broadcast(this, AttackedPlayer, PosTypeToWorld(POS_Col), Data.Damage, false); // Madrone change
				AttackedPlayer->ReceivedHitCommon = HitCommon;
				AttackedPlayer->ReceivedHit = Data;
				EHitAction HACT;

				if (AttackedPlayer->PosY == AttackedPlayer->GroundHeight && !(AttackedPlayer->
					PlayerFlags & PLF_IsKnockedDown))
					HACT = NormalHit.GroundHitAction;
				else
					HACT = NormalHit.AirHitAction;

				AttackedPlayer->HandleHitAction(HACT);
				Hitstop = Data.Hitstop;
			}
			else
			{
				AttackedPlayer->PlayerFlags |= PLF_ReceivedCounterHit;

				CallSubroutine(Subroutine_Cmn_OnHit);
				CallSubroutine(Subroutine_Cmn_OnCounterHit);
				bSkipCounterHitColor = false; // Madrone change: a hook may turn the red flash off
				CallSubroutines(Witch_Subroutine_OnCounterHit); // Madrone change: stacking counter-hit hooks

				TriggerEvent(EVT_Hit, StateMachine_Primary);
				TriggerEvent(EVT_CounterHit, StateMachine_Primary);
				AttackedPlayer->TriggerEvent(EVT_ReceiveHit, StateMachine_Primary);
				if (AttackedPlayer->IsMainPlayer())
				{
					TriggerEvent(EVT_HitMainPlayer, StateMachine_Primary);
					TriggerEvent(EVT_CounterHitMainPlayer, StateMachine_Primary);
					AttackedPlayer->TriggerEvent(EVT_ReceiveHitMainPlayer, StateMachine_Primary);
				}

				if (!bSkipCounterHitColor) // Madrone change
				{
					AttackedPlayer->AddColor = FLinearColor(1, 0, 0.0, 1);
					AttackedPlayer->MulColor = FLinearColor(2.5, 0.1, 0.1, 1);
					AttackedPlayer->AddFadeSpeed = 0.1;
					AttackedPlayer->MulFadeSpeed = 0.1;
				}

				if (IsPlayer && Player->PlayerFlags & PLF_HitgrabActive)
				{
					AttackedPlayer->JumpToStatePrimary(State_Universal_ThrowLock);
					AttackedPlayer->PlayerFlags |= PLF_IsThrowLock;
					AttackedPlayer->AttackOwner = Player;
					Player->ThrowExe();
					return;
				}

				const FHitData Data = InitHitDataByAttackLevel(false);
				FHitData CounterData = InitHitDataByAttackLevel(true);
				GameState->ExtensionsModifyLandingHit(this, AttackedPlayer, CounterData); // Madrone change: element rules
				CreateCommonParticle(HitCommon.HitVFX, POS_Col, FVector(0, 0, 0),
				                     FRotator(HitCommon.HitAngle, 0, 0));
				PlayCommonSound(HitCommon.HitSFX);
				if (!GameState->IsResimulating()) OnHitLanded.Broadcast(this, AttackedPlayer, PosTypeToWorld(POS_Col), CounterData.Damage, true); // Madrone change
				AttackedPlayer->ReceivedHitCommon = HitCommon;
				AttackedPlayer->ReceivedHit = CounterData;
				EHitAction HACT;

				if (AttackedPlayer->PosY == AttackedPlayer->GroundHeight && !(AttackedPlayer->
					PlayerFlags & PLF_IsKnockedDown))
					HACT = CounterHit.GroundHitAction;
				else
					HACT = CounterHit.AirHitAction;

				AttackedPlayer->HandleHitAction(HACT);
				Hitstop = Data.Hitstop;
			}
		}
	}
}

// Madrone change: sends a projectile back. Docs: WitchTools Docs/Parry.md, "Reflecting projectiles".
ABattleObject* ABattleObject::ReflectProjectile(ABattleObject* Projectile, APlayerObject* Reflector, const FProjectileReflect Settings,
                                                const int32 HoldFrames)
{
	if (!Projectile || !Reflector || !Reflector->GameState || Projectile->IsPlayer || !Projectile->IsActive || !Projectile->ObjectState
		|| !Projectile->Player || !Projectile->ObjectState->bReflectable || Projectile->MiscFlags & MISC_DeactivateOnNextUpdate)
	{
		return nullptr;
	}

	// What flies back: the same state from the same character, or one of the reflector's.
	const UState* State = nullptr;
	int32 StateIndex = INDEX_NONE;
	bool bCommon = false;
	APlayerObject* Source = nullptr;
	if (Settings.ReplacementState.IsValid())
	{
		StateIndex = Reflector->ObjectStateNames.Find(Settings.ReplacementState);
		if (StateIndex != INDEX_NONE) State = Reflector->ObjectStates[StateIndex];
		else UE_LOG(LogTemp, Warning, TEXT("Reflect: %s has no object state %s, reflecting a copy"), *Reflector->GetName(), *Settings.ReplacementState.ToString());
	}
	const bool bReplaced = State != nullptr;
	if (!State)
	{
		APlayerObject* Data = Projectile->GetDataPlayer();
		bCommon = Projectile->bIsCommonState;
		const TArray<FGameplayTag>& Names = bCommon ? Data->CommonObjectStateNames : Data->ObjectStateNames;
		StateIndex = Names.Find(Projectile->ObjectStateName);
		if (StateIndex == INDEX_NONE) return nullptr;
		State = bCommon ? Data->CommonObjectStates[StateIndex] : Data->ObjectStates[StateIndex];
		Source = Data != Reflector ? Data : nullptr;
	}

	// From the reflector, as high as it met them, toward the opponent (else back where it came from).
	EObjDir Dir = Projectile->Direction == DIR_Right ? DIR_Left : DIR_Right;
	if (Reflector->Enemy && Reflector->Enemy->PosX != Reflector->PosX) Dir = Reflector->Enemy->PosX > Reflector->PosX ? DIR_Right : DIR_Left;

	// Read before anything changes: the new object may need this one's slot only next frame, but its registers are cleared.
	const int32 Speed = static_cast<int32>(static_cast<int64>(Projectile->ObjectReg1) * Settings.SpeedPercent / 100);
	const int32 Damage = static_cast<int32>(static_cast<int64>(Projectile->ReflectDamagePercent) * Settings.DamagePercent / 100);
	const bool bSimple = Projectile->bSimpleInput;

	ABattleObject* Back = Reflector->GameState->AddBattleObject(State, Reflector->PosX, Projectile->PosY, Dir, StateIndex, bCommon,
	                                                            Reflector, false, Source);
	if (!Back) return nullptr;
	// Init runs again on its first update (ActionTime 0) and reads these.
	Back->bReflected = true;
	Back->PosX = Back->PrevPosX = Reflector->PosX; // its first Init, just now, may have put it at a muzzle
	Back->PosY = Back->PrevPosY = Projectile->PosY;
	Back->ReflectDamagePercent = Damage;
	Back->ReflectElement = Settings.Element != HACTS_None || bReplaced ? Settings.Element : Projectile->ReflectElement;
	Back->bSimpleInput = bSimple;
	Back->ObjectID = 0;
	Back->ObjectReg1 = Speed;
	Back->ObjectReg2 = 1;
	Back->Hitstop = HoldFrames;
	Reflector->GameState->ExtensionsOnProjectileReflected(Projectile, Back, bReplaced);

	Projectile->AttackFlags &= ~ATK_HitActive;
	Projectile->Hitstop = 0; // or it would wait out its freeze before it goes
	Projectile->DeactivateObject();
	return Back;
}

// Madrone change
void ABattleObject::DestroyByElement(ABattleObject* Source)
{
	if (!Source || MiscFlags & MISC_DeactivateOnNextUpdate) return;
	const FHitData Data = Source->InitHitDataByAttackLevel(false);
	ReceivedHitCommon = Source->HitCommon;
	ReceivedHit = Data;
	TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
	CreateCommonParticle(HitCommon.HitVFXOverride.IsValid() ? HitCommon.HitVFXOverride : FGameplayTag(Particle_Hit_Clash), POS_Self);
	AttackFlags &= ~ATK_HitActive;
	DeactivateObject();
}

void ABattleObject::HandleCustomCollision_PreHit(ABattleObject* OtherObj)
{
	if (!(AttackFlags & ATK_CustomCollision)){return;}

	// Madrone change: an elemental Special Hitbox over anyone's normal Hurtbox (wind pushing a fighter or a prop; element
	// rules decide). Doesn't need the other's hit active, spends nothing, freezes nobody.
	if (AttackFlags & ATK_IsAttacking && AttackFlags & ATK_HitActive && NormalHit.SpecialHitAction != HACTS_None
		&& !OtherObj->bEnvironment
		&& CheckBoxOverlap(OtherObj, BOX_Special_Hitbox, FGameplayTag::EmptyTag, BOX_Hurt, FGameplayTag::EmptyTag))
	{
		GameState->ExtensionsOnElementTouch(this, OtherObj, NormalHit.SpecialHitAction);
	}
	
	if (AttackFlags & ATK_IsAttacking && AttackFlags & ATK_HitActive /* && OtherObj->Player->PlayerIndex != Player->
		PlayerIndex*/
		&& OtherObj->AttackFlags & ATK_HitActive)
	{
		//if (CheckBoxOverlap(OtherObj, BOX_Custom, FGameplayTag::EmptyTag, BOX_Custom, FGameplayTag::EmptyTag))
		if (CheckBoxOverlap(OtherObj, BOX_Special_Hitbox, FGameplayTag::EmptyTag, BOX_Special_Hurtbox, FGameplayTag::EmptyTag))
		{
			// Madrone change: environment contacts (ground field cells): nobody freezes, nobody's hit is spent, no clash
			// effect. A cell touched by an element tells the extension; a cell's own element reaching something else
			// (a gas puddle, a fuel prop) gives that thing the hit data and its HitOrBlock event, as an elemental hit does.
			if ((bEnvironment || OtherObj->bEnvironment) && NormalHit.SpecialHitAction != HACTS_None)
			{
				if (!GameState->ExtensionsCanHitObject(this, OtherObj, true)) return;
				if (OtherObj->MiscFlags & MISC_FragileToElements) OtherObj->DestroyByElement(this);
				else if (!OtherObj->bEnvironment)
				{
					const FHitData Data = InitHitDataByAttackLevel(false);
					OtherObj->ReceivedHitCommon = HitCommon;
					OtherObj->ReceivedHit = Data;
					OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				}
				GameState->ExtensionsOnElementContact(this, OtherObj, NormalHit.SpecialHitAction);
				return;
			}
			// Madrone change: something too small to stop an element (Nick's spitball in a fire): it alone gets the hit.
			if (OtherObj->MiscFlags & MISC_FragileToElements)
			{
				OtherObj->DestroyByElement(this);
				return;
			}
			//TODO:: clean up some of the repeated code in these
			if (IsPlayer && OtherObj->IsPlayer)
			{
				Hitstop = 16;
				OtherObj->Hitstop = 16;
				AttackFlags &= ~ATK_HitActive;
				OtherObj->AttackFlags &= ~ATK_HitActive;
				Player->EnableAttacks();
				Player->EnableCancelIntoSelf(true);
				Player->EnableState(ENB_ForwardDash, StateMachine_Primary);
				OtherObj->Player->EnableAttacks();
				OtherObj->Player->EnableCancelIntoSelf(true);
				OtherObj->Player->EnableState(ENB_ForwardDash, StateMachine_Primary);
				const FHitData Data = InitHitDataByAttackLevel(false);
				OtherObj->ReceivedHitCommon = HitCommon;
				OtherObj->ReceivedHit = Data;
				TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				CreateCommonParticle(Particle_Hit_Clash, POS_Col, FVector(0, 0, 0));
				PlayCommonSound(Sound_Hit_Clash);
			}
			else if (!IsPlayer && !OtherObj->IsPlayer)
			{
				OtherObj->Hitstop = 16;
				Hitstop = 16;
				AttackFlags &= ~ATK_HitActive;
				OtherObj->AttackFlags &= ~ATK_HitActive;
				const FHitData Data = InitHitDataByAttackLevel(false);
				OtherObj->ReceivedHitCommon = HitCommon;
				OtherObj->ReceivedHit = Data;
				TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				CreateCommonParticle(Particle_Hit_Clash, POS_Col, FVector(0, 0, 0));
				PlayCommonSound(Sound_Hit_Clash);
			}
			else if (IsPlayer && !OtherObj->IsPlayer)
			{
				OtherObj->Hitstop = 16;
				Hitstop = 16;
				AttackFlags &= ~ATK_HitActive;
				OtherObj->AttackFlags &= ~ATK_HitActive;
				const FHitData Data = InitHitDataByAttackLevel(false);
				OtherObj->ReceivedHitCommon = HitCommon;
				OtherObj->ReceivedHit = Data;
				TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				CreateCommonParticle(Particle_Hit_Clash, POS_Col, FVector(0, 0, 0));
				PlayCommonSound(Sound_Hit_Clash);
			}
		}
	}
}

FHitData ABattleObject::InitHitDataByAttackLevel(bool IsCounter)
{
	if (HitCommon.AttackLevel < 0)
		HitCommon.AttackLevel = 0;
	if (HitCommon.AttackLevel > 5)
		HitCommon.AttackLevel = 5;

	switch (HitCommon.AttackLevel)
	{
	case 0:
	default:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 9;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 15000;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15000;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 11;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 10;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 10;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 300;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 20000;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 21000;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_S;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_S;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_S;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_S;
			break;
		}
		break;
	case 1:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 11;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 17500;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15025;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 12;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 12;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 12;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 400;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 22500;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 21500;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop + 2;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_S;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_S;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_S;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_S;
			break;
		}
		break;
	case 2:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 13;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 20000;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15050;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 13;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 14;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 14;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 600;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 25000;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 22000;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop + 4;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_M;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_M;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_M;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_M;
			break;
		}
		break;
	case 3:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 16;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 22500;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15075;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 14;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 17;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 16;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 800;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 27500;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 22500;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop + 8;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_M;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_M;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_M;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_M;
			break;
		}
		break;
	case 4:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 18;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 25000;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15100;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 15;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 19;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 18;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 1000;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 30000;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 23000;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop + 12;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_L;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_L;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_L;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_L;
			break;
		}
		break;
	case 5:
		if (HitCommon.BlockstopModifier == INT_MAX)
			HitCommon.BlockstopModifier = 0;
		if (HitCommon.Blockstun == INT_MAX)
			HitCommon.Blockstun = 20;
		if (HitCommon.GroundGuardPushbackX == INT_MAX)
			HitCommon.GroundGuardPushbackX = 30000;
		if (HitCommon.AirGuardPushbackX == INT_MAX)
			HitCommon.AirGuardPushbackX = 7500;
		if (HitCommon.AirGuardPushbackY == INT_MAX)
			HitCommon.AirGuardPushbackY = 15125;
		if (HitCommon.GuardGravity == INT_MAX)
			HitCommon.GuardGravity = 1900;
		if (NormalHit.Hitstop == INT_MAX)
			NormalHit.Hitstop = 18;
		if (NormalHit.Hitstun == INT_MAX)
			NormalHit.Hitstun = 22;
		if (NormalHit.Untech == INT_MAX)
			NormalHit.Untech = 21;
		if (NormalHit.Damage == INT_MAX)
			NormalHit.Damage = 1250;
		if (NormalHit.GroundPushbackX == INT_MAX)
			NormalHit.GroundPushbackX = 40000;
		if (NormalHit.AirPushbackX == INT_MAX)
			NormalHit.AirPushbackX = 10500;
		if (NormalHit.AirPushbackY == INT_MAX)
			NormalHit.AirPushbackY = 23500;
		if (NormalHit.Gravity == INT_MAX)
			NormalHit.Gravity = 1900;
		if (CounterHit.Hitstop == INT_MAX)
			CounterHit.Hitstop = NormalHit.Hitstop + 16;
		switch (HitCommon.VFXType)
		{
		case EHitVFXType::VFX_Strike:
		case EHitVFXType::VFX_Slash:
			HitCommon.HitVFX = Particle_Hit_L;
			break;
		case EHitVFXType::VFX_Special:
			HitCommon.HitVFX = Particle_Hit_SP;
			break;
		}
		switch (HitCommon.SFXType)
		{
		case EHitSFXType::SFX_Punch:
			HitCommon.HitSFX = Sound_Hit_Punch_L;
			break;
		case EHitSFXType::SFX_Kick:
			HitCommon.HitSFX = Sound_Hit_Kick_L;
			break;
		case EHitSFXType::SFX_Slash:
			HitCommon.HitSFX = Sound_Hit_Slash_L;
			break;
		}
		break;
	}

	if (HitCommon.GuardSFXOverride != FGameplayTag::EmptyTag)
	{
		HitCommon.GuardSFX = HitCommon.GuardSFXOverride;
	}
	if (HitCommon.HitSFXOverride != FGameplayTag::EmptyTag)
	{
		HitCommon.HitSFX = HitCommon.HitSFXOverride;
	}

	if (HitCommon.GuardVFXOverride != FGameplayTag::EmptyTag)
	{
		HitCommon.GuardVFX = HitCommon.GuardVFXOverride;
	}
	if (HitCommon.HitVFXOverride != FGameplayTag::EmptyTag)
	{
		HitCommon.HitVFX = HitCommon.HitVFXOverride;
	}

	if (NormalHit.EnemyHitstopModifier == INT_MAX)
		NormalHit.EnemyHitstopModifier = 0;
	if (NormalHit.RecoverableDamagePercent == INT_MAX)
		NormalHit.RecoverableDamagePercent = 40;
	if (NormalHit.MinimumDamagePercent == INT_MAX)
		NormalHit.MinimumDamagePercent = 0;
	if (NormalHit.InitialProration == INT_MAX)
		NormalHit.InitialProration = 100;
	if (NormalHit.ForcedProration == INT_MAX)
		NormalHit.ForcedProration = 90;

	if (CounterHit.EnemyHitstopModifier == INT_MAX)
		CounterHit.EnemyHitstopModifier = NormalHit.EnemyHitstopModifier;
	if (CounterHit.MinimumDamagePercent == INT_MAX)
		CounterHit.MinimumDamagePercent = NormalHit.MinimumDamagePercent;
	if (CounterHit.InitialProration == INT_MAX)
		CounterHit.InitialProration = NormalHit.InitialProration;
	if (CounterHit.ForcedProration == INT_MAX)
		CounterHit.ForcedProration = NormalHit.ForcedProration;

	if (CounterHit.Hitstun == INT_MAX)
		CounterHit.Hitstun = NormalHit.Hitstun;
	if (CounterHit.Untech == INT_MAX)
		CounterHit.Untech = NormalHit.Untech * 2;
	if (CounterHit.Damage == INT_MAX)
		CounterHit.Damage = NormalHit.Damage * 110 / 100;
	if (CounterHit.GroundPushbackX == INT_MAX)
		CounterHit.GroundPushbackX = NormalHit.GroundPushbackX;
	if (CounterHit.AirPushbackX == INT_MAX)
		CounterHit.AirPushbackX = NormalHit.AirPushbackX;
	if (CounterHit.AirPushbackY == INT_MAX)
		CounterHit.AirPushbackY = NormalHit.AirPushbackY;
	if (CounterHit.Gravity == INT_MAX)
		CounterHit.Gravity = NormalHit.Gravity;
	if (CounterHit.AirPushbackXOverTime.Value == INT_MAX)
		CounterHit.AirPushbackXOverTime.Value = NormalHit.AirPushbackXOverTime.Value;
	if (CounterHit.AirPushbackXOverTime.BeginFrame == INT_MAX)
		CounterHit.AirPushbackXOverTime.BeginFrame = NormalHit.AirPushbackXOverTime.BeginFrame;
	if (CounterHit.AirPushbackXOverTime.EndFrame == INT_MAX)
		CounterHit.AirPushbackXOverTime.EndFrame = NormalHit.AirPushbackXOverTime.EndFrame;
	if (CounterHit.AirPushbackYOverTime.Value == INT_MAX)
		CounterHit.AirPushbackYOverTime.Value = NormalHit.AirPushbackYOverTime.Value;
	if (CounterHit.AirPushbackYOverTime.BeginFrame == INT_MAX)
		CounterHit.AirPushbackYOverTime.BeginFrame = NormalHit.AirPushbackYOverTime.BeginFrame;
	if (CounterHit.AirPushbackYOverTime.EndFrame == INT_MAX)
		CounterHit.AirPushbackYOverTime.EndFrame = NormalHit.AirPushbackYOverTime.EndFrame;
	if (CounterHit.GravityOverTime.Value == INT_MAX)
		CounterHit.GravityOverTime.Value = NormalHit.GravityOverTime.Value;
	if (CounterHit.GravityOverTime.BeginFrame == INT_MAX)
		CounterHit.GravityOverTime.BeginFrame = NormalHit.GravityOverTime.BeginFrame;
	if (CounterHit.GravityOverTime.EndFrame == INT_MAX)
		CounterHit.GravityOverTime.EndFrame = NormalHit.GravityOverTime.EndFrame;
	if (CounterHit.BlowbackLevel == INT_MAX)
		CounterHit.BlowbackLevel = NormalHit.BlowbackLevel;
	if (CounterHit.FloatingCrumpleType == FLT_None)
		CounterHit.FloatingCrumpleType = NormalHit.FloatingCrumpleType;

	if (CounterHit.Position.Type == HPT_Non)
		CounterHit.Position.Type = NormalHit.Position.Type;
	if (CounterHit.Position.PosX == INT_MAX)
		CounterHit.Position.PosX = NormalHit.Position.PosX;
	if (CounterHit.Position.PosY == INT_MAX)
		CounterHit.Position.PosY = NormalHit.Position.PosY;

	if (CounterHit.GroundHitAction == HACT_GroundNormal)
		CounterHit.GroundHitAction = NormalHit.GroundHitAction;
	if (CounterHit.AirHitAction == HACT_AirNormal)
		CounterHit.AirHitAction = NormalHit.AirHitAction;
	if (CounterHit.CustomHitAction == FGameplayTag::EmptyTag)
		CounterHit.CustomHitAction = NormalHit.CustomHitAction;

	if (NormalHit.KnockdownTime == INT_MAX)
		NormalHit.KnockdownTime = 12;
	if (CounterHit.KnockdownTime == INT_MAX)
		CounterHit.KnockdownTime = NormalHit.KnockdownTime;

	if (NormalHit.HardKnockdown == INT_MAX)
		NormalHit.HardKnockdown = 0;
	if (CounterHit.HardKnockdown == INT_MAX)
		CounterHit.HardKnockdown = NormalHit.HardKnockdown;

	if (NormalHit.WallBounce.WallBounceStop == INT_MAX)
		NormalHit.WallBounce.WallBounceStop = 6;
	if (NormalHit.WallBounce.WallBounceXSpeed == INT_MAX)
		NormalHit.WallBounce.WallBounceXSpeed = NormalHit.AirPushbackX;
	if (NormalHit.WallBounce.WallBounceXRate == INT_MAX)
		NormalHit.WallBounce.WallBounceXRate = 33;
	if (NormalHit.WallBounce.WallBounceYSpeed == INT_MAX)
		NormalHit.WallBounce.WallBounceYSpeed = NormalHit.AirPushbackY;
	if (NormalHit.WallBounce.WallBounceYRate == INT_MAX)
		NormalHit.WallBounce.WallBounceYRate = 100;
	if (NormalHit.WallBounce.WallBounceGravity == INT_MAX)
		NormalHit.WallBounce.WallBounceGravity = NormalHit.Gravity;

	if (CounterHit.WallBounce.WallBounceStop == INT_MAX)
		CounterHit.WallBounce.WallBounceStop = NormalHit.WallBounce.WallBounceStop;
	if (CounterHit.WallBounce.WallBounceCount == -1)
	{
		CounterHit.WallBounce.WallBounceCount = NormalHit.WallBounce.WallBounceCount;
		// Madrone change: a counter hit with no wall bounce of its own bounces like the normal hit.
		CounterHit.WallBounce.WallBounceRicochet = NormalHit.WallBounce.WallBounceRicochet;
		CounterHit.WallBounce.WallBounceInCornerOnly = NormalHit.WallBounce.WallBounceInCornerOnly;
		if (CounterHit.WallBounce.WallBounceUntech == INT_MAX)
			CounterHit.WallBounce.WallBounceUntech = NormalHit.WallBounce.WallBounceUntech;
	}
	if (CounterHit.WallBounce.WallBounceXSpeed == INT_MAX)
		CounterHit.WallBounce.WallBounceXSpeed = NormalHit.WallBounce.WallBounceXSpeed;
	if (CounterHit.WallBounce.WallBounceXRate == INT_MAX)
		CounterHit.WallBounce.WallBounceXRate = NormalHit.WallBounce.WallBounceXRate;
	if (CounterHit.WallBounce.WallBounceYSpeed == INT_MAX)
		CounterHit.WallBounce.WallBounceYSpeed = NormalHit.WallBounce.WallBounceYSpeed;
	if (CounterHit.WallBounce.WallBounceYRate == INT_MAX)
		CounterHit.WallBounce.WallBounceYRate = NormalHit.WallBounce.WallBounceYRate;
	if (CounterHit.WallBounce.WallBounceGravity == INT_MAX)
		CounterHit.WallBounce.WallBounceGravity = NormalHit.WallBounce.WallBounceGravity;

	if (NormalHit.GroundBounce.GroundBounceStop == INT_MAX)
		NormalHit.GroundBounce.GroundBounceStop = 6;
	if (NormalHit.GroundBounce.GroundBounceXSpeed == INT_MAX)
		NormalHit.GroundBounce.GroundBounceXSpeed = NormalHit.AirPushbackX;
	if (NormalHit.GroundBounce.GroundBounceXRate == INT_MAX)
		NormalHit.GroundBounce.GroundBounceXRate = 100;
	if (NormalHit.GroundBounce.GroundBounceYSpeed == INT_MAX)
		NormalHit.GroundBounce.GroundBounceYSpeed = FMath::Abs(NormalHit.AirPushbackY);
	if (NormalHit.GroundBounce.GroundBounceYRate == INT_MAX)
		NormalHit.GroundBounce.GroundBounceYRate = 100;
	if (NormalHit.GroundBounce.GroundBounceGravity == INT_MAX)
		NormalHit.GroundBounce.GroundBounceGravity = NormalHit.Gravity;

	if (CounterHit.GroundBounce.GroundBounceStop == INT_MAX)
		CounterHit.GroundBounce.GroundBounceStop = NormalHit.GroundBounce.GroundBounceStop;
	if (CounterHit.GroundBounce.GroundBounceCount == -1)
		CounterHit.GroundBounce.GroundBounceCount = NormalHit.GroundBounce.GroundBounceCount;
	if (CounterHit.GroundBounce.GroundBounceXSpeed == INT_MAX)
		CounterHit.GroundBounce.GroundBounceXSpeed = NormalHit.GroundBounce.GroundBounceXSpeed;
	if (CounterHit.GroundBounce.GroundBounceXRate == INT_MAX)
		CounterHit.GroundBounce.GroundBounceXRate = NormalHit.GroundBounce.GroundBounceXRate;
	if (CounterHit.GroundBounce.GroundBounceYSpeed == INT_MAX)
		CounterHit.GroundBounce.GroundBounceYSpeed = NormalHit.GroundBounce.GroundBounceYSpeed;
	if (CounterHit.GroundBounce.GroundBounceYRate == INT_MAX)
		CounterHit.GroundBounce.GroundBounceYRate = NormalHit.GroundBounce.GroundBounceYRate;
	if (CounterHit.GroundBounce.GroundBounceGravity == INT_MAX)
		CounterHit.GroundBounce.GroundBounceGravity = NormalHit.GroundBounce.GroundBounceGravity;

	FHitData Data;
	if (!IsCounter)
		Data = NormalHit;
	else
		Data = CounterHit;

	// Madrone change: a move entered with a simple input deals less damage. Baked into the hit here, when it lands: the
	// victim applies it later (after hitstop), when a projectile may already be gone and its flag reset.
	if (bSimpleInput && Data.Damage != INT_MAX)
		Data.Damage = UNightSkyBattleRules::ScaleSimpleInputDamage(Data.Damage);
	// Madrone change: a reflected projectile's (FProjectileReflect).
	if (ReflectDamagePercent != 100 && Data.Damage != INT_MAX)
		Data.Damage = static_cast<int32>(static_cast<int64>(Data.Damage) * ReflectDamagePercent / 100);

	return Data;
}

void ABattleObject::HandleClashCollision(ABattleObject* OtherObj)
{
	if (bEnvironment || OtherObj->bEnvironment) return; // Madrone change: the environment never clashes
	// Madrone change: an attack that sends projectiles back (Set Reflecting, Attacks): its hit box over the projectile's.
	// Fighters come first in the sorted list, so this is decided before the projectile's own hit is tested.
	if (IsPlayer && Player->bReflectAttacks && !OtherObj->IsPlayer && OtherObj->Player->PlayerIndex != Player->PlayerIndex
		&& AttackFlags & ATK_IsAttacking && AttackFlags & ATK_HitActive
		&& OtherObj->AttackFlags & ATK_IsAttacking && OtherObj->AttackFlags & ATK_HitActive
		&& CheckBoxOverlap(OtherObj, BOX_Hit, FGameplayTag::EmptyTag, BOX_Hit, FGameplayTag::EmptyTag)
		&& Player->TryReflect(OtherObj, Player->ActiveReflect, 0))
	{
		return;
	}
	if (AttackFlags & ATK_IsAttacking && AttackFlags & ATK_HitActive && OtherObj->Player->PlayerIndex != Player->
		PlayerIndex
		&& OtherObj->AttackFlags & ATK_IsAttacking && OtherObj->AttackFlags & ATK_HitActive)
	{
		if (CheckBoxOverlap(OtherObj, BOX_Hit, FGameplayTag::EmptyTag, BOX_Hit, FGameplayTag::EmptyTag)
			&& GameState->ExtensionsCanClash(this, OtherObj)) // Madrone change: a projectile that took on the other's element
		{
			if (IsPlayer && OtherObj->IsPlayer)
			{
				Hitstop = 16;
				OtherObj->Hitstop = 16;
				AttackFlags &= ~ATK_HitActive;
				OtherObj->AttackFlags &= ~ATK_HitActive;
				Player->EnableAttacks();
				Player->EnableCancelIntoSelf(true);
				Player->EnableState(ENB_ForwardDash, StateMachine_Primary);
				OtherObj->Player->EnableAttacks();
				OtherObj->Player->EnableCancelIntoSelf(true);
				OtherObj->Player->EnableState(ENB_ForwardDash, StateMachine_Primary);
				TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				CreateCommonParticle(Particle_Hit_Clash, POS_Col, FVector(0, 0, 0));
				PlayCommonSound(Sound_Hit_Clash);
			}
			else if (!IsPlayer && !OtherObj->IsPlayer)
			{
				OtherObj->Hitstop = 16;
				Hitstop = 16;
				AttackFlags &= ~ATK_HitActive;
				OtherObj->AttackFlags &= ~ATK_HitActive;
				TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				OtherObj->TriggerEvent(EVT_HitOrBlock, StateMachine_Primary);
				CreateCommonParticle(Particle_Hit_Clash, POS_Col, FVector(0, 0, 0));
				PlayCommonSound(Sound_Hit_Clash);
			}
		}
	}
}

void ABattleObject::HandleFlip()
{
	if (!Player->Enemy) return;

	GameState->SetScreenBounds();

	FaceOpponent();
}

void ABattleObject::PosTypeToPosition(EPosType Type, int32& OutPosX, int32& OutPosY) const
{
	switch (Type)
	{
	case POS_Self:
		OutPosX = PosX;
		OutPosY = PosY;
		break;
	case POS_Player:
		OutPosX = Player->PosX;
		OutPosY = Player->PosY;
		break;
	case POS_Center:
		OutPosX = PosX;
		if (!IsPlayer)
		{
			OutPosY = PosY;
			break;
		}
		{
			int32 CenterPosY = PosY;
			switch (Player->Stance)
			{
			case ACT_Standing:
			case ACT_Jumping:
			default:
				CenterPosY += 200000;
				break;
			case ACT_Crouching:
				CenterPosY += 90000;
				break;
			}
			OutPosY = CenterPosY;
		}
		break;
	case POS_Ground:
		OutPosX = PosX;
		OutPosY = GroundHeight;
		break;
	case POS_Enemy:
		OutPosX = Player->Enemy->PosX;
		OutPosY = Player->Enemy->PosY;
		break;
	case POS_Col:
		OutPosX = ColPosX;
		OutPosY = ColPosY;
		break;
	default:
		break;
	}
}

void ABattleObject::ScreenPosToWorldPos(const int32 X, const int32 Y, int32& OutX, int32& OutY) const
{
	if (!GameState) return;
	
	GameState->ScreenPosToWorldPos(X, Y, OutX, OutY);
}

void ABattleObject::WorldPosToScreenPos(const int32 X, const int32 Y, int32& OutX, int32& OutY) const
{
	if (!GameState) return;

	GameState->WorldPosToScreenPos(X, Y, OutX, OutY);
}

void ABattleObject::TriggerEvent(EEventType EventType, FGameplayTag StateMachineName)
{
	if (EventType == EVT_Update) UpdateTime++;
	if (const auto SubroutineName = EventHandlers[EventType].SubroutineName; SubroutineName != FGameplayTag::EmptyTag)
	{
		USubroutine* Subroutine = GetSubroutine(SubroutineName); // Madrone change: lookup moved to GetSubroutine
		if (!Subroutine) return;

		UFunction* const Func = Subroutine->FindFunction(EventHandlers[EventType].FunctionName);
		if (IsValid(Func) && Func->ParmsSize == 0)
		{
			Subroutine->Parent = this;
			Subroutine->ProcessEvent(Func, nullptr);
		}
		return;
	}

	UState* State = ObjectState;
	if (IsPlayer)
		State = Player->GetStateMachine(StateMachineName).CurrentState;
	if (!IsValid(State))
		return;
	UFunction* const Func = State->FindFunction(EventHandlers[EventType].FunctionName);
	if (IsValid(Func) && Func->ParmsSize == 0)
	{
		if (!IsPlayer) State->Parent = this; // Madrone change: as for subroutines above
		State->ProcessEvent(Func, nullptr);
	}
}

void ABattleObject::UpdateCel()
{
	if (TimeUntilNextCel > 0)
		TimeUntilNextCel--;
	if (TimeUntilNextCel == 0)
		CelIndex++;
}

//for collision viewer

template <typename T>
constexpr auto min(T a, T b)
{
	return a < b ? a : b;
}

template <typename T>
constexpr auto max(T a, T b)
{
	return a > b ? a : b;
}

static void clip_line_y(
	const FVector2D& line_a, const FVector2D& line_b,
	float min_x, float max_x,
	float* min_y, float* max_y)
{
	const auto delta = line_b - line_a;

	if (abs(delta.X) > FLT_EPSILON)
	{
		const auto slope = delta.Y / delta.X;
		const auto intercept = line_a.Y - slope * line_a.X;
		*min_y = slope * min_x + intercept;
		*max_y = slope * max_x + intercept;
	}
	else
	{
		*min_y = line_a.Y;
		*max_y = line_b.Y;
	}

	if (*min_y > *max_y)
		std::swap(*min_y, *max_y);
}

bool line_box_intersection(
	const FVector2D& box_min, const FVector2D& box_max,
	const FVector2D& line_a, const FVector2D& line_b,
	float* entry_fraction, float* exit_fraction)
{
	// No intersection if line runs along the edge of the box
	if (line_a.X == line_b.X && (line_a.X == box_min.X || line_a.X == box_max.X))
		return false;

	if (line_a.Y == line_b.Y && (line_a.Y == box_min.Y || line_a.Y == box_max.Y))
		return false;

	// Clip X values to segment within box_min.X and box_max.X
	const auto min_x = max(min(line_a.X, line_b.X), box_min.X);
	const auto max_x = min(max(line_a.X, line_b.X), box_max.X);

	// Check if the line is in the bounds of the box on the X axis
	if (min_x > max_x)
		return false;

	// Clip Y values to segment within min_x and max_x
	float min_y, max_y;
	clip_line_y(line_a, line_b, min_x, max_x, &min_y, &max_y);

	// Clip Y values to segment within box_min.Y and box_max.Y
	min_y = max(min_y, (float)box_min.Y);
	max_y = min(max_y, (float)box_max.Y);

	// Check if the clipped line is in the bounds of the box on the Y axis
	if (min_y > max_y)
		return false;

	const FVector2D entry(
		line_a.X < line_b.X ? min_x : max_x,
		line_a.Y < line_b.Y ? min_y : max_y);

	const FVector2D exit(
		line_a.X > line_b.X ? min_x : max_x,
		line_a.Y > line_b.Y ? min_y : max_y);

	const auto length = (line_b - line_a).Size();
	*entry_fraction = (entry - line_a).Size() / length;
	*exit_fraction = (exit - line_a).Size() / length;

	return true;
}

void ABattleObject::CollisionView()
{
	TArray<TArray<FVector2D>> Corners;
	TArray<TArray<TArray<FVector2D>>> Lines;
	for (auto Box : Boxes)
	{
		TArray<FVector2D> CurrentCorners;
		if (Direction == DIR_Right)
		{
			CurrentCorners.Add(FVector2D(float(Box.PosX) / COORD_SCALE - float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE - float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated((float)AnglePitch_x1000 / 1000));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(Box.PosX) / COORD_SCALE + float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE - float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated((float)AnglePitch_x1000 / 1000));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(Box.PosX) / COORD_SCALE + float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE + float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated((float)AnglePitch_x1000 / 1000));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(Box.PosX) / COORD_SCALE - float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE + float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated((float)AnglePitch_x1000 / 1000));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
		}
		else
		{
			CurrentCorners.Add(FVector2D(float(-Box.PosX) / COORD_SCALE - float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE - float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated(180 - (float)AnglePitch_x1000 / 1000 + 180));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(-Box.PosX) / COORD_SCALE + float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE - float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated(180 - (float)AnglePitch_x1000 / 1000 + 180));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(-Box.PosX) / COORD_SCALE + float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE + float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated(180 - (float)AnglePitch_x1000 / 1000 + 180));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
			CurrentCorners.Add(FVector2D(float(-Box.PosX) / COORD_SCALE - float(Box.SizeX) / COORD_SCALE / 2,
			                             float(Box.PosY) / COORD_SCALE + float(Box.SizeY) / COORD_SCALE / 2).
				GetRotated(180 - (float)AnglePitch_x1000 / 1000 + 180));
			CurrentCorners.Last() += FVector2D(PosX / COORD_SCALE, PosY / COORD_SCALE);
		}
		Corners.Add(CurrentCorners);
		TArray<TArray<FVector2D>> CurrentLines;
		for (int j = 0; j < 4; j++)
		{
			CurrentLines.Add(TArray{CurrentCorners[j], CurrentCorners[(j + 1) % 4]});
		}
		Lines.Add(CurrentLines);
		FLinearColor color;
		if (Box.Type == BOX_Special_Hurtbox)
			color = FLinearColor(1.f, 0.f, 0.5f, .25f);
		else if (Box.Type == BOX_Special_Hitbox)
			color = FLinearColor(0.f, 0.f, 1.f, .25f);
		else if (Box.Type == BOX_Hit)
			color = FLinearColor(1.f, 0.f, 0.f, .25f);
		else if (AttackFlags & ATK_IsAttacking)
			color = FLinearColor(0.f, 1.f, 1.f, .25f);
		else
			color = FLinearColor(0.f, 1.f, 0.f, .25f);
		
		FTransform OffsetTransform = FTransform::Identity;
		if (GameState){OffsetTransform =  GameState->BattleSceneTransform;}
		
		for (const auto& LineSet : Lines.Last())
		{
			auto start = OffsetTransform.GetRotation().RotateVector(FVector( LineSet[0].X, 0,  LineSet[0].Y)) + OffsetTransform.GetLocation();
			auto end = OffsetTransform.GetRotation().RotateVector(FVector( LineSet[1].X, 0,  LineSet[1].Y)) + OffsetTransform.GetLocation();
			DrawDebugLine(GetWorld(), start, end, color.ToFColor(false),false, 1 / 60, 255, 2.f);

			if ( Box.CustomType.IsValid())
			{
				FString customtypestring = Box.CustomType.ToString();
				for (int i = 0; i < customtypestring.Len() % 3; i++)
				{
					customtypestring.InsertAt(0, "\n"); 
				}
				DrawDebugString(GetWorld(), start, customtypestring, nullptr, color.ToFColor(true), 1/60, true);
			}

		}
	}
	TArray<FVector2D> CurrentCorners;
	CurrentCorners.Add(FVector2D(L / COORD_SCALE, B / COORD_SCALE));
	CurrentCorners.Add(FVector2D(R / COORD_SCALE, B / COORD_SCALE));
	CurrentCorners.Add(FVector2D(R / COORD_SCALE, T / COORD_SCALE));
	CurrentCorners.Add(FVector2D(L / COORD_SCALE, T / COORD_SCALE));
	TArray<TArray<FVector2D>> CurrentLines;
	for (int j = 0; j < 4; j++)
	{
		CurrentLines.Add(TArray{CurrentCorners[j], CurrentCorners[(j + 1) % 4]});
	}
	FLinearColor color = FLinearColor(1.f, 1.f, 0.f, .2f);

	FTransform OffsetTransform = FTransform::Identity;
	if (GameState){OffsetTransform =  GameState->BattleSceneTransform;}
	
	for (const auto& LineSet : CurrentLines)
	{
		auto start = OffsetTransform.GetRotation().RotateVector(FVector( LineSet[0].X, 0,  LineSet[0].Y)) + OffsetTransform.GetLocation();
		auto end =  OffsetTransform.GetRotation().RotateVector(FVector( LineSet[1].X, 0,  LineSet[1].Y)) + OffsetTransform.GetLocation();
		DrawDebugLine(GetWorld(), start, end, color.ToFColor(false),false, 1 / 60, 255, 2.f);
	}
	
}

void ABattleObject::SaveForRollback(unsigned char* Buffer) const
{
	FMemory::Memcpy(Buffer, &ObjSync, SizeOfBattleObject);
}

void ABattleObject::LoadForRollback(const unsigned char* Buffer)
{
	FMemory::Memcpy(&ObjSync, Buffer, SizeOfBattleObject);
	if (!IsPlayer)
	{
		const APlayerObject* Data = GetDataPlayer(); // Madrone change: a reflected projectile's states are its first owner's
		const int StateIndex = Data->ObjectStateNames.Find(ObjectStateName);
		if (StateIndex != INDEX_NONE)
		{
			ObjectState = Data->ObjectStates[StateIndex];
			ObjectState->Parent = this;
		}
		// Madrone change: lets the state put back what isn't in the saved bytes (e.g. boxes it builds itself).
		if (IsValid(ObjectState)) ObjectState->OnRollbackLoaded();
	}
}

void ABattleObject::UpdateVisuals()
{
	if (!IsActive) return;
	if (!bRender) return;
	if (IsPlayer && !Player->IsOnScreen()) return;
	
	if (IsValid(GameState))
	{
		if (GameState->BattleState.CurrentSequenceTime >= 0)
		{
			ScreenSpaceDepthOffset = 0;
			if (DrawPriorityLinkObj)
				ScreenSpaceDepthOffset = DrawPriorityLinkObj->ScreenSpaceDepthOffset;
		}
		else
		{
			if (DrawPriorityLinkObj)
				ScreenSpaceDepthOffset = DrawPriorityLinkObj->ScreenSpaceDepthOffset;
			else
				ScreenSpaceDepthOffset = (MaxDrawPriority - DrawPriority) * 50;
		}
	}
	else
	{
		ScreenSpaceDepthOffset = 0;
	}

	AddColor = FMath::Lerp(AddColor, AddFadeColor, AddFadeSpeed);
	MulColor = FMath::Lerp(MulColor, MulFadeColor, MulFadeSpeed);
	Transparency = FMath::Lerp(Transparency, FadeTransparency, TransparencySpeed);
}

// Madrone change: names for UpdateVisualsNoRollback and the particle spawners, made once.
namespace NSEVisualNames
{
	static const FName Transparency(TEXT("Transparency"));
	static const FName ScreenSpaceDepthOffset(TEXT("ScreenSpaceDepthOffset"));
	static const FName AddColor(TEXT("AddColor"));
	static const FName MulColor(TEXT("MulColor"));
	static const FName DamageColor(TEXT("DamageColor"));
	static const FName DamageColor2(TEXT("DamageColor2"));
	static const FName SpriteRotate(TEXT("SpriteRotate"));

	// What SetScalarParameterValue / SetVectorParameterValue do first: find the instance's own entry for the name and
	// leave when it already holds the value. Done here on the instance's arrays (a few entries, integer compares), so an
	// unchanged value costs no call; anything else goes through the engine's setter.
	static bool IsNamed(const FMaterialParameterInfo& Info, const FName& Name)
	{
		return Info.Name == Name && Info.Association == EMaterialParameterAssociation::GlobalParameter && Info.Index == INDEX_NONE;
	}

	static void PushScalar(UMaterialInstanceDynamic* Material, const FName& Name, const float Value)
	{
		for (const FScalarParameterValue& Entry : Material->ScalarParameterValues)
		{
			if (!IsNamed(Entry.ParameterInfo, Name)) continue;
			if (Entry.ParameterValue == Value) return;
			break;
		}
		Material->SetScalarParameterValue(Name, Value);
	}

	static void PushVector(UMaterialInstanceDynamic* Material, const FName& Name, const FLinearColor& Value)
	{
		for (const FVectorParameterValue& Entry : Material->VectorParameterValues)
		{
			if (!IsNamed(Entry.ParameterInfo, Name)) continue;
			if (Entry.ParameterValue == Value) return;
			break;
		}
		Material->SetVectorParameterValue(Name, Value);
	}
}

void ABattleObject::UpdateVisualsNoRollback()
{
	UpdateVisuals_BP();

	if (!bRender)
	{
		SetActorHiddenInGame(true);
		return;
	}
	
	if (IsPlayer)
	{
		if ((Player->PlayerFlags & PLF_IsOnScreen) == 0)
		{
			SetActorHiddenInGame(true);
			return;
		}
	}
	else
	{
		if (!IsActive)
		{
			SetActorHiddenInGame(true);
			return;
		}
	}
	SetActorHiddenInGame(false);
	// Madrone change: the linked particle's two variables are pushed when they change (or the particle does), with
	// names made once. They were set every frame, each with a name lookup. Nothing else sets these two on it.
	if (LinkedParticle)
	{
		const float SpriteRotate = Direction == DIR_Left ? AnglePitch_x1000 / 1000 : -AnglePitch_x1000 / 1000;
		if (PushedParticle != LinkedParticle)
		{
			PushedParticle = LinkedParticle;
			bPushedParticleRotate = false;
			bPushedParticleDepth = false;
		}
		if (!bPushedParticleRotate || PushedParticleRotate != SpriteRotate)
		{
			LinkedParticle->SetVariableFloat(NSEVisualNames::SpriteRotate, SpriteRotate);
			PushedParticleRotate = SpriteRotate;
			bPushedParticleRotate = true;
		}
	}
	if (LinkedActor)
	{
		TArray<USkeletalMeshComponent*> SkeletalMeshComponents;
		GetComponents(USkeletalMeshComponent::StaticClass(), SkeletalMeshComponents);

		for (auto SkeletalMeshComponent : SkeletalMeshComponents)
		{
			if (!SkeletalMeshComponent->IsVisible()) continue;
			if (!SkeletalMeshComponent->IsVisible() || !IsValid(SkeletalMeshComponent->GetAnimInstance())) continue;
			SkeletalMeshComponent->GetAnimInstance()->UpdateAnimation(OneFrame, false); 
			SkeletalMeshComponent->TickAnimation(OneFrame, false); 
			SkeletalMeshComponent->TickPose(OneFrame, true);  
		}
	}
	
	FRotator FlipRotation = FRotator::ZeroRotator;
	if (Direction == DIR_Left)
	{
		if ( IsPlayer ) // TODO:: Something like this if special characters are invertef not mirrored
		{
			if (Player->bMirrorWhenFlip) // flip character around like a 3d fighter madrone changes here
			{
				FlipRotation = FRotator(0, 180, 0);
				SetActorScale3D(FVector(1, 1, 1) * ObjectScale);
				if (!GameState) SetActorRotation(FlipRotation);
			}
			else if (!Player->bMirrorAnimationsWhenFlip) //invert character to mirror like a 2d sprite (physics assets wont work when inverted)
			{
				SetActorScale3D(FVector(-1, 1, 1) * ObjectScale);
			}
			// otherwise mirror animations (bMirrorWhenFlip==false && bMirrorAnimationsWhenFlip==true)
		}
		else 
		{
			if (bMirrorWhenFlip) // flip character around like a 3d fighter madrone changes here
			{
				FlipRotation = FRotator(0, 180, 0);
				SetActorScale3D(FVector(1, 1, 1) * ObjectScale);
				if (!GameState) SetActorRotation(FlipRotation);
			}
			else
			{
				SetActorScale3D(FVector(-1, 1, 1) * ObjectScale);
			}
		}
	}
	else
	{
		SetActorScale3D(FVector(1, 1, 1) * ObjectScale);
	}

	if (GameState)
	{
		if (SocketName == NAME_None) //only set visual location if not attached to socket
		{
			FRotator Rotation = FRotator(AnglePitch_x1000 / 1000, AngleYaw_x1000 / 1000, AngleRoll_x1000 / 1000);
			if (Direction == DIR_Left)
				Rotation.Pitch = 180 - Rotation.Pitch + 180;
			SetActorRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(CosmeticWarpYaw)) * // Madrone change: warp
				GameState->BattleSceneTransform.GetRotation() * (Rotation.Quaternion() * FlipRotation.
					Quaternion() * ObjectRotation.Quaternion()));
			FVector Location = FVector(static_cast<float>(PosX) / COORD_SCALE, static_cast<float>(PosZ) / COORD_SCALE,
									   static_cast<float>(PosY) / COORD_SCALE) + ObjectOffset;
			Location = GameState->BattleSceneTransform.GetRotation().RotateVector(Location) + GameState->
				BattleSceneTransform.GetLocation();
			SetActorLocation(Location + CosmeticWarpOffset); // Madrone change: see CosmeticWarpOffset
		}
		else
		{
			// Madrone change: follow a socket. Facing left with mirrored animations, FSocketMirror places the object
			// as the exact mirror image of its right-side placement (see SocketMirror.h for why and how).
			FTransform ComponentSpace;
			USkeletalMeshComponent* FollowedMesh = nullptr;
			bool bMirrored = false;
			if (GetSocketFollowTransform(ComponentSpace, FollowedMesh, bMirrored))
			{
				const FTransform SocketWorldTransform = ComponentSpace * FollowedMesh->GetComponentTransform();
				SetActorLocation(SocketWorldTransform.GetLocation());
				SetActorRotation(SocketWorldTransform.Rotator());
				if (bMirrored)
				{
					// The mirroring is all in the rotation: undo the -1 X scale the flip code above gives
					// left-facing objects, or the object would be mirrored twice.
					SetActorScale3D(ObjectScale);
				}
			}
		}
	}
	
	if (LinkedActor)
	{
		LinkedActor->SetActorScale3D(GetActorScale3D());
		LinkedActor->SetActorRotation(GetActorRotation());
		LinkedActor->SetActorLocation(GetActorLocation());
	}
	if (LinkedParticle && (!bPushedParticleDepth || PushedParticleDepth != ScreenSpaceDepthOffset)) // Madrone change: see above
	{
		LinkedParticle->SetVariableFloat(NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
		PushedParticleDepth = ScreenSpaceDepthOffset;
		bPushedParticleDepth = true;
	}

	// Madrone change: the six material parameters. This made six FNames (a name-table lookup each) and called six
	// setters per material slot and overlay of every component, every frame, and for objects walked the skeletal meshes
	// a second time with two heap arrays. Now the names are made once, and a value is pushed only when the material
	// doesn't hold it already. The material in the slot is read each frame, as before, and the comparison is against
	// the value stored in that material instance itself (PushScalar / PushVector), not against a remembered copy: a
	// material that was replaced, or a parameter something else wrote, gets this frame's values exactly as it did.
	{
		TInlineComponentArray<UPrimitiveComponent*> Components;
		GetComponents(Components);
		for (UPrimitiveComponent* Component : Components)
		{
			USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Component);
			const int32 NumMaterials = Component->GetNumMaterials();
			for (int32 i = 0; i < NumMaterials; i++)
			{
				UMaterialInterface* Material = Component->GetMaterial(i);
				if (!Material) continue;
				if (UMaterialInstanceDynamic* MIDynamic = Cast<UMaterialInstanceDynamic>(Material))
				{
					if (!IsValid(MIDynamic)) continue;
					NSEVisualNames::PushScalar(MIDynamic, NSEVisualNames::Transparency, Transparency);
					NSEVisualNames::PushScalar(MIDynamic, NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::AddColor, AddColor);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::MulColor, MulColor);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::DamageColor, DamageColor);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::DamageColor2, DamageColor2);
				}
				else if (!IsPlayer && Mesh)
				{
					// An object's skeletal mesh gets a dynamic instance for each plain material. As before, a new
					// one gets these four now and all six from the next frame.
					UMaterialInstanceDynamic* NewDynamic = UMaterialInstanceDynamic::Create(Material, this);
					Mesh->SetMaterial(i, NewDynamic);
					NewDynamic->SetScalarParameterValue(NSEVisualNames::Transparency, Transparency);
					NewDynamic->SetScalarParameterValue(NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
					NewDynamic->SetVectorParameterValue(NSEVisualNames::DamageColor, DamageColor);
					NewDynamic->SetVectorParameterValue(NSEVisualNames::DamageColor2, DamageColor2);
				}
			}
			if (IsValid(Mesh))
			{
				if (UMaterialInstanceDynamic* MIDynamic = Cast<UMaterialInstanceDynamic>(Mesh->OverlayMaterial); IsValid(MIDynamic))
				{
					NSEVisualNames::PushScalar(MIDynamic, NSEVisualNames::Transparency, Transparency);
					NSEVisualNames::PushScalar(MIDynamic, NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::DamageColor, DamageColor);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::DamageColor2, DamageColor2);
					//TODO:: have this on normal materials not overlay
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::AddColor, AddColor);
					NSEVisualNames::PushVector(MIDynamic, NSEVisualNames::MulColor, MulColor);
				}
			}
		}
	}

	FrameBlendPosition = static_cast<float>(MaxCelTime - TimeUntilNextCel) / static_cast<float>(MaxCelTime);
	MarkComponentsRenderStateDirty();
}

void ABattleObject::FuncCall(const FName& FuncName) const
{
	UState* CurrentState = ObjectState;
	if (IsPlayer)
		CurrentState = Player->PrimaryStateMachine.CurrentState;

	UFunction* const Func = CurrentState->FindFunction(FuncName);
	if (IsValid(Func) && Func->ParmsSize == 0)
	{
		if (!IsPlayer) CurrentState->Parent = const_cast<ABattleObject*>(this); // Madrone change: see Update
		CurrentState->ProcessEvent(Func, nullptr);
	}
}

UNightSkyAnimSequenceUserData* ABattleObject::GetAnimSequenceUserData(const FName PartName) const
{
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (int i = 0; i < Components.Num(); i++)
	{
		const auto Component = Components[i];
		if (Component->GetName() != PartName) continue;
		
		const auto AnimSequence = GetAnimSequenceForPart(*Component->GetName());
		if (!AnimSequence) return nullptr;

		if (!AnimSequence->FindMetaDataByClass(UNightSkyAnimMetaData::StaticClass())) return nullptr;
		return AnimSequence->GetAssetUserData<UNightSkyAnimSequenceUserData>();
	}

	return nullptr;
}

TArray<UNightSkyAnimSequenceUserData*> ABattleObject::GetAnimSequenceUserDatas() const
{
	TArray<UNightSkyAnimSequenceUserData*> UserDatas;
	
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (int i = 0; i < Components.Num(); i++)
	{
		const auto Component = Components[i];
		const auto AnimSequence = GetAnimSequenceForPart(*Component->GetName());
		if (!AnimSequence) continue;

		auto UserData = AnimSequence->GetAssetUserData<UNightSkyAnimSequenceUserData>();
		if (!UserData) continue;

		UserDatas.Add(UserData);
	}

	return UserDatas;
}

void ABattleObject::GetBoxes()
{
	Boxes.Empty();
	const APlayerObject* Data = GetDataPlayer(); // Madrone change: a reflected projectile's cels are its first owner's
	if (Player->CommonCollisionData != nullptr)
	{
		for (int i = 0; i < Player->CommonCollisionData->CollisionFrames.Num(); i++)
		{
			if (Player->CommonCollisionData->CollisionFrames[i].CelName == CelName)
			{
				AnimStructs = Player->CommonCollisionData->CollisionFrames[i].Anim;
				AnimBlendIn = Player->CommonCollisionData->CollisionFrames[i].AnimBlendIn;
				AnimBlendOut = Player->CommonCollisionData->CollisionFrames[i].AnimBlendOut;
				AnimFrame = Player->CommonCollisionData->CollisionFrames[i].AnimFrame;
				if (BlendCelName == FGameplayTag::EmptyTag) BlendAnimFrame = AnimFrame;
				Boxes = Player->CommonCollisionData->CollisionFrames[i].Boxes;
			}
			if (Player->CommonCollisionData->CollisionFrames[i].CelName == BlendCelName)
			{
				BlendAnimFrame = Player->CommonCollisionData->CollisionFrames[i].AnimFrame;
				for (auto& Box : Player->CommonCollisionData->CollisionFrames[i].Boxes)
				{
					if (Box.Type != BOX_Offset) continue;

					NextOffsetX = Box.PosX;
					NextOffsetY = Box.PosY;
				}
			}
		}
	}
	if (Data->CollisionData != nullptr)
	{
		for (int i = 0; i < Data->CollisionData->CollisionFrames.Num(); i++)
		{
			if (Data->CollisionData->CollisionFrames[i].CelName == CelName)
			{
				AnimStructs = Data->CollisionData->CollisionFrames[i].Anim;
				AnimBlendIn = Data->CollisionData->CollisionFrames[i].AnimBlendIn;
				AnimBlendOut = Data->CollisionData->CollisionFrames[i].AnimBlendOut;
				AnimFrame = Data->CollisionData->CollisionFrames[i].AnimFrame;
				if (BlendCelName == FGameplayTag::EmptyTag) BlendAnimFrame = AnimFrame;
				Boxes = Data->CollisionData->CollisionFrames[i].Boxes;
			}
			if (Data->CollisionData->CollisionFrames[i].CelName == BlendCelName)
			{
				BlendAnimFrame = Data->CollisionData->CollisionFrames[i].AnimFrame;
				for (auto& Box : Data->CollisionData->CollisionFrames[i].Boxes)
				{
					if (Box.Type != BOX_Offset) continue;

					NextOffsetX = Box.PosX;
					NextOffsetY = Box.PosY;
				}
			}
		}
	}
}

void ABattleObject::InitObject()
{
	if (IsPlayer)
		return;
	if (IsValid(LinkedParticle))
	{
		LinkedParticle->Deactivate();
		LinkedParticle->DestroyComponent();
		LinkedParticle = nullptr;
	}
	ObjectState->Parent = this;
	ObjectState->Init();
	if (bReflected) ObjectID = 0; // Madrone change
	ObjectState->PlayEnterSound(); // Madrone change: the object state's spawn sound (UState::EnterSound)
	FVector Location = FVector(static_cast<float>(PosX) / COORD_SCALE, static_cast<float>(PosZ) / COORD_SCALE,
	                           static_cast<float>(PosY) / COORD_SCALE);
	Location = GameState->BattleSceneTransform.GetRotation().RotateVector(Location) + GameState->BattleSceneTransform.
		GetLocation();
	SetActorLocation(Location);
	SetActorRotation(GameState->BattleSceneTransform.GetRotation());
	if (Direction == DIR_Left)
	{
		SetActorScale3D(FVector(-1, 1, 1));
	}
	else
	{
		SetActorScale3D(FVector(1, 1, 1));
	}
	
	TInlineComponentArray<UPrimitiveComponent*> Components;
	GetComponents(Components);
	for (const auto& Component : Components)
	{
		Component->AddTickPrerequisiteActor(this);
		// Madrone change: this actor's own tick may be off (DisableUnusedTick), and a disabled tick orders nothing:
		// keep the components after the game state directly.
		if (GameState) Component->AddTickPrerequisiteActor(GameState);
	}
}

void ABattleObject::RestoreSpawnState()
{
	if (IsPlayer) return;
	if (IsValid(LinkedParticle))
	{
		LinkedParticle->SetVisibility(false);
		LinkedParticle->Deactivate();
		LinkedParticle->DestroyComponent();
	}
	LinkedParticle = nullptr;
	// A link actor belongs to the fighter that stored it and goes with it; only let go of it (LinkedActor is SaveGame,
	// cleared below).
	if (IsValid(LinkedActor)) LinkedActor->SetActorHiddenInGame(true);

	// Exactly what a new object of this class holds: the block rollback copies, then the SaveGame properties rollback
	// serializes (some live outside the block: arrays, the link actor).
	const ABattleObject* Defaults = GetClass()->GetDefaultObject<ABattleObject>();
	FMemory::Memcpy(&ObjSync, &Defaults->ObjSync, SizeOfBattleObject);
	for (TFieldIterator<FProperty> It(GetClass()); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_SaveGame)) It->CopyCompleteValue_InContainer(this, Defaults);
	}
	ObjectState = nullptr; // it was a copy of a state of the last battle's fighter
	bSkipCounterHitColor = false;
	CosmeticWarpOffset = FVector::ZeroVector;
	CosmeticWarpYaw = 0.f;
	SetActorScale3D(FVector::OneVector);
	SetActorHiddenInGame(Defaults->IsHidden());
}

void ABattleObject::DisableUnusedTick()
{
	if (IsPlayer) return;
	// A Blueprint battle object class with its own Event Tick keeps ticking.
	if (const UFunction* TickEvent = GetClass()->FindFunctionByName(TEXT("ReceiveTick")))
	{
		if (const UClass* TickClass = TickEvent->GetOwnerClass(); TickClass && !TickClass->HasAnyClassFlags(CLASS_Native)) return;
	}
	SetActorTickEnabled(false);
}

void ABattleObject::Update()
{
	CalculatePushbox();

	if (!IsPlayer)
	{
		PositionLinkUpdate();
		
		if (StopLinkObj)
			Hitstop = StopLinkObj->Hitstop;
	}

	if (bEnvironment) Hitstop = 0; // Madrone change: environment objects (ground field cells) never freeze

	if (Hitstop > 0) //break if hitstop active.
	{
		Hitstop--;
		return;
	}

	if (!IsPlayer && MiscFlags & MISC_DeactivateOnNextUpdate)
	{
		ResetObject();
		return;
	}

	if (IsPlayer)
		if (Player->PlayerFlags & PLF_IsThrowLock)
			return;

	if (Timer0 > 0)
	{
		--Timer0;
		if (Timer0 == 0) TriggerEvent(EVT_Timer0, StateMachine_Primary);
	}
	if (Timer1 > 0)
	{
		--Timer1;
		if (Timer1 == 0) TriggerEvent(EVT_Timer1, StateMachine_Primary);
	}

	if (MiscFlags & MISC_FlipEnable)
		HandleFlip();

	if (PosY == GroundHeight && PrevPosY != GroundHeight)
	{
		if (!IsPlayer)
		{
			TriggerEvent(EVT_Landing, StateMachine_Primary);
			SpeedX = 0;
		}
	}

	if (!IsPlayer)
	{
		Move();
		
		GameState->SetScreenBounds();
		
		ObjectState->Parent = this; // Madrone change: the state may be shared with other objects since a rollback load
		if (ActionTime == 0)
		{
			ObjectState->Init();
			if (bReflected) ObjectID = 0; // Madrone change: it doesn't keep the reflector from throwing its own
		}

		ObjectState->CallExec();
		TriggerEvent(EVT_Update, StateMachine_Primary);
		
		if (LinkedActor)
			LinkedActor->Update();
		
		UpdateCel();
		ActionTime++;

		if (MiscFlags & MISC_DeactivateIfBeyondBounds)
		{
			if (PosX > GameState->BattleState.ScreenData.ScreenBoundsRight * 1000 + 85000
				|| PosX < GameState->BattleState.ScreenData.ScreenBoundsLeft * 1000 - 85000)
				DeactivateObject();
		}
	}
}

void ABattleObject::ResetObject()
{
	if (IsPlayer)
		return;

	if (IsValid(LinkedParticle))
	{
		LinkedParticle->SetVisibility(false);
		LinkedParticle->Deactivate();
		LinkedParticle->DestroyComponent();
		LinkedParticle = nullptr;
	}
	RemoveLinkActor();
	
	IsActive = false;
	PosX = 0;
	PosY = 0;
	PosZ = 0;
	PrevPosX = 0;
	PrevPosY = 0;
	PrevPosZ = 0;
	PrevOffsetX = 0;
	PrevOffsetY = 0;
	NextOffsetX = 0;
	NextOffsetY = 0;
	PrevRootMotionX = 0;
	PrevRootMotionY = 0;
	PrevRootMotionZ = 0;
	AnglePitch_x1000 = 0;
	AngleYaw_x1000 = 0;
	AngleRoll_x1000 = 0;
	SpeedX = 0;
	SpeedY = 0;
	SpeedZ = 0;
	Gravity = 0;
	Inertia = 0;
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
	AttackFlags = ATK_AttackProjectileAttribute;
	StunTime = 0;
	StunTimeMax = 0;
	Hitstop = 0;
	MiscFlags = 0;
	Direction = DIR_Right;
	SpeedXRate = 100;
	SpeedXRatePerFrame = 100;
	SpeedYRate = 100;
	SpeedYRatePerFrame = 100;
	SpeedZRate = 100;
	SpeedZRatePerFrame = 100;
	GroundHeight = 0;
	ActionReg1 = 0;
	ActionReg2 = 0;
	ActionReg3 = 0;
	ActionReg4 = 0;
	ActionReg5 = 0;
	ActionReg6 = 0;
	ActionReg7 = 0;
	ActionReg8 = 0;
	ObjectReg1 = 0;
	bPushImmovable = false; //Madrone change
	bActsAsWall = false; //Madrone change
	WallPressure = 0; //Madrone change
	bEnvironment = false; //Madrone change
	SourcePlayer = nullptr; //Madrone change
	bReflected = false; //Madrone change
	ReflectDamagePercent = 100; //Madrone change
	ReflectElement = HACTS_None; //Madrone change
	bBulletCarrier = false; //Madrone change
	ContactGroup = 0; //Madrone change
	GroundGrip = 100; //Madrone change
	GripLastPosX = MIN_int32; //Madrone change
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
	Timer0 = 0;
	Timer1 = 0;
	DrawPriority = 0;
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
	MaxCelTime = 0;
	for (auto& Handler : EventHandlers)
		Handler = FEventHandler();
	ColPosX = 0;
	ColPosY = 0;
	// Madrone change: emptied. Blank boxes were left in the list, and a blank box is a zero-size hurtbox: a reused object
	// could be hit at its origin until its first cel, and only in a rollback's re-run.
	Boxes.Empty();
	LabelName = FGameplayTag();
	GotoLabelActive = false;
	ObjectStateName = FGameplayTag();
	ObjectID = 0;
	Player = nullptr;
	AttackTarget = nullptr;
	StopLinkObj = nullptr;
	PositionLinkObj = nullptr;
	MaterialLinkObj = nullptr;
	SocketName = NAME_None;
	SocketObj = OBJ_Self;
	SocketOffset = FVector::ZeroVector;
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
	for (const auto Object : GameState->SortedObjects)
	{
		Object->ObjectsToIgnoreHitsFrom.Remove(this);
	}
}

UAnimSequenceBase* ABattleObject::GetAnimSequenceForPart(const FName Part) const
{
	for (auto [PartName, AnimSequence, Flipbook] : AnimStructs)
	{
		if (PartName == Part) return AnimSequence;
	}

	return nullptr;
}

UPaperFlipbook* ABattleObject::GetFlipbookForPart(const FName Part) const
{
	for (auto [PartName, AnimSequence, Flipbook] : AnimStructs)
	{
		if (PartName == Part) return Flipbook;
	}

	return nullptr;
}

bool ABattleObject::IsStopped() const
{
	if (!GameState) return false;
	if (!IsPlayer && IsValid(StopLinkObj) && StopLinkObj->IsStopped()) return true;
	if (GameState->BattleState.SuperFreezeDuration && this != GameState->BattleState.SuperFreezeCaller && !(MiscFlags & MISC_IgnoreSuperFreeze)) return true;
	if (GameState->BattleState.SuperFreezeSelfDuration && this == GameState->BattleState.SuperFreezeCaller && !(MiscFlags & MISC_IgnoreSuperFreeze)) return true;
	return Hitstop > 0 || (IsPlayer && Player->PlayerFlags & PLF_IsThrowLock);
}

bool ABattleObject::IsTimerPaused() const
{
	if (!GameState) return false;
	return GameState->BattleState.PauseTimer;
}

void ABattleObject::CallSubroutine(FGameplayTag Name)
{
	SubroutineReturnVal1 = 0;
	SubroutineReturnVal2 = 0;
	SubroutineReturnVal3 = 0;
	SubroutineReturnVal4 = 0;

	if (USubroutine* Subroutine = GetSubroutine(Name)) // Madrone change: lookup moved to GetSubroutine
	{
		Subroutine->Parent = this;
		Subroutine->Exec();
	}
}

USubroutine* ABattleObject::GetSubroutine(FGameplayTag Name) const // Madrone change
{
	if (!Player) return nullptr;
	if (const int32 Index = Player->CommonSubroutineNames.Find(Name); Index != INDEX_NONE)
		return Player->CommonSubroutines[Index];
	if (const int32 Index = GetDataPlayer()->SubroutineNames.Find(Name); Index != INDEX_NONE)
		return GetDataPlayer()->Subroutines[Index];
	return nullptr;
}

TArray<USubroutine*> ABattleObject::GetSubroutines(FGameplayTag Name) const // Madrone change
{
	TArray<USubroutine*> Found;
	if (!Player) return Found;
	for (int32 i = 0; i < Player->CommonSubroutineNames.Num(); i++)
	{
		if (Player->CommonSubroutineNames[i] == Name) Found.Add(Player->CommonSubroutines[i]);
	}
	for (int32 i = 0; i < GetDataPlayer()->SubroutineNames.Num(); i++)
	{
		if (GetDataPlayer()->SubroutineNames[i] == Name) Found.Add(GetDataPlayer()->Subroutines[i]);
	}
	return Found;
}

void ABattleObject::CallSubroutines(FGameplayTag Name) // Madrone change
{
	SubroutineReturnVal1 = 0;
	SubroutineReturnVal2 = 0;
	SubroutineReturnVal3 = 0;
	SubroutineReturnVal4 = 0;

	for (USubroutine* Subroutine : GetSubroutines(Name))
	{
		if (!Subroutine) continue;
		Subroutine->Parent = this;
		Subroutine->Exec();
	}
}

void ABattleObject::CallSubroutineWithArgs(FGameplayTag Name, int32 Arg1, int32 Arg2, int32 Arg3, int32 Arg4)
{
	SubroutineReg1 = Arg1;
	SubroutineReg2 = Arg2;
	SubroutineReg3 = Arg3;
	SubroutineReg4 = Arg4;
	CallSubroutine(Name);
}

void ABattleObject::InitEventHandler(EEventType EventType, FName FuncName, int32 Value, FGameplayTag SubroutineName)
{
	switch (EventType)
	{
	case EVT_Timer0:
		Timer0 = Value;
		break;
	case EVT_Timer1:
		Timer1 = Value;
		break;
	case EVT_Update:
		UpdateTime = 0;
	default: break;
	}
	EventHandlers[EventType].FunctionName = FuncName;
	EventHandlers[EventType].SubroutineName = SubroutineName;
}

void ABattleObject::RemoveEventHandler(EEventType EventType)
{
	EventHandlers[EventType].FunctionName = NAME_None;
	EventHandlers[EventType].SubroutineName = FGameplayTag();
	if (EventType == EVT_Update)
		UpdateTime = 0;
}

FGameplayTag ABattleObject::GetCelName() const
{
	return CelName;
}

FGameplayTag ABattleObject::GetLabelName() const
{
	return LabelName;
}

void ABattleObject::SetCelName(FGameplayTag InName)
{
	CelName = InName;
	SetBlendCelName(FGameplayTag::EmptyTag);
	BlendAnimFrame = 0;

	GetBoxes();
	
	// Get position offset from boxes
	if (!GameState) return;
	for (auto Box : Boxes)
	{
		if (Box.Type == BOX_Offset)
		{
			PosY += Box.PosY - PrevOffsetY;
			AddPosXWithDir(Box.PosX - PrevOffsetX);

			PrevOffsetX = Box.PosX;
			PrevOffsetY = Box.PosY;
		}
	}
}

void ABattleObject::SetBlendCelName(FGameplayTag InName)
{
	BlendCelName = InName;
	FrameBlendPosition = 0;

	GetBoxes();
}

void ABattleObject::GotoLabel(FGameplayTag InName)
{
	if (!GameState && !CharaSelectGameState) return;
	LabelName = InName;
	GotoLabelActive = true;

	if (!Player)
	{
		ObjectState->Parent = this; // Madrone change
		ObjectState->CallExec();
	}
	else Player->PrimaryStateMachine.Update();
}

void ABattleObject::SetTimeUntilNextCel(int32 InTime)
{
	TimeUntilNextCel = InTime;
}

void ABattleObject::SetCelDuration(int32 InTime)
{
	MaxCelTime = InTime;
	TimeUntilNextCel = MaxCelTime;
}

void ABattleObject::AddPosXWithDir(int InPosX)
{
	if (Direction == DIR_Right)
	{
		PosX += InPosX;
	}
	else
	{
		PosX -= InPosX;
	}
}

void ABattleObject::ApplyRootMotion()
{
	PrevRootMotionX = 0;
	PrevRootMotionY = 0;
	PrevRootMotionZ = 0;
}

// Madrone change
FWallBounceData ABattleObject::MakeRicochetWallBounce(int32 Count, int32 SpeedKeptPercent, int32 Hitstop, bool bInCornerOnly)
{
	FWallBounceData Data;
	Data.WallBounceCount = Count;
	Data.WallBounceRicochet = true;
	Data.WallBounceXRate = SpeedKeptPercent;
	Data.WallBounceYRate = SpeedKeptPercent;
	Data.WallBounceStop = Hitstop;
	Data.WallBounceUntech = 0; // keep the untech the fighter had left
	Data.WallBounceInCornerOnly = bInCornerOnly;
	return Data;
}

void ABattleObject::SetSpeedXRaw(int InSpeedX)
{
	if (Direction == DIR_Right)
	{
		SpeedX = InSpeedX;
	}
	else
	{
		SpeedX = -InSpeedX;
	}
}

void ABattleObject::AddSpeedXRaw(int InSpeedX)
{
	if (Direction == DIR_Right)
	{
		SpeedX += InSpeedX;
	}
	else
	{
		SpeedX -= InSpeedX;
	}
}

int32 ABattleObject::GetPosYCenter() const
{
	int32 CenterPosY = PosY;
	if (IsPlayer)
	{
		switch (Player->Stance)
		{
		case ACT_Standing:
		case ACT_Jumping:
		default:
			CenterPosY += 200000;
			break;
		case ACT_Crouching:
			CenterPosY += 90000;
			break;
		}
	}
	return CenterPosY;
}

void ABattleObject::SetPitch(int32 Pitch_x1000)
{
	AnglePitch_x1000 = NormalizeAngle(Pitch_x1000);
}

void ABattleObject::SetYaw(int32 Yaw_x1000)
{
	AngleYaw_x1000 = NormalizeAngle(Yaw_x1000);
}

void ABattleObject::SetRoll(int32 Roll_x1000)
{
	AngleRoll_x1000 = NormalizeAngle(Roll_x1000);
}

int32 ABattleObject::NormalizeAngle(int32 Angle_x1000)
{
	Angle_x1000 %= 360000;
	if (Angle_x1000 < 0) Angle_x1000 += 360000;
	return Angle_x1000;
}

int32 ABattleObject::CalculateSpeedAngle() const
{
	return UNightSkyBlueprintFunctionLibrary::Vec2Angle_x1000(SpeedX, SpeedY);
}

int32 ABattleObject::CalculateDistanceBetweenPoints(EDistanceType Type, EObjType Obj1, EPosType Pos1, EObjType Obj2,
                                                    EPosType Pos2)
{
	const ABattleObject* Actor1 = GetBattleObject(Obj1);
	const ABattleObject* Actor2 = GetBattleObject(Obj2);
	if (IsValid(Actor1) && IsValid(Actor2))
	{
		int32 PosX1 = 0;
		int32 PosX2 = 0;
		int32 PosY1 = 0;
		int32 PosY2 = 0;

		Actor1->PosTypeToPosition(Pos1, PosX1, PosY1);
		Actor2->PosTypeToPosition(Pos2, PosX2, PosY2);

		int32 ObjDist;

		switch (Type)
		{
		case DIST_Distance:
			ObjDist = isqrt(
				static_cast<int64>(PosX2 - PosX1) * static_cast<int64>(PosX2 - PosX1) + static_cast<int64>(PosY2 -
					PosY1) * static_cast<int64>(PosY2 - PosY1));
			break;
		case DIST_DistanceX:
			ObjDist = abs(PosX2 - PosX1);
			break;
		case DIST_DistanceY:
			ObjDist = abs(PosY2 - PosY1);
			break;
		case DIST_FrontDistanceX:
			{
				int DirFlag = 1;
				if (Actor1->Direction == DIR_Left)
				{
					DirFlag = -1;
				}
				ObjDist = (PosX2 - PosX1) * DirFlag;
			}
			break;
		default:
			return 0;
		}
		return ObjDist;
	}
	return 0;
}

int32 ABattleObject::CalculateAngleBetweenPoints(EObjType Obj1, EPosType Pos1, EObjType Obj2, EPosType Pos2)
{
	const ABattleObject* Actor1 = GetBattleObject(Obj1);
	const ABattleObject* Actor2 = GetBattleObject(Obj2);
	if (IsValid(Actor1) && IsValid(Actor2))
	{
		int32 PosX1 = 0;
		int32 PosX2 = 0;
		int32 PosY1 = 0;
		int32 PosY2 = 0;

		Actor1->PosTypeToPosition(Pos1, PosX1, PosY1);
		Actor2->PosTypeToPosition(Pos2, PosX2, PosY2);

		const auto X = abs(PosX2 - PosX1);
		const auto Y = PosY2 - PosY1;

		return UNightSkyBlueprintFunctionLibrary::Vec2Angle_x1000(X, Y);
	}
	return 0;
}

void ABattleObject::SetFacing(EObjDir NewDir)
{
	Direction = NewDir;
}

void ABattleObject::FlipObject()
{
	if (Direction == DIR_Right)
		Direction = DIR_Left;
	else
		Direction = DIR_Right;
}

void ABattleObject::FaceOpponent()
{
	const EObjDir CurrentDir = Direction;
	if (!Player->Enemy) return;

	if (GameState) GameState->SetScreenBounds();

	if (PosX + 30000 < Player->Enemy->PosX - 30000)
	{
		SetFacing(DIR_Right);
	}
	else if (PosX - 30000 > Player->Enemy->PosX + 30000)
	{
		SetFacing(DIR_Left);
	}
	if (CurrentDir != Direction)
	{
		SpeedX = -SpeedX;
		Inertia = -Inertia;
		if (IsPlayer)
		{
			Player->StoredInputBuffer.FlipInputsInBuffer();
			if (Player->Stance == ACT_Standing && Player->GetEnableFlags(StateMachine_Primary) & ENB_Standing)
				Player->JumpToStatePrimary(State_Universal_StandFlip);
			else if (Player->Stance == ACT_Crouching && Player->GetEnableFlags(StateMachine_Primary) & ENB_Crouching)
				Player->JumpToStatePrimary(State_Universal_CrouchFlip);
			else if (Player->Stance == ACT_Jumping && Player->GetEnableFlags(StateMachine_Primary) & ENB_Jumping)
				Player->JumpToStatePrimary(State_Universal_JumpFlip);
		}
	}
}

bool ABattleObject::CheckIsGrounded() const
{
	return PosY <= GroundHeight;
}

void ABattleObject::EnableHit(bool Enabled)
{
	if (Enabled)
	{
		AttackFlags |= ATK_HitActive;

		if (GameState)
		{
			for (const auto Object : GameState->SortedObjects)
			{
				Object->ObjectsToIgnoreHitsFrom.Remove(this);
			}
		}
	}
	else
	{
		AttackFlags &= ~ATK_HitActive;
	}

	if (!IsPlayer)
	{
		SetProjectileAttribute(true);
	}
}

void ABattleObject::SetAttacking(bool Attacking, bool AllowCancel)
{
	if (Attacking)
	{
		AttackFlags |= ATK_IsAttacking;
		AttackFlags &= ~ATK_HasHit;
	}
	else
	{
		AttackFlags &= ~ATK_IsAttacking;
	}
	AttackFlags &= ~ATK_HitActive;
	if (IsPlayer)
	{
		Player->EnableChainCancel(AllowCancel);
	}
}

void ABattleObject::SetPlayerHit(bool Enable)
{
	if (!IsPlayer)
	{
		if (Enable)
		{
			AttackFlags |= ATK_SetPlayerHit;
		}
		else
		{
			AttackFlags &= ~ATK_SetPlayerHit;
		}
	}
}

void ABattleObject::SetProjectileAttribute(bool Attribute)
{
	if (Attribute)
		AttackFlags |= ATK_AttackProjectileAttribute;
	else
		AttackFlags &= ~ATK_AttackProjectileAttribute;
}

void ABattleObject::SetProrateOnce(bool Once)
{
	if (Once)
		AttackFlags |= ATK_ProrateOnce;
	else
		AttackFlags &= ~ATK_ProrateOnce;
}

void ABattleObject::SetIgnoreOTG(bool Ignore)
{
	if (Ignore)
		AttackFlags |= ATK_IgnoreOTG;
	else
		AttackFlags &= ~ATK_IgnoreOTG;
}

void ABattleObject::SetHitOTG(bool Enable)
{
	if (Enable)
		AttackFlags |= ATK_HitOTG;
	else
		AttackFlags &= ~ATK_HitOTG;
}

void ABattleObject::SetHitCustomCollision(bool Enable)
{
	if (Enable)
		AttackFlags |= ATK_CustomCollision;
	else
		AttackFlags &= ~ATK_CustomCollision;

}

void ABattleObject::SetIgnorePushbackScaling(bool Ignore)
{
	if (Ignore)
		AttackFlags |= ATK_IgnorePushbackScaling;
	else
		AttackFlags &= ~ATK_IgnorePushbackScaling;
}

void ABattleObject::SetIgnoreHitstunScaling(bool Ignore)
{
	if (Ignore)
		AttackFlags |= ATK_IgnoreHitstunScaling;
	else
		AttackFlags &= ~ATK_IgnoreHitstunScaling;
}

void ABattleObject::DeactivateObject()
{
	if (IsPlayer) // Don't use on players
		return;
	// Remove from player cache
	for (int i = 0; i < 16; i++)
	{
		if (this == Player->StoredBattleObjects[i])
		{
			Player->StoredBattleObjects[i] = nullptr;
			break;
		}
	}
	
	//Madrone change
	if (IsValid(LinkedParticle))
	{
		LinkedParticle->SetVisibility(false);
		LinkedParticle->Deactivate();
	}
	//Madrone change
	if (PositionLinkObj != nullptr)
	{
		PositionLinkObj->DeactivateObject();	
	}

	// Wait until the next frame to complete
	MiscFlags |= MISC_DeactivateOnNextUpdate;
}

void ABattleObject::SetParrying(bool enable)
{
	if (enable)
		MiscFlags |= MISC_Parrying;
	else
		MiscFlags &= ~MISC_Parrying;
}

void ABattleObject::SetHandleParrySubroutine(FGameplayTag name)
{
	HandleParrySubroutineName = name;
}

bool ABattleObject::CheckBoxOverlap(ABattleObject* OtherObj, const EBoxType SelfType, const FGameplayTag SelfCustomType,
                                    const EBoxType OtherType, const FGameplayTag OtherCustomType)
{
	auto RotatePoint = [](int32 (&Point)[2], int32 Angle)
	{
		const int OrigPoint[] = {Point[0], Point[1]};
		Point[0] = (int64)OrigPoint[0] * UNightSkyBlueprintFunctionLibrary::Cos_x1000(Angle / 100) / 1000 - (int64)
			OrigPoint[1] *
			UNightSkyBlueprintFunctionLibrary::Sin_x1000(Angle / 100) / 1000;
		Point[1] = (int64)OrigPoint[0] * UNightSkyBlueprintFunctionLibrary::Sin_x1000(Angle / 100) / 1000 + (int64)
			OrigPoint[1] *
			UNightSkyBlueprintFunctionLibrary::Cos_x1000(Angle / 100) / 1000;
	};

	// Lambda to automate getting the normal vectors for a box
	auto GetNormalAxes = [](const int32 (&Vertices)[4][2], int32 (&Normals)[4][2], bool bFacingRight)
	{
		// Loop over verts
		for (int i = 0; i < std::size(Vertices); i++)
		{
			// Get vertices
			const auto P1 = Vertices[i];
			const auto P2 = Vertices[i + 1 == std::size(Vertices) ? 0 : i + 1];
			// Get edge vector
			const int32 Edge[2] = {P1[0] - P2[0], P1[1] - P2[1]};
			// Get normal vector
			int32 Normal[2] = {Edge[1], -Edge[0]};
			if (bFacingRight)
			{
				Normal[0] = -Normal[0];
				Normal[1] = -Normal[1];
			}
			// Normalize vector
			auto Length = isqrt((int64)Normal[0] * Normal[0] + (int64)Normal[1] * Normal[1]);
			if (Length == 0)
				Length = 1;
			Normal[0] = (int64)Normal[0] * COORD_SCALE / Length;
			Normal[1] = (int64)Normal[1] * COORD_SCALE / Length;
			// Assign to passed in array
			Normals[i][0] = Normal[0];
			Normals[i][1] = Normal[1];
		}
	};

	// Lambda to project a box onto an axis.
	auto ProjectBoxOntoAxis = [](const int32 (&Vertices)[4][2], const int32 (&Normal)[2],
	                             int32 (&Proj)[2])
	{
		// Calculate minimum from dot product
		int32 Min = (int64)Vertices[0][0] * Normal[0] / COORD_SCALE + (int64)Vertices[0][1] * Normal[1] / COORD_SCALE;
		int32 Max = Min;

		for (int i = 0; i < std::size(Vertices); i++)
		{
			const int32 P = (int64)Vertices[i][0] * Normal[0] / COORD_SCALE + (int64)Vertices[i][1] * Normal[1] /
				COORD_SCALE;
			if (P < Min)
				Min = P;
			else if (P > Max)
				Max = P;
		}

		Proj[0] = Min;
		Proj[1] = Max;
	};

	// Lambda to check if projections overlap.
	auto IsOverlapping = [](const int32 (&Proj1)[2], const int32 (&Proj2)[2]) -> bool
	{
		return !(Proj1[1] < Proj2[0] || Proj2[1] < Proj1[0]);
	};

	// Calculate boxes for self
	for (auto& Box : Boxes)
	{
		if (Box.Type != SelfType)
			continue;
		//Madrone change commented below out should replace with custom hitbox hurtbox checks
		//if (Box.Type == BOX_Custom && Box.CustomType != SelfCustomType)
		//	continue;

		// Calculate vertices
		int32 P1[2] = {-Box.SizeX / 2, -Box.SizeY / 2};
		int32 P2[2] = {-Box.SizeX / 2, Box.SizeY / 2};
		int32 P3[2] = {Box.SizeX / 2, Box.SizeY / 2};
		int32 P4[2] = {Box.SizeX / 2, -Box.SizeY / 2};

		// Calculate rotated points
		auto Angle = Direction == DIR_Right ? AnglePitch_x1000 : 180000 - AnglePitch_x1000 + 180000;

		// Calculate box transform
		if (Direction == DIR_Right)
		{
			P1[0] += Box.PosX;
			P2[0] += Box.PosX;
			P3[0] += Box.PosX;
			P4[0] += Box.PosX;
		}
		else
		{
			P1[0] += -Box.PosX;
			P2[0] += -Box.PosX;
			P3[0] += -Box.PosX;
			P4[0] += -Box.PosX;
		}

		P1[1] += Box.PosY;
		P2[1] += Box.PosY;
		P3[1] += Box.PosY;
		P4[1] += Box.PosY;

		RotatePoint(P1, Angle);
		RotatePoint(P2, Angle);
		RotatePoint(P3, Angle);
		RotatePoint(P4, Angle);

		// Calculate scene transform
		P1[0] += PosX;
		P2[0] += PosX;
		P3[0] += PosX;
		P4[0] += PosX;

		P1[1] += PosY;
		P2[1] += PosY;
		P3[1] += PosY;
		P4[1] += PosY;

		int32 Vertices[4][2] = {
			{P1[0], P1[1]},
			{P2[0], P2[1]},
			{P3[0], P3[1]},
			{P4[0], P4[1]},
		};
		int32 Normals[4][2];
		GetNormalAxes(Vertices, Normals, Direction == DIR_Right);
		
		// Repeat for other object
		for (auto& OtherBox : OtherObj->Boxes)
		{
			if (OtherBox.Type != OtherType)
				continue;
			if (OtherBox.Type == BOX_Custom && OtherBox.CustomType != Box.CustomType)
				continue;
			
			//Madrone change  Box.CustomType
			//if (OtherBox.Type == BOX_Custom && OtherBox.CustomType != OtherCustomType)
			//	continue;
			if (OtherBox.Type == BOX_Special_Hurtbox && OtherBox.CustomType != Box.CustomType)
				continue;

			int32 OtherP1[2] = {-OtherBox.SizeX / 2, -OtherBox.SizeY / 2};
			int32 OtherP2[2] = {-OtherBox.SizeX / 2, OtherBox.SizeY / 2};
			int32 OtherP3[2] = {OtherBox.SizeX / 2, OtherBox.SizeY / 2};
			int32 OtherP4[2] = {OtherBox.SizeX / 2, -OtherBox.SizeY / 2};
			
			auto OtherAngle = OtherObj->Direction == DIR_Right
				                  ? OtherObj->AnglePitch_x1000
				                  : 180000 - OtherObj->AnglePitch_x1000 + 180000;
			
			if (OtherObj->Direction == DIR_Right)
			{
				OtherP1[0] += OtherBox.PosX;
				OtherP2[0] += OtherBox.PosX;
				OtherP3[0] += OtherBox.PosX;
				OtherP4[0] += OtherBox.PosX;
			}
			else
			{
				OtherP1[0] += -OtherBox.PosX;
				OtherP2[0] += -OtherBox.PosX;
				OtherP3[0] += -OtherBox.PosX;
				OtherP4[0] += -OtherBox.PosX;
			}

			OtherP1[1] += OtherBox.PosY;
			OtherP2[1] += OtherBox.PosY;
			OtherP3[1] += OtherBox.PosY;
			OtherP4[1] += OtherBox.PosY;

			RotatePoint(OtherP1, OtherAngle);
			RotatePoint(OtherP2, OtherAngle);
			RotatePoint(OtherP3, OtherAngle);
			RotatePoint(OtherP4, OtherAngle);

			OtherP1[0] += OtherObj->PosX;
			OtherP2[0] += OtherObj->PosX;
			OtherP3[0] += OtherObj->PosX;
			OtherP4[0] += OtherObj->PosX;

			OtherP1[1] += OtherObj->PosY;
			OtherP2[1] += OtherObj->PosY;
			OtherP3[1] += OtherObj->PosY;
			OtherP4[1] += OtherObj->PosY;

			int32 OtherVertices[4][2] = {
				{OtherP1[0], OtherP1[1]},
				{OtherP2[0], OtherP2[1]},
				{OtherP3[0], OtherP3[1]},
				{OtherP4[0], OtherP4[1]},
			};
			int32 OtherNormals[4][2];
			GetNormalAxes(OtherVertices, OtherNormals, Direction == DIR_Right);
			
			int32 Overlap = INT_MAX;
			int32 Smallest[2];

			// Loop over the first set of normals
			for (int i = 0; i < std::size(Normals); i++)
			{
				int32 Axis[2] = {Normals[i][0], Normals[i][1]};
				// Project both shapes onto the axis
				int32 Proj1[2];
				ProjectBoxOntoAxis(Vertices, Axis, Proj1);
				int32 Proj2[2];
				ProjectBoxOntoAxis(OtherVertices, Axis, Proj2);
				// If the projections overlap...
				if (IsOverlapping(Proj1, Proj2))
				{
					int32 O = FMath::Abs(FMath::Min(Proj1[1], Proj2[1]) - FMath::Min(Proj1[0], Proj2[0]));
					if (O < Overlap)
					{
						Overlap = O;
						Smallest[0] = Axis[0];
						Smallest[1] = Axis[1];
					}
				}
				else
				{
					// Otherwise, the shapes don't overlap.
					goto END;
				}
			}

			// Loop over the second set of normals
			for (int i = 0; i < std::size(OtherNormals); i++)
			{
				int32 Axis[2] = {OtherNormals[i][0], OtherNormals[i][1]};
				// Project both shapes onto the axis
				int32 Proj1[2];
				ProjectBoxOntoAxis(Vertices, Axis, Proj1);
				int32 Proj2[2];
				ProjectBoxOntoAxis(OtherVertices, Axis, Proj2);
				// If the projections overlap...
				if (IsOverlapping(Proj1, Proj2))
				{
					int32 O = FMath::Abs(FMath::Min(Proj1[1], Proj2[1]) - FMath::Min(Proj1[0], Proj2[0]));
					if (O < Overlap)
					{
						Overlap = O;
						Smallest[0] = Axis[0];
						Smallest[1] = Axis[1];
					}
				}
				else
				{
					// Otherwise, the shapes don't overlap.
					goto END;
				}
			}
			
			ColPosX = (FMath::Max(P1[0], OtherP1[0]) + FMath::Min(P3[0], OtherP3[0])) / 2;
			ColPosY = (FMath::Max(P1[1], OtherP1[1]) + FMath::Min(P2[1], OtherP2[1])) / 2;

			return true;

		END:
			// Collision not detected, continue to next box.
			continue;
		}
	}

	return false;
}

void ABattleObject::GetBoxPosition(const EBoxType BoxType, const FGameplayTag CustomType, int& OutPosX,
                                   int& OutPosY) const
{
	for (auto& Box : Boxes)
	{
		if (Box.Type == BoxType)
		{
			if (Box.Type == BOX_Custom && Box.CustomType != CustomType) continue;

			OutPosX = Box.PosX;
			OutPosY = Box.PosY;

			return;
		}
	}
}

int32 ABattleObject::GetGauge(int32 GaugeIndex) const
{
	if (!GameState) return 0;
	return GameState->GetGauge(Player->PlayerIndex == 0, GaugeIndex);
}

void ABattleObject::SetGauge(int32 GaugeIndex, int32 Value)
{
	if (!GameState) return;
	GameState->SetGauge(Player->PlayerIndex == 0, GaugeIndex, Value);
}

void ABattleObject::UseGauge(int32 GaugeIndex, int32 Value)
{
	if (!GameState) return;
	GameState->UseGauge(Player->PlayerIndex == 0, GaugeIndex, Value);
}

void ABattleObject::EnableFlip(bool Enabled)
{
	if (Enabled)
	{
		MiscFlags |= MISC_FlipEnable;
	}
	else
	{
		MiscFlags = MiscFlags & ~MISC_FlipEnable;
	}
}

void ABattleObject::EnableInertia()
{
	MiscFlags |= MISC_InertiaEnable;
}

void ABattleObject::DisableInertia()
{
	MiscFlags = MiscFlags & ~MISC_InertiaEnable;
}

void ABattleObject::HaltMomentum()
{
	SpeedX = 0;
	SpeedY = 0;
	SpeedZ = 0;
	SpeedXRate = 100;
	SpeedYRate = 100;
	SpeedZRate = 100;
	Gravity = 0;
	Inertia = 0;
}

void ABattleObject::SetWallCollisionActive(bool Active)
{
	if (Active)
		MiscFlags |= MISC_WallCollisionActive;
	else
		MiscFlags &= ~MISC_WallCollisionActive;
}

void ABattleObject::SetFloorCollisionActive(bool Active)
{
	if (Active)
		MiscFlags |= MISC_FloorCollisionActive;
	else
		MiscFlags &= ~MISC_FloorCollisionActive;
}

void ABattleObject::SetPushCollisionActive(bool Active)
{
	if (Active)
		MiscFlags |= MISC_PushCollisionActive;
	else
		MiscFlags &= ~MISC_PushCollisionActive;
}

void ABattleObject::SetPushWidthExtend(int32 Extend)
{
	PushWidthExtend = Extend;
}

//Madrone change
void ABattleObject::SetPushBox(const int32 Width, const int32 Height, const int32 HeightLow)
{
	PushWidth = Width;
	PushHeight = Height;
	PushHeightLow = HeightLow;
	CalculatePushbox();
}

void ABattleObject::CreateCommonParticle(FGameplayTag Name, EPosType PosType, FVector Offset, FRotator Rotation)
{
	if (!GameState) return;
	if (Player->CommonParticleData != nullptr)
	{
		for (FParticleStruct ParticleStruct : Player->CommonParticleData->ParticleStructs)
		{
			if (ParticleStruct.Name == Name && ParticleStruct.ParticleSystem)
			{
				if (Direction == DIR_Left)
				{
					Rotation.Pitch = -Rotation.Pitch;
					Offset = FVector(-Offset.X, Offset.Y, Offset.Z);
				}
				Rotation += GameState->BattleSceneTransform.GetRotation().Rotator();
				int32 TmpPosX;
				int32 TmpPosY;
				PosTypeToPosition(PosType, TmpPosX, TmpPosY);
				FVector FinalLocation = Offset + FVector(TmpPosX / COORD_SCALE, 0, TmpPosY / COORD_SCALE);
				FinalLocation = GameState->BattleSceneTransform.GetRotation().RotateVector(FinalLocation) + GameState->
					BattleSceneTransform.GetLocation();
				UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					this, ParticleStruct.ParticleSystem, FinalLocation, Rotation, GetActorScale());
				if (!NiagaraComponent) return; // none without a renderer (headless watchers and servers)
				GameState->ParticleManager->BattleParticles.Add(FBattleParticle(NiagaraComponent, nullptr));
				NiagaraComponent->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
				NiagaraComponent->SetDesiredAge(0);
				NiagaraComponent->SetVariableFloat(NSEVisualNames::SpriteRotate, -Rotation.Pitch);
				if (Direction == DIR_Left)
				{
					NiagaraComponent->SetVariableVec2(FName("UVScale"), FVector2D(-1, 1));
					NiagaraComponent->SetVariableVec2(FName("PivotOffset"), FVector2D(0, 0.5));
				}
				NiagaraComponent->SetVariableFloat(NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
				NiagaraComponent->SetCustomDepthStencilValue(2);
				NiagaraComponent->SetBoundsScale(40000);
				break;
			}
		}
	}
}

// Madrone change: guard effects, mirrored by side (see the header).
void ABattleObject::CreateGuardParticle(FGameplayTag Name, APlayerObject* Blocker, float TowardCamera, bool bTiltByHitAngle)
{
	if (!GameState || !Player || !Player->CommonParticleData || !IsValid(Blocker)) return;
	UNiagaraSystem* System = nullptr;
	for (const FParticleStruct& ParticleStruct : Player->CommonParticleData->ParticleStructs)
	{
		if (ParticleStruct.Name == Name && ParticleStruct.ParticleSystem)
		{
			System = ParticleStruct.ParticleSystem;
			break;
		}
	}
	if (!System) return;

	// Which side the attacker (or its projectile) is on, seen from the blocker.
	float Facing;
	if (PosX != Blocker->PosX) Facing = PosX > Blocker->PosX ? 1.f : -1.f;
	else Facing = Blocker->Direction == DIR_Right ? 1.f : -1.f;

	int32 CenterX, CenterY;
	Blocker->PosTypeToPosition(POS_Center, CenterX, CenterY);
	FVector CenterLocal(CenterX / COORD_SCALE, 0, CenterY / COORD_SCALE);
	// Crouching: smaller, and its centre high enough that it doesn't sink into the floor (POS_Center is only 39 cm up).
	const bool bCrouching = Blocker->Stance == ACT_Crouching;
	const float Scale = bCrouching ? 0.7f : 1.f;
	if (bCrouching) CenterLocal.Z = Blocker->PosY / COORD_SCALE + 55.f;

	// Where the hit landed: where the boxes met, kept on the attacker's side and not too far above or below the centre.
	FVector ImpactLocal = (ColPosX != 0 || ColPosY != 0)
		                      ? FVector(ColPosX / COORD_SCALE, 0, ColPosY / COORD_SCALE) - CenterLocal
		                      : FVector(Facing, 0, 0);
	ImpactLocal.X = Facing * FMath::Max(FMath::Abs(ImpactLocal.X), 30.f);
	ImpactLocal.Z = FMath::Clamp(ImpactLocal.Z, -60.f, 60.f);
	ImpactLocal = ImpactLocal.GetSafeNormal();

	const FQuat SceneRotation = GameState->BattleSceneTransform.GetRotation();
	// A little toward the camera (+Y), so the effect draws over both fighters' bodies (negative: behind them).
	const FVector Location = SceneRotation.RotateVector(CenterLocal + FVector(0, TowardCamera, 0)) + GameState->BattleSceneTransform.GetLocation();
	// Yaw turns local +X toward the attacker. Pitch is the same on both sides: with the yaw, that mirrors it.
	const FRotator Rotation = (SceneRotation * FRotator(bTiltByHitAngle ? -HitCommon.HitAngle : 0, Facing > 0 ? 0.f : 180.f, 0).Quaternion()).Rotator();

	UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, System, Location, Rotation, FVector(Scale));
	if (!NiagaraComponent) return;
	GameState->ParticleManager->BattleParticles.Add(FBattleParticle(NiagaraComponent, nullptr));
	NiagaraComponent->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
	NiagaraComponent->SetDesiredAge(0);
	NiagaraComponent->SetVariableFloat(FName("Facing"), Facing);
	NiagaraComponent->SetVariableVec3(FName("ImpactDir"), SceneRotation.RotateVector(ImpactLocal));
	NiagaraComponent->SetVariableFloat(NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
	NiagaraComponent->SetCustomDepthStencilValue(2);
	NiagaraComponent->SetBoundsScale(40000);
}

void ABattleObject::CreateCharaParticle(FGameplayTag Name, EPosType PosType, FVector Offset, FRotator Rotation)
{
	if (!GameState) return;
	if (GetDataPlayer()->CharaParticleData != nullptr)
	{
		for (FParticleStruct ParticleStruct : GetDataPlayer()->CharaParticleData->ParticleStructs)
		{
			if (ParticleStruct.Name == Name && ParticleStruct.ParticleSystem)
			{
				if (Direction == DIR_Left)
				{
					Rotation.Pitch = -Rotation.Pitch;
					Offset = FVector(-Offset.X, Offset.Y, Offset.Z);
				}
				Rotation += GameState->BattleSceneTransform.GetRotation().Rotator();
				int32 TmpPosX;
				int32 TmpPosY;
				PosTypeToPosition(PosType, TmpPosX, TmpPosY);
				FVector FinalLocation = Offset + FVector(TmpPosX / COORD_SCALE, 0, TmpPosY / COORD_SCALE);
				FinalLocation = GameState->BattleSceneTransform.GetRotation().RotateVector(FinalLocation) + GameState->
					BattleSceneTransform.GetLocation();
				UNiagaraComponent* NiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					this, ParticleStruct.ParticleSystem, FinalLocation, Rotation, GetActorScale());
				if (!NiagaraComponent) return; // none without a renderer (headless watchers and servers)
				GameState->ParticleManager->BattleParticles.Add(FBattleParticle(NiagaraComponent, nullptr));
				NiagaraComponent->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
				NiagaraComponent->SetDesiredAge(0);
				NiagaraComponent->SetVariableFloat(NSEVisualNames::SpriteRotate, -Rotation.Pitch);
				if (Direction == DIR_Left)
				{
					NiagaraComponent->SetVariableVec2(FName("UVScale"), FVector2D(-1, 1));
					NiagaraComponent->SetVariableVec2(FName("PivotOffset"), FVector2D(0, 0.5));
				}
				NiagaraComponent->SetVariableFloat(NSEVisualNames::ScreenSpaceDepthOffset, ScreenSpaceDepthOffset);
				NiagaraComponent->SetCustomDepthStencilValue(2);
				NiagaraComponent->SetBoundsScale(40000);
				break;
			}
		}
	}
}

void ABattleObject::LinkCommonParticle(FGameplayTag Name)
{
	if (!GameState) return;
	if (IsPlayer)
		return;
	if (Player->CommonParticleData != nullptr)
	{
		for (FParticleStruct ParticleStruct : Player->CommonParticleData->ParticleStructs)
		{
			if (ParticleStruct.Name == Name && ParticleStruct.ParticleSystem)
			{
				if (IsValid(LinkedParticle))
				{
					LinkedParticle->Deactivate();
					LinkedParticle->DestroyComponent();
				}
				LinkedParticle = nullptr;
				LinkedParticle = UNiagaraFunctionLibrary::SpawnSystemAttached(
					ParticleStruct.ParticleSystem, RootComponent, FName(), FVector(), FRotator(),
					EAttachLocation::SnapToTargetIncludingScale, true);
				if (!LinkedParticle) return; // none without a renderer (headless watchers and servers)
				LinkedParticle->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
				LinkedParticle->SetDesiredAge(0);
				GameState->ParticleManager->BattleParticles.Add(FBattleParticle(LinkedParticle, this));
				if (Direction == DIR_Left)
					LinkedParticle->SetVariableVec2(FName("UVScale"), FVector2D(-1, 1));
				LinkedParticle->SetBoundsScale(40000);
				LinkedParticle->SetCustomDepthStencilValue(2);
				break;
			}
		}
	}
}

void ABattleObject::LinkCharaParticle(FGameplayTag Name)
{
	if (!GameState) return;
	if (IsPlayer)
		return;
	if (GetDataPlayer()->CharaParticleData != nullptr)
	{
		for (FParticleStruct ParticleStruct : GetDataPlayer()->CharaParticleData->ParticleStructs)
		{
			if (ParticleStruct.Name == Name && ParticleStruct.ParticleSystem)
			{
				if (IsValid(LinkedParticle))
				{
					LinkedParticle->Deactivate();
					LinkedParticle->DestroyComponent();
				}
				LinkedParticle = nullptr;
				LinkedParticle = UNiagaraFunctionLibrary::SpawnSystemAttached(
					ParticleStruct.ParticleSystem, RootComponent, FName(), FVector(), FRotator(),
					EAttachLocation::SnapToTargetIncludingScale, true);
				if (!LinkedParticle) return; // none without a renderer (headless watchers and servers)
				LinkedParticle->SetAgeUpdateMode(ENiagaraAgeUpdateMode::DesiredAge);
				LinkedParticle->SetDesiredAge(0);
				GameState->ParticleManager->BattleParticles.Add(FBattleParticle(LinkedParticle, this));
				if (Direction == DIR_Left)
					LinkedParticle->SetVariableVec2(FName("UVScale"), FVector2D(-1, 1));
				LinkedParticle->SetBoundsScale(40000);
				LinkedParticle->SetCustomDepthStencilValue(2);
				break;
			}
		}
	}
}

ALinkActor* ABattleObject::LinkActor(FGameplayTag Name)
{
	if (!GameState) return nullptr;
	if (IsPlayer)
		return nullptr;

	RemoveLinkActor();
	for (auto& Container : GetDataPlayer()->StoredLinkActors)
	{
		if (Container.Name == Name && !Container.bIsActive)
		{
			Container.bIsActive = true;
			LinkedActor = Container.StoredActor;
			LinkedActor->SetActorHiddenInGame(false);
			LinkedActor->Init();

			return LinkedActor;
		}
	}
	return nullptr;
}

void ABattleObject::RemoveLinkActor()
{
	if (!LinkedActor) return;

	for (auto& Container : GetDataPlayer()->StoredLinkActors)
	{
		if (Container.StoredActor == LinkedActor)
		{
			Container.bIsActive = false;
			LinkedActor->Exit();
			LinkedActor->SetActorHiddenInGame(true);
			LinkedActor = nullptr;
		}
	}
}

void ABattleObject::PlayCommonSound(FGameplayTag Name)
{
	if (!IsValid(GameState))
		return;
	if (Player->CommonSoundData != nullptr)
	{
		for (FSoundStruct SoundStruct : Player->CommonSoundData->SoundDatas)
		{
			if (SoundStruct.Name == Name)
			{
				GameState->PlayCommonAudio(SoundStruct.SoundWave, SoundStruct.MaxDuration);
				break;
			}
		}
	}
}

void ABattleObject::PlayCharaSound(FGameplayTag Name)
{
	if (!IsValid(GameState))
		return;
	if (GetDataPlayer()->SoundData != nullptr)
	{
		for (FSoundStruct SoundStruct : GetDataPlayer()->SoundData->SoundDatas)
		{
			if (SoundStruct.Name == Name)
			{
				GameState->PlayCharaAudio(SoundStruct.SoundWave, SoundStruct.MaxDuration);
				break;
			}
		}
	}
}

void ABattleObject::AttachToSocketOfObject(FName InSocketName, FVector Offset, FVector RotationOffset, EObjType ObjType)
{
	SocketName = InSocketName;
	SocketObj = ObjType;
	SocketOffset = Offset;
	SocketRotationOffset = RotationOffset;
	
	// Madrone change: no left-hand socket name any more. The mirror partner bone is found per mesh by FSocketMirror,
	// from the fighter's mirror table (or its naming rules), when the fighter faces left.
}

void ABattleObject::HoldTallShot(const int32 Frames, const int32 MaxWidth, const bool bUntilEveryoneLands)
{
	// Madrone change: see the declaration.
	if (GameState) GameState->BattleState.ScreenData.HoldTallShot(Frames, MaxWidth, bUntilEveryoneLands);
}

void ABattleObject::DetachFromSocket()
{
	SocketName = FName();
	SocketObj = OBJ_Self;
	SocketOffset = FVector::ZeroVector;
	SocketRotationOffset = FVector::ZeroVector;
}

bool ABattleObject::GetSocketFollowTransform(FTransform& OutComponentSpace, USkeletalMeshComponent*& OutMesh, bool& bOutMirrored)
{
	OutMesh = nullptr;
	bOutMirrored = false;
	if (SocketName == NAME_None)
	{
		return false;
	}
	ABattleObject* SocketOwner = GetBattleObject(SocketObj);
	if (!SocketOwner)
	{
		return false;
	}

	// The mesh to follow, one mesh so the result is stable:
	//  1. The fighter's body mesh, APlayerObject::GetBodyMesh() (implemented by each fighter Blueprint).
	//  2. Live-retargeted fighters (WitchTools) return their "Body" there: the Manny the animations play on and the
	//     ragdoll simulates, which is NOT drawn (tag WitchBattleSource, Render In Main Pass off). The character the
	//     player sees is a second mesh retargeted from it ("Visual", same bone names, different proportions), and
	//     the object belongs in THAT hand: take the owner's untagged mesh that has the socket.
	//  3. Owners without a body mesh (objects, fighters that don't implement it): the first visible mesh drawn in the
	//     main pass that has the socket, then any visible one, then any.
	static const FName RetargetSourceTag(TEXT("WitchBattleSource"));
	TArray<USkeletalMeshComponent*> Meshes;
	SocketOwner->GetComponents(USkeletalMeshComponent::StaticClass(), Meshes);
	if (SocketOwner->IsPlayer)
	{
		if (USkeletalMeshComponent* Body = Cast<APlayerObject>(SocketOwner)->GetBodyMesh())
		{
			if (!Body->ComponentHasTag(RetargetSourceTag))
			{
				OutMesh = Body->DoesSocketExist(SocketName) ? Body : nullptr;
			}
			else
			{
				for (USkeletalMeshComponent* Mesh : Meshes)
				{
					if (Mesh != Body && !Mesh->ComponentHasTag(RetargetSourceTag) && Mesh->DoesSocketExist(SocketName))
					{
						OutMesh = Mesh;
						break;
					}
				}
			}
		}
	}
	for (int32 Pass = 0; Pass < 3 && !OutMesh; ++Pass)
	{
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			const bool bWanted = Pass == 0 ? Mesh->IsVisible() && Mesh->bRenderInMainPass
				: Pass == 1 ? Mesh->IsVisible() : true;
			if (bWanted && Mesh->DoesSocketExist(SocketName))
			{
				OutMesh = Mesh;
				break;
			}
		}
	}
	if (!OutMesh)
	{
		return false;
	}

	// Mirror when the OWNER (whose pose we follow) faces left and draws that side with mirrored animations. The
	// owner's facing matters, not this object's own Direction: the pose is what got mirrored. Owners that turn
	// around (bMirrorWhenFlip) or flip with a -1 scale need nothing special: their socket transform already is the
	// left-side one.
	const APlayerObject* OwnerPlayer = SocketOwner->IsPlayer ? Cast<APlayerObject>(SocketOwner) : nullptr;
	bOutMirrored = OwnerPlayer && OwnerPlayer->bMirrorAnimationsWhenFlip && !OwnerPlayer->bMirrorWhenFlip
		&& SocketOwner->Direction == DIR_Left;

	// The object's offset from the socket, authored for the right side.
	const FTransform OffsetFromSocket(FQuat::MakeFromEuler(SocketRotationOffset), SocketOffset);
	return FSocketMirror::GetComponentSpaceTransform(OutMesh, SocketName, OffsetFromSocket, bOutMirrored,
		OwnerPlayer ? OwnerPlayer->AnimationMirrorTable.Get() : nullptr, EAxis::X, SocketMirrorSymmetryAxis,
		OutComponentSpace);
}

void ABattleObject::CameraShake(FGameplayTag PatternName, int32 Scale)
{
	if (!GameState) return;
	if (IsValid(Player->CameraShakeData))
	{
		for (auto [Name, CameraShake] : Player->CameraShakeData->CameraShakeStructs)
		{
			if (Name == PatternName)
				GameState->CameraShake(CameraShake, static_cast<float>(Scale) / 1000);
		}
	}
}

int32 ABattleObject::GenerateRandomNumber(int32 Min, int32 Max) const
{
	return GameState->BattleState.RandomManager.RandRange(Min, Max);
}

void ABattleObject::StartSuperFreeze(int Duration, int SelfDuration)
{
	if (!GameState) return;
	GameState->StartSuperFreeze(Duration, SelfDuration, this);
	if (Duration > 0) TriggerEvent(EVT_SuperFreeze, StateMachine_Primary);
}

void ABattleObject::IgnoreSuperFreeze(bool Ignore)
{
	if (Ignore)
		MiscFlags |= MISC_IgnoreSuperFreeze;
	else
		MiscFlags &= ~MISC_IgnoreSuperFreeze;
}

void ABattleObject::SetObjectID(int InObjectID)
{
	ObjectID = InObjectID;
}

ABattleObject* ABattleObject::GetBattleObject(EObjType Type)
{
	switch (Type)
	{
	case OBJ_Self:
		return this;
	case OBJ_MainPlayer:
		return GameState->GetMainPlayer(Player->PlayerIndex == 0);
	case OBJ_Enemy:
		return Player->Enemy;
	case OBJ_Parent:
		return Player;
	case OBJ_Child0:
		if (IsPlayer && Player->StoredBattleObjects[0])
			if (Player->StoredBattleObjects[0]->IsActive)
				return Player->StoredBattleObjects[0];
		return nullptr;
	case OBJ_Child1:
		if (IsPlayer && Player->StoredBattleObjects[1])
			if (Player->StoredBattleObjects[1]->IsActive)
				return Player->StoredBattleObjects[1];
		return nullptr;
	case OBJ_Child2:
		if (IsPlayer && Player->StoredBattleObjects[2])
			if (Player->StoredBattleObjects[2]->IsActive)
				return Player->StoredBattleObjects[2];
		return nullptr;
	case OBJ_Child3:
		if (IsPlayer && Player->StoredBattleObjects[3])
			if (Player->StoredBattleObjects[3]->IsActive)
				return Player->StoredBattleObjects[3];
		return nullptr;
	case OBJ_Child4:
		if (IsPlayer && Player->StoredBattleObjects[4])
			if (Player->StoredBattleObjects[4]->IsActive)
				return Player->StoredBattleObjects[4];
		return nullptr;
	case OBJ_Child5:
		if (IsPlayer && Player->StoredBattleObjects[5])
			if (Player->StoredBattleObjects[5]->IsActive)
				return Player->StoredBattleObjects[5];
		return nullptr;
	case OBJ_Child6:
		if (IsPlayer && Player->StoredBattleObjects[6])
			if (Player->StoredBattleObjects[6]->IsActive)
				return Player->StoredBattleObjects[6];
		return nullptr;
	case OBJ_Child7:
		if (IsPlayer && Player->StoredBattleObjects[7])
			if (Player->StoredBattleObjects[7]->IsActive)
				return Player->StoredBattleObjects[7];
		return nullptr;
	case OBJ_Child8:
		if (IsPlayer && Player->StoredBattleObjects[8])
			if (Player->StoredBattleObjects[8]->IsActive)
				return Player->StoredBattleObjects[8];
		return nullptr;
	case OBJ_Child9:
		if (IsPlayer && Player->StoredBattleObjects[9])
			if (Player->StoredBattleObjects[9]->IsActive)
				return Player->StoredBattleObjects[9];
		return nullptr;
	case OBJ_Child10:
		if (IsPlayer && Player->StoredBattleObjects[10])
			if (Player->StoredBattleObjects[10]->IsActive)
				return Player->StoredBattleObjects[10];
		return nullptr;
	case OBJ_Child11:
		if (IsPlayer && Player->StoredBattleObjects[11])
			if (Player->StoredBattleObjects[11]->IsActive)
				return Player->StoredBattleObjects[11];
		return nullptr;
	case OBJ_Child12:
		if (IsPlayer && Player->StoredBattleObjects[12])
			if (Player->StoredBattleObjects[12]->IsActive)
				return Player->StoredBattleObjects[12];
		return nullptr;
	case OBJ_Child13:
		if (IsPlayer && Player->StoredBattleObjects[13])
			if (Player->StoredBattleObjects[13]->IsActive)
				return Player->StoredBattleObjects[13];
		return nullptr;
	case OBJ_Child14:
		if (IsPlayer && Player->StoredBattleObjects[14])
			if (Player->StoredBattleObjects[14]->IsActive)
				return Player->StoredBattleObjects[14];
		return nullptr;
	case OBJ_Child15:
		if (IsPlayer && Player->StoredBattleObjects[15])
			if (Player->StoredBattleObjects[15]->IsActive)
				return Player->StoredBattleObjects[15];
		return nullptr;
	default:
		return nullptr;
	}
}

ABattleObject* ABattleObject::AddCommonBattleObject(FGameplayTag InStateName, int32 PosXOffset, int32 PosYOffset,
                                                    EPosType PosType)
{
	if (!GameState) return nullptr;
	const int StateIndex = Player->CommonObjectStateNames.Find(InStateName);
	if (StateIndex != INDEX_NONE)
	{
		int32 FinalPosX, FinalPosY;

		PosTypeToPosition(PosType, FinalPosX, FinalPosY);
		if (Direction == DIR_Left) PosXOffset *= -1;
		FinalPosX += PosXOffset;
		FinalPosY += PosYOffset;
		ABattleObject* Spawned = GameState->AddBattleObject(Player->CommonObjectStates[StateIndex],
		                                  FinalPosX, FinalPosY, Direction, StateIndex, true, Player);
		// Madrone change: the new object deals reduced damage if whatever made it did (a fireball's explosion keeps the
		// simple-input reduction after its player has gone back to standing).
		if (Spawned) Spawned->bSimpleInput = bSimpleInput;
		return Spawned;
	}
	return nullptr;
}

ABattleObject* ABattleObject::AddBattleObject(FGameplayTag InStateName, int32 PosXOffset, int32 PosYOffset,
                                              EPosType PosType, bool bIsNeutral_)
{
	if (!GameState) return nullptr;
	const int StateIndex = GetDataPlayer()->ObjectStateNames.Find(InStateName);
	if (StateIndex != INDEX_NONE)
	{
		int32 FinalPosX, FinalPosY;

		PosTypeToPosition(PosType, FinalPosX, FinalPosY);
		if (Direction == DIR_Left) PosXOffset *= -1;
		FinalPosX += PosXOffset;
		FinalPosY += PosYOffset;
		ABattleObject* Spawned = GameState->AddBattleObject(GetDataPlayer()->ObjectStates[StateIndex],
		                                  FinalPosX, FinalPosY, Direction, StateIndex, false, Player, bIsNeutral_, SourcePlayer);
		// Madrone change: the new object deals reduced damage if whatever made it did (a fireball's explosion keeps the
		// simple-input reduction after its player has gone back to standing).
		if (Spawned) Spawned->bSimpleInput = bSimpleInput;
		if (Spawned && !IsPlayer) Spawned->ReflectDamagePercent = ReflectDamagePercent; // Madrone change: a reflected fireball's explosion
		return Spawned;
	}
	return nullptr;
}

void ABattleObject::EnableDeactivateIfBeyondBounds(bool Enable)
{
	if (Enable)
	{
		MiscFlags |= MISC_DeactivateIfBeyondBounds;
	}
	else
	{
		MiscFlags &= ~MISC_DeactivateIfBeyondBounds;
	}
}

void ABattleObject::EnableDeactivateOnStateChange(bool Enable)
{
	if (Enable)
	{
		MiscFlags |= MISC_DeactivateOnStateChange;
	}
	else
	{
		MiscFlags &= ~MISC_DeactivateOnStateChange;
	}
}

void ABattleObject::EnableDeactivateOnReceiveHit(bool Enable)
{
	if (Enable)
	{
		MiscFlags |= MISC_DeactivateOnReceiveHit;
	}
	else
	{
		MiscFlags &= ~MISC_DeactivateOnReceiveHit;
	}
}
