// Developed by Neko Creative Technologies
#pragma once

#include "ProceduralMeshComponent.h"
#include "PWGCollisionMeshComponent.generated.h"

// UE 5.9 uses the provider ID to distinguish complex collision with identical body settings.
UCLASS()
class UPWGCollisionMeshComponent final : public UProceduralMeshComponent
{
	GENERATED_BODY()
public:
	virtual void GetMeshId(FString& OutMeshId) override;
};
