#include "Player/KeeperHUD.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/UserInterfaceSettings.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "UI/SKeeperHud.h"
#include "UI/SKeeperLampHud.h"
#include "UI/SKeeperMenu.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Creature/KeeperCreature.h"
#include "World/KeeperFuseBox.h"
#include "World/KeeperBench.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLamp.h"
#include "World/KeeperShip.h"

namespace
{
	/** The playing HUD is drawn a little smaller than the menus. */
	constexpr float HudSize = 0.82f;
	const FVector TowerView(900.f, 0.f, 1000.f);
	constexpr float TitleDistance = 4600.f;
	constexpr float TitleHeight = 900.f;
	constexpr float TitleDegreesPerSecond = 1.6f;
	/** South-west of the tower, so it stands between the camera and the northern sea. */
	const FVector EndingEye(-1500.f, -3900.f, 750.f);

	/** Scripted runs and quick restarts go straight into the game. */
	bool SkipTitle(const UWorld* World)
	{
		const TCHAR* Line = FCommandLine::Get();
		return World->URL.HasOption(TEXT("NoMenu")) || FParse::Param(Line, TEXT("KeeperSmoke"))
			|| FParse::Param(Line, TEXT("KeeperSmokeLose")) || FParse::Param(Line, TEXT("KeeperNoMenu"))
			|| FParse::Param(Line, TEXT("KeeperBot"))
			|| (FParse::Param(Line, TEXT("KeeperTour")) && !FParse::Param(Line, TEXT("KeeperTourTitle")));
	}
}

AKeeperHUD::AKeeperHUD()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AKeeperHUD::BeginPlay()
{
	Super::BeginPlay();

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
	for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
	{
		Lamps.Add(*It);
	}

	MakeShading();
	// Scripted runs play on while their window is in the background.
	if (FSlateApplication::IsInitialized() && !FApp::IsUnattended())
	{
		FocusHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &AKeeperHUD::OnFocusChanged);
	}
	if (GEngine && GEngine->GameViewport)
	{
		Overlay = Scaled(SNew(SKeeperHud, this), HudSize);
		// Clicks must pass through to the game.
		Overlay->SetVisibility(EVisibility::HitTestInvisible);
		GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 1);
		LampOverlay = Scaled(SNew(SKeeperLampHud, this), HudSize);
		LampOverlay->SetVisibility(EVisibility::HitTestInvisible);
		GEngine->GameViewport->AddViewportWidgetContent(LampOverlay.ToSharedRef(), 2);
	}

	if (SkipTitle(GetWorld()))
	{
		Fade = 0.f;
		if (APlayerController* Controller = GetOwningPlayerController())
		{
			Controller->SetInputMode(FInputModeGameOnly());
		}
		GetWorld()->GetGameState<AKeeperGameState>()->StartRun();
	}
	else
	{
		FKeeperSettings::Get().FitQualityOnce();
		ShowTitle();
	}
}

void AKeeperHUD::OnFocusChanged(const bool bFocused)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!bFocused && State && State->IsPlaying())
	{
		OpenPauseMenu();
	}
}

void AKeeperHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	if (FocusHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(FocusHandle);
	}
	CloseMenu();
	if (Overlay && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	if (LampOverlay && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(LampOverlay.ToSharedRef());
	}
	LampOverlay.Reset();
	Super::EndPlay(Reason);
}

TSharedRef<SWidget> AKeeperHUD::Scaled(const TSharedRef<SWidget>& Content, float Size) const
{
	return SNew(SDPIScaler)
		.DPIScale_Lambda([Size]
		{
			FVector2D View(1920.f, 1080.f);
			if (GEngine && GEngine->GameViewport)
			{
				GEngine->GameViewport->GetViewportSize(View);
			}
			const float Fit = FMath::Max(0.5f, static_cast<float>(FMath::Min(View.X / 1920.0, View.Y / 1080.0)));
			// The engine already scales whatever sits in the viewport by a curve of its own; take that back out.
			const float Curve = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(
				FIntPoint(FMath::RoundToInt(View.X), FMath::RoundToInt(View.Y)));
			return Size * Fit / FMath::Max(0.1f, Curve);
		})
		[
			Content
		];
}

void AKeeperHUD::MakeShading()
{
	constexpr int32 Size = 256;
	const auto Make = [](TFunctionRef<float(float, float)> Alpha)
	{
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size * Size);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float A = Alpha((X + 0.5f) / Size, (Y + 0.5f) / Size);
				Pixels[Y * Size + X] = FColor(255, 255, 255, static_cast<uint8>(FMath::Clamp(A, 0.f, 1.f) * 255.f));
			}
		}
		return UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, NAME_None,
			TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
	};

	VignetteTexture = Make([](float X, float Y)
	{
		return FMath::SmoothStep(0.45f, 1.3f, FMath::Sqrt(FMath::Square(X * 2.f - 1.f) + FMath::Square(Y * 2.f - 1.f)));
	});
	ShadeTexture = Make([](float X, float Y) { return 1.f - FMath::SmoothStep(0.2f, 1.f, X); });
	Vignette.SetResourceObject(VignetteTexture);
	Vignette.ImageSize = FVector2D(Size, Size);
	Shade.SetResourceObject(ShadeTexture);
	Shade.ImageSize = FVector2D(Size, Size);
}

void AKeeperHUD::OpenMenu(EKeeperMenuPage Page)
{
	CloseMenu();
	APlayerController* Controller = GetOwningPlayerController();
	if (!Controller || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	TSharedRef<SKeeperMenu> Widget = SNew(SKeeperMenu, this).Page(Page);
	Menu = Scaled(Widget);
	GEngine->GameViewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Widget);
	Controller->SetInputMode(Mode);
	Controller->SetShowMouseCursor(true);
}

void AKeeperHUD::CloseMenu()
{
	if (Menu && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	Menu.Reset();
}

void AKeeperHUD::ShowTitle()
{
	APlayerController* Controller = GetOwningPlayerController();
	if (!Controller)
	{
		return;
	}
	TitleCamera = GetWorld()->SpawnActor<ACameraActor>();
	TitleCamera->GetCameraComponent()->SetFieldOfView(68.f);
	TitleCamera->GetCameraComponent()->bConstrainAspectRatio = false;
	MoveTitleCamera(0.f);
	Controller->SetViewTarget(TitleCamera);
	OpenMenu(EKeeperMenuPage::Title);
	FKeeperSettings::Get().ApplyVolume(GetWorld());
}

void AKeeperHUD::MoveTitleCamera(float DeltaSeconds)
{
	TitleAngle += TitleDegreesPerSecond * DeltaSeconds;
	const FVector Eye = FVector(TowerView.X, TowerView.Y, TitleHeight)
		+ FRotator(0.f, TitleAngle, 0.f).Vector() * TitleDistance;
	// Aim left of the tower, so it stands clear of the menu.
	const FVector Right = FRotationMatrix((TowerView - Eye).Rotation()).GetUnitAxis(EAxis::Y);
	TitleCamera->SetActorLocationAndRotation(Eye, (TowerView - Right * 1100.f - Eye).Rotation());
}

void AKeeperHUD::Begin()
{
	CloseMenu();
	APlayerController* Controller = GetOwningPlayerController();
	Controller->SetInputMode(FInputModeGameOnly());
	Controller->SetShowMouseCursor(false);
	Controller->SetViewTarget(Controller->GetPawn());
	if (TitleCamera)
	{
		TitleCamera->Destroy();
		TitleCamera = nullptr;
	}
	Fade = 1.f;
	GetWorld()->GetGameState<AKeeperGameState>()->StartRun();
}

void AKeeperHUD::OpenPauseMenu()
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State || !State->HasStarted() || IsMenuOpen())
	{
		return;
	}
	if (State->GetOutcome() != EKeeperOutcome::Playing)
	{
		ToTitle();
		return;
	}
	UGameplayStatics::SetGamePaused(this, true);
	OpenMenu(EKeeperMenuPage::Pause);
}

void AKeeperHUD::Resume()
{
	FKeeperSettings::Get().Save();
	CloseMenu();
	if (APlayerController* Controller = GetOwningPlayerController())
	{
		Controller->SetInputMode(FInputModeGameOnly());
		Controller->SetShowMouseCursor(false);
		// Keys let go while the menu had them are not still held.
		Controller->FlushPressedKeys();
	}
	UGameplayStatics::SetGamePaused(this, false);
}

void AKeeperHUD::Restart()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NoMenu"));
}

void AKeeperHUD::ToTitle()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void AKeeperHUD::QuitGame()
{
	FKeeperSettings::Get().Save();
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayerController(), EQuitPreference::Quit, false);
}

bool AKeeperHUD::IsLampDark() const
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	return State && State->IsPlaying() && State->IsNight() && Generator.IsValid() && !Generator->IsPowering();
}

void AKeeperHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (TitleCamera)
	{
		MoveTitleCamera(DeltaSeconds);
	}
	Fade = FMath::Max(0.f, Fade - DeltaSeconds / 2.5f);
	EndingAge = State && State->GetOutcome() != EKeeperOutcome::Playing ? EndingAge + DeltaSeconds : 0.f;
	UpdateTasks();
	FilmEnding(DeltaSeconds);
}

void AKeeperHUD::FilmEnding(float DeltaSeconds)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	APlayerController* Controller = GetOwningPlayerController();
	if (!State || !Mode || !Controller || State->GetOutcome() == EKeeperOutcome::Playing
		|| State->GetLoss() == EKeeperLoss::Taken)
	{
		return;
	}

	const AKeeperShip* Ship = Mode->GetShip();
	const FVector Subject = Ship ? Ship->GetActorLocation() : FVector(2600.f, 12500.f, 40.f);
	// Look between the lamp and the ship, and drift forward while the words are read.
	const FVector Aim = FMath::Lerp(TowerView + FVector(0.f, 0.f, 300.f), Subject, 0.28f);
	const FVector Eye = EndingEye + (Aim - EndingEye).GetSafeNormal2D() * FMath::Min(EndingAge, 40.f) * 28.f;
	if (!EndingCamera)
	{
		EndingCamera = GetWorld()->SpawnActor<ACameraActor>(Eye, (Aim - Eye).Rotation());
		EndingCamera->GetCameraComponent()->SetFieldOfView(62.f);
		EndingCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		Controller->SetViewTargetWithBlend(EndingCamera, 4.f, VTBlend_EaseInOut, 2.f);
		if (APawn* Pawn = Controller->GetPawn())
		{
			Cast<ACharacter>(Pawn)->GetCharacterMovement()->DisableMovement();
		}
	}
	EndingCamera->SetActorLocationAndRotation(Eye, (Aim - Eye).Rotation());
}

void AKeeperHUD::UpdateTasks()
{
	Tasks.Reset();
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const AKeeperCharacter* Player = Cast<AKeeperCharacter>(GetOwningPawn());
	if (!State || !Player || !Generator.IsValid())
	{
		return;
	}

	int32 Burning = 0;
	for (const TWeakObjectPtr<AKeeperLamp>& Lamp : Lamps)
	{
		Burning += Lamp.IsValid() && Lamp->IsBurning() ? 1 : 0;
	}
	const int32 Fuel = FMath::CeilToInt(Generator->GetFuel());

	if (!State->IsNight())
	{
		if (!Generator->IsRepaired())
		{
			const int32 Scrap = FMath::Min(Player->GetResource(EKeeperResource::Scrap), AKeeperGenerator::RepairScrap);
			Tasks.Add({ FString::Printf(TEXT("Repair the generator by the shed  (scrap %d/%d)"), Scrap, AKeeperGenerator::RepairScrap) });
		}
		else
		{
			// What the storm did last night is still wrong in the morning.
			if (Generator->IsStalled())
			{
				Tasks.Add({ TEXT("Crank the generator") });
			}
			if (Generator->IsTripped())
			{
				Tasks.Add({ TEXT("Reset the breaker on the tower wall") });
			}
			if (!Generator->IsStalled() && !Generator->IsTripped())
			{
				Tasks.Add({ TEXT("Repair the generator"), true });
			}
			Tasks.Add({ FString::Printf(TEXT("Fill its tank before dark  (%d%%)"), Fuel), Fuel >= 90 });
		}
		Tasks.Add({ FString::Printf(TEXT("Gather wood for the fire barrels  (%d burning)"), Burning), Burning >= 2 });
		if (Generator->IsPowering() && Player->GetFlares() < AKeeperBench::FlaresPerPack && AKeeperBench::CanPack(*Player))
		{
			Tasks.Add({ TEXT("Low on flares? Pack more at the workbench in the shed") });
		}
		else if (Generator->IsPowering() && State->GetClock().PhaseRemaining() > 20.f)
		{
			Tasks.Add({ TEXT("Done early? Rest by the radio in the shed") });
		}
		return;
	}

	if (!Generator->IsRepaired())
	{
		Tasks.Add({ TEXT("Repair the generator. The lamp is dark!") });
	}
	else if (Generator->IsStalled())
	{
		Tasks.Add({ TEXT("Crank the generator") });
	}
	else if (Fuel <= 0)
	{
		Tasks.Add({ TEXT("The tank is dry. Pour in fuel!") });
	}
	else if (Generator->IsTripped())
	{
		Tasks.Add({ TEXT("Reset the breaker on the tower wall") });
	}
	else
	{
		Tasks.Add({ FString::Printf(TEXT("Keep the lamp burning  (tank %d%%)"), Fuel) });
	}
	Tasks.Add({ TEXT("Stay in the light until dawn") });
}

void AKeeperHUD::DrawFight(const AKeeperCharacter& Player, float UI)
{
	const FVector2D Middle(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const auto Line = [this, UI](const FVector2D& From, const FVector2D& To, const FLinearColor& Color, float Thickness)
	{
		FCanvasLineItem Item(From, To);
		Item.SetColor(Color);
		Item.LineThickness = Thickness * UI;
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	};
	/** An arc around the middle of the screen; zero degrees is up. */
	const auto Arc = [&Line, Middle, UI](float From, float To, float Radius, const FLinearColor& Color, float Thickness)
	{
		constexpr int32 Steps = 12;
		const auto At = [Middle, Radius, UI](float Degrees)
		{
			const float Angle = FMath::DegreesToRadians(Degrees);
			return Middle + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * Radius * UI;
		};
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Line(At(FMath::Lerp(From, To, Step / float(Steps))), At(FMath::Lerp(From, To, (Step + 1) / float(Steps))), Color, Thickness);
		}
	};

	if (Player.GetBurnFeedback() > 0.f)
	{
		// Four short arcs close round whatever the beam is burning.
		const FLinearColor Heat(1.f, 0.93f, 0.7f, Player.GetBurnFeedback());
		for (int32 Quarter = 0; Quarter < 4; ++Quarter)
		{
			Arc(Quarter * 90.f + 22.f, Quarter * 90.f + 68.f, 26.f, Heat, 3.f);
		}
	}
	if (Player.GetKillFlash() > 0.f)
	{
		const FLinearColor Bright(1.f, 0.82f, 0.5f, Player.GetKillFlash());
		const float Out = (30.f - 12.f * Player.GetKillFlash()) * UI;
		for (const FVector2D& Corner : { FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1) })
		{
			Line(Middle + Corner * Out * 0.45f, Middle + Corner * Out, Bright, 3.f);
		}
	}
	if (Player.GetHurtFlash() > 0.f)
	{
		// Which way to turn: a red crescent on the side the blow came from.
		const float Bearing = FRotator::NormalizeAxis(
			(Player.GetHurtFrom() - Player.GetActorLocation()).Rotation().Yaw - Player.GetControlRotation().Yaw);
		const FLinearColor Blow(0.9f, 0.05f, 0.02f, FMath::Min(1.f, Player.GetHurtFlash() * 1.4f));
		Arc(Bearing - 28.f, Bearing + 28.f, 190.f, Blow, 9.f);
		Arc(Bearing - 18.f, Bearing + 18.f, 204.f, Blow, 5.f);
	}
}

void AKeeperHUD::DrawHUD()
{
	Super::DrawHUD();

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const AKeeperCharacter* Player = Cast<AKeeperCharacter>(GetOwningPawn());
	if (!Canvas || !State || !Player || !State->IsPlaying() || IsMenuOpen() || !Generator.IsValid())
	{
		return;
	}

	const float UI = Canvas->ClipY / 1080.f;
	DrawFight(*Player, UI);
	const auto Mark = [this, Player, UI](const FVector& Spot, const FLinearColor& Color)
	{
		const float Metres = FVector::Dist2D(Spot, Player->GetActorLocation()) / 100.f;
		if (Metres < 3.f)
		{
			return;
		}
		FVector Screen = Canvas->Project(Spot, false);
		const bool bBehind = Screen.Z <= 0.f;
		if (bBehind)
		{
			Screen.X = Canvas->ClipX - Screen.X;
			Screen.Y = Canvas->ClipY;
		}
		const float X = FMath::Clamp(static_cast<float>(Screen.X), 60.f * UI, Canvas->ClipX - 60.f * UI);
		const float Y = FMath::Clamp(static_cast<float>(Screen.Y), 160.f * UI, Canvas->ClipY - 200.f * UI);
		const float R = 9.f * UI;
		const FVector2D Points[] = { { X, Y - R }, { X + R, Y }, { X, Y + R }, { X - R, Y }, { X, Y - R } };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FCanvasLineItem Edge(Points[Index], Points[Index + 1]);
			Edge.SetColor(Color);
			Edge.LineThickness = 2.f * UI;
			Canvas->DrawItem(Edge);
		}
		DrawText(FString::Printf(TEXT("%d m"), FMath::RoundToInt(Metres)), Color,
			X - 14.f * UI, Y + 13.f * UI, GEngine->GetSmallFont(), 1.2f * UI);
	};

	const FVector Engine = Generator->GetActorLocation() + FVector(0.f, 0.f, 130.f);
	const FLinearColor Calm(0.8f, 0.75f, 0.6f, 0.7f);
	const FLinearColor Urgent(1.f, 0.25f, 0.1f);

	const auto MarkBreaker = [this, &Mark](const FLinearColor& Color)
	{
		for (TActorIterator<AKeeperFuseBox> It(GetWorld()); It; ++It)
		{
			Mark(It->GetActorLocation(), Color);
		}
	};

	if (const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		FVector Where;
		if (Mode->GetLanding(Where))
		{
			Mark(Where, Urgent);
		}
		// The big ones are marked wherever they are: they have to be hunted down.
		for (const AKeeperCreature* Creature : Mode->GetCreatures())
		{
			if (IsValid(Creature) && KeeperNightRules::Breed(Creature->GetBreed()).Fear <= 0.f)
			{
				Mark(Creature->GetActorLocation() + FVector(0.f, 0.f, 170.f), Urgent);
			}
		}
	}

	if (!State->IsNight())
	{
		if (!Generator->IsRepaired() || Generator->IsStalled() || Generator->GetFuel() < 90.f)
		{
			Mark(Engine, Calm);
		}
		if (Generator->IsTripped())
		{
			MarkBreaker(Calm);
		}
		return;
	}
	if (!Generator->IsRepaired() || Generator->IsStalled() || Generator->GetFuel() < 25.f)
	{
		Mark(Engine, Urgent);
	}
	else if (Generator->IsTripped())
	{
		MarkBreaker(Urgent);
	}
}
