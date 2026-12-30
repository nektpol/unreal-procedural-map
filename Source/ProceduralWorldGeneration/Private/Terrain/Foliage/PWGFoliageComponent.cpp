// Developed by Neko Creative Technologies
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"
#include "Generation/PWGChunkGenerationParameters.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "PWGGrassBuild.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Biomes/PWGBiomeSampler.h"
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Engine/Texture2DArray.h"
#include "Terrain/Actors/PWGTerrainManager.h"

UPWGFoliageComponent::UPWGFoliageComponent()
{
	// Cosmetic instances have no persistent index. Descending bulk removals can swap from the tail.
	SetRemoveSwap();
	SetVisibility(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	SetVisibleInRayTracing(false);
}

void UPWGFoliageComponent::ResetGrass()
{
	SetVisibility(false);
	if (GetInstanceCount() > 0) ClearInstances();
	if (GetStaticMesh()) SetStaticMesh(nullptr);
}

void UPWGFoliageComponent::BuildGrass(const FChunkGenerationParameters& Params, FIntPoint Coord, const FProcMeshSection& Section,
		UPWGFoliageComponent& Medium, UPWGFoliageComponent& NearBatch)
{
	BuildLayer(Params, Coord, Section, Params.GrassDefinition.Get(), 0, Medium, NearBatch);
}

void UPWGFoliageComponent::BuildLayer(const FChunkGenerationParameters& Params, FIntPoint Coord, const FProcMeshSection& Section, const UPWGFoliageDefinition* D, uint32 SeedSalt, UPWGFoliageComponent& Medium, UPWGFoliageComponent& NearBatch)
{
	if (!IsValid(D) || !IsValid(D->Mesh.Get()))
	{
		ResetGrass();
		Medium.ResetGrass();
		NearBatch.ResetGrass();
		return;
	}

	const AActor* Chunk = GetOwner();
	FPWGGrassBuild Build(Params, Coord, *D, SeedSalt, Chunk ? Cast<APWGTerrainManager>(Chunk->GetOwner()) : nullptr,
		Chunk ? FVector2D(Chunk->GetActorLocation()) : FVector2D::ZeroVector);
	Build.Generate(FPWGGrassSurface(Section));
	UPWGFoliageComponent* Targets[] = {this, &Medium, &NearBatch};
	int32 Remaining = MAX_int32;
	while (Build.BandIndex < 3) Build.Submit(*Targets[Build.BandIndex], D->Mesh.Get(), Remaining);
}

FPWGGrassSurface::FPWGGrassSurface(const FProcMeshSection& Section)
	: Indices(Section.ProcIndexBuffer)
{
	Positions.Reserve(Section.ProcVertexBuffer.Num());
	for (const auto& Vertex : Section.ProcVertexBuffer) Positions.Add(Vertex.Position);
}

FPWGGrassBuild::FPWGGrassBuild(const FChunkGenerationParameters& Params, FIntPoint InCoord,
	const UPWGFoliageDefinition& D, uint32 SeedSalt, const APWGTerrainManager* Manager, FVector2D InOrigin)
	: Coord(InCoord), Origin(InOrigin), WaterLevel(Params.WaterLevel), FarFraction(D.FarFraction),
	  MediumFraction(D.MediumFraction), TintStrength(Manager ? FMath::Clamp(Manager->BiomeTintStrength * D.GroundTintInfluence, 0.f, 1.f) : 0.f),
	  bFilter(!D.BiomeResponses.IsEmpty())
{
	MinimumBankWetness = D.MinimumBankWetness;
	const float FloorHeight = FMath::Max(D.MinimumHeight, WaterLevel + D.ShoreClearance);
	const uint32 Seed = uint32(Params.NoiseGenerationParameters.Seed) + uint32(D.SeedOffset) + SeedSalt;
	Settings = {Coord.X, Coord.Y, Seed, Params.GetChunkWorldSize(), D.Spacing, D.Density,
		D.PatchSize, FloorHeight, D.MaximumHeight, D.MaxSlopeDegrees, D.MinScale, FMath::Max(D.MinScale, D.MaxScale)};
	if (Manager)
		FPWGFoliageMask::Capture(*Manager,FBox2D(Origin,Origin).ExpandBy(Settings.Size*.5),D,Masks);
	if (Manager && (TintStrength > 0.f || bFilter))
	{
		Sampler.Emplace(Manager->MakeBiomeSampler());
		const auto* Lib = Manager->SurfaceLibrary.Get();
		if (Manager->SurfaceMaterial && Lib && Lib->BaseColorArray && Lib->NormalArray && Lib->PackedARHArray && Manager->SurfaceBlend.CellsPerChunk > 0)
		{
			const auto* Layers = Manager->EnvironmentLayers ? Manager->EnvironmentLayers.Get() : GetDefault<UPWGEnvironmentLayers>();
			Snow.Emplace(*Layers);
		}
		for (const auto& Rule : Sampler->GetRules())
		{
			Responses.Add(D.BiomeResponses.FindRef(Rule.Id));
			if (Snow)
			{
				const auto* Def = Lib->ResolveSurface(Rule.SurfaceId.IsNone() ? Rule.Id : Rule.SurfaceId);
				Snow->Retention.Add(Def ? Def->SnowRetention : 0.f);
			}
		}
	}
	EndDistances[0] = FMath::Max(0, D.CullDistance);
	EndDistances[1] = FMath::Clamp(D.MediumDistance, 1, EndDistances[0] > 0 ? EndDistances[0] : MAX_int32);
	EndDistances[2] = FMath::Clamp(D.NearDistance, 1, EndDistances[1]);
}

void FPWGGrassBuild::Generate(const FPWGGrassSurface& Surface)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_GrassPlacement);
	auto Read = [&Surface](int32 Index)
	{
		const auto& P = Surface.Positions[Surface.Indices[Index]];
		return PWGGrass::Point{P.X, P.Y, P.Z};
	};
	auto Emit = [&](uint32 Key, PWGGrass::Point P, double Yaw, double Scale, double Rank)
	{
		const FVector2D WorldXY = Origin + FVector2D(P.X,P.Y);
		float Wetness = 0.f;
		for (const auto& Mask : Masks)
		{
			if (Mask.Contains(WorldXY)) return;
			if (Wetness < MinimumBankWetness) Wetness = FMath::Max(Wetness, Mask.BankWetness(WorldXY));
		}
		if (Wetness < MinimumBankWetness) return;
		const int32 Band = PWGGrass::Band(Rank, FarFraction, MediumFraction);
		if (Sampler.IsSet())
		{
			const auto Sample = Sampler->Evaluate(WorldXY, (float(P.Z) - WaterLevel) * .01f);
			if (Sample.Dominant == INDEX_NONE && bFilter) return;
			float Coverage = Sample.Dominant == INDEX_NONE ? 1.f : 0.f, Size = 1.f;
			FLinearColor Delta = FLinearColor::Transparent;
			for (int32 I = 0; I < Sample.Weights.Num(); ++I)
			{
				const auto& Rule = Sampler->GetRules()[I];
				float W = Sample.Weights[I];
				// Universal surfaces use the palette weights directly. Only legacy terrain
				// amplifies particular regions with its vertex masks.
				if (!Snow && Sample.TundraCoverage > 0.f)
				{
					W = FMath::Lerp(W, Rule.bTundraSurface ? W / Sample.TundraWeight : 0.f, Sample.TundraCoverage);
				}
				if (!Snow && Sample.DesertCoverage > 0.f)
				{
					// Use the same mask as the terrain. At full coverage only desert rules contribute.
					W = FMath::Lerp(W, Rule.bDesertSurface ? Sample.Weights[I] / Sample.DesertWeight : 0.f, Sample.DesertCoverage);
				}
				Coverage += W * Responses[I].Coverage;
				Size += W * (Responses[I].Scale - 1.f);
				if (TintStrength > 0.f) Delta += (Rule.GroundTint.GetClamped(0.f, 2.f) - FLinearColor::White) * W;
			}
			// A separate stable draw avoids biasing scale, patch shape or visibility bands.
			float Cover = Sample.SnowCoverage;
			if (Snow)
			{
				float Retention = 0.f;
				for (int32 I=0; I<Sample.Weights.Num(); ++I) Retention += Sample.Weights[I] * Snow->Retention[I];
				Cover = Snow->Potential((float(P.Z)-WaterLevel)*.01f, Sample.Temperature, Retention);
			}
			Coverage *= 1.f - Cover;
			const uint32 Salt = PWGGrass::Mix(uint32(Coord.X)) ^ PWGGrass::Mix(uint32(Coord.Y) + 0x9e3779b9u);
			if (Coverage < 1.f - UE_SMALL_NUMBER && PWGGrass::Unit(Key, Salt, Settings.Seed + 7) >= Coverage) return;
			Scale *= FMath::Clamp(Size, .1f, 2.f);
			if (TintStrength > 0.f)
			{
				TintData[Band].Append({Delta.R * TintStrength, Delta.G * TintStrength, Delta.B * TintStrength});
			}
		}
		auto& Transforms = Batches[Band];
		Transforms.Emplace(FRotator(0, Yaw, 0), FVector(P.X, P.Y, P.Z), FVector(Scale));
	};
	PWGGrass::Generate(Settings, Surface.Indices.Num(), Read, Emit);

	bReady.Store(true);
}

bool FPWGGrassBuild::Submit(UPWGFoliageComponent& Batch, UStaticMesh* Mesh, int32& Remaining)
{
	check(IsInGameThread() && bReady.Load() && BandIndex < 3);
	TRACE_CPUPROFILER_EVENT_SCOPE(PWG_GrassSubmission);
	const auto& Transforms = Batches[BandIndex];
	const auto& Tint = TintData[BandIndex];
	if (Offset == 0)
	{
		Batch.ClearInstances();
		Batch.SetStaticMesh(Mesh);
		Batch.SetCullDistances(0, EndDistances[BandIndex]);
		Batch.SetNumCustomDataFloats(Tint.IsEmpty() ? 0 : 3);
	}
	const int32 Count = FMath::Min(Transforms.Num() - Offset, Remaining);
	if (Count > 0)
	{
		if (Count == Transforms.Num())
		{
			Batch.AddInstances(Transforms, false, false, false);
		}
		else
		{
			const TArray<FTransform> Slice(Transforms.GetData() + Offset, Count);
			Batch.AddInstances(Slice, false, false, false);
		}
		if (!Tint.IsEmpty())
		{
			Batch.SetCustomData(Offset, Offset + Count - 1, MakeArrayView(Tint).Slice(Offset * 3, Count * 3), true);
		}
		Offset += Count;
		Remaining -= Count;
	}
	Batch.SetVisibility(Offset > 0);
	if (Offset == Transforms.Num())
	{
		++BandIndex;
		Offset = 0;
	}
	return BandIndex == 3;
}
