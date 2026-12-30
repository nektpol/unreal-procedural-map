// Developed by Neko Creative Technologies
#include "Terrain/Modifiers/PWGModifierLibrary.h"
#include "Terrain/Modifiers/PWGModifierGeometry.h"

namespace
{
	bool FailModifier(FString& Error, const TCHAR* Message)
	{
		Error = Message;
		return false;
	}

	bool ValidSettings(const FPWGModifierSettings& Settings)
	{
		return Settings.HeightSamplesPerAxis >= 2 && Settings.HeightSamplesPerAxis <= 64 &&
			FMath::IsFinite(Settings.CorridorSampleSpacing) && Settings.CorridorSampleSpacing >= 1.f &&
			Settings.SamplesPerSide >= 1 && Settings.SamplesPerSide <= 16 &&
			Settings.MaxCorridorStations >= 2 && Settings.MaxCorridorStations <= 8192 &&
			Settings.MaxPoints >= 3 && FMath::IsFinite(Settings.SplineTolerance) && Settings.SplineTolerance > 0
			&& FMath::IsFinite(Settings.MaxSegmentLength) && Settings.MaxSegmentLength > 0;
	}

	bool ValidCurve(const UCurveFloat* Curve)
	{
		if (!Curve) return true;
		if (!IsValid(Curve) || Curve->FloatCurve.GetNumKeys() < 2) return false;
		for (const FRichCurveKey& Key : Curve->FloatCurve.GetConstRefOfKeys())
		{
			if (!FMath::IsFinite(Key.Time) || !FMath::IsFinite(Key.Value) ||
				!FMath::IsFinite(Key.ArriveTangent) || !FMath::IsFinite(Key.LeaveTangent)) return false;
		}
		return true;
	}
}

bool UPWGModifierDefinition::ValidateDefinition(FString& Error) const
{
	Error.Reset();
	const auto& P = Profile;
	const auto& L = P.Limits;
	if (Revision < 1) return FailModifier(Error, TEXT("Revision must be positive."));
	if (P.MaxVisualLOD < 0 || P.MaxVisualLOD > 6)
		return FailModifier(Error, TEXT("Maximum visual LOD must be between 0 and 6."));
	if (P.SmoothRadiusCells < 1 || P.SmoothRadiusCells > 64)
		return FailModifier(Error, TEXT("Smoothing radius must be 1 to 64 cells."));
	const auto& C = P.Corridor;
	if (!FMath::IsFinite(C.CrownHeight) || !FMath::IsFinite(C.FlatCoreFraction) ||
		C.FlatCoreFraction < 0.f || C.FlatCoreFraction > .99f ||
		!FMath::IsFinite(C.MinimumFallPercent) || C.MinimumFallPercent < 0.f ||
		!FMath::IsFinite(C.HeightBlendDistance) || C.HeightBlendDistance < 0.f)
		return FailModifier(Error,TEXT("Check corridor crown, core fraction, shoulder distance and minimum fall."));
	if (C.bRequireDownhill && (P.Operation != EPWGHeightOperation::Carve || P.Target != EPWGHeightTarget::PathElevation))
		return FailModifier(Error,TEXT("Downhill validation needs Carve with Path Elevation."));
	if (P.Target == EPWGHeightTarget::ExistingGround && P.Operation != EPWGHeightOperation::Carve)
		return FailModifier(Error,TEXT("Existing Ground is for relative carving."));
	if (P.Operation == EPWGHeightOperation::Flatten && P.Target == EPWGHeightTarget::PathElevation)
		return FailModifier(Error, TEXT("Flatten requires a single elevation. Use Grade for path elevations."));
	if (!FMath::IsFinite(P.HeightOffset) || !FMath::IsFinite(P.BoundaryOffset))
		return FailModifier(Error, TEXT("Offsets must be finite."));
	for (float Distance : {P.Width, P.Length, P.Depth, P.BlendDistance, P.Clearance, P.WetnessReach, L.MaxHeightRange, L.MaxCut, L.MaxFill})
	{
		if (!FMath::IsFinite(Distance) || Distance < 0)
			return FailModifier(Error, TEXT("Distances must be finite and non-negative."));
	}
	if (P.Width <= 0 || P.Length <= 0 || (P.Shape != EPWGModifierShape::ClosedPolygon && P.Width + 2.*P.BoundaryOffset <= 0)
		|| (P.Shape == EPWGModifierShape::Box && P.Length + 2.*P.BoundaryOffset <= 0))
		return FailModifier(Error, TEXT("Shape dimensions must remain positive after inset."));
	for (float Amount : {P.Strength, P.SurfaceCoverage, P.Wetness, P.SnowSuppression, P.RockSuppression})
	{
		if (!FMath::IsFinite(Amount) || Amount < 0 || Amount > 1)
			return FailModifier(Error, TEXT("Strength, surface coverage and environment masks must be within 0 to 1."));
	}
	if (!FMath::IsFinite(L.MaxSlopeDegrees) || L.MaxSlopeDegrees < 0 || L.MaxSlopeDegrees > 90)
		return FailModifier(Error, TEXT("Slope must be within 0 to 90 degrees."));
	if ((P.Operation == EPWGHeightOperation::Grade || P.Target == EPWGHeightTarget::PathElevation)
		&& P.Shape != EPWGModifierShape::OpenCorridor)
		return FailModifier(Error, TEXT("Grading and path elevation require an open corridor."));
	if ((P.Operation == EPWGHeightOperation::Raise || P.Operation == EPWGHeightOperation::Lower ||
		P.Operation == EPWGHeightOperation::Carve) && P.Depth <= 0)
		return FailModifier(Error, TEXT("Raise, lower and carve need a positive depth."));
	if (!ValidCurve(EdgeFalloff.Get()) || !ValidCurve(CrossSection.Get()))
		return FailModifier(Error, TEXT("Assigned curves need at least two finite keys."));
	return true;
}

UPWGModifierDefinition* UPWGModifierLibrary::ResolveModifier(FName DefinitionId) const
{
	const auto* Entry = Definitions.Find(DefinitionId);
	return !DefinitionId.IsNone() && Entry && IsValid(Entry->Get()) ? Entry->Get() : nullptr;
}

bool UPWGModifierLibrary::PrepareModifier(const FPWGModifierRequest& Request, FPWGModifierRecord& Record, FString& Error) const
{
	check(IsInGameThread());
	Error.Reset();
	const auto* Def = ResolveModifier(Request.DefinitionId);
	auto Reject = [&](const TCHAR* Message)
	{
		Record = FPWGModifierRecord();
		return FailModifier(Error, Message);
	};
	if (!Def) return Reject(TEXT("Unknown or unassigned modifier definition."));
	if (!ValidSettings(Settings)) return Reject(TEXT("Check library sampling settings and point or station budgets."));
	if (!Def->ValidateDefinition(Error))
	{
		Record = FPWGModifierRecord();
		return false;
	}
	if (!FMath::IsFinite(Request.YawDegrees) || !FMath::IsFinite(Request.ExplicitHeight))
		return Reject(TEXT("Rotation and explicit height must be finite."));
	const int32 N = Request.Points.Num();
	const auto Shape = Def->Profile.Shape;
	const bool Polygon = Shape == EPWGModifierShape::ClosedPolygon;
	const bool Corridor = Shape == EPWGModifierShape::OpenCorridor;
	if (N > Settings.MaxPoints) return Reject(TEXT("Too many points for this library."));
	if (Polygon ? N < 3 : (Corridor ? N < 2 : N != 1))
		return Reject(TEXT("Supply three or more polygon points, two or more corridor points or one centre."));
	for (int32 I = 0; I < N; ++I)
	{
		const auto& Point = Request.Points[I];
		if (Point.Position.ContainsNaN() || !FMath::IsFinite(Point.WidthScale) || Point.WidthScale <= 0 ||
			!FMath::IsFinite(Point.DepthScale) || Point.DepthScale < 0)
			return Reject(TEXT("Check point positions, positive widths and non-negative depths."));
		if (Corridor && Def->Profile.Width * double(Point.WidthScale) + 2.*Def->Profile.BoundaryOffset <= 0)
			return Reject(TEXT("Corridor inset exceeds local width."));
		if (I > 0 || Polygon)
		{
			const auto& Previous = Request.Points[I ? I-1 : N-1].Position;
			if (FVector2D(Point.Position).Equals(FVector2D(Previous)))
				return Reject(TEXT("Duplicate XY endpoints. Omit the repeated polygon closing point."));
		}
	}
	if (Polygon && !UPWGModifierGeometry::IsSimplePolygon(Request.Points))
		return Reject(TEXT("A footprint must enclose area without crossing, touching or retracing itself."));
	FPWGModifierRecord Prepared;
	Prepared.Request = Request;
	if (!Prepared.Request.ModifierId.IsValid()) Prepared.Request.ModifierId = FGuid::NewGuid();
	Prepared.Profile = Def->Profile;
	Prepared.Settings = Settings;
	Prepared.DefinitionRevision = Def->Revision;
	if (Def->EdgeFalloff) Prepared.EdgeFalloff = Def->EdgeFalloff->FloatCurve;
	if (Def->CrossSection) Prepared.CrossSection = Def->CrossSection->FloatCurve;
	Record = MoveTemp(Prepared);
	return true;
}

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UPWGModifierDefinition::IsDataValid(FDataValidationContext& Context) const
{
	FString Error;
	if (ValidateDefinition(Error)) return EDataValidationResult::Valid;
	Context.AddError(FText::FromString(Error));
	return EDataValidationResult::Invalid;
}

EDataValidationResult UPWGModifierLibrary::IsDataValid(FDataValidationContext& Context) const
{
	bool Valid = ValidSettings(Settings) && !Definitions.IsEmpty();
	if (!Valid) Context.AddError(FText::FromString(TEXT("Check sampling settings and add at least one definition.")));
	FString RegistryError;
	if (!ValidateRegistry(RegistryError))
	{
		Valid = false;
		Context.AddError(FText::FromString(RegistryError));
	}
	for (const auto& Entry : Definitions)
	{
		FString Error;
		const auto* Def = ResolveModifier(Entry.Key);
		if (!Def || !Def->ValidateDefinition(Error))
		{
			Valid = false;
			Context.AddError(FText::FromString(Entry.Key.ToString() + TEXT(": ") +
				(Def ? Error : FString(TEXT("Provide a key and definition.")))));
		}
	}
	return Valid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
