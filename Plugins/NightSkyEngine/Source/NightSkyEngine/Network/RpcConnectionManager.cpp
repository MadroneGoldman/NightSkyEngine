// Fill out your copyright notice in the Description page of Project Settings.


#include "RpcConnectionManager.h"


RpcConnectionManager::RpcConnectionManager()
{
	playerIndex = 0;
}

RpcConnectionManager::~RpcConnectionManager()
{
}

int RpcConnectionManager::SendTo(const char* buffer, int len, int flags, int connection_id)
{
	// Madrone change: every queued packet is sent now (ANightSkyPlayerController::SendGgpo), so the queue is bounded for
	// the time nothing sends (the other player's pawn isn't there yet): the oldest go first, GGPO resends what matters.
	sendSchedule.AddTail(TArray<int8>((const int8*)buffer, len));
	while (sendSchedule.Num() > MaxQueuedMessages) sendSchedule.RemoveNode(sendSchedule.GetHead());

	return 0;
}

int RpcConnectionManager::RecvFrom(char* buffer, int len, int flags, int* connection_id)
{
	// Madrone change: one packet per call, oldest first (GGPO's poll calls this until it returns -1). It used to hand
	// over the newest packet only and throw the rest of the queue away. A packet is never larger than the buffer
	// (GGPO's MAX_UDP_PACKET_SIZE on both ends), but it is clamped anyway (it was copied unchecked).
	while (receiveSchedule.Num() > 0)
	{
		auto* msg = receiveSchedule.GetHead();
		const TArray<int8>& msgVal = msg->GetValue();
		const int leng = FMath::Min(msgVal.Num(), len);
		if (leng > 0) memcpy(buffer, msgVal.GetData(), leng);
		receiveSchedule.RemoveNode(msg);
		if (leng <= 0) continue; // an empty packet: skip it, the ones behind it still count
		*connection_id = playerIndex;
		return leng;
	}
	return -1;
}
