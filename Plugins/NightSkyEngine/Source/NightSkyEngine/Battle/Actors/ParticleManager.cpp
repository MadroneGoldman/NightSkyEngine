// Fill out your copyright notice in the Description page of Project Settings.


#include "ParticleManager.h"
#include "NiagaraComponent.h"
#include "NightSkyEngine/Battle/NightSkyGameState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ParticleManager)

// Sets default values
AParticleManager::AParticleManager()
{
	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;
}

// Called when the game starts or when spawned
void AParticleManager::BeginPlay()
{
	Super::BeginPlay();
}

// Called every frame
void AParticleManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AParticleManager::UpdateParticles(const int32 Frame)
{
	BattleParticles.RemoveAll([=](const FBattleParticle& Particle)
	{
		return !IsValid(Particle.NiagaraComponent);
	});
	for (FBattleParticle& Particle : BattleParticles)
	{
		UNiagaraComponent* NiagaraComponent = Particle.NiagaraComponent;
		const ABattleObject* ParticleOwner = Particle.ParticleOwner;
		NiagaraComponent->SetPaused(false);
		// Madrone change: spawned by a frame re-run after a rollback. Those frames don't age particles, so give it the
		// frames it missed (a few at most: the rollback window).
		if (Particle.bSpawnedInResim)
		{
			Particle.bSpawnedInResim = false;
			const int32 Missed = FMath::Clamp(Frame - Particle.SpawnFrame - 1, 0, 16);
			if (Missed > 0)
			{
				NiagaraComponent->AdvanceSimulation(Missed, OneFrame);
				NiagaraComponent->SetDesiredAge(NiagaraComponent->GetDesiredAge() + Missed * OneFrame);
			}
		}
		if (IsValid(ParticleOwner) && ParticleOwner->IsStopped())
		{
			NiagaraComponent->AdvanceSimulation(1, OneFrame / 1000);
			NiagaraComponent->SetDesiredAge(NiagaraComponent->GetDesiredAge());
			if (NiagaraComponent->IsComplete())
			{
				NiagaraComponent->Deactivate();
				NiagaraComponent->DestroyComponent();
			}
			continue;
		}
		NiagaraComponent->AdvanceSimulation(1, OneFrame);
		NiagaraComponent->SetDesiredAge(NiagaraComponent->GetDesiredAge() + OneFrame);
		if (NiagaraComponent->IsComplete())
		{
			NiagaraComponent->Deactivate();
			NiagaraComponent->DestroyComponent();
		}
	}
}

void AParticleManager::ClearParticles()
{
	for (const FBattleParticle& Particle : BattleParticles)
	{
		if (!IsValid(Particle.NiagaraComponent)) continue;
		Particle.NiagaraComponent->Deactivate();
		Particle.NiagaraComponent->DestroyComponent();
	}
	BattleParticles.Empty();
}

void AParticleManager::PauseParticles()
{
	BattleParticles.RemoveAll([=](const FBattleParticle& Particle)
	{
		return !IsValid(Particle.NiagaraComponent);
	});
	for (const FBattleParticle& BattleParticle : BattleParticles)
	{
		BattleParticle.NiagaraComponent->SetPaused(true);
	}
}

void AParticleManager::EndFrame(const int32 Frame, const bool bResimulating)
{
	// New particles are at the end of the list (nothing reorders it).
	for (int32 i = BattleParticles.Num() - 1; i >= 0 && BattleParticles[i].SpawnFrame < 0; i--)
	{
		FBattleParticle& Particle = BattleParticles[i];
		Particle.SpawnFrame = Frame;
		Particle.bSpawnedInResim = bResimulating;
		if (bResimulating && IsValid(Particle.NiagaraComponent)) Particle.NiagaraComponent->SetPaused(true);
	}
	if (!bResimulating) PauseParticles();
}

void AParticleManager::RollbackParticles(const int32 ToFrame)
{
	for (int32 i = BattleParticles.Num() - 1; i >= 0; i--)
	{
		const FBattleParticle& Particle = BattleParticles[i];
		// Spawned before the frame rolled back to (or outside the simulation): the rollback doesn't undo it.
		if (Particle.SpawnFrame < ToFrame) continue;
		if (IsValid(Particle.NiagaraComponent))
		{
			Particle.NiagaraComponent->Deactivate();
			Particle.NiagaraComponent->DestroyComponent();
		}
		BattleParticles.RemoveAt(i);
	}
}
