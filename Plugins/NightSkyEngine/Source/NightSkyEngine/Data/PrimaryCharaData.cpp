// Madrone change: the fighter class is a soft reference (see PrimaryCharaData.h).

#include "PrimaryCharaData.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "NightSkyEngine/Battle/Objects/PlayerObject.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PrimaryCharaData)

TSubclassOf<APlayerObject> UPrimaryCharaData::LoadPlayerClass() const
{
	return PlayerClass.LoadSynchronous();
}

TSubclassOf<APlayerObject> UPrimaryCharaData::GetPlayerClass() const
{
	return PlayerClass.Get();
}

void FNSEFighterPreload::Request(const TSoftObjectPtr<UPrimaryCharaData>& CharaData)
{
	if (CharaData.IsNull() || Requested.Contains(CharaData.ToSoftObjectPath())) return;
	Requested.Add(CharaData.ToSoftObjectPath());
	if (!Shared) Shared = MakeShared<FShared>();
	RequestClass(Shared, CharaData, 0);
}

void FNSEFighterPreload::RequestClass(const TSharedPtr<FShared>& To, const TSoftObjectPtr<UPrimaryCharaData>& CharaData, const int32 Depth)
{
	// The data asset first (small once its fighter class is a soft reference), then what it names.
	const TWeakPtr<FShared> Weak = To;
	auto DataLoaded = [Weak, CharaData, Depth]()
	{
		const TSharedPtr<FShared> Pinned = Weak.Pin();
		const UPrimaryCharaData* Data = CharaData.Get();
		if (!Pinned || !Data) return;
		if (!Data->PlayerClass.IsNull() && !Data->PlayerClass.IsValid())
		{
			Pinned->Handles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(Data->PlayerClass.ToSoftObjectPath()));
		}
		// A character that always fights with a partner brings it to the battle.
		if (Depth == 0 && !Data->DefaultTagPartner.IsNull()) RequestClass(Pinned, Data->DefaultTagPartner, 1);
	};
	if (CharaData.IsValid())
	{
		DataLoaded();
		return;
	}
	To->Handles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(CharaData.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda(DataLoaded)));
}

void FNSEFighterPreload::Reset()
{
	Shared.Reset();
	Requested.Reset();
}

bool FNSEFighterPreload::IsLoading() const
{
	if (!Shared) return false;
	for (const TSharedPtr<FStreamableHandle>& Handle : Shared->Handles)
	{
		if (Handle.IsValid() && Handle->IsLoadingInProgress()) return true;
	}
	return false;
}
