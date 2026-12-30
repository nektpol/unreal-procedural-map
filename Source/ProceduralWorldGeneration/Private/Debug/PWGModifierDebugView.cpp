// Developed by Neko Creative Technologies
#include "Debug/PWGModifierDebugView.h"
#include "Debug/PWGTerrainDebugComponent.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Surface/PWGTerrainSurfaceData.h"
#include "Terrain/Modifiers/PWGModifierBounds.h"

namespace PWGOverlay
{
	FColor DecisionColor(const FPWGModifierDebugSettings& S, EPWGModifierOverlap Policy)
	{
		if (Policy==EPWGModifierOverlap::Allow) return S.AllowColor;
		if (Policy==EPWGModifierOverlap::RequireReview) return S.ReviewColor;
		return S.RejectColor;
	}

	FString ShortId(FGuid Id) { return Id.ToString(EGuidFormats::Digits).Left(8); }

	void Describe(FPWGModifierDebugView& V)
	{
		const auto& D = V.Decision;
		const auto& C = D.Corridor;
		const auto& F = D.Foundation;
		FString State = D.Policy==EPWGModifierOverlap::Allow ? TEXT("ALLOW") :
			(D.Policy==EPWGModifierOverlap::RequireReview ? TEXT("REVIEW") : TEXT("REJECT"));
		V.Status.Add(State+TEXT("   ")+V.Request.DefinitionId.ToString());
		TArray<FString> Reasons;
		for (auto Issue : F.Issues) Reasons.Add(StaticEnum<EPWGSiteIssue>()->GetNameStringByValue(int64(Issue)));
		for (auto Issue : C.Issues) Reasons.Add(StaticEnum<EPWGSiteIssue>()->GetNameStringByValue(int64(Issue)));
		if (!Reasons.IsEmpty()) V.Status.Add(FString::Join(Reasons,TEXT(" / ")));
		else if (!D.Error.IsEmpty()) V.Status.Add(D.Error);
		if (F.SampleCount)
			V.Status.Add(FString::Printf(TEXT("Z %.0f cm   slope %.1f deg   cut %.0f   fill %.0f cm"),
				F.TargetHeight,F.MaxSlopeDegrees,F.MaxCut,F.MaxFill));
		if (C.LengthXY>0)
		{
			const auto& P = V.Preview.Profile;
			FString Line = FString::Printf(TEXT("%.1f m"),C.LengthXY*.01);
			if (P.Operation==EPWGHeightOperation::Grade || P.Target==EPWGHeightTarget::PathElevation || P.Target==EPWGHeightTarget::Explicit)
				Line += FString::Printf(TEXT("   slope %.1f deg"),C.MaxSlopeDegrees);
			if (P.Operation==EPWGHeightOperation::Carve && P.Target==EPWGHeightTarget::PathElevation)
				Line += FString::Printf(TEXT("   min bed fall %.2f%%"),C.MinimumBedFallPercent);
			if (C.FirstInsufficientFallSegment>=0)
				Line += FString::Printf(TEXT("   segment %d"),C.FirstInsufficientFallSegment);
			V.Status.Add(Line);
			if (C.Stations) V.Status.Add(FString::Printf(TEXT("%d stations   cut %.0f   fill %.0f cm"),C.Stations,C.MaxCut,C.MaxFill));
		}
		if (D.BlockedBy.Num() || D.ReviewWith.Num())
			V.Status.Add(FString::Printf(TEXT("%d blocked   %d review   %d possible"),D.BlockedBy.Num(),D.ReviewWith.Num(),D.PossibleContacts.Num()));
	}
}

void UPWGTerrainDebugComponent::SyncModifierView(bool bEnable)
{
#if !UE_BUILD_SHIPPING
	if (bEnable && !ModifierView)
	{
		ModifierView = MakeShared<FPWGModifierDebugView>();
		ModifierDrawHandle = UDebugDrawService::Register(TEXT("Game"),
			FDebugDrawDelegate::CreateUObject(this,&UPWGTerrainDebugComponent::DrawModifierView));
	}
	else if (!bEnable && ModifierView)
	{
		UDebugDrawService::Unregister(ModifierDrawHandle);
		ModifierDrawHandle.Reset();
		ModifierView.Reset();
	}
#endif
}

int32 UPWGTerrainDebugComponent::GetModifierDebugLineCount() const
{
	return ModifierView ? ModifierView->Lines.Num() : 0;
}

FPWGModifierDecision UPWGTerrainDebugComponent::ShowModifierPreview(const FPWGModifierRequest& Request, bool bUpdate)
{
	FPWGModifierDecision D;
	if (!TerrainManager.IsValid()) { D.Error = TEXT("Play required."); return D; }
	DebugSettings.bShowModifiers = true;
	ApplyDebugSettings();
	if (!ModifierView) { D.Error = TEXT("Modifier visualization unavailable."); return D; }
	auto& V = *ModifierView;
	V.Request = Request;
	if (!V.Request.ModifierId.IsValid() && !bUpdate) V.Request.ModifierId = FGuid::NewGuid();
	V.bUpdate = bUpdate;
	V.bPreview = true;
	V.LastRevision = -1;
	RefreshModifierView();
	return V.Decision;
}

void UPWGTerrainDebugComponent::ClearModifierPreview()
{
	if (!ModifierView) return;
	*ModifierView = FPWGModifierDebugView();
	RefreshModifierView();
}

void UPWGTerrainDebugComponent::RefreshModifierView()
{
	using namespace PWGOverlay;
	const auto* Manager = TerrainManager.Get();
	if (!Manager || !ModifierView) return;
	auto& V = *ModifierView;
	V.Lines.Reset();
	V.Labels.Reset();
	V.Status.Reset();
	V.Shown = 0;
	V.bUnloaded = V.bLimited = false;
	const auto* Registry = Manager->ModifierRegistry.Get();
	if (!Registry) return;
	const auto& S = DebugSettings.Modifiers;
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const FVector2D Focus(PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : Manager->GetActorLocation());
	const FBox2D View = FBox2D(Focus,Focus).ExpandBy(DebugSettings.DebugDrawDistance);
	int32 Budget = FMath::Clamp(S.WorkBudget,1024,8000000);
	auto Project = [&](FVector2D XY, FVector& Out)
	{
		FTerrainSurfaceData Data;
		if (!Manager->TryGetTerrainSurfaceData(XY,Data)) { V.bUnloaded=true; return false; }
		Out = FVector(XY,Data.Height+FMath::Max(0.f,S.Lift));
		return true;
	};
	auto DrawRecord = [&](const FPWGModifierRecord& R, bool bCandidate, FColor Color)
	{
		const auto& P = R.Profile;
		const auto& Points = R.Request.Points;
		if (Points.IsEmpty() || !PWGRegistry::Footprint(R).ExpandBy(PWGRegistry::Margin(P)).Intersect(View)) return;
		++V.Shown;
		const int32 Start = V.Lines.Num();
		auto Line = [&](FVector2D A,FVector2D B,FColor Tint,bool bArrow)
		{
			if (V.Lines.Num()>=12000) { V.bLimited=true; return; }
			FVector From,To;
			if (Project(A,From) && Project(B,To)) V.Lines.Add({From,To,Tint,bArrow});
		};
		FPWGModifierDebugView::Contours(R,View,S,Color,Budget,V.bLimited,
			[&](FVector2D A,FVector2D B,FColor Tint){ Line(A,B,Tint,false); });
		if (S.bPathDirection && P.Shape==EPWGModifierShape::OpenCorridor)
		{
			for (int32 I=1; I<Points.Num(); ++I)
			{
				FVector2D A(Points[I-1].Position), B(Points[I].Position);
				const auto& C = V.Decision.Corridor;
				const bool bFailed = bCandidate && (C.FirstInsufficientFallSegment==I-1 ||
					(C.Issues.Contains(EPWGSiteIssue::Slope) && C.SteepestSegment==I-1));
				const FColor Tint = bFailed ? S.RejectColor : S.DirectionColor;
				// Clip the centre line before subdividing so distant endpoints do not hide a crossing.
				const auto Delta = B-A;
				double Lo=0., Hi=1.;
				for (int32 Axis=0; Axis<2; ++Axis)
				{
					if (Delta[Axis]==0.)
					{
						if (A[Axis]<View.Min[Axis] || A[Axis]>View.Max[Axis]) Hi=-1.;
						continue;
					}
					const double T0=(View.Min[Axis]-A[Axis])/Delta[Axis], T1=(View.Max[Axis]-A[Axis])/Delta[Axis];
					Lo=FMath::Max(Lo,FMath::Min(T0,T1));
					Hi=FMath::Min(Hi,FMath::Max(T0,T1));
				}
				if (Hi<=Lo) continue;
				const int32 N = FMath::CeilToInt(FMath::Clamp(Delta.Size()*(Hi-Lo)/200.,1.,128.));
				if (Budget<N) { V.bLimited=true; break; }
				Budget-=N;
				for (int32 J=0; J<N; ++J)
					Line(A+Delta*(Lo+(Hi-Lo)*J/N),A+Delta*(Lo+(Hi-Lo)*(J+1)/N),Tint,J==N/2);
			}
		}
		if (S.bLabels && !bCandidate && V.Lines.Num()>Start)
		{
			FString Label = R.Request.DefinitionId.ToString();
			Label+=TEXT("   ")+ShortId(R.Request.ModifierId);
			if (R.Request.OwnerId.IsValid()) Label+=TEXT("   owner ")+ShortId(R.Request.OwnerId);
			Label += P.bPersistent ? TEXT("   persistent") : TEXT("   transient");
			V.Labels.Add({V.Lines[Start].A,Label,Color});
		}
	};
	if (V.bPreview)
	{
		if (V.LastRevision!=Registry->GetModifierRevision())
		{
			V.LastRevision = Registry->GetModifierRevision();
			V.Decision = Registry->PreviewModifier(V.Request,V.bUpdate);
			V.Preview = {};
			FString Error;
			if (const auto* Lib=Manager->ModifierLibrary.Get()) Lib->PrepareModifier(V.Request,V.Preview,Error);
		}
		Describe(V);
		DrawRecord(V.Preview,true,DecisionColor(S,V.Decision.Policy));
	}
	if (!S.bShowRegistered) return;
	for (FGuid Id : Registry->GetModifiersInArea(View.Min,View.Max))
	{
		if (V.Shown>=FMath::Clamp(S.MaxModifiers,1,128) || Budget<=0) { V.bLimited=true; break; }
		FPWGModifierRecord R;
		if (!Registry->GetModifier(Id,R)) continue;
		if ((!S.DefinitionFilter.IsNone() && R.Request.DefinitionId!=S.DefinitionFilter) ||
			(S.OwnerFilter.IsValid() && R.Request.OwnerId!=S.OwnerFilter)) continue;
		const auto Color = V.Decision.BlockedBy.Contains(Id) ? S.RejectColor :
			(V.Decision.ReviewWith.Contains(Id) ? S.ReviewColor : S.FootprintColor);
		DrawRecord(R,false,Color);
	}
}

void UPWGTerrainDebugComponent::DrawModifierView(UCanvas* Canvas, APlayerController* Controller)
{
	if (!ModifierView || !Canvas || !Controller || Controller->GetWorld()!=GetWorld() || !GEngine) return;
	const auto& V = *ModifierView;
	const auto& S = DebugSettings.Modifiers;
	const float Width = FMath::Clamp(S.StrokePixels,1.f,12.f);
	auto Stroke = [&](FVector2D A,FVector2D B,FColor C,float Thickness)
	{
		Canvas->K2_DrawLine(A,B,Thickness,FLinearColor::FromSRGBColor(C));
	};
	const double Scale = FMath::Clamp(double(DebugSettings.ScreenTextScale),.5,4.);
	const FVector2D FontScale(Scale,Scale);
	const double RowHeight = 18.*Scale;
	const auto Background = [&](FVector2D At,FVector2D Size)
	{
		Canvas->K2_DrawTexture(nullptr,At,Size,FVector2D::ZeroVector,FVector2D::UnitVector,FLinearColor(.009f,.016f,.025f,.83f));
	};
	auto Text = [&](FVector2D XY,const FString& Message,FColor Color)
	{
		Canvas->K2_DrawText(GEngine->GetMediumFont(),Message,XY,FontScale,FLinearColor::FromSRGBColor(Color),
			0,FLinearColor::Black,FVector2D(1,1));
	};
	auto Measure = [&](const FString& Message) { return Canvas->K2_TextSize(GEngine->GetMediumFont(),Message,FontScale).X; };
	// The proposal is collected first for budget priority. Paint it last when the old core coincides.
	for (int32 I=V.Lines.Num()-1; I>=0; --I)
	{
		const auto& L = V.Lines[I];
		const auto A = Canvas->Project(L.A), B = Canvas->Project(L.B);
		if (A.Z<=0 || B.Z<=0) continue;
		const FVector2D X(A), Y(B);
		Stroke(X,Y,L.Color,Width);
		if (L.bArrow && (Y-X).Size()>4.)
		{
			const auto Back = (X-Y).GetSafeNormal()*14.;
			Stroke(Y,Y+Back.GetRotated(32),L.Color,Width+1);
			Stroke(Y,Y+Back.GetRotated(-32),L.Color,Width+1);
		}
	}
	for (const auto& L : V.Labels)
	{
		const auto P = Canvas->Project(L.Position);
		if (P.Z<=0) continue;
		const FVector2D At = FVector2D(P)+FVector2D(6,-RowHeight-5);
		Background(At-FVector2D(6,3),FVector2D(Measure(L.Text)+12,RowHeight));
		Text(At,L.Text,L.Color);
	}
	TArray<TPair<FString,FColor>,TInlineAllocator<8>> Legend;
	if (S.bLegend)
	{
		Legend.Emplace(FString::Printf(TEXT("PWG    |    %d modifier%s%s%s"),V.Shown,V.Shown==1 ? TEXT("") : TEXT("s"),
			V.bLimited ? TEXT("   / limited") : TEXT(""), V.bUnloaded ? TEXT("   / unloaded") : TEXT("")),FColor::White);
		if (S.bFootprint) Legend.Emplace(TEXT("Core"),S.FootprintColor);
		if (S.bHeightBlend) Legend.Emplace(TEXT("Height blend"),S.HeightColor);
		if (S.bFoliage) Legend.Emplace(TEXT("Foliage clearance"),S.FoliageColor);
		if (S.bSurface) Legend.Emplace(TEXT("Surface / snow / rock"),S.SurfaceColor);
		if (S.bWetness) Legend.Emplace(TEXT("Wetness"),S.WetnessColor);
		if (S.bPathDirection) Legend.Emplace(TEXT("Path order"),S.DirectionColor);
	}
	FVector2D Row = S.LegendPosition;
	if (Row.ContainsNaN()) return;
	if (Legend.Num())
	{
		double W = 0;
		for (const auto& Item : Legend) W = FMath::Max(W,Measure(Item.Key)+32.);
		Background(Row-FVector2D(12,10),FVector2D(W+24,RowHeight*Legend.Num()+16));
		for (int32 I=0; I<Legend.Num(); ++I)
		{
			if (I) Stroke(Row+FVector2D(0,6*Scale),Row+FVector2D(21,6*Scale),Legend[I].Value,4);
			Text(Row+FVector2D(I ? 32 : 0,0),Legend[I].Key,FColor::White);
			Row.Y+=RowHeight;
		}
		Row.Y+=24;
	}
	if (V.Status.Num())
	{
		double W = 0;
		for (const auto& Message : V.Status) W = FMath::Max(W,Measure(Message));
		Background(Row-FVector2D(12,10),FVector2D(W+24,RowHeight*V.Status.Num()+16));
		for (int32 I=0; I<V.Status.Num(); ++I)
		{
			Text(Row,V.Status[I],I ? FColor::White : PWGOverlay::DecisionColor(S,V.Decision.Policy));
			Row.Y+=RowHeight;
		}
	}
}
