// Developed by Neko Creative technologies


#include "MapGenerator.h"

AMapGenerator::AMapGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
}

#if WITH_EDITOR
void AMapGenerator::PostEditChangeProperty(
	FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (!bAutoGenerate)
	{
		return;
	}

	if (PropertyChangedEvent.ChangeType & EPropertyChangeType::Interactive)
	{
		return;
	}

	const FName PropertyName =
		PropertyChangedEvent.GetMemberPropertyName();

	if (PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, MapWidth) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, MapHeight) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, CellSize) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, GenerationParameters) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, DrawType) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(AMapGenerator, TerrainPalette))
	{
		GenerateMap();
	}
}
#endif

void AMapGenerator::GenerateMap_Implementation()
{
}



