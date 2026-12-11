// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "NightSkyEngine/Miscellaneous/NightSkyGameInstance.h"
#include "NetworkPawn.generated.h"

class APlayerObject;

USTRUCT()
struct FNetworkMirror
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FPrimaryAssetId> PlayerList;
	UPROPERTY()
	FPrimaryAssetId Stage;
};

UCLASS()
class NIGHTSKYENGINE_API ANetworkPawn : public APawn
{
	GENERATED_BODY()

public:
	// Sets default values for this pawn's properties
	ANetworkPawn();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	UPROPERTY(BlueprintReadOnly, Replicated)
	bool CharaDataReceived = false;
	UPROPERTY(BlueprintReadOnly, Replicated)
	bool bRematchAccepted = false;
	
	UFUNCTION( Server, Reliable )
	void ServerChecksumCheck(uint32 Checksum, int32 InFrame);
	UFUNCTION( Client, Reliable )
	void ClientChecksumCheck(uint32 Checksum, int32 InFrame);
	UFUNCTION( Server, Reliable )
	void ServerGetBattleData(FBattleData InBattleData, FNetworkMirror Mirror);
	UFUNCTION( Client, Reliable )
	void ClientGetBattleData(FBattleData InBattleData, FNetworkMirror Mirror);
	UFUNCTION( Server, Reliable )
	void ServerGetFinishedLoading(bool Finished);

	void ServerGetCharaData(TArray<FPrimaryAssetId> Assets);
	void ClientGetCharaData(TArray<FPrimaryAssetId> Assets);

	UPROPERTY()
	class AFighterMultiplayerRunner* FighterMultiplayerRunner = nullptr;
	
	// The reliable pair is the old path, kept for ns.Net.GgpoReliable 1 (see ANightSkyPlayerController::SendGgpo).
	UFUNCTION( Server, Reliable )
	void SendGgpoToServer(const TArray<int8> &GgpoMessage);
	UFUNCTION( Client, Reliable )
	void SendGgpoToClient(const TArray<int8> &GgpoMessage);

	/** Madrone change: GGPO packets as unreliable RPCs (the default). GGPO is written for UDP: it numbers its packets,
	 * resends inputs until they're acknowledged and retries its handshake, so a lost or late packet costs nothing, while
	 * a reliable RPC stalls every later packet behind one lost one. */
	UFUNCTION( Server, Unreliable )
	void SendGgpoToServerUnreliable(const TArray<int8> &GgpoMessage);
	UFUNCTION( Client, Unreliable )
	void SendGgpoToClientUnreliable(const TArray<int8> &GgpoMessage);

	/** Madrone change: a received GGPO packet, queued in arrival order for RpcConnectionManager::RecvFrom. */
	void QueueReceivedGgpo(const TArray<int8>& GgpoMessage);
	
	UFUNCTION( Server, Reliable )
	void SendRematchToServer();
};
