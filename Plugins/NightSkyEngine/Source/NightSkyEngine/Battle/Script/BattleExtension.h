// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NightSkyEngine/Battle/NightSkyGameState.h"
#include "NightSkyEngine/Battle/Misc/SerializableObj.h"
#include "BattleExtension.generated.h"

class UTexture2D;

/** Madrone change: a status an extension gives a fighter, shown under its health bar (UBattleExtension::GetFighterStatusIcons). */
struct FNSEFighterStatusIcon
{
	UTexture2D* Icon = nullptr;
	FLinearColor Tint = FLinearColor::White;
	/** Time left, 1 to 0. */
	float Left = 1.f;
	bool operator==(const FNSEFighterStatusIcon& Other) const { return Icon == Other.Icon && Tint == Other.Tint; }
};

/**
 * @brief A customizable extension to the battle ruleset.
 *
 * Allows modifying some general battle behavior.
 */
UCLASS(BlueprintType, Blueprintable)
class NIGHTSKYENGINE_API UBattleExtension : public USerializableObj
{
	GENERATED_BODY()

public:
	/**
     * The owning game state.
     */
	UPROPERTY(BlueprintReadOnly)
	ANightSkyGameState* Parent;
	
	/**
	 * The name of the subroutine.
	 * Used to call the subroutine.
	 */
	UPROPERTY(BlueprintReadOnly, EditAnywhere)
	FGameplayTag Name;

	/**
	 * The primary function of the subroutine.
	 */
	UFUNCTION(BlueprintNativeEvent)
	void Exec();

	// Madrone change: C++ hooks, called on every extension of the game state (WitchTools ground fields and element rules,
	// Docs/GroundFields.md). Everything here runs inside rollback unless it says otherwise: deterministic, no randomness
	// outside BattleState.RandomManager.

	/** Every battle frame after objects are sorted and before they update (fighter inputs, states, moves). Not during a
	 * super freeze. */
	virtual void OnBattleFrame() {}
	/** Once per drawn frame, after visuals update, never while resimulating: read rolled-back state, drive visuals. */
	virtual void OnDrawFrame() {}
	/** Every round init, every battle format (training resets too). */
	virtual void OnRoundInit() {}
	/** Asked before Attacker tests its hit or elemental box against Target, when either is an environment object
	 * (ABattleObject::bEnvironment). bElemental: the Special Hitbox / Special Hurtbox test (else the normal hit). False
	 * skips the pair this frame. Asked every frame for every such pair, before boxes are tested: no side effects. */
	virtual bool CanHitObject(ABattleObject* Attacker, ABattleObject* Target, bool bElemental) { return true; }
	/** After everyone moved, before this frame's hits are tested (super freezes too): boxes and positions are final.
	 * Projectiles take on elements here (WitchTools, Docs/ElementalHits.md). */
	virtual void OnBeforeHits() {}
	/** Asked when the hit boxes of two projectiles (or two fighters) of different sides may clash. False: they pass
	 * through each other. No side effects. */
	virtual bool CanClash(const ABattleObject* One, const ABattleObject* Other) { return true; }
	/** A normal hit's boxes overlapped (before parry, armor, block or the hit itself is decided). */
	virtual void OnHitConnected(ABattleObject* Attacker, ABattleObject* Target) {}
	/** The hit data of a landing hit, as it's made (InitHitDataByAttackLevel, Attacker->AttackTarget set): change it here
	 * (an Electric hit on a Wet fighter does more). */
	virtual void ModifyLandingHit(ABattleObject* Attacker, ABattleObject* Target, FHitData& Data) {}
	/** An elemental Special Hitbox met an environment object's Special Hurtbox (Target->bEnvironment), or an environment
	 * object's Special Hitbox met another object's Special Hurtbox (Source->bEnvironment). Nobody froze and the attack
	 * wasn't spent. */
	virtual void OnElementContact(ABattleObject* Source, ABattleObject* Target, ESpecialHitAction Element) {}
	/** An elemental Special Hitbox overlapped another object's normal Hurtbox (wind pushing a fighter or a prop, every
	 * frame it overlaps: keep your own lock). No filters: check invulnerability, throws and the element yourself. */
	virtual void OnElementTouch(ABattleObject* Source, ABattleObject* Target, ESpecialHitAction Element) {}
	/** Original was sent back (ABattleObject::ReflectProjectile) as Reflected, which has Reflected->ReflectElement to take on
	 * (bReplaced: it's another projectile, not a copy). Original is still active: it goes right after. */
	virtual void OnProjectileReflected(ABattleObject* Original, ABattleObject* Reflected, bool bReplaced) {}
	/** Carrier (ABattleObject::bBulletCarrier) just hit Reflector with a bullet that Reflector sends back. True: done. */
	virtual bool ReflectBullet(ABattleObject* Carrier, APlayerObject* Reflector, const FProjectileReflect& Settings) { return false; }
	/** Asked when Attacker could hit Player (APlayerObject::IsInvulnerable, before the boxes are tested, every frame): true
	 * keeps it from hitting (a projectile dodge, WitchTools Docs/EatMoves.md). No side effects. */
	virtual bool IsInvulnerable(const APlayerObject* Player, const ABattleObject* Attacker) const { return false; }
	/** The HUD asks every drawn frame what to show under Player's health bar. */
	virtual void GetFighterStatusIcons(const APlayerObject* Player, TArray<FNSEFighterStatusIcon>& Out) const {}
	/** With collision boxes shown, on drawn frames: draw your own. */
	virtual void OnCollisionView() {}
	/** The CPU weighs a movement or waiting state for Player (walks, dashes, jumps, stand, crouch; not attacks): what to
	 * add to its weight (weights run about 0 to 200). Burning ground ahead makes walking forward a bad idea. */
	virtual int32 GetCPUWeightOffset(const APlayerObject* Player, const UState* State) const { return 0; }
	/** Madrone change: something of yours is about to hit Player (not the enemy's own move, which the CPU sees by itself):
	 * the CPU defends as against an attack. */
	virtual bool IsCPUThreatened(const APlayerObject* Player) const { return false; }
};
