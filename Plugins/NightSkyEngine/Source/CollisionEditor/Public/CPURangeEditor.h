// Madrone change: a visual editor for a state's CPU attack range (FStateCPUData Attack X/Y Begin/End) in the collision
// viewer. The range is drawn as a yellow box over the fighter, dragged in the viewport, and written back to the state.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"

class APlayerObject;
class UCollisionData;
class UState;
class SWidget;
template <typename OptionType> class SComboBox;

/** A state of the selected fighter that the CPU range panel can show. */
struct FCPURangeCandidate
{
	TSubclassOf<UState> Class;
	/** Which of the fighter's state lists it's in: States, Object States, or a sub state machine's tag. */
	FString Source;
	FString Label;
	/** Whether one of its graphs (or its defaults) names the selected cel. */
	bool bUsesCel = false;
};

/** The four range values, in battle units (COORD_SCALE per cm), relative to the fighter and facing forward. */
struct FCPURange
{
	int32 XBegin = 0;
	int32 XEnd = 0;
	int32 YBegin = 0;
	int32 YEnd = 0;
	bool operator==(const FCPURange& Other) const
	{
		return XBegin == Other.XBegin && XEnd == Other.XEnd && YBegin == Other.YBegin && YEnd == Other.YEnd;
	}
	bool operator!=(const FCPURange& Other) const { return !(*this == Other); }
};

/** What part of the box the mouse grabs: edge bits can combine (a corner), Move drags the whole box. */
namespace CPURangeHandle
{
	enum : uint8 { None = 0, XBegin = 1, XEnd = 2, YBegin = 4, YEnd = 8, Move = 16 };
}

/**
 * The CPU attack range part of the collision viewer. The toolkit owns one: it tells it the fighter and cel, draws it on
 * the scene's tick, and the viewport client hands it mouse drags. Edits wait (per state) until Update State writes them
 * to the state Blueprint's defaults (undoable, marks the asset dirty: save it as usual).
 */
class COLLISIONEDITOR_API FCPURangeEditor : public TSharedFromThis<FCPURangeEditor>
{
public:
	/** The fighter (its class, for its state lists) and the selected cel changed: lists the states again. */
	void SetContext(const UClass* FighterClass, UCollisionData* InData, FGameplayTag InCel);
	void SetPlayer(APlayerObject* InPlayer);

	/** The panel under the Cel Browser. */
	TSharedRef<SWidget> MakeWidget();

	/** Draws the yellow box (one frame), when it's shown and a state is picked. */
	void Draw(UWorld* World) const;

	bool IsActive() const;
	bool IsShown() const { return bShow; }
	/** How far the viewport is zoomed out (1 = the default view): the box's lines thicken with it so they stay visible. */
	void SetViewScale(float Scale) { ViewScale = FMath::Max(Scale, 0.1f); }
	void SetShown(bool bOn) { bShow = bOn; }

	// Viewport dragging, in the preview's world space: the battle plane is X (right) and Z (up), at Y = 0.
	uint8 HitTest(const FVector& WorldPoint, float Tolerance) const;
	void BeginDrag(uint8 Handle, const FVector& WorldPoint);
	void DragTo(const FVector& WorldPoint, bool bFine);
	void EndDrag() { DragHandle = CPURangeHandle::None; }
	bool IsDragging() const { return DragHandle != CPURangeHandle::None; }

	// For tools (UCollisionViewerLibrary) and the panel.
	const TArray<TSharedPtr<FCPURangeCandidate>>& GetCandidates() const { return Candidates; }
	bool SelectCandidate(int32 Index);
	TSubclassOf<UState> GetSelectedState() const;
	FCPURange GetRange() const;
	FCPURange GetSavedRange() const;
	void SetPending(const FCPURange& Range);
	bool IsEdited() const;
	/** Writes the edit to the state's defaults, and to child state Blueprints that kept the old value. */
	bool Apply(FString& OutMessage);
	void Revert();
	/** The range where the opponent's origin (feet) touches one of the state's hitboxes, from all its cels. */
	bool FitToHitboxes(FString& OutMessage);
	void SetListAllStates(bool bOn);
	/** Copies the shown range (edits included) to the clipboard as (AttackXBeginRange=..,AttackXEndRange=..,..). */
	bool CopyRange(FString& OutMessage) const;
	/** Pastes a copied range onto the picked state as an edit (Update State keeps it). Also takes a CPU Data copied from
	 * a state's details panel: only its four range values are used. */
	bool PasteRange(FString& OutMessage);
	static FString RangeToText(const FCPURange& Range);
	static bool RangeFromText(const FString& Text, FCPURange& OutRange);

	/** The gameplay tags a state's Blueprint graphs (its parents' too) and defaults name: its cels among them. */
	static TSet<FGameplayTag> TagsOfState(const UClass* StateClass);
	static FCPURange ReadRange(const UState* State);

private:
	void RebuildCandidates();
	void UpdateSharedNote();
	FString DescribeRange(const FCPURange& R) const;

	bool bShow = false;
	float ViewScale = 1.f;
	bool bListAllStates = false;
	const UClass* Fighter = nullptr;
	TWeakObjectPtr<UCollisionData> Data;
	TWeakObjectPtr<APlayerObject> Player;
	FGameplayTag Cel;

	TArray<TSharedPtr<FCPURangeCandidate>> Candidates;
	TSharedPtr<FCPURangeCandidate> Selected;
	/** The last state picked, kept across cels when the next cel's states include it. */
	TWeakObjectPtr<UClass> LastPicked;
	/** Edits not written yet, per state class. */
	TMap<TWeakObjectPtr<UClass>, FCPURange> Pending;
	int32 NumUsingCel = 0;
	FString SharedNote;
	FString Message;

	uint8 DragHandle = CPURangeHandle::None;
	FCPURange DragStartRange;
	FVector DragStartPoint = FVector::ZeroVector;

	TSharedPtr<SComboBox<TSharedPtr<FCPURangeCandidate>>> Combo;
};
