// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ParticleManager.generated.h"

class UNiagaraComponent;
class ABattleObject;

USTRUCT()
struct FBattleParticle
{
	GENERATED_BODY()
	
	FBattleParticle()
	{
		NiagaraComponent = nullptr;
		ParticleOwner = nullptr;
	}
	
	FBattleParticle(UNiagaraComponent* InNiagaraComponent, ABattleObject* InOwner)
		: NiagaraComponent(InNiagaraComponent), ParticleOwner(InOwner) {}
	
	UPROPERTY()
	UNiagaraComponent* NiagaraComponent;
	UPROPERTY()
	ABattleObject* ParticleOwner;

	/** Madrone change: BattleState.FrameNumber at the start of the battle frame that spawned it (EndFrame stamps it).
	 * -1: not stamped yet, or spawned outside the simulation (a rollback never undoes those). Cosmetic, not rolled back. */
	int32 SpawnFrame = -1;
	/** Madrone change: spawned by a frame re-run after a rollback: those frames don't age particles, so the next real
	 * frame's UpdateParticles catches it up. */
	bool bSpawnedInResim = false;
};

UCLASS()
class NIGHTSKYENGINE_API AParticleManager : public AActor
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FBattleParticle> BattleParticles;

	// Sets default values for this actor's properties
	AParticleManager();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;
	/** Ages every particle by one battle frame. Madrone change: only called on real frames (not ones re-run after a
	 * rollback); Frame is BattleState.FrameNumber at the start of the frame. */
	void UpdateParticles(int32 Frame);
	void PauseParticles();
	/** Madrone change: end of a battle frame that started at Frame. Stamps the particles the frame spawned, then pauses:
	 * every particle on a real frame (they only advance in UpdateParticles), only the new ones on a re-run frame (the
	 * others are still paused from the last real frame). */
	void EndFrame(int32 Frame, bool bResimulating);
	/** Madrone change: destroys every battle particle. Only UpdateParticles ages them (desired age mode), so whatever was
	 * alive when a battle ended stayed frozen in the world. */
	void ClearParticles();
	/** Madrone change: a rollback load to the state at the start of frame ToFrame. Particles are cosmetic, so this only
	 * undoes what the rollback undoes: particles spawned by frame ToFrame or later are destroyed (the re-run frames
	 * spawn them again). Older ones keep running as they are: it used to reset and re-simulate every system on every
	 * load. */
	void RollbackParticles(int32 ToFrame);
};
