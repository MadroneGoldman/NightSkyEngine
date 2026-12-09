#include "Viewport/CollisionAnimationViewportClient.h"
#include "AdvancedPreviewScene.h"
#include "CollisionDataEditorToolkit.h"
#include "CPURangeEditor.h"
#include "SceneView.h"
#include "UnrealClient.h"

FCollisionAnimationViewportClient::FCollisionAnimationViewportClient(const TSharedRef<SEditorViewport>& InEditorViewport, const TSharedRef<FAdvancedPreviewScene>& InPreviewScene)
    : FEditorViewportClient(nullptr, &InPreviewScene.Get(), StaticCastSharedRef<SEditorViewport>(InEditorViewport))
{
    AdvancedPreviewScene = static_cast<FAdvancedPreviewScene*>(PreviewScene);

    // Set initial viewport properties
    SetRealtime(true);
    DrawHelper.bDrawGrid = false;
    DrawHelper.bDrawPivot = false;
    DrawHelper.AxesLineThickness = 5;
    DrawHelper.PivotSize = 5;

    // Enable screen percentage rendering
    EngineShowFlags.SetScreenPercentage(true);

    // Set perspective as default view mode
    SetViewportType(LVT_Perspective);
    SetViewModes(VMI_Lit, VMI_Lit);
}

void FCollisionAnimationViewportClient::Tick(float DeltaSeconds)
{
    FEditorViewportClient::Tick(DeltaSeconds);

    // Set initial camera position and orientation
    SetViewLocation(FVector(0, 720, 175));
    SetViewRotation(FRotator(0, -90, 0));
    ViewFOV = 54;
}

FCollisionAnimationViewportClient::~FCollisionAnimationViewportClient()
{
    // Clean up code if necessary
}

// Madrone change: the CPU attack range box is dragged on the battle plane (Y = 0) with the left mouse button.

TSharedPtr<FCPURangeEditor> FCollisionAnimationViewportClient::GetRangeEditor() const
{
    const TSharedPtr<FCollisionDataEditorToolkit> Editor = Toolkit.Pin();
    return Editor ? Editor->GetCPURangeEditor() : nullptr;
}

bool FCollisionAnimationViewportClient::MouseOnBattlePlane(FViewport* InViewport, const int32 X, const int32 Y, FVector& OutPoint, float& OutTolerance)
{
    if (!InViewport) return false;
    FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(InViewport, GetScene(), EngineShowFlags).SetRealtimeUpdate(IsRealtime()));
    FSceneView* View = CalcSceneView(&ViewFamily);
    if (!View) return false;
    const FViewportCursorLocation Cursor(View, this, X, Y);
    const FVector Origin = Cursor.GetOrigin();
    const FVector Direction = Cursor.GetDirection();
    if (FMath::IsNearlyZero(Direction.Y)) return false;
    const double T = -Origin.Y / Direction.Y;
    if (T <= 0) return false;
    OutPoint = Origin + Direction * T;
    // About 8 pixels, in world units at the plane's distance.
    const double Height = FMath::Max(1, InViewport->GetSizeXY().Y);
    OutTolerance = 8.0 * 2.0 * T * FMath::Tan(FMath::DegreesToRadians(ViewFOV * 0.5)) / Height;
    return true;
}

bool FCollisionAnimationViewportClient::InputKey(const FInputKeyEventArgs& EventArgs)
{
    const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor();
    if (Range && EventArgs.Key == EKeys::LeftMouseButton)
    {
        if (EventArgs.Event == IE_Pressed && Range->IsActive())
        {
            FVector Point;
            float Tolerance;
            const FIntPoint Mouse(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY());
            if (MouseOnBattlePlane(EventArgs.Viewport, Mouse.X, Mouse.Y, Point, Tolerance))
            {
                if (const uint8 Handle = Range->HitTest(Point, Tolerance))
                {
                    Range->BeginDrag(Handle, Point);
                    return true;
                }
            }
        }
        else if (EventArgs.Event == IE_Released && Range->IsDragging())
        {
            Range->EndDrag();
            return true;
        }
    }
    return FEditorViewportClient::InputKey(EventArgs);
}

bool FCollisionAnimationViewportClient::InputAxis(const FInputKeyEventArgs& Args)
{
    const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor();
    if (Range && Range->IsDragging())
    {
        // The mouse moves the box, not the camera.
        if (Args.Key == EKeys::MouseX || Args.Key == EKeys::MouseY)
        {
            FVector Point;
            float Tolerance;
            if (MouseOnBattlePlane(Args.Viewport, Args.Viewport->GetMouseX(), Args.Viewport->GetMouseY(), Point, Tolerance))
            {
                Range->DragTo(Point, Args.Viewport->KeyState(EKeys::LeftShift) || Args.Viewport->KeyState(EKeys::RightShift));
            }
        }
        return true;
    }
    return FEditorViewportClient::InputAxis(Args);
}

void FCollisionAnimationViewportClient::MouseMove(FViewport* InViewport, const int32 X, const int32 Y)
{
    const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor();
    if (Range && Range->IsDragging())
    {
        FVector Point;
        float Tolerance;
        if (MouseOnBattlePlane(InViewport, X, Y, Point, Tolerance))
        {
            Range->DragTo(Point, InViewport->KeyState(EKeys::LeftShift) || InViewport->KeyState(EKeys::RightShift));
        }
        return;
    }
    FEditorViewportClient::MouseMove(InViewport, X, Y);
}

void FCollisionAnimationViewportClient::CapturedMouseMove(FViewport* InViewport, const int32 X, const int32 Y)
{
    const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor();
    if (Range && Range->IsDragging())
    {
        MouseMove(InViewport, X, Y);
        return;
    }
    FEditorViewportClient::CapturedMouseMove(InViewport, X, Y);
}

EMouseCursor::Type FCollisionAnimationViewportClient::GetCursor(FViewport* InViewport, const int32 X, const int32 Y)
{
    const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor();
    if (Range && Range->IsActive())
    {
        FVector Point;
        float Tolerance;
        if (MouseOnBattlePlane(InViewport, X, Y, Point, Tolerance))
        {
            const uint8 Handle = Range->HitTest(Point, Tolerance);
            const bool bX = Handle & (CPURangeHandle::XBegin | CPURangeHandle::XEnd);
            const bool bY = Handle & (CPURangeHandle::YBegin | CPURangeHandle::YEnd);
            if (Handle & CPURangeHandle::Move) return EMouseCursor::CardinalCross;
            if (bX && bY) return EMouseCursor::CardinalCross;
            if (bX) return EMouseCursor::ResizeLeftRight;
            if (bY) return EMouseCursor::ResizeUpDown;
        }
    }
    return FEditorViewportClient::GetCursor(InViewport, X, Y);
}
