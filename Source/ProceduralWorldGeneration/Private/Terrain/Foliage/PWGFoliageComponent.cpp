// Developed by Neko Creative Technologies
#include "Terrain/Foliage/PWGFoliageComponent.h"
#include "Terrain/Foliage/PWGFoliageDefinition.h"
#include "Generation/PWGChunkGenerationParameters.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "PWGGrassPlacement.h"

UPWGFoliageComponent::UPWGFoliageComponent()
{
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

	const float FloorHeight = FMath::Max(D->MinimumHeight, Params.WaterLevel + D->ShoreClearance);
	const uint32 Seed = uint32(Params.NoiseGenerationParameters.Seed) + uint32(D->SeedOffset) + SeedSalt;
	const PWGGrass::Settings Settings{Coord.X, Coord.Y, Seed, Params.GetChunkWorldSize(), D->Spacing, D->Density,
		D->PatchSize, FloorHeight, D->MaximumHeight, D->MaxSlopeDegrees, D->MinScale, FMath::Max(D->MinScale, D->MaxScale)};

	TArray<FTransform> Batches[3];
	auto Read = [&Section](int32 Index)
	{
		const auto& P = Section.ProcVertexBuffer[Section.ProcIndexBuffer[Index]].Position;
		return PWGGrass::Point{P.X, P.Y, P.Z};
	};
	auto Emit = [&Batches, D](uint32, PWGGrass::Point P, double Yaw, double Scale, double Rank)
	{
		auto& Transforms = Batches[PWGGrass::Band(Rank, D->FarFraction, D->MediumFraction)];
		Transforms.Emplace(FRotator(0, Yaw, 0), FVector(P.X, P.Y, P.Z), FVector(Scale));
	};
	PWGGrass::Generate(Settings, Section.ProcIndexBuffer.Num(), Read, Emit);

	const int32 FarEnd = FMath::Max(0, D->CullDistance);
	const int32 MediumEnd = FMath::Clamp(D->MediumDistance, 1, FarEnd > 0 ? FarEnd : MAX_int32);
	const int32 NearEnd = FMath::Clamp(D->NearDistance, 1, MediumEnd);
	ApplyBatch(D->Mesh.Get(), Batches[0], FarEnd);
	Medium.ApplyBatch(D->Mesh.Get(), Batches[1], MediumEnd);
	NearBatch.ApplyBatch(D->Mesh.Get(), Batches[2], NearEnd);
}

void UPWGFoliageComponent::ApplyBatch(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, int32 EndDistance)
{
	ClearInstances();
	SetStaticMesh(Mesh);
	SetCullDistances(0, EndDistance);
	if (!Transforms.IsEmpty()) AddInstances(Transforms, false, false, false);
	SetVisibility(!Transforms.IsEmpty());
}
