#pragma once

#include "CoreMinimal.h"

class ARLDirectionalShieldBoss;
class ARLProjectileMirrorWall;
class AStaticMeshActor;
class URLEnemyAttackComponent;
class URLEnemyMovementComponent;
class URLProjectileDefinitionDataAsset;

// Borrow encounter services for one update only. The room retains ownership of the guide actors.
struct FRLBankVolleyFrame
{
	ARLDirectionalShieldBoss& Boss;
	URLEnemyAttackComponent& Attack;
	URLEnemyMovementComponent& Movement;
	ARLProjectileMirrorWall* Candidate;
	APawn* Player;
	URLProjectileDefinitionDataAsset* NormalShot;
	float Elapsed;
	float Age;
	float Progress;
	bool bAdvancing;
	TFunctionRef<int32()> Phase;
	TFunctionRef<float()> Radius;
	TFunctionRef<AStaticMeshActor*()> MakeGuide;
	TFunctionRef<void(const FVector&, const FVector&)> Fire;
};

class FRLBankVolley
{
public:
	void Update(const FRLBankVolleyFrame& Frame);
	void Stop(ARLDirectionalShieldBoss& Boss, bool bResume, float Elapsed);
	void ReadyAt(float Time) { NextBankAction = Time; }
	void ForgetGuides();

private:
	friend class FRLTutorialRewardTest;
	bool Aim(const FRLBankVolleyFrame& Frame, ARLProjectileMirrorWall& Wall, const FVector& Target);
	TWeakObjectPtr<ARLProjectileMirrorWall> VolleyMirror;
	enum class EBankPattern : uint8 { Burst, Fan, Retarget, RingFan };
	EBankPattern BankPattern = EBankPattern::Burst;
	TWeakObjectPtr<AStaticMeshActor> BankGuides[6];
	FVector BankStart = FVector::ZeroVector;
	FVector BankDirections[3] = {};
	float NextBankAction = 0.f;
	int32 BankShotsLeft = 0;
};
