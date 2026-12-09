// Madrone change: a visual editor for a state's CPU attack range in the collision viewer.

#include "CPURangeEditor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Battle/Misc/Globals.h"
#include "Battle/Objects/PlayerObject.h"
#include "Battle/Script/State.h"
#include "Data/CollisionData.h"
#include "Data/StateData.h"
#include "DrawDebugHelpers.h"
#include "EdGraph/EdGraph.h"
#include "HAL/PlatformApplicationMisc.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "ScopedTransaction.h"
#include "UObject/UObjectHash.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "NightSkyCollisionEditor"

namespace
{
	const FColor RangeColor(255, 220, 0);
	const FColor EditedColor(255, 150, 0);
	// Drags snap to this many battle units (a little under half a cm); Shift drags in single units.
	constexpr int32 DragSnap = 1000;

	void AddTagsFromText(const FString& Text, TSet<FGameplayTag>& Out)
	{
		static const FString Key = TEXT("TagName=\"");
		int32 From = 0;
		while (true)
		{
			const int32 At = Text.Find(Key, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE) return;
			const int32 Start = At + Key.Len();
			const int32 End = Text.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
			if (End == INDEX_NONE) return;
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Text.Mid(Start, End - Start)), false);
			if (Tag.IsValid()) Out.Add(Tag);
			From = End + 1;
		}
	}

	int32 Snap(const double Value, const bool bFine)
	{
		return bFine ? FMath::RoundToInt32(Value) : FMath::RoundToInt32(Value / DragSnap) * DragSnap;
	}

	FString ClassLabel(const UClass* Class)
	{
		FString Name = Class->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}
}

TSet<FGameplayTag> FCPURangeEditor::TagsOfState(const UClass* StateClass)
{
	TSet<FGameplayTag> Tags;
	if (!StateClass) return Tags;
	// Cels are set by tag pins in the graphs (Set Cel Name, the state macros), in the state or a parent state Blueprint.
	for (const UClass* Class = StateClass; Class && Class != UState::StaticClass(); Class = Class->GetSuperClass())
	{
		const UBlueprint* Blueprint = UBlueprint::GetBlueprintFromClass(Class);
		if (!Blueprint) continue;
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (const UEdGraph* Graph : Graphs)
		{
			if (!Graph) continue;
			for (const UEdGraphNode* Node : Graph->Nodes)
			{
				if (!Node) continue;
				for (const UEdGraphPin* Pin : Node->Pins)
				{
					if (Pin && Pin->LinkedTo.IsEmpty() && Pin->DefaultValue.Contains(TEXT("TagName=")))
					{
						AddTagsFromText(Pin->DefaultValue, Tags);
					}
				}
			}
		}
	}
	// And by tag properties on the state (C++ states, or a Blueprint variable holding the cel).
	if (const UObject* Defaults = StateClass->GetDefaultObject())
	{
		for (TFieldIterator<FStructProperty> It(StateClass); It; ++It)
		{
			if (It->Struct != FGameplayTag::StaticStruct()) continue;
			const FGameplayTag* Tag = It->ContainerPtrToValuePtr<FGameplayTag>(Defaults);
			if (Tag && Tag->IsValid()) Tags.Add(*Tag);
		}
	}
	return Tags;
}

FCPURange FCPURangeEditor::ReadRange(const UState* State)
{
	FCPURange Range;
	if (!State) return Range;
	Range.XBegin = State->CPUData.AttackXBeginRange;
	Range.XEnd = State->CPUData.AttackXEndRange;
	Range.YBegin = State->CPUData.AttackYBeginRange;
	Range.YEnd = State->CPUData.AttackYEndRange;
	return Range;
}

void FCPURangeEditor::SetPlayer(APlayerObject* InPlayer)
{
	Player = InPlayer;
}

void FCPURangeEditor::SetContext(const UClass* FighterClass, UCollisionData* InData, const FGameplayTag InCel)
{
	Fighter = FighterClass;
	Data = InData;
	Cel = InCel;
	RebuildCandidates();
}

void FCPURangeEditor::SetListAllStates(const bool bOn)
{
	bListAllStates = bOn;
	RebuildCandidates();
}

void FCPURangeEditor::RebuildCandidates()
{
	Candidates.Reset();
	Selected.Reset();
	NumUsingCel = 0;
	Message.Reset();

	const APlayerObject* Defaults = Fighter ? Cast<APlayerObject>(Fighter->GetDefaultObject()) : nullptr;
	if (Defaults)
	{
		TArray<TPair<FString, const UStateData*>> Lists;
		Lists.Add({TEXT("States"), Defaults->CharaStateData});
		Lists.Add({TEXT("Object States"), Defaults->ObjectStateData});
		for (const auto& Sub : Defaults->SubStateData) Lists.Add({Sub.Key.ToString(), Sub.Value});

		TSet<const UClass*> Seen;
		for (const auto& [Source, List] : Lists)
		{
			if (!List) continue;
			for (const TSubclassOf<UState>& StateClass : List->StateArray)
			{
				if (!StateClass || Seen.Contains(StateClass.Get())) continue;
				Seen.Add(StateClass.Get());
				const bool bUses = Cel.IsValid() && TagsOfState(StateClass).Contains(Cel);
				if (!bUses && !bListAllStates) continue;

				const TSharedPtr<FCPURangeCandidate> Candidate = MakeShared<FCPURangeCandidate>();
				Candidate->Class = StateClass;
				Candidate->Source = Source;
				Candidate->bUsesCel = bUses;
				const UState* State = StateClass.GetDefaultObject();
				Candidate->Label = FString::Printf(TEXT("%s%s  (%s, %s)"), bUses && bListAllStates ? TEXT("* ") : TEXT(""),
				                                   *State->GetDisplayName().ToString(), *ClassLabel(StateClass), *Source);
				Candidates.Add(Candidate);
				if (bUses) ++NumUsingCel;
			}
		}
		// States that use the cel first.
		Candidates.StableSort([](const TSharedPtr<FCPURangeCandidate>& A, const TSharedPtr<FCPURangeCandidate>& B)
		{
			return A->bUsesCel && !B->bUsesCel;
		});
	}

	for (const TSharedPtr<FCPURangeCandidate>& Candidate : Candidates)
	{
		if (LastPicked.IsValid() && Candidate->Class.Get() == LastPicked.Get())
		{
			Selected = Candidate;
			break;
		}
	}
	if (!Selected && !Candidates.IsEmpty() && Candidates[0]->bUsesCel) Selected = Candidates[0];

	if (Combo.IsValid())
	{
		Combo->RefreshOptions();
		Combo->SetSelectedItem(Selected);
	}
	UpdateSharedNote();
}

bool FCPURangeEditor::SelectCandidate(const int32 Index)
{
	if (!Candidates.IsValidIndex(Index)) return false;
	Selected = Candidates[Index];
	LastPicked = Selected->Class.Get();
	if (Combo.IsValid()) Combo->SetSelectedItem(Selected);
	Message.Reset();
	UpdateSharedNote();
	return true;
}

TSubclassOf<UState> FCPURangeEditor::GetSelectedState() const
{
	return Selected.IsValid() ? Selected->Class : nullptr;
}

void FCPURangeEditor::UpdateSharedNote()
{
	SharedNote.Reset();
	const UClass* StateClass = GetSelectedState();
	if (!StateClass) return;

	// A state can be in several fighters' lists (the Manny states are): an edit changes it for all of them.
	const APlayerObject* Defaults = Fighter ? Cast<APlayerObject>(Fighter->GetDefaultObject()) : nullptr;
	TArray<FString> Others;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> Assets;
	Registry.GetAssetsByClass(UStateData::StaticClass()->GetClassPathName(), Assets, true);
	for (const FAssetData& Asset : Assets)
	{
		const UStateData* List = Cast<UStateData>(Asset.GetAsset());
		if (!List || (Defaults && (List == Defaults->CharaStateData || List == Defaults->ObjectStateData))) continue;
		bool bOwnSub = false;
		if (Defaults) for (const auto& Sub : Defaults->SubStateData) bOwnSub |= Sub.Value == List;
		if (bOwnSub) continue;
		if (List->StateArray.Contains(StateClass)) Others.Add(Asset.AssetName.ToString());
	}
	if (!Others.IsEmpty())
	{
		SharedNote = FString::Printf(TEXT("Shared: also in %s. Updating it changes the CPU range for those fighters too."),
		                             *FString::Join(Others, TEXT(", ")));
	}
	if (!UBlueprint::GetBlueprintFromClass(StateClass))
	{
		SharedNote += SharedNote.IsEmpty() ? TEXT("") : TEXT("\n");
		SharedNote += TEXT("A C++ state: its range is set in code, so it can be shown but not updated here.");
	}
}

FCPURange FCPURangeEditor::GetSavedRange() const
{
	const UClass* StateClass = GetSelectedState();
	return StateClass ? ReadRange(GetDefault<UState>(StateClass)) : FCPURange();
}

FCPURange FCPURangeEditor::GetRange() const
{
	if (const UClass* StateClass = GetSelectedState())
	{
		if (const FCPURange* Edit = Pending.Find(const_cast<UClass*>(StateClass))) return *Edit;
	}
	return GetSavedRange();
}

void FCPURangeEditor::SetPending(const FCPURange& Range)
{
	UClass* StateClass = GetSelectedState();
	if (!StateClass) return;
	if (Range == GetSavedRange()) Pending.Remove(StateClass);
	else Pending.Add(StateClass, Range);
	Message.Reset();
}

bool FCPURangeEditor::IsEdited() const
{
	const UClass* StateClass = GetSelectedState();
	return StateClass && Pending.Contains(const_cast<UClass*>(StateClass));
}

void FCPURangeEditor::Revert()
{
	if (UClass* StateClass = GetSelectedState()) Pending.Remove(StateClass);
	Message = TEXT("Reverted to the state's saved range.");
}

bool FCPURangeEditor::Apply(FString& OutMessage)
{
	UClass* StateClass = GetSelectedState();
	if (!StateClass)
	{
		OutMessage = TEXT("No state picked.");
		return false;
	}
	if (!UBlueprint::GetBlueprintFromClass(StateClass))
	{
		OutMessage = TEXT("A C++ state: change its range in code.");
		return false;
	}
	const FCPURange Old = GetSavedRange();
	const FCPURange New = GetRange();
	if (Old == New)
	{
		OutMessage = TEXT("Nothing to update.");
		return false;
	}

	FScopedTransaction Transaction(LOCTEXT("UpdateCPURange", "Update CPU Attack Range"));
	FProperty* Property = FindFProperty<FProperty>(UState::StaticClass(), GET_MEMBER_NAME_CHECKED(UState, CPUData));
	auto Write = [&](UState* State)
	{
		State->Modify();
		if (Property) State->PreEditChange(Property);
		State->CPUData.AttackXBeginRange = New.XBegin;
		State->CPUData.AttackXEndRange = New.XEnd;
		State->CPUData.AttackYBeginRange = New.YBegin;
		State->CPUData.AttackYEndRange = New.YEnd;
		if (Property)
		{
			FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
			State->PostEditChangeProperty(Event);
		}
		State->MarkPackageDirty();
	};
	Write(StateClass->GetDefaultObject<UState>());

	// Child state Blueprints that kept the parent's range follow it, as they would after an edit in Class Defaults.
	TArray<FString> Children;
	TArray<UClass*> Derived;
	GetDerivedClasses(StateClass, Derived, true);
	for (UClass* Child : Derived)
	{
		if (Child->HasAnyClassFlags(CLASS_NewerVersionExists | CLASS_Deprecated)) continue;
		if (Child->GetName().StartsWith(TEXT("SKEL_")) || Child->GetName().StartsWith(TEXT("REINST_"))) continue;
		UState* ChildDefaults = Child->GetDefaultObject<UState>();
		if (ReadRange(ChildDefaults) != Old) continue;
		Write(ChildDefaults);
		Children.Add(ClassLabel(Child));
	}

	Pending.Remove(StateClass);
	OutMessage = FString::Printf(TEXT("Updated %s%s. Save it to keep the change."), *ClassLabel(StateClass),
	                             Children.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (and %s)"), *FString::Join(Children, TEXT(", "))));
	return true;
}

FString FCPURangeEditor::RangeToText(const FCPURange& R)
{
	return FString::Printf(TEXT("(AttackXBeginRange=%d,AttackXEndRange=%d,AttackYBeginRange=%d,AttackYEndRange=%d)"),
	                       R.XBegin, R.XEnd, R.YBegin, R.YEnd);
}

bool FCPURangeEditor::RangeFromText(const FString& Text, FCPURange& Out)
{
	FCPURange R;
	if (!FParse::Value(*Text, TEXT("AttackXBeginRange="), R.XBegin) || !FParse::Value(*Text, TEXT("AttackXEndRange="), R.XEnd)
		|| !FParse::Value(*Text, TEXT("AttackYBeginRange="), R.YBegin) || !FParse::Value(*Text, TEXT("AttackYEndRange="), R.YEnd))
	{
		return false;
	}
	Out = R;
	return true;
}

bool FCPURangeEditor::CopyRange(FString& OutMessage) const
{
	const UClass* StateClass = GetSelectedState();
	if (!StateClass)
	{
		OutMessage = TEXT("No state picked.");
		return false;
	}
	FPlatformApplicationMisc::ClipboardCopy(*RangeToText(GetRange()));
	OutMessage = FString::Printf(TEXT("Copied %s's range%s. Pick another state and Paste Range."), *ClassLabel(StateClass),
	                             IsEdited() ? TEXT(" (with its edit)") : TEXT(""));
	return true;
}

bool FCPURangeEditor::PasteRange(FString& OutMessage)
{
	const UClass* StateClass = GetSelectedState();
	if (!StateClass)
	{
		OutMessage = TEXT("No state picked.");
		return false;
	}
	FString Text;
	FPlatformApplicationMisc::ClipboardPaste(Text);
	FCPURange Range;
	if (!RangeFromText(Text, Range))
	{
		OutMessage = TEXT("The clipboard holds no attack range (Copy Range, or Copy on a state's CPU Data).");
		return false;
	}
	SetPending(Range);
	OutMessage = FString::Printf(TEXT("Pasted onto %s. Update State to keep it."), *ClassLabel(StateClass));
	return true;
}

bool FCPURangeEditor::FitToHitboxes(FString& OutMessage)
{
	const UClass* StateClass = GetSelectedState();
	UCollisionData* CollisionData = Data.Get();
	const APlayerObject* Defaults = Fighter ? Cast<APlayerObject>(Fighter->GetDefaultObject()) : nullptr;
	if (!StateClass || !CollisionData || !Defaults)
	{
		OutMessage = TEXT("Pick a fighter and a state first.");
		return false;
	}
	const TSet<FGameplayTag> Tags = TagsOfState(StateClass);
	bool bAny = false;
	int32 Left = 0, Right = 0, Bottom = 0, Top = 0;
	int32 NumCels = 0;
	// How tall the opponent is: this fighter standing in for it, by its push box or its hurtboxes in these cels.
	int32 BodyTop = Defaults->StandPushHeight;
	for (const FCollisionStruct& Frame : CollisionData->CollisionFrames)
	{
		if (!Tags.Contains(Frame.CelName)) continue;
		bool bCounted = false;
		for (const FCollisionBox& Box : Frame.Boxes)
		{
			if (Box.Type == BOX_Hurt) BodyTop = FMath::Max(BodyTop, Box.PosY + Box.SizeY / 2);
			if (Box.Type != BOX_Hit) continue;
			const int32 L = Box.PosX - Box.SizeX / 2, R = Box.PosX + Box.SizeX / 2;
			const int32 B = Box.PosY - Box.SizeY / 2, T = Box.PosY + Box.SizeY / 2;
			Left = bAny ? FMath::Min(Left, L) : L;
			Right = bAny ? FMath::Max(Right, R) : R;
			Bottom = bAny ? FMath::Min(Bottom, B) : B;
			Top = bAny ? FMath::Max(Top, T) : T;
			bAny = true;
			if (!bCounted) ++NumCels, bCounted = true;
		}
	}
	if (!bAny)
	{
		OutMessage = TEXT("None of this state's cels has a hitbox in this collision data.");
		return false;
	}
	// The range holds the opponent's origin (its feet, the middle of its body): pad the hitboxes by a standing body.
	const int32 HalfWidth = Defaults->StandPushWidth / 2;
	const int32 Height = BodyTop;
	FCPURange Range;
	Range.XBegin = Snap(Left - HalfWidth, false);
	Range.XEnd = Snap(Right + HalfWidth, false);
	Range.YBegin = Snap(Bottom - Height, false);
	Range.YEnd = Snap(Top, false);
	SetPending(Range);
	OutMessage = FString::Printf(TEXT("Fitted to the hitboxes of %d cel(s), padded by a standing body (%.0f cm tall). Update State to keep it."), NumCels, Height / COORD_SCALE);
	return true;
}

bool FCPURangeEditor::IsActive() const
{
	return bShow && GetSelectedState() && Player.IsValid();
}

void FCPURangeEditor::Draw(UWorld* World) const
{
	if (!World || !IsActive()) return;
	const APlayerObject* Fighter_ = Player.Get();
	const FCPURange R = GetRange();
	const float Sign = Fighter_->Direction == DIR_Right ? 1.f : -1.f;
	const float X1 = (Fighter_->PosX + Sign * R.XBegin) / COORD_SCALE;
	const float X2 = (Fighter_->PosX + Sign * R.XEnd) / COORD_SCALE;
	const float Z1 = (Fighter_->PosY + R.YBegin) / COORD_SCALE;
	const float Z2 = (Fighter_->PosY + R.YEnd) / COORD_SCALE;
	const FVector Corners[4] = {{X1, 0, Z1}, {X2, 0, Z1}, {X2, 0, Z2}, {X1, 0, Z2}};
	const FColor Color = IsEdited() ? EditedColor : RangeColor;
	for (int32 i = 0; i < 4; ++i)
	{
		// One frame, as ABattleObject::CollisionView draws the boxes (the preview world only clears that batcher).
		DrawDebugLine(World, Corners[i], Corners[(i + 1) % 4], Color, false, 0.f, 255, 2.f * ViewScale);
		DrawDebugPoint(World, Corners[i], 8.f, Color, false, 0.f, 255);
	}
	FString Label = FString::Printf(TEXT("CPU: %s%s"), *GetDefault<UState>(GetSelectedState())->GetDisplayName().ToString(),
	                                IsEdited() ? TEXT(" (edited)") : TEXT(""));
	DrawDebugString(World, FVector(FMath::Min(X1, X2), 0, FMath::Max(Z1, Z2)), Label, nullptr, Color, 0.f, true);
}

uint8 FCPURangeEditor::HitTest(const FVector& P, const float Tolerance) const
{
	if (!IsActive()) return CPURangeHandle::None;
	const APlayerObject* Fighter_ = Player.Get();
	const FCPURange R = GetRange();
	const float Sign = Fighter_->Direction == DIR_Right ? 1.f : -1.f;
	const float XB = (Fighter_->PosX + Sign * R.XBegin) / COORD_SCALE;
	const float XE = (Fighter_->PosX + Sign * R.XEnd) / COORD_SCALE;
	const float ZB = (Fighter_->PosY + R.YBegin) / COORD_SCALE;
	const float ZE = (Fighter_->PosY + R.YEnd) / COORD_SCALE;
	const float MinX = FMath::Min(XB, XE), MaxX = FMath::Max(XB, XE);
	const float MinZ = FMath::Min(ZB, ZE), MaxZ = FMath::Max(ZB, ZE);
	const bool bInX = P.X >= MinX - Tolerance && P.X <= MaxX + Tolerance;
	const bool bInZ = P.Z >= MinZ - Tolerance && P.Z <= MaxZ + Tolerance;
	uint8 Handle = CPURangeHandle::None;
	if (bInZ)
	{
		// The nearer edge wins when the box is thinner than the tolerance.
		const float DB = FMath::Abs(P.X - XB), DE = FMath::Abs(P.X - XE);
		if (DB <= Tolerance && DB <= DE) Handle |= CPURangeHandle::XBegin;
		else if (DE <= Tolerance) Handle |= CPURangeHandle::XEnd;
	}
	if (bInX)
	{
		const float DB = FMath::Abs(P.Z - ZB), DE = FMath::Abs(P.Z - ZE);
		if (DB <= Tolerance && DB <= DE) Handle |= CPURangeHandle::YBegin;
		else if (DE <= Tolerance) Handle |= CPURangeHandle::YEnd;
	}
	if (Handle == CPURangeHandle::None && P.X > MinX && P.X < MaxX && P.Z > MinZ && P.Z < MaxZ) Handle = CPURangeHandle::Move;
	return Handle;
}

void FCPURangeEditor::BeginDrag(const uint8 Handle, const FVector& WorldPoint)
{
	DragHandle = Handle;
	DragStartRange = GetRange();
	DragStartPoint = WorldPoint;
	if (UClass* StateClass = GetSelectedState()) LastPicked = StateClass;
}

void FCPURangeEditor::DragTo(const FVector& P, const bool bFine)
{
	if (!IsDragging() || !Player.IsValid()) return;
	const APlayerObject* Fighter_ = Player.Get();
	const double Sign = Fighter_->Direction == DIR_Right ? 1.0 : -1.0;
	FCPURange R = DragStartRange;
	if (DragHandle & CPURangeHandle::Move)
	{
		const int32 DX = Snap((P.X - DragStartPoint.X) * COORD_SCALE * Sign, bFine);
		const int32 DY = Snap((P.Z - DragStartPoint.Z) * COORD_SCALE, bFine);
		R.XBegin += DX;
		R.XEnd += DX;
		R.YBegin += DY;
		R.YEnd += DY;
	}
	else
	{
		const int32 FieldX = Snap((P.X * COORD_SCALE - Fighter_->PosX) * Sign, bFine);
		const int32 FieldY = Snap(P.Z * COORD_SCALE - Fighter_->PosY, bFine);
		if (DragHandle & CPURangeHandle::XBegin) R.XBegin = FieldX;
		if (DragHandle & CPURangeHandle::XEnd) R.XEnd = FieldX;
		if (DragHandle & CPURangeHandle::YBegin) R.YBegin = FieldY;
		if (DragHandle & CPURangeHandle::YEnd) R.YEnd = FieldY;
	}
	SetPending(R);
}

FString FCPURangeEditor::DescribeRange(const FCPURange& R) const
{
	return FString::Printf(TEXT("%.0f to %.0f cm ahead, %.0f to %.0f cm up"), R.XBegin / COORD_SCALE, R.XEnd / COORD_SCALE,
	                       R.YBegin / COORD_SCALE, R.YEnd / COORD_SCALE);
}

TSharedRef<SWidget> FCPURangeEditor::MakeWidget()
{
	auto Field = [this](const FText& Name, int32 FCPURange::* Member)
	{
		return SNew(SNumericEntryBox<int32>)
			.AllowSpin(true)
			.MinSliderValue(-2000000)
			.MaxSliderValue(2000000)
			.Delta(DragSnap)
			.IsEnabled_Lambda([this] { return GetSelectedState() != nullptr; })
			.Value_Lambda([this, Member]() -> TOptional<int32>
			{
				if (!GetSelectedState()) return TOptional<int32>();
				return GetRange().*Member;
			})
			.OnValueChanged_Lambda([this, Member](const int32 Value)
			{
				FCPURange R = GetRange();
				R.*Member = Value;
				SetPending(R);
			})
			.OnValueCommitted_Lambda([this, Member](const int32 Value, ETextCommit::Type)
			{
				FCPURange R = GetRange();
				R.*Member = Value;
				SetPending(R);
			})
			.ToolTipText(Name);
	};

	auto Label = [](const FText& Text)
	{
		return SNew(STextBlock).Text(Text).Margin(FMargin(0, 0, 6, 0));
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SCheckBox)
			.ToolTipText(LOCTEXT("CPURangeShowTip", "Draws the picked state's CPU attack range in yellow: where the opponent's origin (its feet, the middle of its body) has to be for the CPU to pick the move. Drag its edges, corners or middle in the viewport (Shift: finer)."))
			.IsChecked_Lambda([this] { return bShow ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](const ECheckBoxState State) { bShow = State == ECheckBoxState::Checked; })
			[
				SNew(STextBlock).Text(LOCTEXT("CPURangeShow", "Show CPU Attack Range"))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text_Lambda([this]
			{
				if (!Fighter) return LOCTEXT("CPURangeNoFighter", "Pick a fighter above.");
				if (!Cel.IsValid()) return LOCTEXT("CPURangeNoCel", "Select a cel.");
				return FText::Format(LOCTEXT("CPURangeCount", "{0} state(s) use {1}"), NumUsingCel, FText::FromString(Cel.ToString()));
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
		[
			SAssignNew(Combo, SComboBox<TSharedPtr<FCPURangeCandidate>>)
			.OptionsSource(&Candidates)
			.InitiallySelectedItem(Selected)
			.OnGenerateWidget_Lambda([](const TSharedPtr<FCPURangeCandidate>& Item)
			{
				return SNew(STextBlock).Text(FText::FromString(Item.IsValid() ? Item->Label : FString()));
			})
			.OnSelectionChanged_Lambda([this](const TSharedPtr<FCPURangeCandidate>& Item, ESelectInfo::Type Info)
			{
				if (Info == ESelectInfo::Direct || !Item.IsValid()) return;
				SelectCandidate(Candidates.IndexOfByKey(Item));
			})
			[
				SNew(STextBlock).Text_Lambda([this]
				{
					if (Selected.IsValid()) return FText::FromString(Selected->Label);
					return Candidates.IsEmpty() ? LOCTEXT("CPURangeNoStates", "No state uses this cel") : LOCTEXT("CPURangePick", "Pick a state");
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SCheckBox)
			.ToolTipText(LOCTEXT("CPURangeAllTip", "Lists every state of the fighter, for a state whose cels the viewer can't find (set from a variable or in C++). States that use the cel are marked *."))
			.IsChecked_Lambda([this] { return bListAllStates ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](const ECheckBoxState State) { SetListAllStates(State == ECheckBoxState::Checked); })
			[
				SNew(STextBlock).Text(LOCTEXT("CPURangeAll", "List All States"))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
		[
			SNew(SGridPanel).FillColumn(1, 1.f)
			+ SGridPanel::Slot(0, 0).VAlign(VAlign_Center)[Label(LOCTEXT("XBegin", "X Begin"))]
			+ SGridPanel::Slot(1, 0).Padding(0, 1)[Field(LOCTEXT("XBeginTip", "Attack X Begin Range: the near edge, ahead of the fighter"), &FCPURange::XBegin)]
			+ SGridPanel::Slot(0, 1).VAlign(VAlign_Center)[Label(LOCTEXT("XEnd", "X End"))]
			+ SGridPanel::Slot(1, 1).Padding(0, 1)[Field(LOCTEXT("XEndTip", "Attack X End Range: the far edge"), &FCPURange::XEnd)]
			+ SGridPanel::Slot(0, 2).VAlign(VAlign_Center)[Label(LOCTEXT("YBegin", "Y Begin"))]
			+ SGridPanel::Slot(1, 2).Padding(0, 1)[Field(LOCTEXT("YBeginTip", "Attack Y Begin Range: the bottom, above the fighter's origin"), &FCPURange::YBegin)]
			+ SGridPanel::Slot(0, 3).VAlign(VAlign_Center)[Label(LOCTEXT("YEnd", "Y End"))]
			+ SGridPanel::Slot(1, 3).Padding(0, 1)[Field(LOCTEXT("YEndTip", "Attack Y End Range: the top"), &FCPURange::YEnd)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text_Lambda([this]
			{
				if (!GetSelectedState()) return FText::GetEmpty();
				FString Text = DescribeRange(GetRange());
				if (IsEdited()) Text += FString::Printf(TEXT("\nSaved: %s"), *DescribeRange(GetSavedRange()));
				return FText::FromString(Text);
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 2, 0)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("CPURangeApply", "Update State"))
				.ToolTipText(LOCTEXT("CPURangeApplyTip", "Writes the box to the state's CPU Data (undoable). Save the state Blueprint to keep it."))
				.IsEnabled_Lambda([this] { return IsEdited(); })
				.OnClicked_Lambda([this] { Apply(Message); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 2, 0)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("CPURangeRevert", "Revert"))
				.IsEnabled_Lambda([this] { return IsEdited(); })
				.OnClicked_Lambda([this] { Revert(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 2, 0)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("CPURangeCopy", "Copy Range"))
				.ToolTipText(LOCTEXT("CPURangeCopyTip", "Copies all four range values (as shown, edits included) to the clipboard."))
				.IsEnabled_Lambda([this] { return GetSelectedState() != nullptr; })
				.OnClicked_Lambda([this] { CopyRange(Message); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 2, 0)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.Text(LOCTEXT("CPURangePaste", "Paste Range"))
				.ToolTipText(LOCTEXT("CPURangePasteTip", "Puts a copied range on the picked state, as an edit: Update State keeps it. A CPU Data copied from a state's details works too (only its range is used)."))
				.IsEnabled_Lambda([this] { return GetSelectedState() != nullptr; })
				.OnClicked_Lambda([this] { PasteRange(Message); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.Text(LOCTEXT("CPURangeFit", "Fit to Hitboxes"))
			.ToolTipText(LOCTEXT("CPURangeFitTip", "Sets the box to where the opponent's origin would touch any hitbox of the state's cels, padded by a standing body (this fighter's Stand Push Width/Height). A starting point to adjust: it doesn't know about startup or movement."))
			.IsEnabled_Lambda([this] { return GetSelectedState() != nullptr; })
			.OnClicked_Lambda([this] { FitToHitboxes(Message); return FReply::Handled(); })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text_Lambda([this]
			{
				FString Text = Message;
				if (!SharedNote.IsEmpty()) Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n")) + SharedNote;
				int32 Others = 0;
				for (const auto& Edit : Pending) Others += Edit.Key.Get() != GetSelectedState().Get();
				if (Others) Text += FString::Printf(TEXT("%s%d other state(s) edited, not updated yet."), Text.IsEmpty() ? TEXT("") : TEXT("\n"), Others);
				return FText::FromString(Text);
			})
		];
}

#undef LOCTEXT_NAMESPACE
