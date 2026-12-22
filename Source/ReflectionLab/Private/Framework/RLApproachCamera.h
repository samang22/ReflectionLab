#pragma once

#include "CoreMinimal.h"

namespace RLApproachCamera
{
	inline constexpr float MaxArmLength = 6240.f;

	// Stable combat silhouettes, excluding trails and transient rally effects.
	inline void AddDuelBounds(TArray<FVector, TInlineAllocator<16>>& Points, const FVector& Player, const FVector& Boss)
	{
		for (int X : {-1, 1})
		{
			for (int Y : {-1, 1})
			{
				for (int Z : {-1, 1})
				{
					Points.Add(Player + FVector(65 * X, 65 * Y, 90 * Z));
					Points.Add(Boss + FVector(135 * X, 135 * Y, 120 * Z));
				}
			}
		}
	}

	// Projection scales include the viewport aspect ratio. Leave 7% on each edge.
	inline float Fit(const FVector& Player, TConstArrayView<FVector> Enemies, const FRotator& Rotation,
		const FVector2D& Projection, const FBox& Bounds, float BaseLength, FVector& InOutCenter)
	{
		if (Enemies.IsEmpty()) { return BaseLength; }
		const FRotationMatrix Axes(Rotation);
		const FVector2D Scale = Projection / 0.86;
		// Each edge imposes a minimum arm length. Balance opposite edges in
		// camera space, including perspective depth. Player is the local origin.
		FVector2D Positive = FVector2D::ZeroVector;
		FVector2D Negative = FVector2D::ZeroVector;
		for (const FVector& Point : Enemies)
		{
			const FVector Local = Axes.InverseTransformVector(Point - Player);
			const FVector2D Span = FVector2D(Local.Y, Local.Z) * Scale;
			const FVector2D Depth(Local.X, Local.X);
			Positive = Positive.ComponentMax(Span - Depth);
			Negative = Negative.ComponentMax(-Span - Depth);
		}
		const FVector2D Shift = (Positive - Negative) * 0.5 / Scale;
		const FVector Forward = Axes.GetUnitAxis(EAxis::X);
		FVector Center = Player + Axes.TransformVector(FVector(0, Shift.X, Shift.Y)) - InOutCenter;
		if (!FMath::IsNearlyZero(Forward.Z))
		{
			Center += Forward * ((Player.Z - Center.Z) / Forward.Z);
		}
		Center.Z = Player.Z;
		if (Bounds.IsValid)
		{
			Center = Bounds.GetClosestPointTo(Center);
			Center.Z = Player.Z;
		}
		InOutCenter += Center;
		// Re-evaluate all four edges at the actual (possibly clamped) center.
		const FVector Actual = Axes.InverseTransformVector(InOutCenter - Player);
		const FVector2D Bias = FVector2D(Actual.Y, Actual.Z) * Scale;
		const FVector2D Required = (Positive - Bias).ComponentMax(Negative + Bias);
		const double Length = FMath::Max(Required.X, Required.Y) + Actual.X;
		return FMath::Clamp(static_cast<float>(Length), BaseLength, MaxArmLength);
	}

	// During a pan the interpolated center can lag behind the fitted center.
	// Keep a smaller 3% buffer there without feeding the temporary pan error into the zoom target.
	inline float PanSafetyLength(const FVector& Player, TConstArrayView<FVector> Enemies, const FRotator& Rotation,
		const FVector2D& Projection, const FVector& Center)
	{
		const FRotationMatrix Axes(Rotation);
		const FVector2D Scale = Projection / .94;
		const auto Required = [&](const FVector& Point)
		{
			const FVector Local = Axes.InverseTransformVector(Point - Center);
			return FMath::Max(FMath::Abs(Local.Y) * Scale.X, FMath::Abs(Local.Z) * Scale.Y) - Local.X;
		};
		double Length = Required(Player);
		for (const FVector& Point : Enemies) { Length = FMath::Max(Length, Required(Point)); }
		return FMath::Clamp(static_cast<float>(Length), 0.f, MaxArmLength);
	}

	inline void UpdateZoom(float Required, float DeltaTime, float& Target, float& Delay, float SafetyLength = 0.f)
	{
		if (Required > Target * 1.05f || (Required > Target && SafetyLength > Target))
		{
			Target = Required;
			Delay = 0.8f;
		}
		else if (Required < Target * 0.95f)
		{
			Delay = FMath::Max(0.f, Delay - DeltaTime);
			if (Delay <= 0.f) { Target = Required; }
		}
		else { Delay = 0.8f; }
	}
}
