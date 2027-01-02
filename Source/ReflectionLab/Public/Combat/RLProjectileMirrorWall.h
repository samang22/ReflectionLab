#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TimerHandle.h"
#include "RLProjectileMirrorWall.generated.h"
class UStaticMeshComponent;
class UMaterialInterface;
class UProjectileMovementComponent;
class USoundBase;

UCLASS()
class REFLECTIONLAB_API ARLProjectileMirrorWall : public AActor
{
	GENERATED_BODY()
public:
	ARLProjectileMirrorWall();
	void Configure(float HalfWidth, UMaterialInterface* Material, int32 BounceLimit = 4);
	int32 GetBounceLimit() const { return MaxBounces; }
	bool AllowsBounce(bool bReflected) const { return !bReflectedOnly || bReflected; }
	FVector GetMirroredTarget(const FVector& Target, float ProjectileRadius) const;
	void SetBankTarget(APawn* Target) { BankTarget = Target; }
	FVector AssistPlayerBank(const FVector& Contact, const FVector& Outgoing) const;
	void ConfigureBounce(UProjectileMovementComponent* Movement) const;
	void PlayRicochetFeedback(const FHitResult& Hit, const FVector& IncomingVelocity);
	void PlayDeploymentSound(bool bLocking) const;
	void SetPossession(APawn* Boss, bool bWarning = false);
	APawn* GetPossessor() const { return Possessor.Get(); }
	DECLARE_DELEGATE_TwoParams(FPracticeHit, ARLProjectileMirrorWall&, APawn&);
	FPracticeHit OnPracticeHit;
	void FlashCounter();
	void PlayCapturePulse(UStaticMesh* Segment, UMaterialInterface* Material, float Radius, bool bOperatorDefeated = false);
private:
	void SetChargeColor(const FLinearColor& Color);
	TWeakObjectPtr<APawn> BankTarget;
	TWeakObjectPtr<APawn> Possessor;
	FTimerHandle CounterFlash;
	FTimerHandle CaptureTimer;
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> CaptureRing;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Discharge;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DischargeGlow;
	void StopCapturePulse();
	void UpdateCapturePulse();
	float CaptureRadius = 0.f;
	double CaptureStart = 0.;
	void RestorePanelColor();
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WallMaterial;
	void HideRicochetFeedback();
	UPROPERTY(EditAnywhere, Category="Mirror")
	bool bReflectedOnly = false;
	int32 MaxBounces = 4;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
	UPROPERTY(EditAnywhere, Category="Mirror|Feedback") TObjectPtr<USoundBase> DeploymentSound;
	UPROPERTY(EditAnywhere, Category="Mirror|Feedback") TObjectPtr<USoundBase> RicochetSound;
	UPROPERTY(EditAnywhere, Category="Mirror|Feedback") TObjectPtr<UMaterialInterface> RicochetMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ImpactFlash;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> OutgoingStreak;
	FTimerHandle RicochetTimer;
	static constexpr float HalfThickness = 20;
};
