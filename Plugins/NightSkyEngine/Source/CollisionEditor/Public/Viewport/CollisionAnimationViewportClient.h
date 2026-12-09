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

    /*FRenderTarget* GetRenderTarget() { return Viewport->GetRenderTargetTexture(); }
    FSceneInterface* GetScene() const { return (FSceneInterface*)(GetWorld()->Scene); }*/

private:

    FAdvancedPreviewScene* AdvancedPreviewScene;

    // Madrone change
    bool MouseOnBattlePlane(FViewport* InViewport, int32 X, int32 Y, FVector& OutPoint, float& OutTolerance);
    TSharedPtr<class FCPURangeEditor> GetRangeEditor() const;
};