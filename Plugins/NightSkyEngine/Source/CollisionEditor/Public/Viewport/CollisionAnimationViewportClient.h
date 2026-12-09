#pragma once

#include "CoreMinimal.h"
#include "SEditorViewport.h"
#include "AdvancedPreviewScene.h"
#include "SCommonEditorViewportToolbarBase.h"

class UAnimationAsset;
class FCollisionAnimationPreviewScene;
class FCollisionDataEditorToolkit;

// Define the viewport client
class FCollisionAnimationViewportClient : public FEditorViewportClient
{
public:
    FCollisionAnimationViewportClient(const TSharedRef<SEditorViewport>& InEditorViewport, const TSharedRef<FAdvancedPreviewScene>& InPreviewScene);
    virtual void Tick(float DeltaSeconds) override;
    
    virtual ~FCollisionAnimationViewportClient();

    // Madrone change: dragging the CPU attack range box (FCPURangeEditor) with the left mouse button.
    TWeakPtr<FCollisionDataEditorToolkit> Toolkit;
    virtual bool InputKey(const FInputKeyEventArgs& EventArgs) override;
    virtual bool InputAxis(const FInputKeyEventArgs& Args) override;
    virtual void MouseMove(FViewport* InViewport, int32 X, int32 Y) override;
    virtual void CapturedMouseMove(FViewport* InViewport, int32 X, int32 Y) override;
    virtual EMouseCursor::Type GetCursor(FViewport* InViewport, int32 X, int32 Y) override;

    // Madrone change: the side view zooms (mouse wheel, toward the cursor) and pans (right or middle drag), for ranges of
    // moves that reach far or high (a launched opponent). Home or F, or ResetView, puts the default view back.
    void ResetView();
    /** Sets the view: Distance from the battle plane (720 by default), looking at Center (X, height; 0, 175 by default). */
    void SetView(float Distance, FVector2D Center);
    bool IsDefaultView() const { return ViewDistance == DefaultViewDistance && ViewCenter == DefaultViewCenter; }

    /*FRenderTarget* GetRenderTarget() { return Viewport->GetRenderTargetTexture(); }
    FSceneInterface* GetScene() const { return (FSceneInterface*)(GetWorld()->Scene); }*/

private:

    FAdvancedPreviewScene* AdvancedPreviewScene;

    // Madrone change
    static constexpr float DefaultViewDistance = 720.f;
    static constexpr float MinViewDistance = 150.f;
    static constexpr float MaxViewDistance = 8000.f;
    inline static const FVector2D DefaultViewCenter = FVector2D(0, 175);
    float ViewDistance = DefaultViewDistance;
    FVector2D ViewCenter = DefaultViewCenter;
    bool bPanning = false;
    FVector2D PanGrab = FVector2D::ZeroVector;
    void ApplyView();
    void Zoom(FViewport* InViewport, bool bIn);
    void PanTo(FViewport* InViewport, int32 X, int32 Y);
    bool MouseOnBattlePlane(FViewport* InViewport, int32 X, int32 Y, FVector& OutPoint, float& OutTolerance);
    TSharedPtr<class FCPURangeEditor> GetRangeEditor() const;
};