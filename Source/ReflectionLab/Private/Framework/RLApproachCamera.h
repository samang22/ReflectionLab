#pragma once

#include "CoreMinimal.h"

namespace RLApproachCamera
{
	// Projection scales already include the viewport aspect ratio. Leave 12% on each edge.
	inline float Fit(const FVector& Player, TConstArrayView<FVector> Enemies, const FRotator& Rotation,
		const FVector2D& Projection, const FBox& Bounds, float BaseLength, FVector& InOutCenter)
	{
		if (Enemies.IsEmpty()) { return BaseLength; }
		const FRotationMatrix Axes(Rotation);
		const FVector2D Scale = Projection / 0.76;
		FBox Group(Player, Player);
		for (const FVector& Point : Enemies) { Group += Point; }

		// Pan in the floor plane, limiting the shift to 15% of the base view per axis.
		const FVector Right = Axes.GetUnitAxis(EAxis::Y).GetSafeNormal2D();
		const FVector Up = Axes.GetUnitAxis(EAxis::Z).GetSafeNormal2D();
		const FVector Delta = Group.GetCenter() - Player;
		const FVector2D Limit = FVector2D(0.30 * BaseLength) / Projection;
		FVector Center = Player + Right * FMath::Clamp(Delta.Dot(Right), -Limit.X, Limit.X)
			+ Up * FMath::Clamp(Delta.Dot(Up), -Limit.Y, Limit.Y);
		if (Bounds.IsValid)
		{
			Center = Bounds.GetClosestPointTo(Center);
			Center.Z = Player.Z;
		}
		InOutCenter += Center;
		const auto Required = [&](const FVector& Point)
		{
			const FVector Local = Axes.InverseTransformVector(Point - InOutCenter);
			return FMath::Max(FMath::Abs(Local.Y) * Scale.X, FMath::Abs(Local.Z) * Scale.Y) - Local.X;
		};
		double Length = Required(Player);
		for (const FVector& Point : Enemies) { Length = FMath::Max(Length, Required(Point)); }
		return FMath::Clamp(static_cast<float>(Length), BaseLength, BaseLength * 1.6f);
	}

	inline void UpdateZoom(float Required, float DeltaTime, float& Target, float& Delay)
	{
		if (Required > Target * 1.05f)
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
