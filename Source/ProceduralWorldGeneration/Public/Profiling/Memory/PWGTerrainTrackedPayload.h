// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Profiling/Memory/PWGTerrainAsyncMemoryTracker.h"

class FTerrainPayloadMemoryLease
{
public:
	FTerrainPayloadMemoryLease() = default;

	~FTerrainPayloadMemoryLease()
	{
		Release();
	}

	FTerrainPayloadMemoryLease(const FTerrainPayloadMemoryLease&) = delete;
	FTerrainPayloadMemoryLease& operator=(const FTerrainPayloadMemoryLease&) = delete;

	void Register(const FTerrainAsyncMemoryTrackerPtr& InTracker, ETerrainAsyncMemoryCategory InCategory, uint64 InBytes)
	{
		check(!Tracker.IsValid());

		if (!InTracker.IsValid())
		{
			return;
		}

		Tracker = InTracker;

		Category = InCategory;

		Bytes = InBytes;

		Tracker->RegisterAllocation(Category, Bytes);
	}

	void Release()
	{
		if (!Tracker.IsValid())
		{
			return;
		}

		Tracker->ReleaseAllocation(Category, Bytes);

		Tracker.Reset();

		Bytes = 0;
	}

private:
	FTerrainAsyncMemoryTrackerPtr Tracker;

	ETerrainAsyncMemoryCategory Category = ETerrainAsyncMemoryCategory::NoiseResult;

	uint64 Bytes = 0;
};

template<typename PayloadType>
class TTerrainTrackedPayload
{
public:
	TTerrainTrackedPayload(const FTerrainAsyncMemoryTrackerPtr& InTracker, ETerrainAsyncMemoryCategory InCategory, PayloadType InData)
		: Data(MoveTemp(InData))
	{
		if (InTracker.IsValid())
		{
			MemoryLease.Register(InTracker, InCategory, Data.GetAllocatedBytes());
		}
	}

	TTerrainTrackedPayload(const TTerrainTrackedPayload&) = delete;
	TTerrainTrackedPayload& operator=(const TTerrainTrackedPayload&) = delete;

	TTerrainTrackedPayload(TTerrainTrackedPayload&&) = delete;
	TTerrainTrackedPayload& operator=(TTerrainTrackedPayload&&) = delete;

	const PayloadType& GetData() const
	{
		return Data;
	}

	PayloadType TakeData()
	{
		check(!bDataTaken);

		bDataTaken = true;

		PayloadType Result = MoveTemp(Data);

		MemoryLease.Release();

		return Result;
	}

private:
	// Declared before Data so that it is destroyed after Data.
	FTerrainPayloadMemoryLease MemoryLease;

	PayloadType Data;

	bool bDataTaken = false;
};

template<typename PayloadType>
using TTerrainTrackedPayloadPtr =
	TSharedPtr<TTerrainTrackedPayload<PayloadType>, ESPMode::ThreadSafe>;