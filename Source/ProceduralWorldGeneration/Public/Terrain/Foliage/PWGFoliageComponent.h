// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PWGFoliageComponent.generated.h"

struct FChunkGenerationParameters;
struct FProcMeshSection;
class UStaticMesh;
class UPWGFoliageDefinition;

/** One distance batch for cosmetic grass. */
UCLASS()
class PROCEDURALWORLDGENERATION_API UPWGFoliageComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	/** Configure a non-interactive batch owned by a terrain chunk. */
	UPWGFoliageComponent();

	/** Drop all transforms and the previous mesh assignment. */
	void ResetGrass();

	/** Project seeded grass candidates onto the accepted visual terrain section. */
	void BuildGrass(const FChunkGenerationParameters& Params, FIntPoint Coord, const FProcMeshSection& Section,
		UPWGFoliageComponent& Medium, UPWGFoliageComponent& NearBatch);

	/** Project one independent layer into three disjoint distance batches. */
	void BuildLayer(const FChunkGenerationParameters& Params, FIntPoint Coord, const FProcMeshSection& Section, const UPWGFoliageDefinition* D, uint32 SeedSalt, UPWGFoliageComponent& Medium, UPWGFoliageComponent& NearBatch);

private:
	/** Replace one disjoint set of local transforms and its camera distance limit. */
	void ApplyBatch(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, int32 EndDistance);
};
