// Fill out your copyright notice in the Description page of Project Settings.


#include "NightSkyAIController.h"

#include "NightSkyEngine/Battle/NightSkyGameState.h"
#include "NightSkyEngine/Battle/Objects/PlayerObject.h"
#include "NightSkyCPUBrain.h" // Madrone change: the decisions live in FNightSkyCPUBrain (rollback)

#include UE_INLINE_GENERATED_CPP_BY_NAME(NightSkyAIController)

// Sets default values
ANightSkyAIController::ANightSkyAIController()
{
	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
}

// Called when the game starts or when spawned
void ANightSkyAIController::BeginPlay()
{
	Super::BeginPlay();

	GameState = ANightSkyGameState::Get(this);
}

// Madrone change: everything below goes through FNightSkyCPUBrain, which keeps its state in the fighter's CPUState
// (rolled back). The game state runs the brain itself (UpdateGameState), with or without this controller; this class
// stays for the pawn's AI controller class and for Blueprints that call the weights.
FNightSkyCPUBrain ANightSkyAIController::MakeBrain() const
{
	APlayerObject* Fighter = Player ? Player.Get() : GetPawn<APlayerObject>();
	// the fighter's own fight first (a world can run several)
	ANightSkyGameState* State = Fighter && Fighter->GameState ? Fighter->GameState.Get() : GameState.Get();
	return FNightSkyCPUBrain(Fighter, State, true);
}

void ANightSkyAIController::Update()
{
	if (!Player) Player = GetPawn<APlayerObject>();
	FNightSkyCPUBrain::Run(Player, GameState ? GameState.Get() : nullptr, true);
}

void ANightSkyAIController::ResetParams()
{
	if (Player) MakeBrain().ResetParams();
}

bool ANightSkyAIController::SetInputs()
{
	return Player && GameState ? MakeBrain().SetInputs() : false;
}

int32 ANightSkyAIController::GetEnemyDistanceX() const
{
	if (!IsValid(Player)) return 0;
	return MakeBrain().GetEnemyDistanceX();
}

int32 ANightSkyAIController::GetEnemyDistanceY() const
{
	if (!IsValid(Player)) return 0;
	return MakeBrain().GetEnemyDistanceY();
}

int32 ANightSkyAIController::CheckBasicWeight(const UState* State) const
{
	if (!IsValid(Player) || !GameState || !State) return 0;
	return MakeBrain().CheckBasicWeight(State);
}

int32 ANightSkyAIController::BaroqueCancelWeight() const
{
	if (!IsValid(Player) || !GameState) return 0;
	return MakeBrain().BaroqueCancelWeight();
}

int32 ANightSkyAIController::PatienceShift() const
{
	if (!IsValid(Player)) return 0;
	return MakeBrain().PatienceShift();
}

int32 ANightSkyAIController::CheckAttackWeight(const UState* State) const
{
	if (!IsValid(Player) || !GameState || !State) return 0;
	return MakeBrain().CheckAttackWeight(State);
}

int32 ANightSkyAIController::CheckDefenseWeight(const UState* State)
{
	if (!IsValid(Player) || !GameState || !State) return 0;
	return MakeBrain().CheckDefenseWeight(State);
}
