#include "Combat/RLVFXPoolSubsystem.h"

#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"
#include "Framework/RLPoolDiagnosticsSubsystem.h"

UNiagaraComponent* URLVFXPoolSubsystem::PlaySystemAtLocation(
	UNiagaraSystem* System,
	const FVector& Location,
	const FRotator& Rotation,
	const FVector& Scale,
	TFunction<void(UNiagaraComponent&)> BeforeActivate)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !IsValid(System))
	{
		return nullptr;
	}

	UNiagaraComponent* Component = RLPoolStorage::PopValid(InactiveBySystem.FindOrAdd(System).Inactive);
	const bool bReused = IsValid(Component);

	if (!Component)
	{
		Component = NewObject<UNiagaraComponent>(this);
		if (!Component)
		{
			return nullptr;
		}

		Component->SetAutoActivate(false);
		Component->SetAutoDestroy(false);
		Component->SetAsset(System);
		Component->OnSystemFinished.AddUniqueDynamic(
			this,
			&ThisClass::HandleSystemFinished);
		Component->RegisterComponentWithWorld(World);
		Component->SetHiddenInGame(true);
		PooledComponents.Add(Component);
		ComponentSystems.Add(Component, System);
		URLPoolDiagnosticsSubsystem::Created(Component, TEXT("Niagara"));
	}

	Component->SetWorldLocationAndRotation(Location, Rotation);
	Component->SetWorldScale3D(Scale);
	Component->SetHiddenInGame(false);
	Component->SetVisibility(true, true);
	Leases.Acquire(Component);
	URLPoolDiagnosticsSubsystem::Acquired(Component, TEXT("Niagara"), bReused);
	if (BeforeActivate) { BeforeActivate(*Component); }
	Component->Activate(true);
	return Component;
}

void URLVFXPoolSubsystem::ReleaseSystem(UNiagaraComponent* Component)
{
	if (!IsValid(Component) || Component->GetWorld() != GetWorld() || !Leases.Release(Component))
	{
		return;
	}

	Component->DeactivateImmediate();
	Component->SetVisibility(false, true);
	Component->SetHiddenInGame(true);
	URLPoolDiagnosticsSubsystem::Released(Component, TEXT("Niagara"));
	auto& Inactive = InactiveBySystem.FindOrAdd(ComponentSystems.FindRef(Component)).Inactive;
	if (RLPoolStorage::CanRetain(Inactive.Num())) { Inactive.Add(Component); }
	else
	{
		Component->OnSystemFinished.RemoveDynamic(this, &ThisClass::HandleSystemFinished);
		ComponentSystems.Remove(Component);
		PooledComponents.RemoveSingleSwap(Component);
		URLPoolDiagnosticsSubsystem::Retired(Component, TEXT("Niagara"));
		Component->DestroyComponent();
	}
}

void URLVFXPoolSubsystem::Deinitialize()
{
	Leases.Reset();
	for (UNiagaraComponent* Component : PooledComponents)
	{
		if (IsValid(Component))
		{
			Component->OnSystemFinished.RemoveDynamic(
				this,
				&ThisClass::HandleSystemFinished);
			Component->DeactivateImmediate();
			Component->DestroyComponent();
		}
	}

	InactiveBySystem.Reset();
	ComponentSystems.Reset();
	PooledComponents.Reset();
	Super::Deinitialize();
}

void URLVFXPoolSubsystem::HandleSystemFinished(UNiagaraComponent* FinishedComponent)
{
	ReleaseSystem(FinishedComponent);
}
