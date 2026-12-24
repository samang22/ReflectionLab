#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Combat/RLImpactMarks.h"
#include "Combat/RLProjectile.h"
#include "Combat/RLProjectilePoolSubsystem.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Framework/GameMode/RLGameModeBase.h"
#include "Framework/RLChamberTransitions.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
class FCheckLabMarks : public IAutomationLatentCommand
{
public:
	explicit FCheckLabMarks(FAutomationTestBase* InTest) : Test(InTest) {}
	bool Update() override
	{
		UWorld* World = GEditor->PlayWorld;
		if (FPlatformTime::Seconds() - Started > 35.)
		{
			Test->AddError(TEXT("Timed out waiting for impact marks"));
			return true;
		}
		auto* Mode = World ? World->GetAuthGameMode<ARLGameModeBase>() : nullptr;
		APawn* Player = World && World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		if (!Mode || !Player || Mode->GetRunState() != ERLRunState::PlayingRound) { return false; }
		auto* Marks = World->GetSubsystem<URLImpactMarks>();
		auto Count = [World](bool bBlast)
		{
			int32 Result = 0;
			for (TObjectIterator<UDecalComponent> It; It; ++It)
			{
				if (It->GetWorld() == World && It->ComponentHasTag(TEXT("RL.SurfaceMark")) &&
					It->IsVisible() && (It->DecalSize.Y > 20) == bBlast) { ++Result; }
			}
			return Result;
		};
		const FString Map = GEditor->GetEditorWorldContext().World()->GetName();
		const bool bR01 = Map == TEXT("R01_Explosion");
		if (!bShot)
		{
			if (!Test->TestNotNull(TEXT("BP mark material"), Mode->ImpactMarkMaterial.Get())) { return true; }
			const FVector Pos = Player->GetActorLocation() + FVector(320, 135, 0);
			if (!World->LineTraceSingleByObjectType(Floor, Pos, Pos - FVector(0,0,300), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Test->AddError(TEXT("Expected playable floor"));
				return true;
			}
			auto* Pool = World->GetSubsystem<URLProjectilePoolSubsystem>();
			auto* Class = LoadClass<ARLProjectile>(nullptr, TEXT("/Game/ReflectionLab/Gameplay/Projectiles/BP_RLProjectile.BP_RLProjectile_C"));
			for (int32 I = 0; I < 2; ++I)
			{
				const FVector From = Pos + FVector(0, -160 * I, 0);
				auto* Shot = Pool->AcquireProjectile(Class, FTransform(From), Player, Player);
				if (!Test->TestNotNull(TEXT("Test projectile"), Shot)) { return true; }
				if (I == 1) { Shot->ConfigureAsExplosive(); }
				Shot->SetActorLocation(From - FVector(0,0,250), true);
			}
			Test->TestTrue(TEXT("Swept normal hit leaves a mark"), Count(false) > 0);
			Test->TestTrue(TEXT("Detonation scorches floor"), Count(true) > 0);
			bShot = true;
			ShotTime = World->GetTimeSeconds();
			return false;
		}
		const double Age = World->GetTimeSeconds() - ShotTime;
		if (!bCaptured)
		{
			if (Age < (bR01 ? 1.2 : .65)) { return false; }
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / (bR01 ? FString(TEXT("R01Marks.png")) : Map + TEXT("Marks.png"))), false, false);
			bCaptured = true;
			return false;
		}
		if (FScreenshotRequest::IsScreenshotRequested()) { return false; }
		if (!bR01)
		{
			Marks->BeginRoom(Floor.GetActor()->GetLevel());
			Test->TestEqual(TEXT("Room reset"), Count(false) + Count(true), 0);
			return true;
		}
		if (Age < 4.8) { return false; }
		if (!bCooled)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/R01Cooled.png")), false, false);
			bCooled = true;
			return false;
		}
		auto* Level = Floor.GetActor()->GetLevel();
		Marks->BeginRoom(Level);
		Test->TestEqual(TEXT("Room reset"), Count(false) + Count(true), 0);
		bool bDoorTested = false;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			auto* Mesh = It->GetStaticMeshComponent();
			if (It->GetLevel() != Level || It->IsHidden() || !Mesh->ComponentHasTag(TEXT("RLChamberDoor"))) { continue; }
			const FVector Center = Mesh->Bounds.Origin;
			const FVector Axis = Mesh->Bounds.BoxExtent.X < Mesh->Bounds.BoxExtent.Y ? FVector::ForwardVector : FVector::RightVector;
			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, Center + Axis * 200, Center - Axis * 200, FCollisionObjectQueryParams(ECC_WorldStatic)) || Hit.GetComponent() != Mesh || !Hit.IsValidBlockingHit()) { continue; }
			Marks->AddBlast(Hit.ImpactPoint + Hit.ImpactNormal * 40., 180.f);
			Test->TestTrue(TEXT("Burn on door and nearby floor"), Count(true) >= 2);
			Marks->AddHit(Hit, true);
			UDecalComponent* Mark = nullptr;
			for (USceneComponent* Child : Mesh->GetAttachChildren())
			{
				auto* Candidate = Cast<UDecalComponent>(Child);
				if (Candidate && Candidate->ComponentHasTag(TEXT("RL.SurfaceMark")) && Candidate->DecalSize.Y < 20) { Mark = Candidate; }
			}
			if (!Test->TestNotNull(TEXT("Door mark attached"), Mark)) { return true; }
			const double Height = Mark->GetComponentLocation().Z;
			FRLChamberDoors Doors;
			Doors.Set(*It, true, true);
			Doors.Update(.2f);
			Test->TestTrue(TEXT("Mark travels down with panel"), Mark->GetComponentLocation().Z < Height - 10.);
			Doors.FinishAll();
			Test->TestFalse(TEXT("Open door leaves no mark"), Mark->IsVisible());
			Doors.Set(*It, false, false);
			bDoorTested = true;
			break;
		}
		Test->TestTrue(TEXT("Tested a closed R01 door"), bDoorTested);
		Marks->BeginRoom(Level);
		for (int32 I = 0; I < 140; ++I) { Marks->AddHit(Floor, I%2 == 0); }
		for (int32 I = 0; I < 30; ++I) { Marks->AddBlast(Floor.ImpactPoint + FVector(0,0,60), 100); }
		Test->TestEqual(TEXT("Normal capacity"), Count(false), 128);
		Test->TestEqual(TEXT("Burn capacity"), Count(true), 24);
		Marks->BeginRoom(nullptr);
		Marks->AddHit(Floor, false);
		Marks->AddBlast(Floor.ImpactPoint + FVector(0,0,60), 100);
		Test->TestEqual(TEXT("Disabled without a room"), Count(false) + Count(true), 0);
		return true;
	}
private:
	FAutomationTestBase* Test;
	double Started = FPlatformTime::Seconds(), ShotTime = 0.;
	FHitResult Floor;
	bool bShot = false, bCaptured = false, bCooled = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRLImpactMarkTest, "RLEditor.ImpactMarks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRLImpactMarkTest::RunTest(const FString&)
{
	const FString Map = GEditor->GetEditorWorldContext().World()->GetName();
	const TArray<FString> Rooms = { TEXT("T00_Orientation"), TEXT("R01_Explosion"), TEXT("R02_Reflection"),
		TEXT("R03_OverloadRally"), TEXT("R04_TwinCores"), TEXT("R05_RobotBoss") };
	if (!FApp::IsUnattended() || GEditor->PlayWorld || !Rooms.Contains(Map))
	{
		AddWarning(TEXT("Run in an isolated unattended editor on a campaign room or T00_Orientation."));
		return true;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckLabMarks(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
