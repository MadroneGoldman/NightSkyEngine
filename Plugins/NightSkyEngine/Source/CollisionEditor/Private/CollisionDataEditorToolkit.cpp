#include "CollisionDataEditorToolkit.h"
#include "Logging.h"
#include "CelAssetTree.h"
#include "CPURangeEditor.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Battle/Objects/PlayerObject.h"
#include "Data/CollisionData.h"
#include "Editor/PropertyEditor/Public/PropertyEditorModule.h"
#include "Viewport/CollisionAnimationPreviewScene.h"
#include "Viewport/CollisionAnimationViewport.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SButton.h"
#include "Components/LineBatchComponent.h"
#include "Components/DirectionalLightComponent.h"


#define LOCTEXT_NAMESPACE "NightSkyCollisionEditor"

FCollisionDataEditorToolkit::FCollisionDataEditorToolkit()
{
}

FCollisionDataEditorToolkit::~FCollisionDataEditorToolkit()
{
}

void FCollisionDataEditorToolkit::Initialize(UCollisionData* InCollisionData, const EToolkitMode::Type Mode,
                                             const TSharedPtr<IToolkitHost>& InitToolkitHost)
{
	CollisionData = InCollisionData;
	
	for (auto& Collision : CollisionData->CollisionFrames)
	{
		for (auto& Box : Collision.Boxes)
		{
			Box.EditorInit();
		}
	}

	// Setup details view
	FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DetailsViewArgs;
	DetailsViewArgs.bUpdatesFromSelection = true;
	DetailsViewArgs.bLockable = false;
	DetailsViewArgs.bAllowSearch = true;
	DetailsViewArgs.bHideSelectionTip = true;

	DetailsView = PropertyModule.CreateDetailView(DetailsViewArgs);
	DetailsView->SetObject(CollisionData);

	// Setup PlayerObject BP picker
	InitializePlayerObjectBPPicker();
	// Setup cel asset tree
	InitializeCelAssetTree();
	// Madrone change
	CPURangeEditor = MakeShared<FCPURangeEditor>();

#if WITH_EDITORONLY_DATA
	// Subscribe to collision frames changes to refresh tree
	CollisionData->OnCollisionFramesChanged.AddSP(this, &FCollisionDataEditorToolkit::OnCollisionFramesChanged);
#endif

	// Set up viewport
	InitializePreviewScene();

	// Define the layout
	const TSharedRef<FTabManager::FLayout> StandaloneLayout = FTabManager::NewLayout(
		"Standalone_CollisionDataEditor_Layout")
		->AddArea
		(
			FTabManager::NewPrimaryArea()
			->SetOrientation(Orient_Horizontal)
			->Split
			(
				// Left side
				FTabManager::NewStack()
				->AddTab("PlayerObjectSelectorTab", ETabState::OpenedTab)
				->SetSizeCoefficient(0.15f)
			)
			->Split
			(
				// Middle
				FTabManager::NewStack()
				->AddTab("ViewportTab", ETabState::OpenedTab)
				->SetHideTabWell(true)
				->SetSizeCoefficient(0.55f)
			)
			->Split
			(
				// Right side
				FTabManager::NewStack()
				->AddTab("CollisionDataDetailsTab", ETabState::OpenedTab)
				->SetSizeCoefficient(0.3f)
			)
		);

	// Register tab spawners
	// Ensure the ToolkitHost is valid and has a valid TabManager
	if (InitToolkitHost.IsValid() && InitToolkitHost->GetTabManager().IsValid())
	{
		TabManager = InitToolkitHost->GetTabManager(); // Do I need to set this or is it already set?
		RegisterTabSpawners(TabManager.ToSharedRef());
	}
	else
	{
		// Handle the error condition here, e.g., log an error or assert
		UE_LOG(LogCollisionEditor, Warning, TEXT("Toolkit host or tab manager is not valid."));
	}

	InitAssetEditor(Mode, InitToolkitHost, FName("CollisionDataEditorApp"), StandaloneLayout, true, true,
	                TArray<UObject*>({CollisionData}));
	PreviewScene->SetupScene(CollisionData);
}

void FCollisionDataEditorToolkit::InitializePlayerObjectBPPicker()
{
	PlayerObjectBPPicker = SNew(SClassPropertyEntryBox)
		.MetaClass(APlayerObject::StaticClass())
		.SelectedClass(PlayerObjectClass)
		.OnSetClass(this, &FCollisionDataEditorToolkit::OnPlayerObjectBPSelected)
		.AllowNone(false);
}

FGameplayTag FCollisionDataEditorToolkit::GetCurrentCelName() const
{
	if (PlayerObject && PlayerObject->CelName.IsValid())
		return PlayerObject->CelName;

	return FGameplayTag::EmptyTag;
}

void FCollisionDataEditorToolkit::OnClose()
{
#if WITH_EDITORONLY_DATA
	if (CollisionData)
	{
		CollisionData->OnCollisionFramesChanged.RemoveAll(this);
	}
#endif
	FAssetEditorToolkit::OnClose();
}

void FCollisionDataEditorToolkit::InitializeCelAssetTree()
{
	SAssignNew(CelAssetTree, SCelAssetTree, CollisionData)
		.OnCelSelected(this, &FCollisionDataEditorToolkit::OnCelSelected);
}

void FCollisionDataEditorToolkit::OnCelSelected(int32 CelIndex)
{
	if (!CollisionData || !CollisionData->CollisionFrames.IsValidIndex(CelIndex))
	{
		return;
	}

	const FGameplayTag& CelName = CollisionData->CollisionFrames[CelIndex].CelName;
	SelectedCel = CelName;

	if (PlayerObject && CelName.IsValid())
	{
		PlayerObject->SetCelName(CelName);
	}
	UpdateCPURangeContext(); // Madrone change

#if WITH_EDITORONLY_DATA
	CollisionData->EditorSelectedIndex = CelIndex;
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
#endif
}

// Madrone change
void FCollisionDataEditorToolkit::RedrawBoxes()
{
	if (PreviewScene.IsValid()) PreviewScene->UpdateCollisionView();
}

// Madrone change
void FCollisionDataEditorToolkit::ClearBoxes()
{
	if (!PreviewScene.IsValid() || !PreviewScene->GetWorld()) return;
	for (const UWorld::ELineBatcherType Type : {UWorld::ELineBatcherType::World, UWorld::ELineBatcherType::WorldPersistent})
	{
		if (ULineBatchComponent* Lines = PreviewScene->GetWorld()->GetLineBatcher(Type)) Lines->Flush();
	}
}

// Madrone change
void FCollisionDataEditorToolkit::SetPictureLook(const bool bOn)
{
	if (!PreviewScene.IsValid()) return;
	bPictureLook = bOn;
	PreviewScene->SetFloorVisibility(!bOn, true);
	PreviewScene->SetEnvironmentVisibility(!bOn, true);
	if (PreviewViewportWidget.IsValid())
	{
		if (const TSharedPtr<FEditorViewportClient> Client = PreviewViewportWidget->GetViewportClient())
		{
			Client->EngineShowFlags.SetBillboardSprites(!bOn);
			Client->Invalidate();
		}
	}
	UDirectionalLightComponent* Light = PreviewScene->DirectionalLight;
	if (bOn)
	{
		if (Light && !bSavedLight)
		{
			SavedLightRotation = Light->GetComponentRotation();
			SavedLightIntensity = Light->Intensity;
			bSavedLight = true;
		}
		// The camera looks from +Y: light from that side, above and a little in front of the fighter.
		PreviewScene->SetLightDirection(FRotator(-35.f, -65.f, 0.f));
		PreviewScene->SetLightBrightness(6.f);
		PreviewScene->SetSkyBrightness(1.f);
	}
	else if (bSavedLight)
	{
		PreviewScene->SetLightDirection(SavedLightRotation);
		PreviewScene->SetLightBrightness(SavedLightIntensity);
	}
}

// Madrone change
void FCollisionDataEditorToolkit::ResetView()
{
	if (PreviewViewportWidget.IsValid())
	{
		if (const TSharedPtr<FCollisionAnimationViewportClient> Client = PreviewViewportWidget->GetCollisionClient()) Client->ResetView();
	}
}

// Madrone change
void FCollisionDataEditorToolkit::SetView(const float Distance, const FVector2D Center)
{
	if (PreviewViewportWidget.IsValid())
	{
		if (const TSharedPtr<FCollisionAnimationViewportClient> Client = PreviewViewportWidget->GetCollisionClient()) Client->SetView(Distance, Center);
	}
}

// Madrone change
bool FCollisionDataEditorToolkit::ShowCel(const FGameplayTag Cel)
{
	if (!CollisionData) return false;
	const int32 Index = CollisionData->CollisionFrames.IndexOfByPredicate([&Cel](const auto& Frame) { return Frame.CelName == Cel; });
	if (Index == INDEX_NONE) return false;
	OnCelSelected(Index);
	return true;
}

void FCollisionDataEditorToolkit::OnCollisionFramesChanged()
{
	if (CelAssetTree.IsValid())
	{
		CelAssetTree->RefreshTree();
	}
}

void FCollisionDataEditorToolkit::OnPlayerObjectBPSelected(const UClass* Class)
{
	if (!Class) return;
	PlayerObjectClass = const_cast<UClass*>(Class);
	PlayerObject = PreviewScene->SetPlayerObject(Class);
	// CollisionData->SelectedPlayerObjectClass = Class;
	PlayerObject->SetCelName(SelectedCel);
	UE_LOG(LogCollisionEditor, Log, TEXT("Selected PlayerObject: %s"), *PlayerObject->GetName());
	UpdateCPURangeContext(); // Madrone change
}

// Madrone change
void FCollisionDataEditorToolkit::UpdateCPURangeContext()
{
	if (!CPURangeEditor.IsValid()) return;
	CPURangeEditor->SetPlayer(PlayerObject);
	CPURangeEditor->SetContext(PlayerObjectClass, CollisionData, SelectedCel);
}

TSharedRef<SDockTab> FCollisionDataEditorToolkit::SpawnTab_CollisionDataDetails(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("CollisionDataDetailsTabLabel", "Collision Data Details"))
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SBorder)
			.Padding(4)
			[
				DetailsView->AsShared()
			]
		];
}

TSharedRef<SDockTab> FCollisionDataEditorToolkit::SpawnTab_PlayerObjectSelector(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("PlayerObjectSelectorTabLabel", "Cel Browser"))
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.Padding(4)
				[
					PlayerObjectBPPicker.ToSharedRef()
				]
			]
			// Madrone change: the move wiki's picture look, by hand.
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.Padding(4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(SCheckBox)
						.ToolTipText(LOCTEXT("WikiLookTip", "How the move wiki takes its pictures: no floor or sky, the light aimed at the fighter"))
						.IsChecked_Lambda([this] { return bPictureLook ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([this](const ECheckBoxState State) { SetPictureLook(State == ECheckBoxState::Checked); })
						[
							SNew(STextBlock).Text(LOCTEXT("WikiLook", "Wiki Look"))
						]
					]
					// Madrone change: the viewport zooms and pans; this puts the default view back.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("ResetView", "Reset View"))
						.ToolTipText(LOCTEXT("ResetViewTip", "Viewport: mouse wheel zooms toward the cursor, right or middle drag pans. This (or Home / F in the viewport) puts the default view back."))
						.OnClicked_Lambda([this] { ResetView(); return FReply::Handled(); })
					]
				]
			]
			// Madrone change: the CPU attack range of the states that use the selected cel.
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.Padding(4)
				[
					SNew(SExpandableArea)
					.InitiallyCollapsed(false)
					.HeaderContent()[SNew(STextBlock).Text(LOCTEXT("CPURangeHeader", "CPU Attack Range"))]
					.BodyContent()[CPURangeEditor->MakeWidget()]
				]
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNew(SBorder)
				.Padding(4)
				[
					CelAssetTree.ToSharedRef()
				]
			]
		];
}

TSharedRef<SDockTab> FCollisionDataEditorToolkit::SpawnTab_ViewportTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("ViewportTabLabel", "Viewport"))
		.TabRole(ETabRole::MajorTab)
		[
			SNew(SBorder)
			.Padding(4)
			[
				PreviewViewportWidget.ToSharedRef() // Make sure to use the viewport widget
			]
		];
}

FText FCollisionDataEditorToolkit::GetSelectedState() const
{
	return FText::FromString(SelectedCel.ToString());
}

// Code to set the animation to a specific frames
void FCollisionDataEditorToolkit::UpdateAnimationPlayback(int32 Frame)
{
	if (PlayerObject)
	{
		PlayerObject->CelIndex = Frame;
	}
}

void FCollisionDataEditorToolkit::InitializePreviewScene()
{
	if (!PreviewScene.IsValid())
	{
		PreviewScene = MakeShareable(new FCollisionAnimationPreviewScene(
			FPreviewScene::ConstructionValues()
			.AllowAudioPlayback(false)
			.ShouldSimulatePhysics(false)
			, SharedThis(this)
		));
	}

	PreviewViewportWidget = SNew(SCollisionAnimationViewport, SharedThis(this), PreviewScene);
}

FName FCollisionDataEditorToolkit::GetToolkitFName() const
{
	return FName("CollisionDataEditor");
}

FText FCollisionDataEditorToolkit::GetBaseToolkitName() const
{
	return LOCTEXT("AppLabel", "Collision Data Editor");
}

FText FCollisionDataEditorToolkit::GetToolkitName() const
{
	return FText::FromString(CollisionData->GetName());
}

FString FCollisionDataEditorToolkit::GetWorldCentricTabPrefix() const
{
	return FString("CollisionDataEditor");
}

FLinearColor FCollisionDataEditorToolkit::GetWorldCentricTabColorScale() const
{
	return FLinearColor::White;
}

void FCollisionDataEditorToolkit::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	UE_LOG(LogCollisionEditor, Warning, TEXT("Registering Tab Spawners"));
	WorkspaceMenuCategory = InTabManager->AddLocalWorkspaceMenuCategory(
		LOCTEXT("WorkspaceMenu_CollisionDataEditor", "Collision Data Editor"));

	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);

	InTabManager->RegisterTabSpawner("CollisionDataDetailsTab",
	                                 FOnSpawnTab::CreateSP(
		                                 this, &FCollisionDataEditorToolkit::SpawnTab_CollisionDataDetails))
	            .SetDisplayName(LOCTEXT("CollisionDataDetailsTab", "Collision Data Details"))
	            .SetGroup(WorkspaceMenuCategory.ToSharedRef());

	InTabManager->RegisterTabSpawner("PlayerObjectSelectorTab",
	                                 FOnSpawnTab::CreateSP(
		                                 this, &FCollisionDataEditorToolkit::SpawnTab_PlayerObjectSelector))
	            .SetDisplayName(LOCTEXT("PlayerObjectSelectorTab", "Cel Browser"))
	            .SetGroup(WorkspaceMenuCategory.ToSharedRef());

	InTabManager->RegisterTabSpawner("ViewportTab",
	                                 FOnSpawnTab::CreateSP(this, &FCollisionDataEditorToolkit::SpawnTab_ViewportTab))
	            .SetDisplayName(LOCTEXT("ViewportTab", "Viewport"))
	            .SetGroup(WorkspaceMenuCategory.ToSharedRef());
}

void FCollisionDataEditorToolkit::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);

	InTabManager->UnregisterTabSpawner("CollisionDataDetailsTab");
	InTabManager->UnregisterTabSpawner("PlayerObjectSelectorTab");
	InTabManager->UnregisterTabSpawner("ViewportTab");
}

#undef LOCTEXT_NAMESPACE
