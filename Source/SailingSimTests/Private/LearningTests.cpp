#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "Drills.h"
#include "Learning.h"
#include "EasyAssists.h"
#include "SailingHUD.h"
#include "Internationalization/Regex.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags LearningFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

/**
 * Graphics G7: the learning content in Content/Learning (from Inputs/drills) against the game. Every briefing names a
 * drill, has the drill's steps in the same order with the same wording, and debrief lines for the drill's outcomes;
 * every tip keys on an event the detector fires and every key token resolves; every question has a valid answer and
 * each drill has enough questions for its quiz.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLearningContentTest, "SailingSim.Drills.LearningContent", LearningFlags)
bool FSailingLearningContentTest::RunTest(const FString& Parameters)
{
	FLearningContent Content;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("Loads %s (%s)"), *FLearningContent::Dir(), *Error), Content.Load(FLearningContent::Dir(), &Error))) return false;
	AddInfo(FString::Printf(TEXT("%d briefings, %d events, %d tips, %d questions"), Content.Briefings.Num(), Content.Events.Num(), Content.Tips.Num(), Content.Questions.Num()));

	TSet<ESailingDrill> Seen;
	for (const FDrillBriefing& B : Content.Briefings)
	{
		if (!TestTrue(FString::Printf(TEXT("%s is a drill"), *B.Id), B.Drill != ESailingDrill::None)) continue;
		Seen.Add(B.Drill);
		TestEqual(FString::Printf(TEXT("%s name"), *B.Id), B.Name, FString(DrillName(B.Drill)));
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, 0.0, 2.0 * kKnot);
		FDrillRunner Runner;
		Runner.Start(B.Drill, Boat, 0.0);
		const TArray<FString>& Steps = Runner.GetSteps();
		if (TestEqual(FString::Printf(TEXT("%s step count"), *B.Id), B.Steps.Num(), Steps.Num()))
		{
			for (int32 I = 0; I < Steps.Num(); ++I)
			{
				TestEqual(FString::Printf(TEXT("%s step %d matches Drills.cpp"), *B.Id, I + 1), B.Steps[I].SimText, Steps[I]);
				TestFalse(FString::Printf(TEXT("%s step %d has a coach line"), *B.Id, I + 1), B.Steps[I].Coach.IsEmpty());
				FString Bad;
				TestTrue(FString::Printf(TEXT("%s step %d keys resolve (%s)"), *B.Id, I + 1, *Bad), FLearningContent::KeysResolve(B.Steps[I].Text + B.Steps[I].Coach, &Bad));
			}
		}
		for (const FString& Outcome : FDrillRunner::Outcomes(B.Drill))
		{
			TestTrue(FString::Printf(TEXT("%s has a debrief for '%s'"), *B.Id, *Outcome), B.Debrief.Contains(Outcome));
		}
		for (const TPair<FString, FString>& D : B.Debrief)
		{
			TestTrue(FString::Printf(TEXT("%s debrief '%s' is an outcome"), *B.Id, *D.Key), FDrillRunner::Outcomes(B.Drill).Contains(D.Key));
		}
		int32 Available = 0;
		for (const FQuizQuestion& Q : Content.Questions) Available += Q.Drills.Num() == 0 || Q.Drills.Contains(B.Drill);
		TestTrue(FString::Printf(TEXT("%s: %d questions for a quiz of %d"), *B.Id, Available, B.QuizAfter), B.QuizAfter > 0 && Available >= B.QuizAfter);
		FRandomStream Rng(7);
		const TArray<FQuizQuestion> Quiz = Content.MakeQuiz(B.Drill, Rng);
		TestEqual(FString::Printf(TEXT("%s quiz length"), *B.Id), Quiz.Num(), B.QuizAfter);
		for (const FQuizQuestion& Q : Quiz) TestTrue(FString::Printf(TEXT("%s shuffled answer kept"), *Q.Id), Q.Options.IsValidIndex(Q.Answer));
	}
	TestEqual(TEXT("A briefing for every drill"), Seen.Num(), int32(ESailingDrill::Count) - 1);

	// The crew-overboard pick-up: into the wind, either side (Bean, Oct 14 2026).
	{
		FBoatModel Boat;
		FDrillRunner Runner;
		Runner.Start(ESailingDrill::CrewOverboardFigureEight, Boat, 0.0);
		const FString Last = Runner.GetSteps().Last();
		TestTrue(TEXT("Figure-eight stops by turning into the wind"), Last.Contains(TEXT("into the wind")));
		TestFalse(TEXT("Figure-eight names no pick-up side"), Last.Contains(TEXT("windward of")) || Last.Contains(TEXT("leeward of")));
	}

	const TArray<FString>& Known = FLearningEvents::Known();
	for (const FLearningTip& T : Content.Tips)
	{
		TestTrue(FString::Printf(TEXT("Tip %s: event %s is in the event table"), *T.Id, *T.Event), Content.Events.Contains(T.Event));
		TestTrue(FString::Printf(TEXT("Tip %s: event %s is detected"), *T.Id, *T.Event), Known.Contains(T.Event));
		TestTrue(FString::Printf(TEXT("Tip %s fits the tip card"), *T.Id), T.Text.Len() <= 240);
		FString Bad;
		TestTrue(FString::Printf(TEXT("Tip %s keys resolve (%s)"), *T.Id, *Bad), FLearningContent::KeysResolve(T.Text, &Bad));
		TestFalse(FString::Printf(TEXT("Tip %s has no key token left after resolving"), *T.Id), FLearningContent::ResolveKeys(T.Text).Contains(TEXT("{key:")));
	}
	for (const TPair<FString, FString>& E : Content.Events) TestTrue(FString::Printf(TEXT("Event %s is detected"), *E.Key), Known.Contains(E.Key));
	for (const FQuizQuestion& Q : Content.Questions)
	{
		TestTrue(FString::Printf(TEXT("Question %s has four options and a valid answer"), *Q.Id), Q.Options.Num() == 4 && Q.Options.IsValidIndex(Q.Answer));
	}
	const FString Debrief = Content.Debrief(ESailingDrill::ReturnAndDock, TEXT("hard"), 125.0, 2.34);
	TestTrue(TEXT("Debrief fills {contact_kn}"), Debrief.Contains(TEXT("2.3")) && !Debrief.Contains(TEXT("{")));
	return true;
}

/**
 * #433-#435: on a boat with no jib (the Sunfish) the drills, briefings, quizzes and tips use the dinghy wording, and the
 * jib drills are not offered. The dinghy briefings match the runner's steps on the Sunfish, and nothing a Sunfish sailor
 * reads or is asked mentions a jib, a crew, a keel or the J/22.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDinghyContentTest, "SailingSim.Drills.DinghyContent", LearningFlags)
bool FSailingDinghyContentTest::RunTest(const FString& Parameters)
{
	FLearningContent Content;
	if (!TestTrue(TEXT("Content loads"), Content.Load(FLearningContent::Dir()))) return false;
	const FBoatConfig Sunfish = FBoatConfig::Make(EBoatType::Sunfish);
	const FBoatConfig J22;
	TestTrue(TEXT("The Sunfish sails as a dinghy"), FDrillRunner::IsDinghy(Sunfish));
	TestFalse(TEXT("The J/22 does not"), FDrillRunner::IsDinghy(J22));
	const FRegexPattern Keelboat(TEXT("\\b(jib|J/22|keelboat|keel|crew|outboard|fenders?|lifelines?|winch)\\b"), ERegexPatternFlags::CaseInsensitive);
	auto Says = [&Keelboat](const FString& Text)
	{
		// "Crew overboard!" is the call itself, said on any boat.
		FRegexMatcher M(Keelboat, Text.Replace(TEXT("Crew overboard"), TEXT("")).Replace(TEXT("crew-overboard"), TEXT("")));
		return M.FindNext() ? M.GetCaptureGroup(0) : FString();
	};
	int32 Offered = 0;
	for (int32 I = 1; I < int32(ESailingDrill::Count); ++I)
	{
		const ESailingDrill Drill = ESailingDrill(I);
		TestTrue(FString::Printf(TEXT("The J/22 sails %s"), DrillName(Drill)), FDrillRunner::CanSail(Drill, J22));
		if (!FDrillRunner::CanSail(Drill, Sunfish)) continue;
		++Offered;
		FBoatModel Boat(Sunfish);
		Boat.Reset(0.0, 0.0, 0.0, 2.0 * kKnot);
		FDrillRunner Runner;
		Runner.Start(Drill, Boat, 0.0);
		TestTrue(FString::Printf(TEXT("%s on the Sunfish is a dinghy run"), DrillName(Drill)), Runner.IsDinghyRun());
		const FDrillBriefing* B = Content.Briefing(Drill, true);
		if (!TestNotNull(FString::Printf(TEXT("%s has a briefing"), DrillName(Drill)), B)) continue;
		TestTrue(FString::Printf(TEXT("%s has its own dinghy briefing"), DrillName(Drill)), B != Content.Briefing(Drill));
		if (TestEqual(FString::Printf(TEXT("%s dinghy step count"), DrillName(Drill)), B->Steps.Num(), Runner.GetSteps().Num()))
		{
			for (int32 S = 0; S < B->Steps.Num(); ++S)
			{
				TestEqual(FString::Printf(TEXT("%s dinghy step %d matches the runner"), DrillName(Drill), S + 1), B->Steps[S].SimText, Runner.GetSteps()[S]);
				FString Bad;
				TestTrue(FString::Printf(TEXT("%s dinghy step %d keys resolve (%s)"), DrillName(Drill), S + 1, *Bad), FLearningContent::KeysResolve(B->Steps[S].Text + B->Steps[S].Coach, &Bad));
			}
		}
		for (const FString& Outcome : FDrillRunner::Outcomes(Drill)) TestTrue(FString::Printf(TEXT("%s dinghy debrief for '%s'"), DrillName(Drill), *Outcome), B->Debrief.Contains(Outcome));
		// Everything the Sunfish sailor reads for the drill.
		TArray<FString> Read = { B->Goal, B->Why, B->Setup, B->LakeNotes, Runner.GetStatus() };
		Read.Append(Runner.GetSteps());
		Read.Append(B->Good);
		for (const FDrillBriefing::FCommand& C : B->Commands) Read.Append({ C.Call, C.Reply, C.Meaning });
		for (const FDrillBriefing::FStep& S : B->Steps) Read.Append({ S.Text, S.Coach });
		for (const TPair<FString, FString>& M : B->Mistakes) Read.Append({ M.Key, M.Value });
		for (const TPair<FString, FString>& D : B->Debrief) Read.Add(D.Value);
		for (const FString& Line : Read)
		{
			const FString Word = Says(Line);
			TestTrue(FString::Printf(TEXT("%s dinghy text says no '%s': %s"), DrillName(Drill), *Word, *Line), Word.IsEmpty());
		}
		// The quiz: the full length, no keelboat question, nothing that leans on a jib or a crew.
		for (int32 Seed = 1; Seed <= 20; ++Seed)
		{
			FRandomStream Rng(Seed);
			const TArray<FQuizQuestion> Quiz = Content.MakeQuiz(Drill, Rng, true);
			TestEqual(FString::Printf(TEXT("%s dinghy quiz length"), DrillName(Drill)), Quiz.Num(), B->QuizAfter);
			for (const FQuizQuestion& Q : Quiz)
			{
				TestNotEqual(FString::Printf(TEXT("%s asked on a dinghy"), *Q.Id), Q.Class, FString(TEXT("keelboat")));
				const FString Word = Says(Q.Question + TEXT(" ") + Q.Options[Q.Answer]);
				TestTrue(FString::Printf(TEXT("%s on a dinghy says no '%s'"), *Q.Id, *Word), Q.Class == TEXT("dinghy") || Word.IsEmpty());
			}
		}
		FRandomStream Rng(3);
		for (const FQuizQuestion& Q : Content.MakeQuiz(Drill, Rng, false)) TestNotEqual(FString::Printf(TEXT("%s asked on the J/22"), *Q.Id), Q.Class, FString(TEXT("dinghy")));
	}
	TestEqual(TEXT("A dinghy is offered four drills"), Offered, 4);
	TestFalse(TEXT("No heave to on the Sunfish"), FDrillRunner::CanSail(ESailingDrill::HeaveTo, Sunfish));
	TestFalse(TEXT("No figure-eight on the Sunfish"), FDrillRunner::CanSail(ESailingDrill::CrewOverboardFigureEight, Sunfish));
	// The J/22 keeps her own wording.
	{
		FBoatModel Boat;
		FDrillRunner Runner;
		Runner.Start(ESailingDrill::CrewOverboardQuickStop, Boat, 0.0);
		TestFalse(TEXT("The J/22 run is not a dinghy run"), Runner.IsDinghyRun());
		TestTrue(TEXT("The J/22 quick-stop keeps the jib backed"), Runner.GetSteps()[1].Contains(TEXT("jib")));
	}
	// Tips: on a dinghy no keelboat tip is shown, and every keelboat tip with a twin has a dinghy one for its event.
	for (const FLearningTip& T : Content.Tips)
	{
		if (T.Class.IsEmpty() && T.Fits(ESailingDrill::SailATriangle))
		{
			const FString Word = Says(T.Text);
			TestTrue(FString::Printf(TEXT("Tip %s, shown on any boat, says no '%s'"), *T.Id, *Word), Word.IsEmpty());
		}
		TestTrue(FString::Printf(TEXT("Tip %s has a known class"), *T.Id), T.Class.IsEmpty() || T.Class == TEXT("keelboat") || T.Class == TEXT("dinghy"));
	}
	FLearningCoach Coach;
	FLearningFrame F;
	F.bDinghy = true;
	F.Drill = ESailingDrill::CrewOverboardQuickStop;
	F.bDrillActive = true;
	F.DummyDistance = 8.0;
	F.TwsKnots = 10.0;
	F.Knots = 3.0;
	for (int32 I = 0; I < 200; ++I)
	{
		F.Time = I * 0.05;
		Coach.Update(F, Content);
		if (const FLearningTip* T = Coach.Current(F.Time)) TestNotEqual(FString::Printf(TEXT("Tip %s shown on a dinghy"), *T->Id), T->Class, FString(TEXT("keelboat")));
	}
	return true;
}

/** The event detector and the coach on scripted frames: a tack, irons, a fast crew-overboard approach, a stand-on call. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLearningEventsTest, "SailingSim.Drills.LearningEvents", LearningFlags)
bool FSailingLearningEventsTest::RunTest(const FString& Parameters)
{
	FLearningContent Content;
	if (!TestTrue(TEXT("Content loads"), Content.Load(FLearningContent::Dir()))) return false;
	FLearningEvents Events;
	TSet<FString> Fired;
	FLearningFrame F;
	F.TwsKnots = 10.0;
	F.Knots = 4.0;
	auto Run = [&](double Seconds, TFunctionRef<void(double)> Set)
	{
		for (double T = 0.0; T < Seconds; T += 0.05)
		{
			Set(T);
			F.Time += 0.05;
			TArray<FString> Out;
			Events.Update(F, Out);
			for (const FString& E : Out) Fired.Add(E);
		}
	};
	// Close-hauled on starboard, then the tiller to leeward through head to wind onto port.
	Run(5.0, [&](double) { F.TwaDeg = 45.0; F.Tiller = 0.0; });
	Run(4.0, [&](double T) { F.TwaDeg = 45.0 - T * 22.5; F.Tiller = F.TwaDeg > 0.0 ? 0.5 : -0.5; F.Knots = 4.0 - T * 0.5; });
	Run(3.0, [&](double) { F.TwaDeg = -45.0; F.Tiller = 0.0; F.Knots = 3.5; });
	TestTrue(TEXT("tack.start"), Fired.Contains(TEXT("tack.start")));
	TestTrue(TEXT("tack.complete"), Fired.Contains(TEXT("tack.complete")));
	TestFalse(TEXT("No jibe in a tack"), Fired.Contains(TEXT("jibe.complete")));
	// In irons.
	Run(6.0, [&](double) { F.TwaDeg = -5.0; F.bInIrons = true; F.Knots = 0.2; });
	Run(1.0, [&](double) { F.TwaDeg = -50.0; F.bInIrons = false; F.Knots = 1.5; });
	TestTrue(TEXT("irons"), Fired.Contains(TEXT("irons")));
	TestTrue(TEXT("irons.escaped"), Fired.Contains(TEXT("irons.escaped")));
	// Crew overboard: too fast near the person.
	F.Drill = ESailingDrill::CrewOverboardFigureEight;
	F.bDrillActive = true;
	Run(2.0, [&](double T) { F.DummyDistance = 14.0 - T; F.Knots = 4.0; F.TwaDeg = -70.0; });
	TestTrue(TEXT("cob.start"), Fired.Contains(TEXT("cob.start")));
	TestTrue(TEXT("cob.fast_approach"), Fired.Contains(TEXT("cob.fast_approach")));
	// Starboard tack boat to leeward of us on port: we give way.
	F.Drill = ESailingDrill::None;
	F.bDrillActive = false;
	F.DummyDistance = -1.0;
	Run(1.0, [&](double) { F.bAdvice = true; F.Encounter = EEncounter::SailingVessels; F.PlayerTack = -1; F.OtherTack = 1; F.bGiveWay = true; F.bStandOn = false; });
	TestTrue(TEXT("rules.port_starboard.give_way"), Fired.Contains(TEXT("rules.port_starboard.give_way")));

	// The coach: a drill's own tip beats an Any tip on the same event, and cooldowns hold.
	FLearningCoach Coach;
	FLearningFrame C;
	C.Drill = ESailingDrill::CrewOverboardQuickStop;
	C.bDrillActive = true;
	C.DummyDistance = 12.0;
	C.Knots = 3.0;
	C.TwaDeg = 60.0;
	C.TwsKnots = 10.0;
	for (int32 I = 0; I < 20; ++I) { C.Time += 0.05; Coach.Update(C, Content); }
	const FLearningTip* Tip = Coach.Current(C.Time);
	if (TestNotNull(TEXT("A tip on a fast approach"), Tip))
	{
		AddInfo(FString::Printf(TEXT("%s: %s"), *Tip->Id, *Coach.CurrentText()));
		bool bDrillTipExists = false;
		for (const FLearningTip& T : Content.Tips) bDrillTipExists |= T.Drills.Contains(C.Drill) && (T.Event == TEXT("cob.fast_approach") || T.Event == TEXT("cob.start"));
		if (bDrillTipExists) TestTrue(TEXT("The drill's own tip wins"), Tip->Drills.Contains(C.Drill));
		TestFalse(TEXT("Keys resolved in the shown text"), Coach.CurrentText().Contains(TEXT("{key:")));
	}
	return true;
}

/**
 * feedback #488: tied up at the dock (Leave the dock's first steps) the coach shows no trim, irons or heel tips, from
 * the HUD's tip list or the learning events; off the dock the same boat gets them.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTipsTiedUpTest, "SailingSim.Drills.TipsTiedUp", LearningFlags)
bool FSailingTipsTiedUpTest::RunTest(const FString& Parameters)
{
	const FEasyAssists Easy = FEasyAssists::For(FBoatConfig(), false);
	FBoatControls C;
	FBoatTelemetry T;
	T.NumJibStrips = T.NumMainStrips = 4;
	for (int32 I = 0; I < 4; ++I) T.JibStrips[I].Flow = T.MainStrips[I].Flow = ESailFlow::Luffing;
	auto Tips = [&](bool bTied)
	{
		TArray<TPair<FString, int32>> Out;
		SailingCollectBoatTips(T, 1.0, C, Easy, false, bTied, Out);
		return Out;
	};
	auto Has = [](const TArray<TPair<FString, int32>>& Out, const TCHAR* S) { return Out.ContainsByPredicate([S](const TPair<FString, int32>& P) { return P.Key.Contains(S); }); };

	// Broad reach with the sails luffing (the J/22 in her slip).
	T.TrueWindAngle = FMath::DegreesToRadians(-120.0);
	TestTrue(TEXT("Under way: jib luffing tip"), Has(Tips(false), TEXT("Jib is luffing")));
	TestEqual(TEXT("Tied up: only the first line"), Tips(true).Num(), 1);
	TestFalse(TEXT("Tied up: no jib tip"), Has(Tips(true), TEXT("Jib is")));
	// Head to wind and stopped (the Sunfish on her dock).
	T.TrueWindAngle = FMath::DegreesToRadians(5.0);
	T.bInIrons = true;
	TestTrue(TEXT("Under way: in irons tip"), Has(Tips(false), TEXT("Stuck head to wind")));
	TestEqual(TEXT("Tied up head to wind: only the first line"), Tips(true).Num(), 1);
	TestFalse(TEXT("Tied up: not in irons"), Has(Tips(true), TEXT("irons")));

	// The learning events: none of the sailing ones fire while tied up, and they do once she is off.
	auto Fired = [](bool bTied)
	{
		FLearningEvents Events;
		FLearningFrame F;
		F.TwsKnots = 10.0;
		F.bTiedUp = bTied;
		TSet<FString> Out;
		for (double S = 0.0; S < 8.0; S += 0.05)
		{
			F.Time = S;
			F.TwaDeg = S < 4.0 ? -120.0 : 5.0;
			F.bInIrons = S >= 4.0;
			F.JibLuff = 4;
			TArray<FString> Ids;
			Events.Update(F, Ids);
			Out.Append(Ids);
		}
		return Out;
	};
	const TSet<FString> Tied = Fired(true), Free = Fired(false);
	TestTrue(TEXT("Events under way: jib.luffing"), Free.Contains(TEXT("jib.luffing")));
	TestTrue(TEXT("Events under way: irons"), Free.Contains(TEXT("irons")));
	TestFalse(TEXT("Events tied up: no jib.luffing"), Tied.Contains(TEXT("jib.luffing")));
	TestFalse(TEXT("Events tied up: no irons"), Tied.Contains(TEXT("irons")));
	return true;
}

/**
 * #857: a square-rigged ship (the frigate) is trimmed by bracing her yards, so neither the HUD's tips nor the learning
 * events speak of a jib or main luffing or stalling on her (the Mac stills had "The jib is luffing... Trim it in (E)").
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTipsSquareRigTest, "SailingSim.Drills.TipsSquareRig", LearningFlags)
bool FSailingTipsSquareRigTest::RunTest(const FString& Parameters)
{
	const FEasyAssists Easy = FEasyAssists::For(FBoatConfig(), false);
	FBoatControls C;
	FBoatTelemetry T;
	T.NumJibStrips = T.NumMainStrips = 4;
	for (int32 I = 0; I < 4; ++I) T.JibStrips[I].Flow = T.MainStrips[I].Flow = ESailFlow::Luffing;
	T.TrueWindAngle = FMath::DegreesToRadians(-90.0);
	auto Tips = [&]()
	{
		TArray<TPair<FString, int32>> Out;
		SailingCollectBoatTips(T, 1.0, C, Easy, false, false, Out);
		return Out;
	};
	auto Has = [](const TArray<TPair<FString, int32>>& Out, const TCHAR* S) { return Out.ContainsByPredicate([S](const TPair<FString, int32>& P) { return P.Key.Contains(S); }); };
	TestTrue(TEXT("Fore-and-aft: jib luffing tip"), Has(Tips(), TEXT("Jib is luffing")));
	T.NumSquareSails = 3;
	TestFalse(TEXT("Square rig: no jib tip"), Has(Tips(), TEXT("Jib")));
	TestFalse(TEXT("Square rig: no main tip"), Has(Tips(), TEXT("Main is")));
	TestFalse(TEXT("Square rig: no telltales"), Has(Tips(), TEXT("telltales")));
	T.HelmForce = 60.0;
	T.TrueWindAngle = FMath::DegreesToRadians(-175.0);
	TestFalse(TEXT("Square rig: no weather helm tip"), Has(Tips(), TEXT("weather helm")));
	TestFalse(TEXT("Square rig: no wing-on-wing tip"), Has(Tips(), TEXT("wing-on-wing")));
	T.NumSquareSails = 0;
	TestTrue(TEXT("Fore-and-aft: weather helm tip"), Has(Tips(), TEXT("weather helm")));
	T.NumSquareSails = 3;
	T.HelmForce = 0.0;
	T.TrueWindAngle = FMath::DegreesToRadians(-90.0);

	auto Fired = [](bool bSquare)
	{
		FLearningEvents Events;
		FLearningFrame F;
		F.TwsKnots = 10.0;
		F.bSquareRig = bSquare;
		TSet<FString> Out;
		for (double S = 0.0; S < 15.0; S += 0.05)
		{
			F.Time = S;
			F.TwaDeg = -90.0;
			F.Knots = 5.0;
			F.JibLuff = S < 5.0 ? 4 : 0;
			F.HelmForce = S >= 5.0 && S < 10.0 ? 60.0 : 0.0;
			TArray<FString> Ids;
			Events.Update(F, Ids);
			Out.Append(Ids);
		}
		return Out;
	};
	TestTrue(TEXT("Events, fore-and-aft: jib.luffing"), Fired(false).Contains(TEXT("jib.luffing")));
	const TSet<FString> Square = Fired(true);
	TestFalse(TEXT("Events, square rig: no jib.luffing"), Square.Contains(TEXT("jib.luffing")));
	TestFalse(TEXT("Events, square rig: no trim.good"), Square.Contains(TEXT("trim.good")));
	TestFalse(TEXT("Events, square rig: no weather_helm"), Square.Contains(TEXT("weather_helm")));
	TestTrue(TEXT("Events, fore-and-aft: weather_helm"), Fired(false).Contains(TEXT("weather_helm")));
	return true;
}

/**
 * Feedback #38: the coach said "Well done: Good tack" while the boat lay capsized (the Mac's Sunfish knockdown stills).
 * Knocked down, the wind swings across her bow without a tack; no event fires then or for a moment after she comes up,
 * no tip stays up, and a real tack afterwards is praised again.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTipsCapsizedTest, "SailingSim.Drills.TipsCapsized", LearningFlags)
bool FSailingTipsCapsizedTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Capsized is knocked down"), FLearningEvents::IsKnockedDown(true, 0.0));
	TestTrue(TEXT("Past 60 degrees of heel is knocked down"), FLearningEvents::IsKnockedDown(false, -75.0));
	TestFalse(TEXT("A hard-pressed 35 degrees is not"), FLearningEvents::IsKnockedDown(false, 35.0));

	FLearningEvents Events;
	TArray<FString> Fired;
	FLearningFrame F;
	F.TwsKnots = 12.0;
	F.Knots = 4.0;
	auto Run = [&](double Seconds, TFunctionRef<void(double)> Set)
	{
		for (double T = 0.0; T < Seconds; T += 0.05)
		{
			Set(T);
			F.Time += 0.05;
			TArray<FString> Out;
			Events.Update(F, Out);
			Fired.Append(Out);
		}
	};
	// Close-hauled on starboard, then knocked down: the tiller flung to leeward and the wind swinging through the bow
	// onto port while she lies on her side, still drifting at 2 kn.
	Run(5.0, [&](double) { F.TwaDeg = 45.0; F.Tiller = 0.0; });
	Fired.Reset();
	Run(4.0, [&](double T) { F.bCapsized = true; F.HeelLeewardDeg = 90.0; F.TwaDeg = 45.0 - T * 22.5; F.Tiller = F.TwaDeg > 0.0 ? 0.5 : -0.5; F.Knots = 2.0; });
	TestEqual(TEXT("No event while knocked down"), Fired.Num(), 0);
	// A danger still speaks while she is over: a squall's gust front.
	Run(0.5, [&](double) { F.Storm = EStormPhase::GustFront; });
	TestTrue(TEXT("A gust front is called while capsized"), Fired.Contains(TEXT("weather.gust_front")));
	Fired.Reset();
	F.Storm = EStormPhase::None;
	// Righted on port and bearing away hard inside the 3 s settle: quiet still.
	Run(2.0, [&](double T) { F.bCapsized = false; F.HeelLeewardDeg = 10.0; F.TwaDeg = -50.0 - T * 30.0; F.Tiller = 0.0; F.Knots = 3.0; });
	TestFalse(TEXT("No bear_away in the settle"), Fired.Contains(TEXT("bear_away")));
	// Back up to close-hauled on port and sailing off: no tack is counted for the roll.
	Run(3.0, [&](double T) { F.TwaDeg = -110.0 + T * 21.67; });
	Run(2.0, [&](double) { F.TwaDeg = -45.0; });
	TestFalse(TEXT("No tack.complete for the capsize"), Fired.Contains(TEXT("tack.complete")));
	TestFalse(TEXT("No tack.slow for the capsize"), Fired.Contains(TEXT("tack.slow")));
	TestFalse(TEXT("No jibe.complete for the capsize"), Fired.Contains(TEXT("jibe.complete")));
	// A real tack back onto starboard afterwards is seen again.
	Run(4.0, [&](double T) { F.TwaDeg = -45.0 + T * 22.5; F.Tiller = F.TwaDeg < 0.0 ? -0.5 : 0.5; F.Knots = 4.0 - T * 0.5; });
	Run(3.0, [&](double) { F.TwaDeg = 45.0; F.Tiller = 0.0; F.Knots = 3.5; });
	TestTrue(TEXT("A real tack after: tack.complete"), Fired.Contains(TEXT("tack.complete")));

	// The card's live lines while she is over are the weather's only: no "Heeling too much: hike out" on her side.
	{
		FWeatherState W;
		W.Storm = EStormPhase::GustFront;
		TArray<TPair<FString, int32>> Lines;
		SailingCollectWeatherTips(W, Lines);
		TestEqual(TEXT("One storm line"), Lines.Num(), 1);
		for (const TPair<FString, int32>& L : Lines)
		{
			TestEqual(TEXT("... a danger"), L.Value, 3);
			TestFalse(TEXT("... not the heel line"), L.Key.StartsWith(TEXT("Heeling")));
		}
		W.Storm = EStormPhase::None;
		Lines.Reset();
		SailingCollectWeatherTips(W, Lines);
		TestEqual(TEXT("Calm: no line"), Lines.Num(), 0);
	}

	// The coach: a tip up as she goes over is taken down.
	FLearningContent Content;
	if (!TestTrue(TEXT("Content loads"), Content.Load(FLearningContent::Dir()))) return false;
	FLearningCoach Coach;
	FLearningFrame C;
	C.Drill = ESailingDrill::CrewOverboardQuickStop;
	C.bDrillActive = true;
	C.DummyDistance = 12.0;
	C.Knots = 3.0;
	C.TwaDeg = 60.0;
	C.TwsKnots = 10.0;
	for (int32 I = 0; I < 20; ++I) { C.Time += 0.05; Coach.Update(C, Content); }
	const FLearningTip* Up = Coach.Current(C.Time);
	if (TestNotNull(TEXT("A tip before the capsize"), Up)) TestTrue(TEXT("... not a danger"), Up->Level < 3);
	const uint32 Before = Coach.PickSerial();
	C.bCapsized = true;
	for (int32 I = 0; I < 20; ++I) { C.Time += 0.05; Coach.Update(C, Content); }
	TestNull(TEXT("No tip on show while capsized"), Coach.Current(C.Time));
	TestEqual(TEXT("No tip picked while capsized"), Coach.PickSerial(), Before);
	return true;
}

/**
 * QA quiz seed (-SailingQuizSeed, developer builds only): the same seed gives the same questions in the same option order
 * on both boats, so a script can answer every drill's quiz with real keys; the right answer stays the same text.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingQuizSeedTest, "SailingSim.UI.QuizSeed", LearningFlags)
bool FSailingQuizSeedTest::RunTest(const FString& Parameters)
{
	FLearningContent Content;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("Loads %s (%s)"), *FLearningContent::Dir(), *Error), Content.Load(FLearningContent::Dir(), &Error))) return false;
	int32 Quizzes = 0;
	for (const FDrillBriefing& B : Content.Briefings)
	{
		for (const bool bDinghy : { false, true })
		{
			FRandomStream A(4242), Bs(4242);
			const TArray<FQuizQuestion> First = Content.MakeQuiz(B.Drill, A, bDinghy);
			const TArray<FQuizQuestion> Second = Content.MakeQuiz(B.Drill, Bs, bDinghy);
			if (!TestEqual(FString::Printf(TEXT("%s (%s): same length"), *B.Id, bDinghy ? TEXT("dinghy") : TEXT("keelboat")), Second.Num(), First.Num())) continue;
			++Quizzes;
			for (int32 I = 0; I < First.Num(); ++I)
			{
				TestEqual(FString::Printf(TEXT("%s question %d: same question"), *B.Id, I), Second[I].Id, First[I].Id);
				TestTrue(FString::Printf(TEXT("%s question %d: same option order"), *B.Id, I), Second[I].Options == First[I].Options);
				TestEqual(FString::Printf(TEXT("%s question %d: same answer"), *B.Id, I), Second[I].Answer, First[I].Answer);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d quizzes (drill x boat) reproduce from a seed"), Quizzes));
	return true;
}
