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

    // Madrone change: the default view, moved by zooming (wheel) and panning (right or middle drag); Home or F puts it back.
    ApplyView();
}

// Madrone change
void FCollisionAnimationViewportClient::ApplyView()
{
    SetViewLocation(FVector(ViewCenter.X, ViewDistance, ViewCenter.Y));
    SetViewRotation(FRotator(0, -90, 0));
    ViewFOV = 54;
    if (const TSharedPtr<FCPURangeEditor> Range = GetRangeEditor()) Range->SetViewScale(ViewDistance / DefaultViewDistance);
}

// Madrone change
void FCollisionAnimationViewportClient::ResetView()
{
    ViewDistance = DefaultViewDistance;
    ViewCenter = DefaultViewCenter;
    bPanning = false;
    ApplyView();
    Invalidate();
}

// Madrone change
void FCollisionAnimationViewportClient::SetView(const float Distance, const FVector2D Center)
{
    ViewDistance = FMath::Clamp(Distance, MinViewDistance, MaxViewDistance);
    ViewCenter = Center;
    ApplyView();
    Invalidate();
}

// Madrone change
void FCollisionAnimationViewportClient::Zoom(FViewport* InViewport, const bool bIn)
{
    const float OldDistance = ViewDistance;
    ViewDistance = FMath::Clamp(ViewDistance * (bIn ? 1.f / 1.2f : 1.2f), MinViewDistance, MaxViewDistance);
    // Toward the cursor: the point under it stays under it.
    FVector Point;
    float Tolerance;
    if (InViewport && MouseOnBattlePlane(InViewport, InViewport->GetMouseX(), InViewport->GetMouseY(), Point, Tolerance))
    {
        const FVector2D Under(Point.X, Point.Z);
        ViewCenter = Under - (Under - ViewCenter) * (ViewDistance / OldDistance);
    }
    ApplyView();
    Invalidate();
}

// Madrone change
void FCollisionAnimationViewportClient::PanTo(FViewport* InViewport, const int32 X, const int32 Y)
{
    FVector Point;
    float Tolerance;
    if (!MouseOnBattlePlane(InViewport, X, Y, Point, Tolerance)) return;
    // Keep the grabbed point under the cursor.
    ViewCenter -= FVector2D(Point.X, Point.Z) - PanGrab;
    ApplyView();
    Invalidate();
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
    // Madrone change: zoom, pan and reset of the fixed side view.
    if (EventArgs.Key == EKeys::MouseScrollUp || EventArgs.Key == EKeys::MouseScrollDown)
    {
        if (EventArgs.Event == IE_Pressed) Zoom(EventArgs.Viewport, EventArgs.Key == EKeys::MouseScrollUp);
        return true;
    }
    if ((EventArgs.Key == EKeys::Home || EventArgs.Key == EKeys::F) && EventArgs.Event == IE_Pressed)
    {
        ResetView();
        return true;
    }
    if (EventArgs.Key == EKeys::RightMouseButton || EventArgs.Key == EKeys::MiddleMouseButton)
    {
        if (EventArgs.Event == IE_Pressed)
        {
            FVector Point;
            float Tolerance;
            if (MouseOnBattlePlane(EventArgs.Viewport, EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY(), Point, Tolerance))
            {
                PanGrab = FVector2D(Point.X, Point.Z);
                bPanning = true;
            }
        }
        else if (EventArgs.Event == IE_Released)
        {
            bPanning = false;
        }
        return true;
    }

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
    if (bPanning)
    {
        if (Args.Key == EKeys::MouseX || Args.Key == EKeys::MouseY) PanTo(Args.Viewport, Args.Viewport->GetMouseX(), Args.Viewport->GetMouseY());
        return true;
    }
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
    if (bPanning)
    {
        PanTo(InViewport, X, Y);
        return;
    }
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
    if (bPanning || (Range && Range->IsDragging()))
    {
        MouseMove(InViewport, X, Y);
        return;
    }
    FEditorViewportClient::CapturedMouseMove(InViewport, X, Y);
}

EMouseCursor::Type FCollisionAnimationViewportClient::GetCursor(FViewport* InViewport, const int32 X, const int32 Y)
{
    if (bPanning) return EMouseCursor::GrabHandClosed;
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
