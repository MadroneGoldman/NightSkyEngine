// Madrone change: the CPU's decision state, rolled back with its fighter.

#pragma once

#include "CoreMinimal.h"

/**
 * What the CPU (FNightSkyCPUBrain) keeps between frames for one fighter. Lives inside APlayerObject's PlayerSync
 * region, so it is saved and loaded for rollback with the fighter (plain data only: it is memcpy'd). The target state
 * is an index into the fighter's PrimaryStateMachine.States, not a pointer.
 */
struct FNSECPUState
{
	int32 WaitCount = 0;
	int32 WaitLimit = 7;
	int32 InputCount = 0;
	/** Index in PrimaryStateMachine.States of the state the CPU is typing inputs for, or -1. */
	int32 TargetStateIndex = -1;
	/** Madrone change: how long it holds the walk it last typed (UState::CPUHoldFrames, varied). */
	int32 HoldFrames = 0;
	bool bBlock = false;
};
