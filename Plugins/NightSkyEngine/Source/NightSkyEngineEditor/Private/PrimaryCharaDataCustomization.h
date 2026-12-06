// Madrone change: "Editor Tools" at the top of a Primary Chara Data asset (Generate Character Portrait), like Narrative's
// Generate Item Thumbnail on item definitions.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class UPrimaryCharaData;

class FPrimaryCharaDataCustomization : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance() { return MakeShareable(new FPrimaryCharaDataCustomization); }

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

private:
	TArray<TWeakObjectPtr<UPrimaryCharaData>> Targets;
};
