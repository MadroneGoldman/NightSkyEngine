// Madrone change.

#pragma once

#include "CoreMinimal.h"

class ANightSkyGameState;

/**
 * The rollback states a GGPO session holds, for its save_game_state / free_buffer callbacks: the state is serialized
 * straight into the block handed to GGPO (it was built in one array, then copied into a second allocation), and a block
 * GGPO frees is kept and reused for a later frame, so a running fight allocates nothing per saved frame.
 * One per session (a member of the runner, which closes its session in EndPlay). Game thread only.
 * Implemented in NightSkyGameState.cpp.
 */
struct NIGHTSKYENGINE_API FNSERollbackBufferPool
{
	/** Saves GameState's rollback state into a block this pool owns. Give the result to GGPO; it stays valid until Free. */
	uint8* Save(ANightSkyGameState& GameState, int32& OutLen, int32* OutChecksum);
	/** GGPO's free_buffer. Null and unknown pointers are ignored. */
	void Free(void* Buffer);

private:
	TMap<const void*, TArray<uint8>> InUse;
	TArray<TArray<uint8>> Spare;
};
