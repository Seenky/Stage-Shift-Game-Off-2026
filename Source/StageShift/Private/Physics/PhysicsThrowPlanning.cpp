#include "Physics/PhysicsManipulationComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodyInstance.h"

namespace
{
constexpr double ThrowTraceSeconds = 2.5;
}

UPhysicsManipulationComponent::FThrowRelease UPhysicsManipulationComponent::PlanThrowRelease(UPrimitiveComponent& Component, float HoldDuration,
    TArray<FVector>* Path, FHitResult* Hit, bool bDrawDebug, bool* bOutBlocked, bool* bOutUsesHighArc) const
{
	const FVector Center = Component.GetComponentTransform().TransformPosition(LocalCarryCenter);
	FThrowRelease Release;
	Release.Adjustment = GetThrowReleaseAdjustment(Component, Center);
	Release.Velocity = ResolveThrowVelocity(Component, ThrowAim, Center, Center + Release.Adjustment, HoldDuration, Path, Hit, bDrawDebug, bOutBlocked,
	    bOutUsesHighArc);
	return Release;
}

void UPhysicsManipulationComponent::SetThrowTarget(const FVector& WorldLocation, const FVector& SurfaceNormal)
{
	ThrowAim.bHasTarget = !WorldLocation.ContainsNaN();
	ThrowAim.Target = WorldLocation;
	ThrowAim.SurfaceNormal = SurfaceNormal.ContainsNaN() ? FVector::UpVector : SurfaceNormal.GetSafeNormal();
	ThrowAim.ViewDirection = FVector::ZeroVector;
}

void UPhysicsManipulationComponent::SetThrowTargetFromView(const FVector& WorldLocation, const FVector& SurfaceNormal, const FVector& ViewDirection)
{
	SetThrowTarget(WorldLocation, SurfaceNormal);
	ThrowAim.ViewDirection = ViewDirection.GetSafeNormal();
}

void UPhysicsManipulationComponent::AddThrowIgnoredCharacters(const UWorld& World, FCollisionQueryParams& Query)
{
	for (TActorIterator<ACharacter> It(&World); It; ++It)
	{
		Query.AddIgnoredActor(*It);
	}
}

FVector UPhysicsManipulationComponent::CalculateThrowVelocity(
    const UPrimitiveComponent& Component, const FThrowAim& Aim, const FVector& Center, const FVector& Start, float HoldDuration, double SweepRadius,
    FVector& OutTarget, float& OutLobSpeedLimit) const
{
	const float Charge = FMath::Clamp((HoldDuration - TapDuration) / FMath::Max(MaxChargeDuration, UE_SMALL_NUMBER), 0.0f, 1.0f);
	const float Speed = FMath::Lerp(MinThrowSpeed, FMath::Max(MinThrowSpeed, MaxThrowSpeed), Charge);
	OutLobSpeedLimit = Speed;
	OutTarget = Aim.Target;
	if (!Aim.bHasTarget)
	{
		const FVector Forward = Aim.Direction.IsNearlyZero() ? GetOwner()->GetActorForwardVector() : Aim.Direction;
		return GetOwner()->GetVelocity() + (Forward + FVector::UpVector * ThrowUpwardBias).GetSafeNormal() * Speed;
	}

	if (Speed <= UE_SMALL_NUMBER) return FVector::ZeroVector;
	const bool bPlayerAim = !Aim.ViewDirection.IsNearlyZero();
	double SurfaceOffset = SweepRadius;
	if (!bPlayerAim)
	{
		const FVector CenterOffset = Component.Bounds.Origin - Center;
		SurfaceOffset = FMath::Max(
		    FVector::DotProduct(Component.Bounds.BoxExtent, Aim.SurfaceNormal.GetAbs()) - FVector::DotProduct(CenterOffset, Aim.SurfaceNormal), 0.0);
	}
	OutTarget = Aim.Target + Aim.SurfaceNormal * SurfaceOffset;
	const FVector Offset = OutTarget - Start;
	const float GravityZ = Component.IsGravityEnabled() && GetWorld() ? GetWorld()->GetGravityZ() : 0.0f;
	if (FMath::Abs(GravityZ) > UE_SMALL_NUMBER && Offset.SizeSquared2D() > 1.0)
	{
		float AimSpeed = Speed;
		if (bAssistTargetRange)
		{
			const float MaxSpeed = bPlayerAim ? FMath::Max(MaxThrowSpeed, MaxAimAssistThrowSpeed) : MaxThrowSpeed;
			// A low charge can be below the minimum ballistic speed for this point.
			const double RequiredSquared = FMath::Abs(GravityZ) * FMath::Max(Offset.Z + Offset.Size(), 0.0);
			const double MinimumSpeed = FMath::Sqrt(RequiredSquared) * (1.0 + UE_KINDA_SMALL_NUMBER);
			AimSpeed = FMath::Max(Speed, FMath::Min(static_cast<float>(MinimumSpeed), MaxSpeed));
			OutLobSpeedLimit = FMath::Max(AimSpeed, MaxSpeed);
		}
		UGameplayStatics::FSuggestProjectileVelocityParameters Parameters(this, Start, OutTarget, AimSpeed);
		Parameters.OverrideGravityZ = GravityZ;
		Parameters.TraceOption = ESuggestProjVelocityTraceOption::DoNotTrace;
		Parameters.bAcceptClosestOnNoSolutions = true;
		FVector Velocity;
		if (UGameplayStatics::SuggestProjectileVelocity(Parameters, Velocity) && !Velocity.ContainsNaN()) return Velocity;
	}
	return Offset.IsNearlyZero() ? GetOwner()->GetActorForwardVector() * Speed : Offset.GetSafeNormal() * Speed;
}

FVector UPhysicsManipulationComponent::ResolveThrowVelocity(UPrimitiveComponent& Component, const FThrowAim& Aim, const FVector& Center,
    const FVector& Start, float HoldDuration, TArray<FVector>* Path, FHitResult* OutHit, bool bDrawDebug, bool* bOutBlocked, bool* bOutUsesHighArc) const
{
	if (bOutUsesHighArc) *bOutUsesHighArc = false;
	const double BoundsRadius = Component.CalcBounds(FTransform::Identity).SphereRadius * Component.GetComponentTransform().GetScale3D().GetAbsMax();
	const double SweepRadius = FMath::Max(BoundsRadius / 1.5, 1.0);
	FVector Target;
	float LobSpeedLimit;
	FVector Velocity = CalculateThrowVelocity(Component, Aim, Center, Start, HoldDuration, SweepRadius, Target, LobSpeedLimit);
	const double Gravity = Component.IsGravityEnabled() ? -GetWorld()->GetGravityZ() : 0.0;
	const bool bPlayerAim = Aim.bHasTarget && !Aim.ViewDirection.IsNearlyZero();
	const bool bCanLob = bPlayerAim && MaxThrowLobHeight > 0.f && Gravity > UE_SMALL_NUMBER;
	if (!Path && !bCanLob) return Velocity;

	FCollisionQueryParams Query(SCENE_QUERY_STAT(ThrowPreview), false, GetOwner());
	Query.AddIgnoredActor(Component.GetOwner());
	Query.bFindInitialOverlaps = false;
	AddThrowIgnoredCharacters(*GetWorld(), Query);

	const auto IsLanding = [&Aim](const FHitResult& Hit)
	{
		return Hit.bBlockingHit && Hit.ImpactNormal.Z >= 0.7
		    && Hit.ImpactPoint.Z <= Aim.Target.Z + 35.0;
	};
	const double LandingTolerance = FMath::Max(25.0, BoundsRadius + 15.0);
	const auto IsLandingAtTarget = [&](const FHitResult& Hit)
	{
		return IsLanding(Hit) && FVector::DistSquared2D(Hit.ImpactPoint, Aim.Target) <= FMath::Square(LandingTolerance);
	};
	FHitResult Hit;
	const FVector Obstruction = TraceThrowPath(Component, Start, Velocity, SweepRadius, Query, Path, Hit, false);
	if (bCanLob && Hit.bBlockingHit && !IsLanding(Hit))
	{
		// Center the prop over the floor target so it can clear the far side of the obstacle.
		const FVector Offset = Target - Start;
		const FVector2D Horizontal(Offset.X, Offset.Y);
		const FVector2D ObstructionHorizontal(Obstruction.X - Start.X, Obstruction.Y - Start.Y);
		const double Progress = Horizontal.SizeSquared() > 1.0 ? FVector2D::DotProduct(ObstructionHorizontal, Horizontal) / Horizontal.SizeSquared() : 0.0;
		if (Progress > UE_KINDA_SMALL_NUMBER && Progress < 1.0 - UE_KINDA_SMALL_NUMBER)
		{
			// At horizontal progress u, gravity adds g*t²*u*(1-u)/2 above the straight start-to-target line.
			const double HeightAtObstruction = Obstruction.Z - Start.Z - Offset.Z * Progress;
			const double HeightPerTimeSquared = 0.5 * Gravity * Progress * (1.0 - Progress);
			constexpr double HeightStep = 20.0;
			TArray<FVector> LobPath;
			for (double Rise = HeightStep; Rise <= MaxThrowLobHeight; Rise += HeightStep)
			{
				const double TimeSquared = (HeightAtObstruction + Rise) / HeightPerTimeSquared;
				if (TimeSquared <= 0.0) continue;
				if (TimeSquared > FMath::Square(ThrowTraceSeconds)) break;
				const double FlightTime = FMath::Sqrt(TimeSquared);
				const FVector LobVelocity = Offset / FlightTime + FVector(0.0, 0.0, 0.5 * Gravity * FlightTime);
				if (LobVelocity.SizeSquared() > FMath::Square(static_cast<double>(LobSpeedLimit))) continue;

				FHitResult LobHit;
				TraceThrowPath(Component, Start, LobVelocity, SweepRadius, Query, Path ? &LobPath : nullptr, LobHit, false);
				if (!IsLandingAtTarget(LobHit)) continue;

				if (bOutUsesHighArc) *bOutUsesHighArc = true;
				Velocity = LobVelocity;
				Hit = LobHit;
				if (Path) *Path = MoveTemp(LobPath);
				break;
			}
		}
	}
	if (bDrawDebug) TraceThrowPath(Component, Start, Velocity, SweepRadius, Query, nullptr, Hit, true);
	if (OutHit) *OutHit = Hit;
	if (bOutBlocked) *bOutBlocked = bPlayerAim ? !IsLandingAtTarget(Hit) : Hit.bBlockingHit && Hit.ImpactNormal.Z < 0.7;
	return Velocity;
}

bool UPhysicsManipulationComponent::PredictThrow(float HoldDuration, TArray<FVector>& Path, FHitResult& Hit, bool bDrawDebug,
    bool* bOutBlocked, bool* bOutUsesHighArc) const
{
	UPrimitiveComponent* Component = ManipulatedComponent.Get();
	if (!Component || !bCarryAttached || !bWasSimulatingPhysics || !IsThrowCharged(HoldDuration) || !GetWorld()) return false;

	PlanThrowRelease(*Component, HoldDuration, &Path, &Hit, bDrawDebug, bOutBlocked, bOutUsesHighArc);
	return Path.Num() > 1;
}

FVector UPhysicsManipulationComponent::TraceThrowPath(const UPrimitiveComponent& Component, const FVector& Start, const FVector& Velocity,
	double SweepRadius, const FCollisionQueryParams& Query, TArray<FVector>* Path, FHitResult& Hit, bool bDrawDebug) const
{
	const FCollisionShape Shape = FCollisionShape::MakeSphere(SweepRadius);
	const FCollisionResponseParams Responses(Component.GetCollisionResponseToChannels());
	const double Gravity = Component.IsGravityEnabled() ? GetWorld()->GetGravityZ() : 0.0;

	constexpr int32 StepsPerSecond = 24;
	constexpr int32 StepCount = static_cast<int32>(ThrowTraceSeconds * StepsPerSecond);
	if (Path)
	{
		Path->Reset(StepCount + 1);
		Path->Add(Start);
	}
	constexpr float DebugLifetime = 0.075f;
	if (bDrawDebug) DrawDebugSphere(GetWorld(), Start, SweepRadius, 12, FColor::Orange, false, DebugLifetime);
	FVector Previous = Start;
	for (int32 Step = 1; Step <= StepCount; ++Step)
	{
		const double Time = Step / static_cast<double>(StepsPerSecond);
		const FVector Next = Start + Velocity * Time + FVector(0, 0, 0.5 * Gravity * Time * Time);
		const bool bHit = GetWorld()->SweepSingleByChannel(
		    Hit, Previous, Next, FQuat::Identity, Component.GetCollisionObjectType(), Shape, Query, Responses);
		if (bDrawDebug)
		{
			DrawDebugLine(GetWorld(), Previous, bHit ? Hit.Location : Next, FColor::Orange, false, DebugLifetime, 0, 1.5f);
			if (bHit)
			{
				DrawDebugLine(GetWorld(), Hit.Location, Next, FColor::Red, false, DebugLifetime);
				DrawDebugSphere(GetWorld(), Hit.Location, SweepRadius, 12, FColor::Red, false, DebugLifetime);
				DrawDebugSphere(GetWorld(), Hit.ImpactPoint, 6.f, 8, FColor::Red, false, DebugLifetime);
			}
		}
		if (bHit)
		{
			const FVector Contact = FMath::Lerp(Previous, Next, Hit.Time);
			if (Path) Path->Add(Contact);
			return Contact;
		}
		if (Path) Path->Add(Next);
		Previous = Next;
	}
	return Previous;
}

FVector UPhysicsManipulationComponent::GetThrowReleaseAdjustment(const UPrimitiveComponent& Component, const FVector& Start) const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !Mesh->GetPhysicsAsset() || ThrowMaxReleaseAdjustment <= 0.0f) return FVector::ZeroVector;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ThrowReleaseClearance), false, GetOwner());
	Query.AddIgnoredActor(Component.GetOwner());
	AddThrowIgnoredCharacters(*GetWorld(), Query);
	const float Radius = Component.Bounds.SphereRadius;
	FVector Center = Start;
	double Remaining = ThrowMaxReleaseAdjustment;
	for (int32 Pass = 0; Pass < 3 && Remaining > UE_KINDA_SMALL_NUMBER; ++Pass)
	{
		FClosestPointOnPhysicsAsset Surface;
		if (!Mesh->GetClosestPointOnPhysicsAsset(Center, Surface, false) || Surface.Distance < 0.0f || Surface.Distance >= Radius + ThrowReleaseClearance) break;
		const FBodyInstance* Body = Mesh->GetBodyInstance(Surface.BoneName);
		if (!Body) break;
		const FVector Fallback = (Center - Character->GetActorLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, Character->GetActorForwardVector());
		const FVector Outward = (Center - Body->GetCOMPosition()).GetSafeNormal(UE_SMALL_NUMBER, Fallback);
		const FBox Bounds = Body->GetBodyBounds();
		if (!Bounds.IsValid) break;
		const double Distance = FMath::Clamp(
		    FVector::DotProduct(Bounds.GetExtent(), Outward.GetAbs()) + Radius + ThrowReleaseClearance - FVector::DotProduct(Center - Bounds.GetCenter(), Outward), 0.0, Remaining);
		if (Distance <= UE_KINDA_SMALL_NUMBER) break;
		FHitResult Hit;
		double Fraction = 1.0;
		if (GetWorld()->SweepSingleByChannel(Hit, Center, Center + Outward * Distance, FQuat::Identity, ECC_PhysicsBody, FCollisionShape::MakeSphere(Radius), Query))
		{
			Fraction = Hit.bStartPenetrating ? 0.0 : FMath::Max(static_cast<double>(Hit.Time) - ThrowReleaseClearance / Distance, 0.0);
		}
		if (Fraction <= UE_KINDA_SMALL_NUMBER) break;
		const FVector Delta = Outward * (Distance * Fraction);
		Center += Delta;
		Remaining -= Delta.Size();
	}
	return Center - Start;
}
