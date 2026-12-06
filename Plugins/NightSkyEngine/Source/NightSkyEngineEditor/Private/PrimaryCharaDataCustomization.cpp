#include "PrimaryCharaDataCustomization.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "NightSkyEditorBlueprintLibrary.h"
#include "NightSkyEngine/Data/PrimaryCharaData.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PrimaryCharaDataCustomization"

void FPrimaryCharaDataCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	Targets.Reset();
	for (const TWeakObjectPtr<UObject>& Object : Objects)
	{
		if (UPrimaryCharaData* Data = Cast<UPrimaryCharaData>(Object.Get())) Targets.Add(Data);
	}
	if (Targets.Num() == 0) return;

	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory("Editor Tools", LOCTEXT("EditorTools", "Editor Tools"),
		ECategoryPriority::Important);
	TArray<TWeakObjectPtr<UPrimaryCharaData>> Captured = Targets;
	Category.AddCustomRow(LOCTEXT("PortraitRow", "Generate Character Portrait"))
	.WholeRowContent()
	[
		SNew(SButton)
		.HAlign(HAlign_Center)
		.ToolTipText(LOCTEXT("PortraitTip", "Renders the character's head and shoulders (standing, transparent background) into "
			"T_<CharaName>_Portrait next to this asset and uses it as Chara Splash Icon, the versus screen's picture (and as the "
			"select and HUD icons when those are empty). Save the asset afterwards."))
		.OnClicked_Lambda([Captured]()
		{
			for (const TWeakObjectPtr<UPrimaryCharaData>& Data : Captured)
			{
				if (Data.IsValid()) UNightSkyEditorBlueprintLibrary::GenerateCharacterPortrait(Data.Get());
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(LOCTEXT("PortraitButton", "Generate Character Portrait"))
		]
	];
}

#undef LOCTEXT_NAMESPACE
