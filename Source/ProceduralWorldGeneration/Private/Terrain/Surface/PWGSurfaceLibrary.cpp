// Developed by Neko Creative Technologies
#include "Terrain/Surface/PWGSurfaceLibrary.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Biomes/PWGBiomeSampler.h"

UPWGSurfaceDefinition* UPWGSurfaceLibrary::ResolveSurface(FName SurfaceId) const
{
	if (!SurfaceId.IsNone())
	{
		const auto* Entry = Surfaces.Find(SurfaceId);
		if (Entry && IsValid(Entry->Get())) return Entry->Get();
	}
	return IsValid(Fallback.Get()) ? Fallback.Get() : nullptr;
}

UPWGSurfaceDefinition* APWGTerrainManager::ResolveBiomeSurface(FName BiomeId) const
{
	if (!IsValid(SurfaceLibrary.Get()) || BiomeId.IsNone()) return nullptr;
	// Match the sampler's filtering, first valid duplicate and empty-palette fallback.
	const auto Sampler = MakeBiomeSampler();
	for (const auto& Rule : Sampler.GetRules())
	{
		if (Rule.Id == BiomeId)
			return SurfaceLibrary->ResolveSurface(Rule.SurfaceId.IsNone() ? Rule.Id : Rule.SurfaceId);
	}
	return nullptr;
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UPWGSurfaceDefinition::IsDataValid(FDataValidationContext& Context) const
{
	auto Result = Super::IsDataValid(Context);
	auto Error = [&](const TCHAR* Message)
	{
		Context.AddError(FText::FromString(Message));
		Result = EDataValidationResult::Invalid;
	};
	if (Primary.BaseColor.IsNull()) Error(TEXT("Assign a primary base colour texture."));
	if (Secondary.BaseColor.IsNull() && (!Secondary.Normal.IsNull() || !Secondary.PackedARH.IsNull()))
		Error(TEXT("Secondary maps require a secondary base colour texture."));
	if (!(TileSize > 0 && PatchSize > 0 && BlendSharpness > 0))
		Error(TEXT("Tile size, patch size and blend sharpness must be positive."));
	if (!(RockStartDegrees >= 0 && RockStartDegrees < RockFullDegrees && RockFullDegrees <= 90))
		Error(TEXT("Rock slope must start below full exposure and stay within 0 to 90 degrees."));
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}

EDataValidationResult UPWGSurfaceLibrary::IsDataValid(FDataValidationContext& Context) const
{
	auto Result = Super::IsDataValid(Context);
	if (Surfaces.IsEmpty() && !IsValid(Fallback.Get()))
	{
		Context.AddError(FText::FromString(TEXT("Assign a surface mapping or fallback.")));
		Result = EDataValidationResult::Invalid;
	}
	for (const auto& Pair : Surfaces)
	{
		if (Pair.Key.IsNone() || !IsValid(Pair.Value.Get()))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("Surface '%s' needs both a name and a definition."), *Pair.Key.ToString())));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
