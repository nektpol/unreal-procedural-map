// Developed by Neko Creative Technologies
#include "Hydrology/PWGHydrologyLibrary.h"
#include "Hydrology/PWGHydrologyGrid.h"
#include "Hydrology/PWGDrainage.h"
#include "Hydrology/PWGBasins.h"
#include "Hydrology/PWGRiverNetwork.h"
#include "Hydrology/PWGRiverPaths.h"
#include "Terrain/Modifiers/PWGModifierLibrary.h"

#include "Materials/MaterialInstanceDynamic.h"

void UPWGWaterEnvironment::ApplyBankSettings(FPWGModifierRecord& Record) const
{
	Record.BankWetCoreCm = 100. * WetBandMeters;
	auto& Profile = Record.Profile;
	Profile.Wetness = MoistureStrength;
	Profile.WetnessReach = Record.BankWetCoreCm + 100. * MoistureReachMeters;
	Profile.bSuppressFoliage = bSuppressFoliage;
	Profile.Clearance = 100.f * FoliageClearanceMeters;
	Profile.FoliageTags = FoliageTags;
}

UMaterialInterface* UPWGWaterAppearance::CreateSurfaceMaterial(UObject* Outer) const
{
	if (!Material) return nullptr;
	auto* Instance = UMaterialInstanceDynamic::Create(Material, Outer);
	Instance->SetVectorParameterValue(TEXT("ShallowWaterColor"), ShallowColor);
	Instance->SetVectorParameterValue(TEXT("DeepWaterColor"), DeepColor);

	// Scale the authored parent values once so rebuilding never compounds overrides.
	auto Scale = [&](FName Parameter, float Factor)
	{
		float Base;
		if (Material->GetScalarParameterValue(FMaterialParameterInfo(Parameter), Base))
			Instance->SetScalarParameterValue(Parameter, Base * Factor);
	};
	Scale(TEXT("FoamOpacity"), FMath::Clamp(FoamStrength, 0.f, 1.f));
	Scale(TEXT("SurfaceFoamStrength"), FMath::Clamp(FoamStrength, 0.f, 1.f));
	Instance->SetScalarParameterValue(TEXT("HydrologyFoamStrength"), FMath::Clamp(FoamStrength,0.f,1.f));
	Instance->SetScalarParameterValue(TEXT("CurrentAnimationScale"), FMath::Max(0.f, FlowAnimationScale));
	static const FName Speeds[] = {
		TEXT("WaveSpeedA X"), TEXT("WaveSpeedA Y"), TEXT("WaveSpeedB X"), TEXT("WaveSpeedB Y"),
		TEXT("FoamAnimationSpeed"), TEXT("SurfaceFoamSpeedA X"), TEXT("SurfaceFoamSpeedA Y"),
		TEXT("SurfaceFoamSpeedB X"), TEXT("SurfaceFoamSpeedB Y"),
		TEXT("FoamDistortionSpeed X"), TEXT("FoamDistortionSpeed Y")
	};
	for (FName Parameter : Speeds) Scale(Parameter, FMath::Max(0.f, FlowAnimationScale));
	return Instance;
}

UPWGWaterDefinition* UPWGHydrologyLibrary::FindWaterDefinition(FName Id) const
{
	if (Id.IsNone()) return nullptr;
	if (Ocean && Ocean->WaterId == Id) return Ocean;
	for (const auto& R : Rivers) if (R && R->WaterId == Id) return R;
	for (const auto& L : Lakes) if (L && L->WaterId == Id) return L;
	return nullptr;
}

UPWGRiverDefinition* UPWGHydrologyLibrary::SelectRiver(float Flow) const
{
	if (!FMath::IsFinite(Flow)) return nullptr;
	Flow = FMath::Clamp(Flow,0.f,1.f);
	UPWGRiverDefinition* Best = nullptr;
	for (const auto& R : Rivers)
		if (R && R->MinimumFlow <= Flow && (!Best || R->MinimumFlow > Best->MinimumFlow))
			Best = R.Get();
	return Best;
}

UPWGLakeDefinition* UPWGHydrologyLibrary::SelectLake(float Height) const
{
	if (!FMath::IsFinite(Height)) return nullptr;
	UPWGLakeDefinition* Best = nullptr;
	UPWGLakeDefinition* Lowest = nullptr;
	for (const auto& L : Lakes)
	{
		if (!L) continue;
		if (!Lowest || L->MinimumElevationMeters < Lowest->MinimumElevationMeters) Lowest = L.Get();
		if (L->MinimumElevationMeters <= Height && (!Best || L->MinimumElevationMeters > Best->MinimumElevationMeters))
			Best = L.Get();
	}
	return Best ? Best : Lowest;
}

bool UPWGHydrologyLibrary::ValidateHydrology(const UPWGModifierLibrary* Modifiers, TArray<FString>& Errors) const
{
	Errors.Reset();
	auto Positive = [](float V) { return FMath::IsFinite(V) && V > 0; };
	auto NonNegative = [](float V) { return FMath::IsFinite(V) && V >= 0; };
	auto Unit = [](float V) { return V >= 0 && V <= 1; };
	if (!Generation || Generation->CellsPerRegion < 1 ||
		!Positive(Generation->SampleSpacingMeters) || Generation->CacheBudgetMiB < 1 ||
		Generation->MaxConcurrentRegions < 1 || Generation->PrefetchRings < 0 || Generation->MaxCachedGrids < 0 ||
		!FPWGHydrologyLayout{Generation->CellsPerRegion,Generation->SampleSpacingMeters*100.,Generation->CacheBudgetMiB}.Bytes())
		Errors.Add(TEXT("Assign valid generation settings and check grid dimensions and streaming limits."));
	if (!Drainage || !Unit(Drainage->RunoffCoefficient) || !Unit(Drainage->RainfallInfluence) || !Unit(Drainage->Evaporation) ||
		!Positive(Drainage->RiverDensity) || !Positive(Drainage->MinimumCatchmentKm2) ||
		!NonNegative(Drainage->MinimumRiverLengthMeters) || !Positive(Drainage->MinimumLakeAreaM2) ||
		!NonNegative(Drainage->MinimumLakeDepthMeters) || !Positive(Drainage->FullFlowRunoffKm2) ||
		Drainage->MaxCarvingSegments<1 || Drainage->MaxCarvingPoints<2 ||
		!Positive(Drainage->MaximumCarveMeters) || (Drainage->bAllowWaterfalls && !Positive(Drainage->WaterfallDropMeters)))
		Errors.Add(TEXT("Assign valid drainage settings and check runoff, basin and channel limits."));

	if (Generation && Drainage)
	{
		FPWGHydrologyLayout Layout{Generation->CellsPerRegion,Generation->SampleSpacingMeters*100.,Generation->CacheBudgetMiB};
		FIntPoint First;
		FPWGDrainage Routing;
		FPWGBasinSolver Solver;
		FPWGRiverSolver RiversSolver;
		FPWGRiverPaths Paths;
		FString PathError;
		if (!Paths.Capture(*this,Modifiers,0,PathError)) Errors.Add(PathError);
		if (!Layout.Expand(FIntPoint::ZeroValue,Generation->PrefetchRings,First) ||
			(Routing.Capture(Drainage) && Solver.Capture(*this) && RiversSolver.Capture(*this) &&
			Layout.Bytes()+Routing.ExtraBytes(Layout.Cells)+Solver.ExtraBytes(Layout.Cells)+RiversSolver.ExtraBytes(Layout.Cells)+
			(Paths.Enabled ? FPWGRiverPaths::ExtraBytes(Layout.Cells) : 0)>int64(Layout.BudgetMiB)*1024*1024))
			Errors.Add(TEXT("Check connected grid dimensions, reduce prefetch rings or increase the cache budget."));
	}
	TSet<FName> Ids;
	auto Check = [&](const UPWGWaterDefinition* D, const FString& Slot)
	{
		if (!D)
		{
			Errors.Add(Slot + TEXT(" is missing."));
			return false;
		}
		if (D->WaterId.IsNone() || Ids.Contains(D->WaterId) || D->WaterType.IsNone())
			Errors.Add(Slot + TEXT(" needs a unique Water ID and a water type."));
		Ids.Add(D->WaterId);
		auto* A = D->Appearance.Get();
		auto* E = D->Environment.Get();
		if (!A || !Unit(A->FoamStrength) || !NonNegative(A->FlowAnimationScale))
			Errors.Add(Slot + TEXT(" needs valid appearance settings."));
		if (!E || !NonNegative(E->MoistureReachMeters) || !Unit(E->MoistureStrength) ||
			!NonNegative(E->FoliageClearanceMeters) || !NonNegative(E->WetBandMeters) || !NonNegative(E->FloodMarginMeters))
			Errors.Add(Slot + TEXT(" needs valid bank settings."));
		return true;
	};
	Check(Ocean, TEXT("Ocean"));
	TSet<float> Flows, Heights;
	for (int32 I=0; I<Rivers.Num(); ++I)
	{
		const auto& R = Rivers[I];
		const FString Slot = FString::Printf(TEXT("Rivers[%d]"),I);
		if (!Check(R, Slot)) continue;
		if (!Unit(R->MinimumFlow) || Flows.Contains(R->MinimumFlow))
			Errors.Add(Slot + TEXT(" needs a unique minimum flow in [0,1]."));
		else Flows.Add(R->MinimumFlow);
		if (!Positive(R->WidthMeters) || !Positive(R->DepthMeters) || !NonNegative(R->BankWidthMeters) ||
			!NonNegative(R->SpeedMetersPerSecond) || !Unit(R->MeanderStrength) ||
			(Drainage && R->DepthMeters > Drainage->MaximumCarveMeters))
			Errors.Add(Slot + TEXT(" has invalid dimensions, carving depth, speed or meander."));
		const auto* M = Modifiers ? Modifiers->ResolveModifier(R->ChannelModifierId) : nullptr;
		if (!M || M->Profile.Shape != EPWGModifierShape::OpenCorridor || M->Profile.Operation != EPWGHeightOperation::Carve)
			Errors.Add(Slot + TEXT(" must reference an open carve corridor in the modifier library."));
	}
	if (!Flows.Contains(0.f)) Errors.Add(TEXT("Include a river with minimum flow zero."));
	if (Lakes.IsEmpty()) Errors.Add(TEXT("Include a lake definition."));
	for (int32 I=0; I<Lakes.Num(); ++I)
	{
		const auto& L = Lakes[I];
		const FString Slot = FString::Printf(TEXT("Lakes[%d]"),I);
		if (!Check(L, Slot)) continue;
		if (!FMath::IsFinite(L->MinimumElevationMeters) || Heights.Contains(L->MinimumElevationMeters))
			Errors.Add(Slot + TEXT(" needs a unique finite elevation."));
		else Heights.Add(L->MinimumElevationMeters);
		if (!Positive(L->MaximumDepthMeters) || !NonNegative(L->ShoreWidthMeters))
			Errors.Add(Slot + TEXT(" has invalid depth or shore width."));
	}
	return Errors.IsEmpty();
}
