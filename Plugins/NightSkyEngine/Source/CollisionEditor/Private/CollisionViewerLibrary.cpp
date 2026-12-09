// Madrone change: drive the collision viewer from tools.

#include "CollisionViewerLibrary.h"

#include "CollisionDataEditorToolkit.h"
#include "CPURangeEditor.h"
#include "Battle/Script/State.h"
#include "Data/CollisionData.h"
#include "Editor.h"
#include "ImageUtils.h"
#include "Slate/SceneViewport.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Viewport/CollisionAnimationViewport.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(CollisionViewerLibrary)

namespace
{
	FCollisionDataEditorToolkit* FindViewer(UCollisionData* Data);

	TSharedPtr<FCPURangeEditor> FindRange(UCollisionData* Data);
}

namespace
{
	FCollisionDataEditorToolkit* FindViewer(UCollisionData* Data)
	{
		if (!Data || !GEditor) return nullptr;
		UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
		IAssetEditorInstance* Instance = Editors ? Editors->FindEditorForAsset(Data, false) : nullptr;
		if (!Instance || Instance->GetEditorName() != FName("CollisionDataEditor")) return nullptr;
		return static_cast<FCollisionDataEditorToolkit*>(Instance);
	}
}

bool UCollisionViewerLibrary::OpenViewer(UCollisionData* Data, TSubclassOf<APlayerObject> Fighter)
{
	if (!Data || !Fighter || !GEditor) return false;
	GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Data);
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	if (!Viewer) return false;
	// Its viewport only gets a size (and draws) once its tab is on screen.
	Viewer->BringToolkitToFront();
	if (const TSharedPtr<FTabManager> Tabs = Viewer->GetTabManager()) Tabs->TryInvokeTab(FTabId("ViewportTab"));
	Viewer->ShowFighter(Fighter);
	Viewer->ResetView(); // Madrone change: the viewport may have been zoomed by hand; tools take the default view.
	return true;
}

// Madrone change
bool UCollisionViewerLibrary::SetView(UCollisionData* Data, const float Distance, const float CenterX, const float CenterHeight)
{
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	if (!Viewer) return false;
	Viewer->SetView(Distance, FVector2D(CenterX, CenterHeight));
	return true;
}

// Madrone change
bool UCollisionViewerLibrary::ResetView(UCollisionData* Data)
{
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	if (!Viewer) return false;
	Viewer->ResetView();
	return true;
}

bool UCollisionViewerLibrary::ShowCel(UCollisionData* Data, const FGameplayTag Cel)
{
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	return Viewer && Viewer->ShowCel(Cel);
}

bool UCollisionViewerLibrary::SaveShot(UCollisionData* Data, const FString& PngPath, const bool bWithBoxes)
{
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	const TSharedPtr<SCollisionAnimationViewport> Widget = Viewer ? Viewer->GetViewportWidget() : nullptr;
	const TSharedPtr<FSceneViewport> Viewport = Widget ? Widget->GetSceneViewport() : nullptr;
	if (!Viewport)
	{
		UE_LOG(LogTemp, Warning, TEXT("Collision viewer SaveShot: %s"), !Viewer ? TEXT("the viewer isn't open") : !Widget ? TEXT("no viewport widget") : TEXT("the viewport isn't made yet (its tab hasn't been shown)"));
		return false;
	}
	if (const TSharedPtr<FEditorViewportClient> Client = Widget->GetViewportClient()) Client->Invalidate();
	if (bWithBoxes) Viewer->RedrawBoxes();
	else Viewer->ClearBoxes();
	Viewport->Draw(false);
	FlushRenderingCommands();
	TArray<FColor> Pixels;
	const FIntPoint Size = Viewport->GetSizeXY();
	if (Size.X <= 0 || Size.Y <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Collision viewer SaveShot: the viewport has no size (%d x %d): is its tab visible?"), Size.X, Size.Y);
		return false;
	}
	if (!Viewport->ReadPixels(Pixels) || Pixels.Num() != Size.X * Size.Y)
	{
		UE_LOG(LogTemp, Warning, TEXT("Collision viewer SaveShot: couldn't read the viewport's pixels (%d of %d)"), Pixels.Num(), Size.X * Size.Y);
		return false;
	}
	for (FColor& Pixel : Pixels) Pixel.A = 255;
	return FImageUtils::SaveImageByExtension(*PngPath, FImageView(Pixels.GetData(), Size.X, Size.Y));
}

bool UCollisionViewerLibrary::SetPictureLook(UCollisionData* Data, const bool bOn)
{
	FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
	if (!Viewer) return false;
	Viewer->SetPictureLook(bOn);
	return true;
}

void UCollisionViewerLibrary::CloseViewer(UCollisionData* Data)
{
	if (Data && GEditor) GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->CloseAllEditorsForAsset(Data);
}


// Madrone change: the CPU attack range panel.

namespace
{
	TSharedPtr<FCPURangeEditor> FindRange(UCollisionData* Data)
	{
		const FCollisionDataEditorToolkit* Viewer = FindViewer(Data);
		return Viewer ? Viewer->GetCPURangeEditor() : nullptr;
	}
}

bool UCollisionViewerLibrary::ShowCPURange(UCollisionData* Data, const bool bShow, const bool bListAllStates)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return false;
	Range->SetShown(bShow);
	Range->SetListAllStates(bListAllStates);
	return true;
}

TArray<FString> UCollisionViewerLibrary::GetCPURangeStates(UCollisionData* Data)
{
	TArray<FString> Labels;
	if (const TSharedPtr<FCPURangeEditor> Range = FindRange(Data))
	{
		for (const TSharedPtr<FCPURangeCandidate>& Candidate : Range->GetCandidates()) Labels.Add(Candidate->Label);
	}
	return Labels;
}

bool UCollisionViewerLibrary::SelectCPURangeState(UCollisionData* Data, const int32 Index)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	return Range && Range->SelectCandidate(Index);
}

TArray<int32> UCollisionViewerLibrary::GetCPURange(UCollisionData* Data)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range || !Range->GetSelectedState()) return {};
	const FCPURange R = Range->GetRange();
	return {R.XBegin, R.XEnd, R.YBegin, R.YEnd};
}

bool UCollisionViewerLibrary::SetCPURange(UCollisionData* Data, const int32 XBegin, const int32 XEnd, const int32 YBegin, const int32 YEnd)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range || !Range->GetSelectedState()) return false;
	Range->SetPending({XBegin, XEnd, YBegin, YEnd});
	return true;
}

bool UCollisionViewerLibrary::DragCPURange(UCollisionData* Data, const FVector From, const FVector To, const float Tolerance)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return false;
	const uint8 Handle = Range->HitTest(From, Tolerance);
	if (!Handle) return false;
	Range->BeginDrag(Handle, From);
	Range->DragTo(To, false);
	Range->EndDrag();
	return true;
}

FString UCollisionViewerLibrary::ApplyCPURange(UCollisionData* Data)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return TEXT("The viewer isn't open.");
	FString Message;
	Range->Apply(Message);
	return Message;
}

FString UCollisionViewerLibrary::FitCPURangeToHitboxes(UCollisionData* Data)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return TEXT("The viewer isn't open.");
	FString Message;
	Range->FitToHitboxes(Message);
	return Message;
}

void UCollisionViewerLibrary::RevertCPURange(UCollisionData* Data)
{
	if (const TSharedPtr<FCPURangeEditor> Range = FindRange(Data)) Range->Revert();
}

TArray<FString> UCollisionViewerLibrary::GetStateTags(const TSubclassOf<UState> StateClass)
{
	TArray<FString> Tags;
	for (const FGameplayTag& Tag : FCPURangeEditor::TagsOfState(StateClass)) Tags.Add(Tag.ToString());
	Tags.Sort();
	return Tags;
}

FString UCollisionViewerLibrary::CopyCPURange(UCollisionData* Data)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return TEXT("The viewer isn't open.");
	FString Message;
	Range->CopyRange(Message);
	return Message;
}

FString UCollisionViewerLibrary::PasteCPURange(UCollisionData* Data)
{
	const TSharedPtr<FCPURangeEditor> Range = FindRange(Data);
	if (!Range) return TEXT("The viewer isn't open.");
	FString Message;
	Range->PasteRange(Message);
	return Message;
}
