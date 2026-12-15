// Developed by Neko Creative Technologies

#include "NoiseMap/PWGNoiseMap.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Profiling/PWGTerrainProfilingContext.h"
#include "Profiling/PWGTerrainProfilingScope.h"

#include "Terrain/Surface/PWGTerrainTypeEvaluator.h"
#include "PWGLogCategories.h"
#include "Engine/Texture2D.h"
#include "Math/RandomStream.h"
#include "NoiseMap/PWGTerrainNoiseSampler.h"
#include "Profiling/Memory/PWGTerrainTrackedPayload.h"
#include "Misc/ScopeLock.h"
#include "RHI.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Serialization/BulkData.h"

namespace
{
	// Process-wide cap on PWG-owned region-upload pixel buffers, independent of recording state.
	constexpr uint64 MaxPendingTextureUploadBytes = 16ull * 1024ull * 1024ull;
	constexpr uint32 MaxPendingTextureUploads = 128;

	class FPWGTextureUploadBudget
	{
	public:
		bool TryReserve(uint64 Bytes)
		{
			FScopeLock Lock(&Mutex);
			if (PendingUploads >= MaxPendingTextureUploads || Bytes > MaxPendingTextureUploadBytes - PendingBytes)
			{
				return false;
			}

			PendingBytes += Bytes;
			++PendingUploads;
			return true;
		}

		void Release(uint64 Bytes)
		{
			FScopeLock Lock(&Mutex);
			check(PendingBytes >= Bytes && PendingUploads > 0);
			PendingBytes -= Bytes;
			--PendingUploads;
		}

		uint64 GetPendingBytes() const
		{
			FScopeLock Lock(&Mutex);
			return PendingBytes;
		}

	private:
		mutable FCriticalSection Mutex;
		uint64 PendingBytes = 0;
		uint32 PendingUploads = 0;
	};

	TSharedRef<FPWGTextureUploadBudget, ESPMode::ThreadSafe> GetTextureUploadBudget()
	{
		static const TSharedRef<FPWGTextureUploadBudget, ESPMode::ThreadSafe> Budget = MakeShared<FPWGTextureUploadBudget, ESPMode::ThreadSafe>();
		return Budget;
	}

	// The cleanup functor owns this payload until Unreal has consumed its source data.
	// Do not capture a chunk, its NoiseMap, a MID, or a UObject in that functor.
	class FPWGTextureUploadPayload
	{
	public:
		FPWGTextureUploadPayload(const TSharedRef<FPWGTextureUploadBudget, ESPMode::ThreadSafe>& InBudget, uint64 InBytes, int32 Width, int32 Height, const FColor* Colors, const FTerrainAsyncMemoryTrackerPtr& MemoryTracker)
			: Region(0, 0, 0, 0, Width, Height), Budget(InBudget), Bytes(InBytes)
		{
			Pixels = static_cast<uint8*>(FMemory::Malloc(static_cast<SIZE_T>(Bytes)));
			FMemory::Memcpy(Pixels, Colors, static_cast<SIZE_T>(Bytes));
			MemoryLease.Register(MemoryTracker, ETerrainAsyncMemoryCategory::TextureUploadBuffer, Bytes);
		}

		~FPWGTextureUploadPayload()
		{
			FMemory::Free(Pixels);
			MemoryLease.Release();
			Budget->Release(Bytes);
		}

		FPWGTextureUploadPayload(const FPWGTextureUploadPayload&) = delete;
		FPWGTextureUploadPayload& operator=(const FPWGTextureUploadPayload&) = delete;

		FUpdateTextureRegion2D Region;
		uint8* Pixels = nullptr;

	private:
		TSharedRef<FPWGTextureUploadBudget, ESPMode::ThreadSafe> Budget;
		uint64 Bytes;
		FPWGTerrainPayloadMemoryLease MemoryLease;
	};

	bool IsCompatibleTexture(UTexture2D* Texture, int32 Width, int32 Height, bool bSRGB)
	{
		if (!IsValid(Texture) || !Texture->HasAnyFlags(RF_Transient) || !Texture->NeverStream || Texture->SRGB != bSRGB || Texture->Filter != TF_Nearest || Texture->AddressX != TA_Clamp || Texture->AddressY != TA_Clamp)
		{
			return false;
		}

		const FTexturePlatformData* PlatformData = Texture->GetPlatformData();
		return PlatformData && PlatformData->SizeX == Width && PlatformData->SizeY == Height && PlatformData->PixelFormat == PF_B8G8R8A8 && PlatformData->Mips.Num() == 1;
	}

	bool TryUpdateTextureResource(UTexture2D* Texture, int32 Width, int32 Height, const TArray<FColor>& Colors, const FTerrainProfilingContext& ProfilingContext)
	{
		check(IsInGameThread());

		// UpdateTextureRegions requires a live, initialized, non-virtual resource.
		const FTextureResource* Resource = Texture->GetResource();
		if (!Resource || !Resource->GetTexture2DResource() || Resource->IsProxy() || Texture->HasPendingInitOrStreaming() || Texture->IsStreamable() || Texture->IsCurrentlyVirtualTextured())
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceNotReady);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceNotReady, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
			return false;
		}

		const uint64 Bytes = static_cast<uint64>(Colors.Num()) * sizeof(FColor);
		auto& BulkData = Texture->GetPlatformData()->Mips[0].BulkData;

		// Keep the CPU mip consistent with the uploaded pixels if Unreal rebuilds the resource.
		// Do not trigger disk IO or lock an absent/locked payload; use the original allocation path instead.
		if (!BulkData.IsBulkDataLoaded() || BulkData.IsLocked() || BulkData.IsDataMemoryMapped() || BulkData.GetBulkDataSize() != static_cast<int64>(Bytes))
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureBackingUnavailable);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureBackingUnavailable, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
			return false;
		}

		const auto Budget = GetTextureUploadBudget();
		if (!Budget->TryReserve(Bytes))
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureUploadBudgetFallback);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureUploadBudgetFallback, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
			return false;
		}

		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureRegionUpdate);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureRegionUpdate, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		const auto Upload = MakeShared<FPWGTextureUploadPayload, ESPMode::ThreadSafe>(Budget, Bytes, Width, Height, Colors.GetData(), ProfilingContext.MemoryTracker);

		void* MipData = BulkData.Lock(LOCK_READ_WRITE);
		if (!MipData)
		{
			BulkData.Unlock();
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureBackingUnavailable);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureBackingUnavailable, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
			return false;
		}

		FMemory::Memcpy(MipData, Upload->Pixels, static_cast<SIZE_T>(Bytes));
		BulkData.Unlock();

		// This is an ordered render-command submission, not a blocking GPU upload.
		// Shared ownership also releases the buffer if the engine does not retain the functor.
		Texture->UpdateTextureRegions(0, 1, &Upload->Region, static_cast<uint32>(Width) * static_cast<uint32>(sizeof(FColor)), static_cast<uint32>(sizeof(FColor)), Upload->Pixels,
			[Upload](uint8*, const FUpdateTextureRegion2D*)
			{
				// Lifetime is tied to the engine's cleanup functor, not to the current chunk assignment.
				(void)Upload;
			});

		return true;
	}
}


FNoiseMap::FNoiseMap(const int32 InWidth, const int32 InHeight, FNoiseMapGenerationParameters InGenerationParameters)
{
	const int64 Num = static_cast<int64>(InWidth) * InHeight;
	const int64 PaddedWidth = static_cast<int64>(InWidth) + Padding * 2;
	const int64 PaddedHeight = static_cast<int64>(InHeight) + Padding * 2;

	if (InWidth <= 0 || InHeight <= 0 || Num > MAX_int32 || PaddedWidth > MAX_int32 || PaddedHeight > MAX_int32)
	{
		return;
	}

	const int64 PaddedNum = PaddedWidth * PaddedHeight;

	if (PaddedNum > MAX_int32)
	{
		return;
	}

	Width = InWidth;
	Height = InHeight;

	InGenerationParameters.Validate();
	GenerationParameters = InGenerationParameters;

	Values.Init(0.0f, static_cast<int32>(PaddedNum));
	Colors.Init(FColor::Black, static_cast<int32>(Num));
}

bool FNoiseMap::IsValidCoordinate(const int32 X, const int32 Y) const
{
	return X >= 0 && X < Width && Y >= 0 && Y < Height;
}

float FNoiseMap::Value(const int32 X, const int32 Y) const
{
	if (!IsValidPaddedCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Value - Invalid coordinate: (%d, %d)"), X, Y);
		return 0.0f;
	}

	return Values[GetPaddedIndex(X, Y)];
}

float FNoiseMap::ColorValue(const int32 X, const int32 Y) const
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::ColorValue - Invalid coordinate: (%d, %d)"), X, Y);
		return 0.0f;
	}

	return Colors[GetIndex(X, Y)].R / 255.0f;
}

FColor FNoiseMap::GetColor(const int32 X, const int32 Y) const
{
	if (!IsValidCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GetColor - Invalid coordinate: (%d, %d)"), X, Y);
		return FColor::Black;
	}

	return Colors[GetIndex(X, Y)];
}

FNoiseMap FNoiseMap::GenerateNoiseMap(int32 MapWidth, int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters, ENoiseNormalizeMode InNormalizeMode)
{
	FNoiseMap NoiseMap(MapWidth, MapHeight, InGenerationParameters);

	if (!NoiseMap.IsValid())
	{
		return FNoiseMap();
	}

	const FPWGTerrainNoiseSampler Sampler(NoiseMap.GenerationParameters);

	if (!Sampler.IsValid())
	{
		return FNoiseMap();
	}

	// Regional samples are already normalized elevations. Local normalization would
	// destroy world-space continuity and disagree with procedural surface queries.
	const bool bGlobalNormalization = InNormalizeMode == ENoiseNormalizeMode::Global || NoiseMap.GenerationParameters.bUseRegionalTerrain;

	for (int32 Y = -Padding; Y < MapHeight + Padding; Y++)
	{
		for (int32 X = -Padding; X < MapWidth + Padding; X++)
		{
			const float NoiseValue = bGlobalNormalization
				? Sampler.SampleNormalized(X, Y, MapWidth, MapHeight)
				: Sampler.SampleRaw(X, Y, MapWidth, MapHeight);

			NoiseMap.SetValue(X, Y, NoiseValue);
		}
	}

	if (bGlobalNormalization)
	{
		NoiseMap.GenerateColors();
	}
	else
	{
		NoiseMap.Normalize(InNormalizeMode);
	}

	return NoiseMap;
}

UTexture2D* FNoiseMap::GenerateTexture(bool bSRGB) const
{
	return GenerateTexture(bSRGB, FTerrainProfilingContext());
}

UTexture2D* FNoiseMap::GenerateTexture(bool bSRGB, const FTerrainProfilingContext& ProfilingContext) const
{
	return GenerateTextureInternal(bSRGB, ProfilingContext, nullptr, false);
}

UTexture2D* FNoiseMap::GenerateOrUpdateTexture(bool bSRGB, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture) const
{
	return GenerateTextureInternal(bSRGB, ProfilingContext, ReusableTexture, true);
}

void FNoiseMap::FlushPendingTextureUploads()
{
	check(IsInGameThread());
	if (GetTextureUploadBudget()->GetPendingBytes() > 0)
	{
		// Only at module shutdown. Never flush the renderer during chunk recycling.
		FlushRenderingCommands();
		ensureMsgf(GetTextureUploadBudget()->GetPendingBytes() == 0, TEXT("PWG texture upload buffers remain at module shutdown"));
	}
}

UTexture2D* FNoiseMap::GenerateTextureInternal(bool bSRGB, const FTerrainProfilingContext& ProfilingContext, UTexture2D* ReusableTexture, bool bAllowResourceReuse) const
{
	if (!IsValid() || !IsInGameThread())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Invalid noise map or not in game thread"));
		return nullptr;
	}

	if (bAllowResourceReuse && ::IsValid(ReusableTexture))
	{
		if (!IsCompatibleTexture(ReusableTexture, Width, Height, bSRGB))
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceIncompatible);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceIncompatible, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
		}
		else if (TryUpdateTextureResource(ReusableTexture, Width, Height, Colors, ProfilingContext))
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceReuse);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceReuse, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
			return ReusableTexture;
		}

		{
			TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceFallback);
			PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceFallback, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
		}
	}

	const TConstArrayView64<uint8> ImageData(reinterpret_cast<const uint8*>(Colors.GetData()),static_cast<int64>(Colors.Num()) * sizeof(FColor));

	UTexture2D* Texture = nullptr;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureCreateTransient);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureCreateTransient, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		Texture = UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8,NAME_None,ImageData);
	}

	if (!Texture)
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::GenerateTexture - Failed to create texture"));
		return nullptr;
	}

	if (bAllowResourceReuse)
	{
		// Single-mip runtime texture: streaming must not overwrite subsequent region updates.
		Texture->NeverStream = true;
		// Retain the CPU mip so a later resource recreation can use current pixel data.
		if (FTexturePlatformData* PlatformData = Texture->GetPlatformData(); PlatformData && PlatformData->Mips.Num() == 1)
		{
			PlatformData->Mips[0].BulkData.ClearBulkDataFlags(BULKDATA_SingleUse);
		}
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceAllocation);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceAllocation, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);
	}

	Texture->SRGB = bSRGB;
	Texture->Filter = TF_Nearest;

	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;

	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TextureResourceUpdate);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TextureResourceUpdate, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		Texture->UpdateResource();
	}

	return Texture;
}

UTexture2D* FNoiseMap::GenerateNoiseTexture(const int32 MapWidth, const int32 MapHeight, const FNoiseMapGenerationParameters& InGenerationParameters)
{
	const FNoiseMap NoiseMap = GenerateNoiseMap(MapWidth, MapHeight, InGenerationParameters);

	return NoiseMap.GenerateTexture();
}

FNoiseMap FNoiseMap::GenerateSamplingWindow(int32 MapWidth, int32 MapHeight, const FIntPoint& StartSample, const FNoiseMapGenerationParameters& InGenerationParameters)
{
	if (MapWidth < 2 || MapHeight < 2)
	{
		return FNoiseMap();
	}

	if (StartSample.X < 0 || StartSample.Y < 0 || StartSample.X >= MapWidth - 1 || StartSample.Y >= MapHeight - 1)
	{
		return FNoiseMap();
	}

	constexpr int32 WindowSize = 2;

	FNoiseMap NoiseMap(WindowSize, WindowSize, InGenerationParameters);

	if (!NoiseMap.IsValid())
	{
		return FNoiseMap();
	}

	const FPWGTerrainNoiseSampler Sampler(NoiseMap.GenerationParameters);

	if (!Sampler.IsValid())
	{
		return FNoiseMap();
	}

	for (int32 Y = -Padding; Y < WindowSize + Padding; Y++)
	{
		for (int32 X = -Padding; X < WindowSize + Padding; X++)
		{
			const int32 SourceX = StartSample.X + X;
			const int32 SourceY = StartSample.Y + Y;

			const float NoiseValue = Sampler.SampleNormalized(SourceX, SourceY, MapWidth, MapHeight);

			NoiseMap.SetValue(X, Y, NoiseValue);
		}
	}

	NoiseMap.GenerateColors();

	return NoiseMap;
}

void FNoiseMap::GenerateColors()
{
	Colors.SetNumUninitialized(Width * Height);

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			Colors[GetIndex(X, Y)] = NoiseToColor(Value(X, Y));
		}
	}
}

void FNoiseMap::GenerateColors(const TArray<FTerrainType>& TerrainTypes)
{
	GenerateColors(TerrainTypes, FTerrainProfilingContext());
}

void FNoiseMap::GenerateColors(const TArray<FTerrainType>& TerrainTypes, const FTerrainProfilingContext& ProfilingContext)
{
	if (!IsValid())
	{
		return;
	}

	TArray<FTerrainType> SortedTerrainTypes = [&TerrainTypes, &ProfilingContext]()
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TexturePalettePreparation);
		PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TexturePalettePreparation, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

		TArray<FTerrainType> Result = TerrainTypes;
		FPWGTerrainTypeEvaluator::SortTerrainTypes(Result);

		return Result;
	}();

	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_TexturePixelColorGeneration);
	PWG_PROFILE_CHUNK_SCOPE(ProfilingContext.Profiler, TexturePixelColorGeneration, ProfilingContext.ChunkCoordinate, ProfilingContext.LOD, ProfilingContext.RequestID);

	if (SortedTerrainTypes.IsEmpty())
	{
		GenerateColors();
		return;
	}

	for (int32 Y = 0; Y < Height; Y++)
	{
		for (int32 X = 0; X < Width; X++)
		{
			const float NoiseValue = Value(X, Y);

			const int32 TerrainTypeIndex = FPWGTerrainTypeEvaluator::FindTerrainTypeIndex(NoiseValue, SortedTerrainTypes);

			Colors[GetIndex(X, Y)] = SortedTerrainTypes.IsValidIndex(TerrainTypeIndex)
				? SortedTerrainTypes[TerrainTypeIndex].Color
				: FColor::Black;
		}
	}
}

bool FNoiseMap::IsValid() const
{
	if (Width <= 0 || Height <= 0)
	{
		return false;
	}

	const int64 Num = static_cast<int64>(Width) * Height;
	const int64 PaddedWidth = static_cast<int64>(Width) + Padding * 2;
	const int64 PaddedHeight = static_cast<int64>(Height) + Padding * 2;

	const int64 PaddedNum = PaddedWidth * PaddedHeight;

	return Num <= MAX_int32 && PaddedNum <= MAX_int32 && Values.Num() == PaddedNum && Colors.Num() == Num;
}

int32 FNoiseMap::GetIndex(const int32 X, const int32 Y) const
{
	return Y * Width + X;
}

void FNoiseMap::SetValue(const int32 X, const int32 Y, const float InValue)
{
	if (!IsValidPaddedCoordinate(X, Y))
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::SetValue - Invalid coordinate: (%d, %d)"), X, Y);
		return;
	}

	Values[GetPaddedIndex(X, Y)] = InValue;
}


void FNoiseMap::SetValueAndColor(const int32 X, const int32 Y, const float InValue, const FColor InColor)
{
	if (!IsValidCoordinate(X, Y))
	{
		return;
	}

	Values[GetPaddedIndex(X, Y)] = InValue;
	Colors[GetIndex(X, Y)] = InColor;
}

FColor FNoiseMap::NoiseToColor(const float NoiseValue)
{
	const uint8 Gray = FMath::RoundToInt(FMath::Clamp(NoiseValue, 0.0f, 1.0f) * 255.0f);

	return FColor(Gray, Gray, Gray, 255);
}

void FNoiseMap::Normalize(ENoiseNormalizeMode NormalizeMode)
{
	if (!IsValid())
	{
		UE_LOG(ProceduralWorldGeneration, Warning, TEXT("NoiseMap::Normalize - Invalid noise map"));
		return;
	}

	float MinValue = BIG_NUMBER;
	float MaxValue = -BIG_NUMBER;

	if (NormalizeMode == ENoiseNormalizeMode::Local)
	{
		for (int32 Y = 0; Y < Height; Y++)
		{
			for (int32 X = 0; X < Width; X++)
			{
				const float NoiseValue = Value(X, Y);

				MinValue = FMath::Min(MinValue, NoiseValue);
				MaxValue = FMath::Max(MaxValue, NoiseValue);
			}
		}
	}
	else
	{
		float MaxAmplitude = 0.0f;
		float Amplitude = 1.0f;

		for (int32 Octave = 0; Octave < GenerationParameters.Octaves; Octave++)
		{
			MaxAmplitude += Amplitude;
			Amplitude *= GenerationParameters.Persistence;
		}

		MinValue = -MaxAmplitude;
		MaxValue = MaxAmplitude;
	}

	const float Range = MaxValue - MinValue;

	if (FMath::IsNearlyZero(Range))
	{
		Values.Init(0.5f, Values.Num());
	}
	else
	{
		const float InvRange = 1.0f / Range;

		for (float& Value : Values)
		{
			Value = FMath::Clamp((Value - MinValue) * InvRange, 0.0f, 1.0f);
		}
	}

	GenerateColors();
}

bool FNoiseMap::IsValidPaddedCoordinate(const int32 X, const int32 Y) const
{
	return X >= -Padding && X < Width + Padding && Y >= -Padding && Y < Height + Padding;
}

int32 FNoiseMap::GetPaddedIndex(const int32 X, const int32 Y) const
{
	return (Y + Padding) * GetPaddedWidth() + X + Padding;
}

bool FNoiseMap::IsValidSampleCoordinate(double X, double Y) const
{
	if (!FMath::IsFinite(X) || !FMath::IsFinite(Y))
	{
		return false;
	}

	return Width > 0
		&& Height > 0
		&& X >= -Padding
		&& Y >= -Padding
		&& X <= Width + Padding - 1
		&& Y <= Height + Padding - 1;
}

bool FNoiseMap::TrySampleValue(double X, double Y, float& OutValue) const
{
	OutValue = 0.f;

	if (!IsValid() || !IsValidSampleCoordinate(X, Y))
	{
		return false;
	}

	const int32 X0 = FMath::FloorToInt(X);
	const int32 Y0 = FMath::FloorToInt(Y);

	const int32 X1 = FMath::Min(X0 + 1, Width + Padding - 1);
	const int32 Y1 = FMath::Min(Y0 + 1, Height + Padding - 1);

	const float AlphaX = static_cast<float>(X - X0);
	const float AlphaY = static_cast<float>(Y - Y0);

	const float V00 = Value(X0, Y0);
	const float V10 = Value(X1, Y0);
	const float V01 = Value(X0, Y1);
	const float V11 = Value(X1, Y1);

	const float Top = FMath::Lerp(V00, V10, AlphaX);
	const float Bottom = FMath::Lerp(V01, V11, AlphaX);

	OutValue = FMath::Lerp(Top, Bottom, AlphaY);

	return true;
}