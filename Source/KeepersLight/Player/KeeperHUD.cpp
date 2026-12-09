#include "Player/KeeperHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperInteractable.h"

void AKeeperHUD::DrawHUD()
{
	Super::DrawHUD();

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const AKeeperCharacter* Player = Cast<AKeeperCharacter>(GetOwningPawn());
	if (!State || !Player || !Canvas)
	{
		return;
	}

	const float UI = Canvas->ClipY / 900.f;
	const FKeeperClock& Clock = State->GetClock();
	const FLinearColor Pale(0.85f, 0.87f, 0.9f);
	const FLinearColor Warm(1.f, 0.72f, 0.35f);

	const int32 Remaining = FMath::CeilToInt(Clock.PhaseRemaining());
	Centered(FString::Printf(TEXT("%s %d of %d    %d:%02d until %s"),
		State->IsNight() ? TEXT("NIGHT") : TEXT("DAY"), Clock.DayNumber, Clock.NightsToSurvive,
		Remaining / 60, Remaining % 60, State->IsNight() ? TEXT("dawn") : TEXT("dark")),
		24.f * UI, State->IsNight() ? Warm : Pale, 1.4f * UI);

	Line(FString::Printf(TEXT("Wood %d    Fuel %d    Scrap %d"),
		Player->GetResource(EKeeperResource::Wood), Player->GetResource(EKeeperResource::Fuel),
		Player->GetResource(EKeeperResource::Scrap)),
		32.f * UI, Canvas->ClipY - 96.f * UI, Pale, 1.3f * UI);
	Line(FString::Printf(TEXT("Health %d    Flashlight %d%%"),
		FMath::CeilToInt(Player->GetHealth()), FMath::CeilToInt(Player->GetBattery())),
		32.f * UI, Canvas->ClipY - 60.f * UI, Player->GetHealth() < 40.f ? FLinearColor::Red : Pale, 1.3f * UI);

	Line(TEXT("WASD move   Shift run   E use   F flashlight   Esc quit"),
		32.f * UI, 24.f * UI, FLinearColor(0.6f, 0.62f, 0.66f), 0.9f * UI);

	DrawRect(Pale, Canvas->ClipX * 0.5f - 2.f, Canvas->ClipY * 0.5f - 2.f, 4.f, 4.f);

	if (State->IsPlaying())
	{
		if (const IKeeperInteractable* Target = Cast<IKeeperInteractable>(Player->GetFocused()))
		{
			Centered(Target->GetPrompt(*Player), Canvas->ClipY * 0.56f, Warm, 1.3f * UI);
		}
		return;
	}

	Centered(State->GetOutcome() == EKeeperOutcome::Won ? TEXT("DAWN. THE SHIP IS SAFE.") : TEXT("THE LIGHT WENT OUT."),
		Canvas->ClipY * 0.38f, Warm, 2.6f * UI);
	Centered(TEXT("Press R to start again"), Canvas->ClipY * 0.47f, Pale, 1.4f * UI);
}

void AKeeperHUD::Line(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale)
{
	DrawText(Text, Color, X, Y, GEngine->GetMediumFont(), Scale);
}

void AKeeperHUD::Centered(const FString& Text, float Y, const FLinearColor& Color, float Scale)
{
	float Width = 0.f;
	float Height = 0.f;
	GetTextSize(Text, Width, Height, GEngine->GetMediumFont(), Scale);
	Line(Text, (Canvas->ClipX - Width) * 0.5f, Y, Color, Scale);
}
