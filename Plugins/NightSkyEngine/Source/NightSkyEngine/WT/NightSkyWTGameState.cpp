// Fill out your copyright notice in the Description page of Project Settings.


#include "NightSkyWTGameState.h"

#include "Algo/BinarySearch.h"
#include "DrawDebugHelpers.h"
#include "NightSkyEngine/Battle/Misc/Globals.h"
#include "NightSkyEngine/Battle/Misc/NightSkyBlueprintFunctionLibrary.h" // Madrone change

#include "Camera/CameraActor.h"
#include "NightSkyEngine/Battle/Actors/ParticleManager.h"
#include "NightSkyEngine/Battle/FighterRunners/FighterLocalRunner.h"
#include "NightSkyEngine/Miscellaneous/NightSkyGameInstance.h"
#include "CineCameraActor.h"
#include "Camera/CameraComponent.h"
#include "LevelSequenceActor.h"
#include "NightSkyEngine/Data/BattleExtensionData.h"
#include "NightSkyEngine/Miscellaneous/Logging.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NightSkyWTGameState)

// Madrone change: 0 destroys the pooled battle objects after every overworld battle and spawns new ones for the next,
// as before (to compare, e.g. under synctest).
static TAutoConsoleVariable<int32> CVarKeepObjectPool(TEXT("ns.Battle.KeepObjectPool"), 1,
	TEXT("1: overworld (WT) battles keep their pooled battle objects between battles. 0: destroy and respawn them."));

void ANightSkyWTGameState::ReleaseBattleObjects()
{
	LogPeakActiveObjects();
	const bool bKeep = CVarKeepObjectPool.GetValueOnGameThread() != 0;
	for (ABattleObject* Object : Objects)
	{
		if (!IsValid(Object)) continue;
		if (bKeep) Object->RestoreSpawnState();
		else Object->Destroy();
	}
	if (!bKeep) Objects.Empty();
	Players.Empty();
	SortedObjects.Empty();
	ObjectSpawnOrder.Empty();
}

// Sets default values
ANightSkyWTGameState::ANightSkyWTGameState()
{
	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	// An overworld fight is built on every machine that plays or watches it (WitchTools Docs/Multiplayer.md): the
	// server's copy must not replicate as an extra game state on clients.
	bReplicates = false;
	BattleSceneTransform = FTransform();
	bIsBattling = false;
	bIsMatchEnd = false;
}

// Called when the game starts or when spawned
void ANightSkyWTGameState::BeginPlay()
{
	AActor::BeginPlay();

	FActorSpawnParameters SpawnParameters;
	ParticleManager = GetWorld()->SpawnActor<AParticleManager>();
	AudioManager = GetWorld()->SpawnActor<AAudioManager>();
	GameInstance = Cast<UNightSkyGameInstance>(GetGameInstance());
	CameraActor = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass());
	CameraActor->GetCameraComponent()->SetFieldOfView(54);
	SequenceCameraActor = GetWorld()->SpawnActor<ACineCameraActor>(ACineCameraActor::StaticClass());
	SequenceActor = GetWorld()->SpawnActor<ALevelSequenceActor>(ALevelSequenceActor::StaticClass());
}

void ANightSkyWTGameState::Init(APlayerObject* P1, APlayerObject* P2,APlayerObject* P1_TagTeammate, APlayerObject* P1_AssistTeammate, TArray<APlayerObject*> P2Allies, APlayerObject* P2_AssistTeammate)
{
	UNightSkyBlueprintFunctionLibrary::ClearSaveGamePropertyCache(); // Madrone change: rebuilt on the first saved frame
	P1Assist = nullptr; // Madrone change: the game state is reused for every overworld battle
	P2Assist = nullptr;
	bIsBattling = true;

	if (IsValid(BattleExtensionData))
	{
		for (auto Extension : BattleExtensionData->ExtensionArray)
		{
			BattleExtensions.Add(NewObject<UBattleExtension>(this, Extension));
			BattleExtensions.Last()->Parent = this;
			BattleExtensionNames.Add(BattleExtensions.Last()->Name);
		}
	}

	int TeamCount1 = 1;
	int TeamCount2 = 1;
	{
		Players.Add(P1);
		P1->SetActorTransform(BattleSceneTransform);
		P1->PlayerFlags |= PLF_IsOnScreen;
		SortedObjects.Add(P1);
		P1->InitPlayer();
		P1->GameState = this;
		P1->AddTickPrerequisiteActor(this);

		if ( P1_TagTeammate != nullptr )
		{
			TeamCount1 = 2;

			Players.Add(P1_TagTeammate);
			P1_TagTeammate->SetActorTransform(BattleSceneTransform);
			SortedObjects.Add(P1_TagTeammate);
			P1_TagTeammate->InitPlayer();
			P1_TagTeammate->GameState = this;
			P1_TagTeammate->AddTickPrerequisiteActor(this);
		}
		if ( P1_AssistTeammate != nullptr )
		{
			P1Assist = P1_AssistTeammate;
			P1_AssistTeammate->SetActorTransform(BattleSceneTransform);
			P1_AssistTeammate->InitPlayer();
			P1_AssistTeammate->GameState = this;
			P1_AssistTeammate->AddTickPrerequisiteActor(this);
			// Madrone change: off screen until called, like NSE's own Init (it was drawn with live boxes at round start)
			P1_AssistTeammate->SetActorHiddenInGame(true);
			P1_AssistTeammate->IsActive = false;
		}
	}
	{
		Players.Add(P2);
		P2->SetActorTransform(BattleSceneTransform);
		P2->PlayerFlags |= PLF_IsOnScreen;
		SortedObjects.Add(P2);
		// Madrone change: the CPU runs inside rollback now (FNightSkyCPUBrain, state in APlayerObject::CPUState), so it's a
		// CPU under the synctest runner too (it used to be a local player there)
		P2->bIsCpu = true;
		P2->SpawnDefaultController();
		P2->bCPUBrain = true; // Madrone change: the CPU brain plays it while bIsCpu, on every machine (clients have no AI controller)
		P2->InitPlayer();
		P2->GameState = this;
		P2->AddTickPrerequisiteActor(this);

		// Madrone change: the opponent's dedicated assist, like P1's (CallAssist index 0)
		if (P2_AssistTeammate != nullptr)
		{
			P2Assist = P2_AssistTeammate;
			P2_AssistTeammate->SetActorTransform(BattleSceneTransform);
			P2_AssistTeammate->InitPlayer();
			P2_AssistTeammate->GameState = this;
			P2_AssistTeammate->PlayerIndex = 1;
			P2_AssistTeammate->AddTickPrerequisiteActor(this);
			P2_AssistTeammate->SetActorHiddenInGame(true);
			P2_AssistTeammate->IsActive = false;
		}
		if ( !P2Allies.IsEmpty() )
		{
			for (auto P2Ally : P2Allies)
			{
				if (P2Ally == nullptr){continue;}
				
				Players.Add(P2Ally);
				P2Ally->SetActorTransform(BattleSceneTransform);
				SortedObjects.Add(P2Ally);
				P2Ally->bIsCpu = true; // Madrone change: a CPU under the synctest runner too (see P2)
				P2Ally->SpawnDefaultController();
				P2Ally->bCPUBrain = true; // Madrone change
				P2Ally->InitPlayer();
				P2Ally->GameState = this;
				P2Ally->AddTickPrerequisiteActor(this);
				TeamCount2 += 1;
			}
		}
	}
	// Madrone change: the assists after every team member (SortObjects keeps the first Players.Num() entries as players)
	if (P1Assist) SortedObjects.Add(P1Assist);
	if (P2Assist) SortedObjects.Add(P2Assist);

	// Madrone change: the pool is kept between battles (ReleaseBattleObjects). A kept object is put back exactly as a
	// new one (RestoreSpawnState), so the battle starts from the same bytes whether this machine's pool is new or used.
	const bool bReusePool = CVarKeepObjectPool.GetValueOnGameThread() != 0 && MaxBattleObjects > 0 && Objects.Num() == MaxBattleObjects
		&& !Objects.ContainsByPredicate([](const ABattleObject* Object) { return !IsValid(Object) || Object->GetClass() != ABattleObject::StaticClass(); });
	if (!bReusePool)
	{
		for (ABattleObject* Object : Objects)
		{
			if (IsValid(Object)) Object->Destroy();
		}
		Objects.Reset();
	}
	for (int i = 0; i < MaxBattleObjects; i++)
	{
		if (bReusePool)
		{
			Objects[i]->RestoreSpawnState();
			Objects[i]->SetActorTransform(BattleSceneTransform);
		}
		else
		{
			Objects.Add(GetWorld()->SpawnActor<ABattleObject>(ABattleObject::StaticClass(), BattleSceneTransform));
			Objects[i]->AddTickPrerequisiteActor(this);
			Objects[i]->DisableUnusedTick(); // Madrone change: its tick does nothing while it has a game state
		}
		Objects[i]->GameState = this;
		SortedObjects.Add(Objects[i]);
	}
	UE_LOG(LogNightSkyEngine, Verbose, TEXT("WT battle init: %s %d pooled battle objects"), bReusePool ? TEXT("reused") : TEXT("spawned"), Objects.Num());
	// Madrone change: as NSE's own Init, so SortObjects keeps spawn order (deterministic after a rollback load)
	ObjectSpawnOrder = SortedObjects;

	UpdateCamera();
	
	OnBattleStartDelegate.Broadcast();
	MatchInitWt(TeamCount1, TeamCount2);
	HUDInit();
}

// Called every frame
void ANightSkyWTGameState::SetBattleFloor(const TArray<FVector2D>& PointsCm)
{
	ClearBattleFloor();
	if (PointsCm.Num() < 2) return;
	FloorPoints.Reserve(PointsCm.Num());
	for (const FVector2D& Point : PointsCm)
	{
		FloorPoints.Add(FIntPoint(FMath::RoundToInt32(Point.X * COORD_SCALE), FMath::RoundToInt32(Point.Y * COORD_SCALE)));
	}
}

void ANightSkyWTGameState::ClearBattleFloor()
{
	FloorPoints.Reset();
	CameraFloorOffset = 0.f;
	bCameraFloorOffsetValid = false;
	CameraPitchOffset = 0.f;
	CameraGroundRaise = 0.f;
	CameraGround.Reset();
	CameraGroundNumX = CameraGroundNumY = 0;
}

void ANightSkyWTGameState::SetCameraGround(const TArray<float>& HeightsCm, const int32 NumX, const int32 NumY, const float OriginXCm, const float StepCm)
{
	CameraGround.Reset();
	CameraGroundNumX = CameraGroundNumY = 0;
	if (NumX < 1 || NumY < 1 || StepCm <= 0.f || HeightsCm.Num() != NumX * NumY) return;
	CameraGround = HeightsCm;
	CameraGroundNumX = NumX;
	CameraGroundNumY = NumY;
	CameraGroundOriginX = OriginXCm;
	CameraGroundStep = StepCm;
}

void ANightSkyWTGameState::ShowCameraGround(const float Seconds) const
{
	if (CameraGround.IsEmpty()) return;
	float Low = UE_BIG_NUMBER, High = -UE_BIG_NUMBER;
	for (const float Height : CameraGround)
	{
		if (Height < -1e5f) continue;
		Low = FMath::Min(Low, Height);
		High = FMath::Max(High, Height);
	}
	for (int32 Row = 0; Row < CameraGroundNumY; Row++)
	{
		for (int32 Column = 0; Column < CameraGroundNumX; Column++)
		{
			const float Height = CameraGround[Row * CameraGroundNumX + Column];
			if (Height < -1e5f) continue;
			const float Share = High > Low ? (Height - Low) / (High - Low) : 0.f;
			const FVector Point = BattleSceneTransform.TransformPositionNoScale(FVector(CameraGroundOriginX + Column * CameraGroundStep, Row * CameraGroundStep, Height));
			DrawDebugPoint(GetWorld(), Point, 6.f, FLinearColor::LerpUsingHSV(FLinearColor::Green, FLinearColor::Red, Share).ToFColor(true), false, Seconds);
		}
	}
	const FVector A = BattleSceneTransform.TransformPositionNoScale(FVector(CameraGroundOriginX, 0, 0));
	const FVector B = BattleSceneTransform.TransformPositionNoScale(FVector(CameraGroundOriginX + (CameraGroundNumX - 1) * CameraGroundStep, 0, 0));
	DrawDebugLine(GetWorld(), A, B, FColor::Magenta, false, Seconds, 0, 4.f);
}

float ANightSkyWTGameState::CameraRaiseOverGround(const float CameraX, const float CameraDepth, const float CameraHeight) const
{
	// Presentation only, so floats are fine here: the camera isn't part of the fight's state (and NSE doesn't move it while
	// re-running frames after a rollback).
	if (CameraGround.IsEmpty() || CameraDepth <= 1.f) return 0.f;
	// NSE's battle camera: 54 degrees across. Half its width at a distance is that distance x tan(27).
	static const float HalfViewTan = FMath::Tan(FMath::DegreesToRadians(27.f));
	const float MinDepth = 100.f; // nearer the line than this is the floor the fighters stand on
	const float NearReach = 100.f; // around the camera itself, it keeps Clearance above the ground
	float Needed = -UE_BIG_NUMBER;
	const int32 LastRow = FMath::Min(CameraGroundNumY - 1, FMath::CeilToInt((CameraDepth + NearReach) / CameraGroundStep));
	for (int32 Row = FMath::CeilToInt(MinDepth / CameraGroundStep); Row <= LastRow; Row++)
	{
		const float Depth = Row * CameraGroundStep;
		const float Ahead = CameraDepth - Depth; // distance from the camera, towards the line
		const float Reach = Ahead > 0.f ? HalfViewTan * Ahead : NearReach;
		const int32 First = FMath::Max(0, FMath::FloorToInt((CameraX - Reach - CameraGroundOriginX) / CameraGroundStep));
		const int32 Last = FMath::Min(CameraGroundNumX - 1, FMath::CeilToInt((CameraX + Reach - CameraGroundOriginX) / CameraGroundStep));
		for (int32 Column = First; Column <= Last; Column++)
		{
			const float Ground = CameraGround[Row * CameraGroundNumX + Column];
			if (Ground < -1e5f) continue;
			const float X = CameraGroundOriginX + Column * CameraGroundStep;
			if (FMath::Abs(Ahead) <= NearReach && FMath::Abs(X - CameraX) <= NearReach)
			{
				Needed = FMath::Max(Needed, Ground + CameraGroundClearance); // the camera itself stays above the ground
			}
			if (Ahead <= 0.f) continue;
			// The sight line from the camera through this spot reaches the fight's line at TargetX: the ground here must stay
			// under the line from the camera to CameraSightHeight above the floor there.
			const float Share = Depth / CameraDepth; // 0 at the fight's line, 1 at the camera
			const float TargetX = CameraX + (X - CameraX) / (1.f - Share);
			const float Target = GetFloorHeightAt(FMath::RoundToInt32(TargetX * COORD_SCALE)) / COORD_SCALE + CameraSightHeight;
			Needed = FMath::Max(Needed, Target + (Ground - Target) / Share);
		}
	}
	return FMath::Clamp(Needed - CameraHeight, 0.f, MaxCameraGroundRaise);
}

TArray<FVector2D> ANightSkyWTGameState::GetBattleFloorPoints() const
{
	TArray<FVector2D> Points;
	Points.Reserve(FloorPoints.Num());
	for (const FIntPoint& Point : FloorPoints) Points.Add(FVector2D(Point.X / COORD_SCALE, Point.Y / COORD_SCALE));
	return Points;
}

int32 ANightSkyWTGameState::FloorHeightOnLine(const int32 InPosX) const
{
	if (InPosX <= FloorPoints[0].X) return FloorPoints[0].Y;
	if (InPosX >= FloorPoints.Last().X) return FloorPoints.Last().Y;
	const int32 Next = Algo::UpperBoundBy(FloorPoints, InPosX, &FIntPoint::X);
	const FIntPoint& A = FloorPoints[Next - 1];
	const FIntPoint& B = FloorPoints[Next];
	// Integers only: a fight has to play out the same way on every machine.
	return A.Y + static_cast<int32>(static_cast<int64>(B.Y - A.Y) * (InPosX - A.X) / (B.X - A.X));
}

int32 ANightSkyWTGameState::GetFloorHeightAt(const int32 InPosX) const
{
	if (!HasBattleFloor()) return 0;
	// Fighters stay upright, so stand on the highest ground under their feet, not just under their middle. Small, or
	// they float over steep slopes: this lifts them by the slope x this distance.
	static const int32 FootReach = FMath::RoundToInt32(15.f * COORD_SCALE);
	return FMath::Max3(FloorHeightOnLine(InPosX - FootReach), FloorHeightOnLine(InPosX), FloorHeightOnLine(InPosX + FootReach));
}

float ANightSkyWTGameState::GetCameraFloorOffset(const FVector& CameraLocation)
{
	if (!HasBattleFloor()) return 0.f;
	// Follow the floor under what's on screen...
	const float Floor = GetFloorHeightAt(BattleState.ScreenData.FinalScreenX * 1000) / COORD_SCALE;
	const float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	float Raise = 0.f;
	const FVector Local = BattleSceneTransform.GetRotation().UnrotateVector(CameraLocation - BattleSceneTransform.GetLocation());
	if (!CameraGround.IsEmpty())
	{
		// ...and rise as much as the ground between the camera and the fight needs (measured at battle start).
		Raise = CameraRaiseOverGround(Local.X, Local.Y, Local.Z + Floor);
	}
	else
	{
		// No ground measured (no landscape): the camera's behaviour from before the ground survey, unchanged: stay above
		// the ground straight beneath it, at most 200 cm up, no tilt.
		constexpr float MaxRaise = 200.f;
		const FVector Top = CameraLocation + FVector(0, 0, Floor + MaxRaise + CameraGroundClearance);
		const FVector Bottom = CameraLocation + FVector(0, 0, Floor - 500.f);
		FHitResult Hit;
		const FCollisionObjectQueryParams Static(ECC_WorldStatic);
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Top, Bottom, Static, FCollisionQueryParams(TEXT("WitchBattleCamera"), false)) && !Hit.bStartPenetrating)
		{
			Raise = FMath::Clamp(Hit.ImpactPoint.Z + CameraGroundClearance - (CameraLocation.Z + Floor), 0.f, MaxRaise);
		}
	}
	if (bCameraFloorOffsetValid)
	{
		CameraFloorOffset = FMath::FInterpTo(CameraFloorOffset, Floor, DeltaSeconds, CameraFloorFollowSpeed);
		CameraGroundRaise = FMath::FInterpTo(CameraGroundRaise, Raise, DeltaSeconds, CameraFloorFollowSpeed);
	}
	else
	{
		CameraFloorOffset = Floor;
		CameraGroundRaise = Raise;
	}
	bCameraFloorOffsetValid = true;
	// Tilt down by the angle the rise added, so the camera keeps looking where it did.
	CameraPitchOffset = !CameraGround.IsEmpty() && Local.Y > 1.f ? -FMath::RadiansToDegrees(FMath::Atan2(CameraGroundRaise, Local.Y)) * CameraRaiseTilt : 0.f;
	return CameraFloorOffset + CameraGroundRaise;
}

void ANightSkyWTGameState::DrawBattleFloor() const
{
	const FTransform& Scene = BattleSceneTransform;
	for (int32 i = 1; i < FloorPoints.Num(); i++)
	{
		const FVector A = Scene.GetRotation().RotateVector(FVector(FloorPoints[i - 1].X / COORD_SCALE, 0, FloorPoints[i - 1].Y / COORD_SCALE)) + Scene.GetLocation();
		const FVector B = Scene.GetRotation().RotateVector(FVector(FloorPoints[i].X / COORD_SCALE, 0, FloorPoints[i].Y / COORD_SCALE)) + Scene.GetLocation();
		DrawDebugLine(GetWorld(), A, B, FColor::Magenta, false, -1.f, 255, 3.f);
	}
}

void ANightSkyWTGameState::SetStageWalls(const bool bHasLeft, const float LeftCm, const bool bHasRight, const float RightCm)
{
	bHasWallLeft = bHasLeft;
	bHasWallRight = bHasRight;
	WallLeft = bHasLeft ? FMath::RoundToInt32(LeftCm / OBJ_SCALE) : 0;
	WallRight = bHasRight ? FMath::RoundToInt32(RightCm / OBJ_SCALE) : 0;
	ApplyStageWalls(BattleState.ScreenData);
}

void ANightSkyWTGameState::ClearStageWalls()
{
	bHasWallLeft = bHasWallRight = false;
	WallLeft = WallRight = 0;
	BattleState.ScreenData.StageBoundsLeft = Cast<ANightSkyGameState>(GetClass()->GetDefaultObject())->BattleState.ScreenData.StageBoundsLeft;
	BattleState.ScreenData.StageBoundsRight = Cast<ANightSkyGameState>(GetClass()->GetDefaultObject())->BattleState.ScreenData.StageBoundsRight;
}

void ANightSkyWTGameState::ApplyStageWalls(FScreenData& Screen) const
{
	// Walls only ever narrow the stage: a wall past the normal edge changes nothing.
	if (bHasWallLeft) Screen.StageBoundsLeft = FMath::Max(Screen.StageBoundsLeft, WallLeft);
	if (bHasWallRight) Screen.StageBoundsRight = FMath::Min(Screen.StageBoundsRight, WallRight);
}

FVector2D ANightSkyWTGameState::GetStageWallsCm() const
{
	return FVector2D(BattleState.ScreenData.StageBoundsLeft * OBJ_SCALE, BattleState.ScreenData.StageBoundsRight * OBJ_SCALE);
}

void ANightSkyWTGameState::DrawStageWalls() const
{
	// Like the floor: lines in the fight's plane. Each stage edge as a post from the floor up; the level's walls are thicker.
	const FTransform& Scene = BattleSceneTransform;
	const auto Post = [&](const int32 Bound, const bool bFromLevel)
	{
		const float X = Bound * OBJ_SCALE;
		const float Floor = GetFloorHeightAt(Bound * 1000) / COORD_SCALE;
		const FVector A = Scene.GetRotation().RotateVector(FVector(X, 0, Floor)) + Scene.GetLocation();
		const FVector B = Scene.GetRotation().RotateVector(FVector(X, 0, Floor + 400.f)) + Scene.GetLocation();
		DrawDebugLine(GetWorld(), A, B, FColor::Magenta, false, -1.f, 255, bFromLevel ? 6.f : 2.f);
	};
	Post(BattleState.ScreenData.StageBoundsLeft, bHasWallLeft && BattleState.ScreenData.StageBoundsLeft == WallLeft);
	Post(BattleState.ScreenData.StageBoundsRight, bHasWallRight && BattleState.ScreenData.StageBoundsRight == WallRight);
}

void ANightSkyWTGameState::Tick(float DeltaTime)
{
	AActor::Tick(DeltaTime);

	if (bViewCollision && HasBattleFloor()) DrawBattleFloor();
	if (bViewCollision && bIsBattling) DrawStageWalls(); // Madrone change
	// Madrone change: this game state lives on between overworld battles (its BeginPlay isn't NSE's), so auto exposure
	// is turned off while a battle runs and back on after it.
	if (bIsBattling != IsValid(ExposureLockActor))
	{
		if (bIsBattling) ApplyBattleExposureLock();
		else RemoveBattleExposureLock();
	}
	
	if (bIsBattling && IsValid(FighterRunner))
		FighterRunner->Update(DeltaTime);

	if (bIsMatchEnd)
	{
		bIsBattling = false;
		bIsMatchEnd = false;
		// Madrone change: battle particles aren't aged after this (desired age mode): they would freeze in the overworld.
		if (IsValid(ParticleManager)) ParticleManager->ClearParticles();
		ReleaseBattleObjects(); // Madrone change: the pool is kept for the next battle (it was destroyed and respawned)
		// Madrone change: pointers to fighters the overworld destroys after the battle (the HUD reads them)
		P1Assist = nullptr;
		P2Assist = nullptr;
		OnBattleEndDelegate.Broadcast();
	}
}