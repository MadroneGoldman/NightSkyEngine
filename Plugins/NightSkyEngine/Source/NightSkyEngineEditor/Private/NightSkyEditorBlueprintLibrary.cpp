// Fill out your copyright notice in the Description page of Project Settings.


#include "NightSkyEditorBlueprintLibrary.h"

#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "PreviewScene.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Factories/Texture2dFactoryNew.h"
#include "NightSkyEngine/Battle/Objects/PlayerObject.h"
#include "NightSkyEngine/Data/CollisionData.h"
#include "NightSkyEngine/Data/PrimaryCharaData.h"
#include "TextureResource.h"
#include "ShaderCompiler.h"
#include "TextureCompiler.h"
#include "ContentStreaming.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NightSkyEditorBlueprintLibrary)

FGameplayTag UNightSkyEditorBlueprintLibrary::GetGameplayTagFromName(FName Name)
{
	return FGameplayTag::RequestGameplayTag(Name);
}


// Madrone change: character portraits (Generate Character Portrait on Primary Chara Data).
namespace NightSkyPortrait
{
	/** The standing cel's animation (a cel named ...Stand, else the first one with an animation). */
	static UAnimSequenceBase* StandAnimation(const APlayerObject* Fighter)
	{
		UAnimSequenceBase* First = nullptr;
		for (const UCollisionData* Data : { Fighter->CollisionData, Fighter->CommonCollisionData })
		{
			if (!Data) continue;
			for (const FCollisionStruct& Frame : Data->CollisionFrames)
			{
				if (Frame.Anim.Num() == 0 || !Frame.Anim[0].AnimSequence) continue;
				if (!First) First = Frame.Anim[0].AnimSequence;
				if (Frame.CelName.GetTagName().ToString().EndsWith(TEXT(".Stand"))) return Frame.Anim[0].AnimSequence;
			}
		}
		return First;
	}

	static USkeletalMeshComponent* NamedMesh(AActor* Actor, const TCHAR* Name)
	{
		TArray<USkeletalMeshComponent*> Meshes;
		Actor->GetComponents(Meshes);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetName() == Name || Mesh->GetFName().ToString().StartsWith(FString(Name) + TEXT("_"))) return Mesh;
		}
		return nullptr;
	}

	static void Pose(const TArray<USkeletalMeshComponent*>& Meshes)
	{
		for (int32 Pass = 0; Pass < 4; Pass++)
		{
			for (USkeletalMeshComponent* Mesh : Meshes)
			{
				Mesh->TickAnimation(1.f / 30.f, false);
				Mesh->RefreshBoneTransforms();
				Mesh->UpdateComponentToWorld();
				Mesh->MarkRenderDynamicDataDirty();
			}
		}
	}

	/** Facing: from the heels toward the balls of the feet (works for any rig with the UE names). */
	static FVector Facing(const USkeletalMeshComponent* Mesh)
	{
		FVector Sum = FVector::ZeroVector;
		for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
		{
			const FName Foot(*FString::Printf(TEXT("foot_%s"), Side));
			const FName Ball(*FString::Printf(TEXT("ball_%s"), Side));
			if (Mesh->GetBoneIndex(Foot) != INDEX_NONE && Mesh->GetBoneIndex(Ball) != INDEX_NONE)
			{
				Sum += Mesh->GetBoneLocation(Ball) - Mesh->GetBoneLocation(Foot);
			}
		}
		Sum.Z = 0;
		return Sum.IsNearlyZero() ? Mesh->GetComponentTransform().TransformVectorNoScale(FVector::YAxisVector).GetSafeNormal2D()
		                          : Sum.GetSafeNormal();
	}
}

UTexture2D* UNightSkyEditorBlueprintLibrary::GenerateCharacterPortrait(UPrimaryCharaData* CharaData, int32 Size, float FrameHeightCm)
{
	using namespace NightSkyPortrait;
	const TSubclassOf<APlayerObject> FighterClass = CharaData ? CharaData->LoadPlayerClass() : nullptr; // Madrone change: soft class
	if (!FighterClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("GenerateCharacterPortrait: %s has no Player Class"), *GetNameSafe(CharaData));
		return nullptr;
	}
	Size = FMath::Clamp(Size, 64, 4096);

	// A private world with only this fighter and our lights in it.
	FPreviewScene Scene(FPreviewScene::ConstructionValues().SetCreateDefaultLighting(false).AllowAudioPlayback(false)
		.SetForceMipsResident(true));
	UWorld* World = Scene.GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerObject* Fighter = World->SpawnActor<APlayerObject>(FighterClass, FTransform::Identity, Params);
	if (!Fighter)
	{
		UE_LOG(LogTemp, Warning, TEXT("GenerateCharacterPortrait: couldn't spawn %s"), *GetNameSafe(FighterClass));
		return nullptr;
	}

	// The driver (Body) plays the standing cel; the drawn mesh (Visual) follows it. A fighter without that split: its first mesh.
	USkeletalMeshComponent* Body = NamedMesh(Fighter, TEXT("Body"));
	USkeletalMeshComponent* Visual = NamedMesh(Fighter, TEXT("Visual"));
	TArray<USkeletalMeshComponent*> AllMeshes;
	Fighter->GetComponents(AllMeshes);
	if (!Body && AllMeshes.Num() > 0) Body = AllMeshes[0];
	if (!Visual) Visual = Body;
	if (!Visual)
	{
		UE_LOG(LogTemp, Warning, TEXT("GenerateCharacterPortrait: %s has no skeletal mesh"), *Fighter->GetName());
		Fighter->Destroy();
		return nullptr;
	}
	if (UAnimSequenceBase* Stand = StandAnimation(Fighter))
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->PlayAnimation(Stand, false);
		Body->SetPosition(0.f, false);
		Body->Stop();
	}
	TArray<USkeletalMeshComponent*> Ordered = { Body };
	if (Visual != Body) Ordered.Add(Visual);
	for (USkeletalMeshComponent* Mesh : AllMeshes) if (!Ordered.Contains(Mesh)) Ordered.Add(Mesh);
	Pose(Ordered);

	// What's drawn: the visual mesh and everything attached under it.
	TArray<UPrimitiveComponent*> Shown;
	TArray<UPrimitiveComponent*> Primitives;
	Fighter->GetComponents(Primitives);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		const bool bMesh = Primitive->IsA<USkinnedMeshComponent>() || Primitive->IsA<UStaticMeshComponent>();
		if (bMesh && (Primitive == Visual || Primitive->IsAttachedTo(Visual)) && Primitive->IsVisible()) Shown.Add(Primitive);
	}

	// Head and shoulders, three-quarter view.
	const FName HeadBone = Visual->GetBoneIndex(TEXT("head")) != INDEX_NONE ? FName(TEXT("head")) : NAME_None;
	const FVector Head = HeadBone.IsNone() ? Visual->Bounds.Origin + FVector(0, 0, Visual->Bounds.BoxExtent.Z * 0.8)
	                                       : Visual->GetBoneLocation(HeadBone);
	const FVector Forward = Facing(Visual);
	const FVector Toward = FRotator(0.f, 25.f, 0.f).RotateVector(Forward);
	const float Fov = 30.f;
	const float Distance = FrameHeightCm * 0.5f / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f));
	// The top of the frame a little above the top of the head (about 22 cm above the head bone).
	const FVector Target = Head + FVector(0, 0, 30.f - FrameHeightCm * 0.5f);
	const FVector CameraAt = Target + Toward * Distance + FVector(0, 0, 6.f);
	const FRotator CameraRotation = (Target - CameraAt).Rotation();

	const auto AddLight = [&Scene](const FRotator& Rotation, const float Intensity, const FLinearColor Color)
	{
		UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(GetTransientPackage());
		Light->Intensity = Intensity;
		Light->LightColor = Color.ToFColor(true);
		Light->CastShadows = false;
		Scene.AddComponent(Light, FTransform(Rotation));
	};
	const float CameraYaw = CameraRotation.Yaw;
	AddLight(FRotator(-35.f, CameraYaw + 40.f, 0.f), 3.f, FLinearColor::White);            // key, from the camera's left
	AddLight(FRotator(-15.f, CameraYaw - 50.f, 0.f), 1.1f, FLinearColor(0.8f, 0.85f, 1.f)); // fill
	AddLight(FRotator(-20.f, CameraYaw + 180.f, 0.f), 2.f, FLinearColor::White);           // rim from behind

	UTextureRenderTarget2D* Target2D = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
	Target2D->RenderTargetFormat = RTF_RGBA16f;
	Target2D->ClearColor = FLinearColor(0, 0, 0, 1);
	Target2D->InitAutoFormat(Size, Size);
	Target2D->UpdateResourceImmediate(true);

	USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(GetTransientPackage());
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->TextureTarget = Target2D;
	Capture->CaptureSource = SCS_SceneColorHDR;
	Capture->FOVAngle = Fov;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	for (UPrimitiveComponent* Primitive : Shown) Capture->ShowOnlyComponent(Primitive);
	Capture->ShowFlags.SetTemporalAA(false);
	Capture->ShowFlags.SetAntiAliasing(true);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
	Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
	Capture->PostProcessSettings.AutoExposureBias = 0.f;
	Scene.AddComponent(Capture, FTransform(CameraRotation, CameraAt));

	// Shaders still compiling draw the default grey material, and textures may not be streamed in yet: wait for both.
	for (UPrimitiveComponent* Primitive : Shown)
	{
		for (int32 i = 0; i < Primitive->GetNumMaterials(); i++)
		{
			UMaterialInterface* Material = Primitive->GetMaterial(i);
			if (!Material) continue;
			TArray<UTexture*> Textures;
			Material->GetUsedTextures(Textures, EMaterialQualityLevel::Num);
			for (UTexture* Used : Textures)
			{
				if (UTexture2D* Used2D = Cast<UTexture2D>(Used)) Used2D->SetForceMipLevelsToBeResident(30.f);
			}
		}
	}
	FTextureCompilingManager::Get().FinishAllCompilation();
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	IStreamingManager::Get().StreamAllResources(5.f);

	// Twice: the first capture can catch textures and shaders still streaming in.
	for (int32 Pass = 0; Pass < 2; Pass++)
	{
		Pose(Ordered);
		Capture->CaptureScene();
		FlushRenderingCommands();
	}

	TArray<FLinearColor> Linear;
	FRenderTarget* Resource = Target2D->GameThread_GetRenderTargetResource();
	if (!Resource || !Resource->ReadLinearColorPixels(Linear) || Linear.Num() != Size * Size)
	{
		UE_LOG(LogTemp, Warning, TEXT("GenerateCharacterPortrait: couldn't read the capture"));
		Fighter->Destroy();
		return nullptr;
	}
	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Linear.Num());
	for (int32 i = 0; i < Linear.Num(); i++)
	{
		// Scene colour's alpha is 1 where nothing was drawn.
		const float Alpha = FMath::Clamp(1.f - Linear[i].A, 0.f, 1.f);
		FLinearColor Colour = Linear[i];
		Colour.A = 1.f;
		FColor Out = Colour.GetClamped().ToFColorSRGB();
		Out.A = static_cast<uint8>(FMath::RoundToInt(Alpha * 255.f));
		Pixels[i] = Out;
	}
	Fighter->Destroy();

	// T_<CharaName>_Portrait next to the character data (replaced when it exists).
	const FString Folder = FPackageName::GetLongPackagePath(CharaData->GetOutermost()->GetName());
	const FString Name = FString::Printf(TEXT("T_%s_Portrait"), *(CharaData->CharaName.IsNone() ? CharaData->GetName() : CharaData->CharaName.ToString()));
	UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Texture)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		Texture = Cast<UTexture2D>(AssetTools.CreateAsset(Name, Folder, UTexture2D::StaticClass(), NewObject<UTexture2DFactoryNew>()));
	}
	if (!Texture)
	{
		UE_LOG(LogTemp, Warning, TEXT("GenerateCharacterPortrait: couldn't make %s/%s"), *Folder, *Name);
		return nullptr;
	}
	Texture->Modify();
	Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
	Texture->SRGB = true;
	Texture->MipGenSettings = TMGS_NoMipmaps;
	Texture->LODGroup = TEXTUREGROUP_UI;
	Texture->CompressionSettings = TC_EditorIcon;
	Texture->PostEditChange();
	Texture->MarkPackageDirty();

	CharaData->Modify();
	CharaData->CharaSplashIcon = Texture;
	if (!CharaData->CharaSelectIcon) CharaData->CharaSelectIcon = Texture;
	if (!CharaData->CharaHUDIcon) CharaData->CharaHUDIcon = Texture;
	CharaData->MarkPackageDirty();
	UE_LOG(LogTemp, Log, TEXT("GenerateCharacterPortrait: %s -> %s/%s (%d shown meshes)"), *CharaData->GetName(), *Folder, *Name, Shown.Num());
	return Texture;
}
