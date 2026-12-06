// Fill out your copyright notice in the Description page of Project Settings.


#include "NightSkyAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "NightSkyEngine/Battle/Objects/PlayerObject.h" // Madrone change
#include "NightSkyEngine/Battle/Script/CarryOverState.h" // Madrone change

#include UE_INLINE_GENERATED_CPP_BY_NAME(NightSkyAnimInstance)

void UNightSkyAnimInstance::Montage_Advance(float DeltaSeconds)
{
	if (UpdateCarryOver()) return; // Madrone change
	if (!RootMontage)
	{
		Super::Montage_Advance(DeltaSeconds);
		return;
	}
	
	Montage_SetPosition(RootMontage, CurrentAnimTime);
}

void UNightSkyAnimInstance::CreateRootMontage(UAnimSequenceBase* Asset, const FAlphaBlendArgs& BlendIn, const FAlphaBlendArgs& BlendOut)
{
	if (!Asset) return;
	RootMontage = PlaySlotAnimationAsDynamicMontage_WithBlendArgs(Asset, "Root", BlendIn, BlendOut, 1, 1, -1,
	                                                              CurrentAnimTime);
	Montage_SetNextSection("Default", "Default", RootMontage);
}

// Madrone change: see NightSkyAnimInstance.h.
bool UNightSkyAnimInstance::UpdateCarryOver()
{
	APlayerObject* Player = Cast<APlayerObject>(GetOwningActor());
	UAnimSequenceBase* Anim = nullptr;
	float Time = 0.f;
	if (!UCarryOverState::GetPresentation(Player, Anim, Time))
	{
		if (CarryMontage && RootMontage == CarryMontage) RootMontage = nullptr; // the battle Blueprint's next cel takes over
		CarryMontage = nullptr;
		CarrySequence = nullptr;
		CarryDrawnTime = -1.f;
		return false;
	}
	float SequenceTime = 0.f;
	UAnimSequenceBase* Sequence = UCarryOverState::ResolveAnim(Anim, Time, SequenceTime);
	if (!Sequence) return false;
	if (!CarryMontage || CarrySequence != Sequence || !Montage_IsActive(CarryMontage))
	{
		// Straight from the overworld pose: no blend in.
		CarryMontage = PlaySlotAnimationAsDynamicMontage_WithBlendArgs(Sequence, "Root", FAlphaBlendArgs(0.f), FAlphaBlendArgs(0.2f),
			1.f, 1, -1.f, SequenceTime);
		CarrySequence = Sequence;
	}
	if (!CarryMontage) return false;
	RootMontage = CarryMontage;
	CurrentAnimTime = SequenceTime;
	Montage_SetPosition(CarryMontage, SequenceTime);

	// Carried-over hits, once each as the drawn time passes them (hits before the fight began already happened).
	const bool bBody = GetSkelMeshComponent() && GetSkelMeshComponent()->GetFName() == TEXT("Body");
	if (CarryDrawnTime < 0.f)
	{
		CarryDrawnTime = Time;
	}
	else if (Time > CarryDrawnTime)
	{
		if (bBody)
		{
			for (const float HitTime : Player->StartCarryOver.HitTimes)
			{
				if (HitTime > CarryDrawnTime && HitTime <= Time)
				{
					const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
					const FName Chest = Mesh->DoesSocketExist(TEXT("spine_03")) ? FName(TEXT("spine_03")) : NAME_None;
					const FVector Where = Chest.IsNone() ? Mesh->GetComponentLocation() + FVector(0, 0, 100) : Mesh->GetSocketLocation(Chest);
					UCarryOverState::OnCarryOverHit.Broadcast(Player, Player->Enemy, Where);
				}
			}
		}
		CarryDrawnTime = Time;
	}
	return true;
}
