#include "Framework/PlayerController/RLLabTuning.h"
#include "Framework/RLPlaytest.h"

#if !UE_BUILD_SHIPPING && (WITH_EDITOR || UE_BUILD_DEVELOPMENT)
#include "Camera/CameraComponent.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/SphereComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Framework/RLLinearChamberComponent.h"
#include "Data/RLProjectileDefinitionDataAsset.h"
#include "Framework/PlayerController/RLPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Player/Components/RLParryComponent.h"
#include "Player/RLPlayerCharacter.h"

const FRLLabTuning::FSpec FRLLabTuning::Specs[] = {
	{TEXT("Walk speed"), 50, 180}, {TEXT("Acceleration"), 25, 250}, {TEXT("Camera FOV"), 70, 140},
	{TEXT("Damage taken"), 10, 300}, {TEXT("Parry range"), 50, 200}, {TEXT("Bat vs enemies"), 25, 400},
	{TEXT("Parry cooldown"), 10, 200}, {TEXT("Roll cooldown"), 10, 250}, {TEXT("Roll play rate"), 50, 150},
	{TEXT("Shooter interval"), 40, 300}, {TEXT("Normal shot speed"), 25, 250}, {TEXT("Rally boss stagger"), 50, 200}
};

bool FRLLabTuning::Allowed(const ARLPlayerController& Controller)
{
	const UWorld* World = Controller.GetWorld();
	return World && (World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Game) &&
		World->GetNetMode() == NM_Standalone && Controller.HasAuthority() && Controller.IsLocalController() &&
		World->GetFirstPlayerController() == &Controller;
}

FRLLabTuning* FRLLabTuning::Find(const UWorld* World)
{
	const auto* PC = World ? Cast<ARLPlayerController>(World->GetFirstPlayerController()) : nullptr;
	return PC && PC->LabTuning && Allowed(*PC) ? PC->LabTuning.Get() : nullptr;
}

float FRLLabTuning::Scale(const UWorld* World, EKey Key)
{
	const auto* Lab = Find(World);
	return Lab ? Lab->Get(Key) / 100.f : 1.f;
}

static FAutoConsoleCommandWithWorldAndArgs GLabCommand(
	TEXT("rl.Lab"), TEXT("Standalone: panel | A | B | reset | fire | clear | status"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&FRLLabTuning::Command), ECVF_Cheat);

void FRLLabTuning::Command(const TArray<FString>& Args, UWorld* World)
{
	auto* PC = World ? Cast<ARLPlayerController>(World->GetFirstPlayerController()) : nullptr;
	auto* Player = PC ? Cast<ARLPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Player || !Allowed(*PC) || !PC->IsGameplayInputAllowed() || Player->IsDead() || Args.Num() != 1) { return; }
	const auto& Op = Args[0];
	if (!PC->LabTuning) { PC->LabTuning = MakeShared<FRLLabTuning>(); }
	auto& Lab = *PC->LabTuning;
	bool bOK = true;
	if (Op == TEXT("panel")) { PC->ToggleLab(); }
	else if (Op == TEXT("fire")) { bOK = Lab.Fire(*Player); }
	else if (Op == TEXT("clear")) { Lab.ClearShot(); }
	else if (Op == TEXT("A") || Op == TEXT("B") || Op == TEXT("reset"))
	{
		bOK = !Player->IsInHitRecovery();
		if (bOK && Op == TEXT("reset")) { Lab.Reset(); Lab.ClearShot(); }
		else if (bOK) { bOK = Lab.Load(Op == TEXT("B")); }
		if (bOK) { Lab.Apply(*Player); }
	}
	else if (Op != TEXT("status")) { bOK = false; }
	const auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	UE_LOG(LogTemp, Display, TEXT("RLLAB %s %s panel=%d boss=%d settings=%s"),
		bOK ? TEXT("OK") : TEXT("FAIL"), *Op, PC->LabPanel.IsValid(), Mode && Mode->GetChamberBoss(), *Lab.Encode());
}

FRLLabTuning::FRLLabTuning() { Reset(); }

void FRLLabTuning::Set(EKey Key, int32 Percent)
{
	Values[Key] = FMath::Clamp(Percent, Specs[Key].Min, Specs[Key].Max);
}

void FRLLabTuning::Reset()
{
	for (int32& Value : Values) { Value = 100; }
}

static FString LabPresetPath(bool bSlotB)
{
	return FPaths::ProjectSavedDir() / TEXT("Lab") / (bSlotB ? TEXT("B.txt") : TEXT("A.txt"));
}

FString FRLLabTuning::Encode() const
{
	FString Data = TEXT("ReflectionLab/1");
	for (int32 Value : Values) { Data += FString::Printf(TEXT(" %d"), Value); }
	return Data;
}

bool FRLLabTuning::Decode(const FString& Data)
{
	TArray<FString> Fields;
	Data.ParseIntoArrayWS(Fields);
	if (Fields.Num() != Count + 1 || Fields[0] != TEXT("ReflectionLab/1")) { return false; }
	int32 Parsed[Count];
	for (int32 I = 0; I < Count; ++I)
	{
		const FString& Field = Fields[I + 1];
		if (Field.Len() > 3 || !LexTryParseString(Parsed[I], *Field) ||
			FString::FromInt(Parsed[I]) != Field || Parsed[I] < Specs[I].Min || Parsed[I] > Specs[I].Max) { return false; }
	}
	FMemory::Memcpy(Values, Parsed, sizeof(Values));
	return true;
}

bool FRLLabTuning::Save(bool bSlotB) const
{
	const auto Path = LabPresetPath(bSlotB);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveStringToFile(Encode(), *Path);
}

bool FRLLabTuning::Load(bool bSlotB)
{
	FString Data;
	return FFileHelper::LoadFileToString(Data, *LabPresetPath(bSlotB)) && Decode(Data);
}

bool FRLLabTuning::HasAppliedTo(const ARLPlayerCharacter* Player) const
{
	return BoundPlayer.Get() == Player;
}

void FRLLabTuning::Apply(ARLPlayerCharacter& Player)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Values[Index] != 100) { FRLPlaytest::Event(&Player, *FString::Printf(TEXT("tune_%d"), Index), Values[Index]); }
	}
	auto* Move = Player.GetCharacterMovement();
	auto* CameraComponent = Player.FindComponentByClass<UCameraComponent>();
	if (BoundPlayer.Get() != &Player)
	{
		BoundPlayer = &Player;
		BaseSpeed = Move->MaxWalkSpeed;
		BaseAcceleration = Move->MaxAcceleration;
		BaseFOV = CameraComponent ? CameraComponent->FieldOfView : 60.f;
	}
	Move->MaxWalkSpeed = BaseSpeed * Get(Walk) / 100.f;
	Move->MaxAcceleration = BaseAcceleration * Get(Acceleration) / 100.f;
	if (CameraComponent) { CameraComponent->SetFieldOfView(BaseFOV * Get(Camera) / 100.f); }
	Player.GetParryComponent()->Configure(Player.GetPlayerStatsData());
}

void FRLLabTuning::ClearShot()
{
	auto* Shot = Probe.Get();
	if (Shot && Shot->IsPoolActive() && Shot->GetLaunchSerial() == ProbeSerial) { Shot->ReturnToPool(); }
	Probe.Reset();
}

bool FRLLabTuning::Fire(ARLPlayerCharacter& Player)
{
	auto* World = Player.GetWorld();
	auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
	if (!Pool) { return false; }
	const auto* Mode = World->GetAuthGameMode<ARLGameModeBase>();
	const auto* Room = Mode ? Mode->FindComponentByClass<URLLinearChamberComponent>() : nullptr;
	if (!Room || !Room->ProjectileClass || !Room->NormalShot) { return false; }
	const FVector Direction = -Player.GetActorForwardVector().GetSafeNormal2D();
	const FVector From = Player.GetActorLocation() - Direction * 650.f;
	if (World->LineTraceTestByChannel(Player.GetActorLocation(), From, ECC_Visibility,
		FCollisionQueryParams(SCENE_QUERY_STAT(LabProbe), false, &Player))) { return false; }
	ClearShot();
	auto* Shot = Pool->AcquireProjectile(Room->ProjectileClass, FTransform(Direction.Rotation(), From), nullptr, nullptr);
	if (!Shot) { return false; }
	Shot->InitializeFromDefinition(Room->NormalShot, &Player, false);
	FRLPlaytest::Event(&Player, TEXT("debug_probe"));
	Probe = Shot;
	ProbeSerial = Shot->GetLaunchSerial();
	Shot->SetProjectileSpeed(Shot->GetBaseSpeed() * Get(ShotSpeed) / 100.f, Direction);
	return true;
}

void FRLLabTuning::Draw(const ARLPlayerCharacter& Player) const
{
	const auto Stats = Player.GetParryComponent()->GetViewState().Stats;
	const FVector Center = Player.GetActorLocation();
	const auto Point = [&](float Angle)
	{
		return Center + Player.GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(Angle, FVector::UpVector) * Stats.ReflectionRange;
	};
	FVector Prev = Center;
	for (int32 I = 0; I <= 24; ++I)
	{
		const FVector Next = Point(Stats.ReflectionHalfAngleDegrees * (I / 12.f - 1.f));
		DrawDebugLine(Player.GetWorld(), Prev, Next, FColor::Yellow, false, 0.f, 0, 2.f);
		Prev = Next;
	}
	DrawDebugLine(Player.GetWorld(), Prev, Center, FColor::Yellow, false, 0.f, 0, 2.f);
	const auto* Shot = Probe.Get();
	if (Shot && Shot->IsPoolActive() && Shot->GetLaunchSerial() == ProbeSerial)
	{
		DrawDebugSphere(Player.GetWorld(), Shot->GetActorLocation(), Shot->GetCollisionSphere()->GetScaledSphereRadius(), 12, FColor::Green);
	}
}
#endif
