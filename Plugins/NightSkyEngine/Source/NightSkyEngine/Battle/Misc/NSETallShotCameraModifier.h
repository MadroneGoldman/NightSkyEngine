// Madrone change: the tall shot's foreground clearing (FScreenData::HoldTallShot, ANightSkyGameState::UpdateCamera).

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "NSETallShotCameraModifier.generated.h"

/** Cuts away everything nearer to the battle camera than NearClip (cm; 0: off), so scenery between a backed-off camera
 * and the fighters doesn't block the view. Only the local view; nothing in the battle depends on it. */
UCLASS()
class NIGHTSKYENGINE_API UNSETallShotCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	float NearClip = 0.f;

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override
	{
		if (NearClip > 0.f) InOutPOV.PerspectiveNearClipPlane = NearClip;
		return false;
	}
};
