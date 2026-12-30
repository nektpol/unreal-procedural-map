// Developed by Neko Creative Technologies
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PWGSurfaceLibrary.generated.h"

class UTexture2D;
class UTexture2DArray;

/** Aligned indices for colour, normal and ARH. Absent secondary layers reuse Primary. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGSurfaceSlices
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	int32 Primary = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	int32 Secondary = INDEX_NONE;
};

/** Source maps for a single world-aligned ground layer. Texture loading belongs to the library builder. */
USTRUCT(BlueprintType)
struct PROCEDURALWORLDGENERATION_API FPWGSurfaceTextures
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Textures")
	TSoftObjectPtr<UTexture2D> BaseColor;

	/** Optional tangent-space normal map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Textures")
	TSoftObjectPtr<UTexture2D> Normal;

	/** Optional linear data. R = ambient occlusion, G = roughness, B = height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Textures")
	TSoftObjectPtr<UTexture2D> PackedARH;
};

/** Reusable ground recipe. Climate, altitude thresholds and vegetation remain outside the surface. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGSurfaceDefinition : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Layers")
	FPWGSurfaceTextures Primary;

	/** Leave empty for a single layer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Layers")
	FPWGSurfaceTextures Secondary;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance", meta=(HideAlphaChannel))
	FLinearColor Tint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mapping", meta=(ClampMin="0.01", Units="m"))
	float TileSize = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mapping", meta=(ClampMin="-360", ClampMax="360"))
	float RotationDegrees = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Mapping", meta=(ClampMin="0", ClampMax="4"))
	float NormalStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance", meta=(ClampMin="0", ClampMax="2"))
	float Saturation = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance", meta=(ClampMin="0", ClampMax="4"))
	float Brightness = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance", meta=(ClampMin="0", ClampMax="4"))
	float Contrast = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Appearance", meta=(ClampMin="0", ClampMax="1"))
	float Roughness = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Variation", meta=(ClampMin="1", Units="m"))
	float PatchSize = 75.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Variation", meta=(ClampMin="0", ClampMax="1"))
	float VariationStrength = 0.25f;

	/** Linear colour multipliers for low and high regions of the world-space patch noise. White is neutral. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Variation", meta=(HideAlphaChannel))
	FLinearColor LowPatchTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Variation", meta=(HideAlphaChannel))
	FLinearColor HighPatchTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blending", meta=(ClampMin="0.01", ClampMax="16"))
	float BlendSharpness = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blending", meta=(ClampMin="0", ClampMax="1"))
	float HeightBlendStrength = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment", meta=(ClampMin="0", ClampMax="90"))
	float RockStartDegrees = 32.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment", meta=(ClampMin="0", ClampMax="90"))
	float RockFullDegrees = 58.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment", meta=(ClampMin="0", ClampMax="1"))
	float SnowRetention = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Environment", meta=(ClampMin="0", ClampMax="1"))
	float WetnessResponse = 1.0f;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/** Style-specific mapping. Keys are stable names, never texture slice indices or map iteration order. */
UCLASS(BlueprintType)
class PROCEDURALWORLDGENERATION_API UPWGSurfaceLibrary : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces")
	TMap<FName, TObjectPtr<UPWGSurfaceDefinition>> Surfaces;

	/** Optional substitute for a missing mapping. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces")
	TObjectPtr<UPWGSurfaceDefinition> Fallback;

	UFUNCTION(BlueprintPure, Category="PWG|Surfaces")
	UPWGSurfaceDefinition* ResolveSurface(FName SurfaceId) const;

	/** Per-slice square resolution. Use a power of two. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Texture Arrays", meta=(ClampMin="64", ClampMax="4096"))
	int32 ArrayResolution = 1024;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	TObjectPtr<UTexture2DArray> BaseColorArray;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	TObjectPtr<UTexture2DArray> NormalArray;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	TObjectPtr<UTexture2DArray> PackedARHArray;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	TMap<FName, FPWGSurfaceSlices> BuiltSlices;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Texture Arrays")
	FPWGSurfaceSlices BuiltFallback;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, Transient, Category="Texture Arrays", meta=(MultiLine=true))
	FString ArrayBuildReport;
#endif

#if WITH_EDITOR
	/** Check all inputs and output paths without modifying generated data. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Texture Arrays")
	void ValidateTextureArrays();

	/** Stage and build all arrays. Save the library and generated assets together. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Texture Arrays")
	void BuildTextureArrays();

	bool PrepareTextureArrays(bool bBuild);

	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
