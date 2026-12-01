#include "Enemies/Components/RLExplosiveBossPresentationComponent.h"

#include "Combat/RLExplosiveBossStaggerVisual.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/RLEnemyCharacter.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
void URLExplosiveBossPresentationComponent::StartStagger()
{
	auto* Boss = Cast<ARLEnemyCharacter>(GetOwner());
	if (!Boss || !GetWorld() || IsValid(StaggerVisual)) { return; }

	if (ShieldRuptureSound && ShieldRuptureVolume > 0.0f)
	{
		UGameplayStatics::PlaySound2D(this, ShieldRuptureSound, ShieldRuptureVolume, 1.0f, 0.0f, nullptr, nullptr, false);
	}

	const FVector Center = Boss->GetActorLocation();
	const double HeadHeight = Boss->GetMesh()->Bounds.GetBox().Max.Z;
	const FVector OrbitCenter(Center.X, Center.Y, FMath::Max(HeadHeight, Center.Z + 65.0) + 32.0);
	FActorSpawnParameters Spawn;
	Spawn.Owner = Boss;
	StaggerVisual = GetWorld()->SpawnActor<ARLExplosiveBossStaggerVisual>(OrbitCenter, FRotator::ZeroRotator, Spawn);
	if (StaggerVisual)
	{
		StaggerVisual->AttachToActor(Boss, FAttachmentTransformRules::KeepWorldTransform);
		StaggerVisual->Initialize(StaggerStarMesh, StaggerEffectMaterial);
		StaggerVisual->PlayShieldShatter(Center, FMath::Max(95.0f, Boss->GetSimpleCollisionRadius() * 1.4f),
			ShieldShardMesh, StaggerEffectMaterial);
	}
}

void URLExplosiveBossPresentationComponent::StopStagger()
{
	if (IsValid(StaggerVisual)) { StaggerVisual->Destroy(); }
	StaggerVisual = nullptr;
}

void URLExplosiveBossPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopStagger();
	Super::EndPlay(Reason);
}
