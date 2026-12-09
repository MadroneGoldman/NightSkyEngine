// Madrone change: drive the collision viewer (the CollisionData asset editor) from tools, e.g. to save pictures of cels.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Battle/Objects/PlayerObject.h"
#include "CollisionViewerLibrary.generated.h"

class APlayerObject;
class UCollisionData;
class UState;

/**
 * The collision viewer as a person uses it: open a CollisionData asset, pick the fighter in its dropdown, select a cel in
 * the Cel Browser, and look at the viewport (the fighter posed at that cel, its boxes drawn over it). Give the editor a
 * frame or two after ShowCel before SaveShot: the viewport poses and draws on its own tick.
 */
UCLASS()
class COLLISIONEDITOR_API UCollisionViewerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Opens (or brings up) the viewer for Data with Fighter selected in its dropdown. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool OpenViewer(UCollisionData* Data, TSubclassOf<APlayerObject> Fighter);

	/** Selects the cel named Cel in the open viewer's Cel Browser. False if the viewer isn't open or has no such cel. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool ShowCel(UCollisionData* Data, FGameplayTag Cel);

	/** Saves the open viewer's viewport to a PNG, with the cel's boxes drawn or without them. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool SaveShot(UCollisionData* Data, const FString& PngPath, bool bWithBoxes = true);

	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static void CloseViewer(UCollisionData* Data);

	/** For pictures: hides the floor and sky backdrop and aims the light at the fighter from the camera's side. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool SetPictureLook(UCollisionData* Data, bool bOn);

	/** The viewport's view: Distance from the battle plane (720 by default), looking at CenterX / CenterHeight (0, 175). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool SetView(UCollisionData* Data, float Distance = 720.f, float CenterX = 0.f, float CenterHeight = 175.f);

	/** Back to the default view, as Reset View does (OpenViewer does it too, so pictures always use it). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer")
	static bool ResetView(UCollisionData* Data);

	// The CPU attack range panel (FCPURangeEditor), as the Cel Browser's "CPU Attack Range" section works it.

	/** Shows or hides the yellow CPU attack range box. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static bool ShowCPURange(UCollisionData* Data, bool bShow, bool bListAllStates = false);

	/** The states the range panel offers for the selected cel (labels, in order). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static TArray<FString> GetCPURangeStates(UCollisionData* Data);

	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static bool SelectCPURangeState(UCollisionData* Data, int32 Index);

	/** The picked state's range as shown (with edits not written yet): X Begin, X End, Y Begin, Y End. Empty with no state. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static TArray<int32> GetCPURange(UCollisionData* Data);

	/** Edits the shown range, as the number fields do (not written to the state until ApplyCPURange). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static bool SetCPURange(UCollisionData* Data, int32 XBegin, int32 XEnd, int32 YBegin, int32 YEnd);

	/** Drags the box as the mouse would, between two points on the battle plane (world X, Z; Y is 0). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static bool DragCPURange(UCollisionData* Data, FVector From, FVector To, float Tolerance = 4.f);

	/** Update State: writes the edit to the state's defaults. Returns the panel's message. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static FString ApplyCPURange(UCollisionData* Data);

	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static FString FitCPURangeToHitboxes(UCollisionData* Data);

	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static void RevertCPURange(UCollisionData* Data);

	/** Copy Range: the picked state's range to the clipboard. Returns the panel's message. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static FString CopyCPURange(UCollisionData* Data);

	/** Paste Range: the clipboard's range onto the picked state, as an edit. Returns the panel's message. */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static FString PasteCPURange(UCollisionData* Data);

	/** The cel and other gameplay tags a state class's graphs and defaults name (how the panel finds a cel's states). */
	UFUNCTION(BlueprintCallable, Category = "NightSky|Collision Viewer|CPU Range")
	static TArray<FString> GetStateTags(TSubclassOf<UState> StateClass);
};
