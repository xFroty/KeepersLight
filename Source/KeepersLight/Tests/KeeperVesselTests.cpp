#include "Misc/AutomationTest.h"
#include "Rules/KeeperVessels.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperVesselRulesTest, "KeepersLight.Rules.Vessels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperVesselRulesTest::RunTest(const FString& Parameters)
{
	using namespace KeeperVesselRules;

	for (int32 Seed = 0; Seed < 40; ++Seed)
	{
		FRandomStream Luck(Seed);
		const TArray<TArray<FKeeperCall>> Run = Plan(Luck);
		TestEqual(TEXT("A plan for every night"), Run.Num(), Nights);
		TestEqual(TEXT("One call the first night"), Run[0].Num(), 1);
		TestEqual(TEXT("Two the second"), Run[1].Num(), 2);
		TestEqual(TEXT("Two the third"), Run[2].Num(), 2);
		int32 Real = 0;
		for (const TArray<FKeeperCall>& Night : Run)
		{
			float Last = 0.f;
			for (const FKeeperCall& Call : Night)
			{
				Real += Call.bReal ? 1 : 0;
				// A night is 140 seconds and a call waits 40 of them.
				TestTrue(TEXT("Never near the end of a night"), Call.At > 0.f && Call.At * 140.f + WaitSeconds < 130.f);
				TestTrue(TEXT("One at a time"), Last == 0.f || (Call.At - Last) * 140.f > WaitSeconds);
				Last = Call.At;
			}
		}
		TestTrue(TEXT("A run holds both kinds"), Real == 2 || Real == 3);
	}

	const FKeeperAnswerResult Saved = Answer(true, EKeeperAnswer::Guided, 1, 1);
	TestTrue(TEXT("A boat shown in sends a crate"), Saved.bCrate && !Saved.Lands() && Saved.Darkness == 0.f);
	const FKeeperAnswerResult Wrecked = Answer(true, EKeeperAnswer::Burned, 1, 1);
	TestTrue(TEXT("A boat burned costs darkness and gives nothing"), Wrecked.Darkness > 0.f && !Wrecked.bCrate && Wrecked.Flares == 0);
	const FKeeperAnswerResult Lost = Answer(true, EKeeperAnswer::Ignored, 1, 1);
	TestTrue(TEXT("A boat left alone just loses her stores"), !Lost.bCrate && !Lost.Lands() && Lost.Darkness == 0.f);
	TestEqual(TEXT("A false one burned leaves a flare"), Answer(false, EKeeperAnswer::Burned, 2, 1).Flares, 1);

	for (int32 Night = 1; Night <= Nights; ++Night)
	{
		const FKeeperWave Shown = Answer(false, EKeeperAnswer::Guided, Night, 1).Party;
		const FKeeperWave Left = Answer(false, EKeeperAnswer::Ignored, Night, 1).Party;
		TestTrue(TEXT("Showing a false one in is worse than leaving it"),
			Shown.Drowned + Shown.Skitters + Shown.Brutes > Left.Drowned + Left.Skitters + Left.Brutes);
		TestTrue(TEXT("Left alone, it still lands a few"), Left.Skitters > 0);
	}
	TestEqual(TEXT("Only the last night's party brings a brute"), Answer(false, EKeeperAnswer::Guided, 3, 1).Party.Brutes, 1);
	TestEqual(TEXT("North is +Y"), FString(Compass(90.f)), FString(TEXT("north")));

	FKeeperLampHeat Heat;
	TestFalse(TEXT("Not burnt out short of the limit"), Heat.Advance(FKeeperLampHeat::BurnSeconds - 0.5f, true));
	TestTrue(TEXT("Burnt out at the limit"), Heat.Advance(1.f, true));
	TestTrue(TEXT("Dark for a while"), FMath::IsNearlyEqual(Heat.DarkLeft(), FKeeperLampHeat::DarkSeconds));
	Heat.Advance(FKeeperLampHeat::DarkSeconds * 0.5f, true);
	TestTrue(TEXT("Still dark half way, whatever is held"), Heat.bBurntOut);
	Heat.Advance(FKeeperLampHeat::DarkSeconds, false);
	TestTrue(TEXT("Then cold and alight again"), !Heat.bBurntOut && Heat.Heat == 0.f);
	Heat.Advance(FKeeperLampHeat::BurnSeconds * 0.5f, true);
	Heat.Advance(FKeeperLampHeat::CoolSeconds * 0.25f, false);
	TestTrue(TEXT("It cools when not burning"), FMath::IsNearlyEqual(Heat.Heat, 0.25f));
	return true;
}

#endif
