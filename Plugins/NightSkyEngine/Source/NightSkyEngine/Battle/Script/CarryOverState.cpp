// Madrone change: see CarryOverState.h.

#include "CarryOverState.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimCompositeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "NightSkyEngine/Battle/NightSkyGameState.h"
#include "NightSkyEngine/Battle/Misc/Globals.h"
#include "NightSkyEngine/Battle/Objects/PlayerObject.h"
#include "NightSkyEngine/Data/StateData.h"

namespace CarryOver
{
	// Night Sky runs a state's Exec twice on the frame it is entered. ObjectReg8 (saved for rollback) remembers the
	// last frame this state ran, so root motion is added once per frame.
	constexpr int32 Magic = 0x0CA00000;

	float TimeAt(const FNSEStartCarryOver& Carry, const int32 Frame)
	{
		return Carry.AnimStartTime + Frame / 60.f * FMath::Max(0.01f, Carry.PlayRate);
	}

	float EndTime(const FNSEStartCarryOver& Carry)
	{
		const float Length = Carry.Anim ? Carry.Anim->GetPlayLength() : 0.f;
		return Carry.AnimEndTime > 0.f ? FMath::Min(Carry.AnimEndTime, Length) : Length;
	}
}

UCarryOverState::FOnCarryOverHit UCarryOverState::OnCarryOverHit;

int32 FNSEStartCarryOver::GetAnimFrames() const
{
	if (!Anim) return 0;
	const float Remaining = CarryOver::EndTime(*this) - AnimStartTime;
	return FMath::Max(0, FMath::CeilToInt32(Remaining / FMath::Max(0.01f, PlayRate) * 60.f));
}

UCarryOverState::UCarryOverState()
{
	Name = State_Universal_CarryOver;
	StateType = EStateType::Custom;
}

UAnimSequenceBase* UCarryOverState::ResolveAnim(UAnimSequenceBase* Anim, const float Time, float& OutSequenceTime)
{
	OutSequenceTime = Time;
	const UAnimMontage* Montage = Cast<UAnimMontage>(Anim);
	if (!Montage) return Anim;
	if (Montage->SlotAnimTracks.IsEmpty()) return nullptr;
	const FAnimTrack& Track = Montage->SlotAnimTracks[0].AnimTrack;
	const FAnimSegment* Segment = Track.GetSegmentAtTime(Time);
	if (!Segment && !Track.AnimSegments.IsEmpty())
	{
		// Past the last segment (rounding at the very end): hold its last pose.
		Segment = &Track.AnimSegments.Last();
		OutSequenceTime = Segment->ConvertTrackPosToAnimPos(Segment->StartPos + Segment->GetLength() - KINDA_SMALL_NUMBER);
		return Segment->GetAnimReference();
	}
	if (!Segment) return nullptr;
	OutSequenceTime = Segment->ConvertTrackPosToAnimPos(Time);
	return Segment->GetAnimReference();
}

int32 UCarryOverState::ForwardRootMotion(UAnimSequenceBase* Anim, const float StartTime, const float Time)
{
	if (!Anim || Time <= StartTime) return 0;
	const FAnimExtractContext Context;
	FTransform Motion;
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(Anim))
	{
		Motion = Montage->ExtractRootMotionFromTrackRange(StartTime, Time, Context);
	}
	else
	{
		Motion = Anim->ExtractRootMotionFromRange(StartTime, Time, Context);
	}
	// Mannequin animations walk forward along +Y.
	return FMath::RoundToInt32(Motion.GetTranslation().Y * COORD_SCALE);
}

bool UCarryOverState::IsLyingAt(UAnimSequenceBase* Anim, const float Time, bool& bOutFaceUp)
{
	bOutFaceUp = true;
	float SequenceTime = 0.f;
	const UAnimSequence* Sequence = Cast<UAnimSequence>(ResolveAnim(Anim, Time, SequenceTime));
	const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
	if (!Skeleton) return false;
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis"));
	if (Pelvis == INDEX_NONE) return false;
	// The pelvis in component space, in the pose and in the reference (standing) pose.
	const FAnimExtractContext Context(static_cast<double>(SequenceTime));
	FTransform Posed = FTransform::Identity, Standing = FTransform::Identity;
	for (int32 Bone = Pelvis; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
	{
		FTransform Local;
		Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Bone), Context, false);
		Posed = Posed * Local;
		Standing = Standing * Ref.GetRefBonePose()[Bone];
	}
	const float StandingHeight = Standing.GetLocation().Z;
	if (StandingHeight <= 1.f || Posed.GetLocation().Z > StandingHeight * 0.45f) return false;
	// Mannequins face +Y: turn that by how the pelvis turned from standing.
	const FQuat Turn = Posed.GetRotation() * Standing.GetRotation().Inverse();
	bOutFaceUp = Turn.RotateVector(FVector(0.f, 1.f, 0.f)).Z >= 0.f;
	return true;
}

FGameplayTag UCarryOverState::GetEndState(const APlayerObject* Player)
{
	if (!Player) return FGameplayTag();
	const FNSEStartCarryOver& Carry = Player->StartCarryOver;
	bool bFaceUp = true;
	if (!Carry.Anim || !Carry.bWakeUpWhenLying || !IsLyingAt(Carry.Anim, CarryOver::EndTime(Carry) - 1.f / 60.f, bFaceUp)) return FGameplayTag();
	const FGameplayTag WakeUp = bFaceUp ? State_Universal_FaceUpWakeUp : State_Universal_FaceDownWakeUp;
	return Player->PrimaryStateMachine.StateNames.Contains(WakeUp) ? WakeUp : FGameplayTag();
}

int32 UCarryOverState::GetEndStateFrames(const APlayerObject* Player)
{
	// Wake-ups are about this long; the countdown only needs to outlast it.
	return GetEndState(Player).IsValid() ? 50 : 0;
}

bool UCarryOverState::GetPresentation(const APlayerObject* Player, UAnimSequenceBase*& OutAnim, float& OutTime)
{
	OutAnim = nullptr;
	OutTime = 0.f;
	if (!IsValid(Player) || !Player->StartCarryOver.Anim) return false;
	const UState* Current = Player->PrimaryStateMachine.CurrentState;
	if (!Current || Current->Name != State_Universal_CarryOver) return false;
	const FNSEStartCarryOver& Carry = Player->StartCarryOver;
	OutAnim = Carry.Anim;
	OutTime = FMath::Min(CarryOver::TimeAt(Carry, Player->ActionTime), CarryOver::EndTime(Carry));
	return true;
}

void UCarryOverState::CallExec()
{
	APlayerObject* Self = Parent && Parent->IsPlayer ? Parent->Player : nullptr;
	if (!Self) return;
	const FNSEStartCarryOver& Carry = Self->StartCarryOver;
	ANightSkyGameState* GameState = Self->GameState;
	if (!Carry.Anim || !GameState)
	{
		Self->JumpToStatePrimary(State_Universal_Stand);
		return;
	}

	const int32 Frame = Parent->ActionTime;
	const float Time = CarryOver::TimeAt(Carry, Frame);
	if (Time >= CarryOver::EndTime(Carry))
	{
		Self->EnableFlip(true);
		const FGameplayTag EndState = GetEndState(Self);
		Self->JumpToStatePrimary(EndState.IsValid() ? EndState : State_Universal_Stand);
		return;
	}

	const bool bFirstRun = Parent->ObjectReg8 != CarryOver::Magic + Frame;
	Parent->ObjectReg8 = CarryOver::Magic + Frame;

	if (Frame == 0)
	{
		Self->HaltMomentum();
		// Face the opponent, or away from it, and keep that while the animation plays.
		if (const APlayerObject* Other = GameState->GetMainPlayer(Self->PlayerIndex != 0))
		{
			const bool bOpponentRight = Other->PosX >= Self->PosX;
			Self->Direction = (bOpponentRight != Carry.bFaceAway) ? DIR_Right : DIR_Left;
		}
		Self->EnableFlip(false);
		// No cel while it plays: no boxes, and nothing for the battle Blueprint to draw (the anim instance draws the
		// carried animation itself, see GetPresentation).
		if (Self->CelName.IsValid()) Self->SetCelName(FGameplayTag::EmptyTag);
		Self->AnimStructs.Reset();
	}

	if (Carry.bApplyRootMotion && bFirstRun && Frame > 0)
	{
		const int32 Before = ForwardRootMotion(Carry.Anim, Carry.AnimStartTime, CarryOver::TimeAt(Carry, Frame - 1));
		const int32 After = ForwardRootMotion(Carry.Anim, Carry.AnimStartTime, Time);
		// Forward is the way the fighter faces, which AddPosXWithDir already follows.
		Self->AddPosXWithDir(After - Before);
	}
}
