#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "EasyAssists.h"
#include "Learning.h"
#include "SailingSettings.h"
#include "SailingHUD.h"
#include "UI/CoachQueue.h"
#include "UI/SailHud.h"
#include "UI/SailUIStyle.h"

// HUD coaching slice 1 (docs/hud-coaching/, Bean Dec 2 2026): the tip card's one message queue, trim advice only in the
// telltale panel, the learning coach's picks kept, the lesson panel's fold.

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags CoachFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	SailCoach::FMessage CoachMsg(const char* Key, int32 Level, SailCoach::ESource Source, const char* Body = "Do the thing now.")
	{
		SailCoach::FMessage M;
		M.Key = Key;
		M.Head = Key;
		M.Body = Body;
		M.Level = Level;
		M.Source = Source;
		return M;
	}
	SailCoach::FMessage EventMsg(const char* Key, int32 Level, const char* Body = "Do the thing now.") { return CoachMsg(Key, Level, SailCoach::ESource::Event, Body); }
	SailCoach::FMessage LiveMsg(const char* Key, int32 Level) { return CoachMsg(Key, Level, SailCoach::ESource::Live); }
	FString OnCard(const SailCoach::FQueue& Q)
	{
		const SailCoach::FMessage* M = Q.Shown();
		return M ? FString(UTF8_TO_TCHAR(M->Key.c_str())) : FString();
	}
	FString Words(int32 N)
	{
		FString S;
		for (int32 I = 0; I < N; ++I) S += TEXT("word ");
		return S;
	}
	/** The queue looked at 10 times a second, as the HUD does, from T to Until; Live (if set) true throughout. */
	void Run(SailCoach::FQueue& Q, double& T, double Until, const TArray<SailCoach::FMessage>& Live = {}, bool bPaused = false)
	{
		for (; T < Until - 1e-6; T += 0.1)
		{
			if (Live.Num() > 0) Q.SetLive(std::vector<SailCoach::FMessage>(Live.GetData(), Live.GetData() + Live.Num()), T);
			Q.Update(T, bPaused);
		}
	}
}

/** Timing: a message stays 4 s plus 0.4 s a word, at least 8 s; a warning waits for the card, nothing is thrown away. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueueTimingTest, "SailingSim.UI.CoachQueue.Timing", CoachFlags)
bool FSailingCoachQueueTimingTest::RunTest(const FString&)
{
	using SailCoach::FQueue;
	SailCoach::FMessage M = EventMsg("short", 0, "");
	TestEqual(TEXT("A one-word tip: the floor of 8 s"), FQueue::HoldSeconds(M), 8.0);
	const std::string Typical = TCHAR_TO_UTF8(*Words(23));
	M.Body = Typical;
	TestEqual(TEXT("Words counts runs of letters"), FQueue::Words(Typical), 23);
	TestEqual(TEXT("The median tip (24 words): 13.6 s, was 6 to 9"), FQueue::HoldSeconds(M), 13.6, 1e-9);
	M.Body = TCHAR_TO_UTF8(*Words(39));
	TestEqual(TEXT("The longest tip (40 words): 20 s"), FQueue::HoldSeconds(M), 20.0, 1e-9);

	FQueue Q;
	double T = 0.0;
	Q.Push(EventMsg("tack.good", 1), T);
	Run(Q, T, 2.0);
	TestEqual(TEXT("The first tip is on the card"), OnCard(Q), FString(TEXT("tack.good")));
	Q.Push(EventMsg("shallow", 2), T);
	Q.Push(EventMsg("gust", 0), T + 0.5);
	Run(Q, T, 7.9);
	TestEqual(TEXT("A warning waits its turn (it used to replace the card at once)"), OnCard(Q), FString(TEXT("tack.good")));
	TestEqual(TEXT("... in the line, with the note behind it"), Q.NumWaiting(), 2);
	Run(Q, T, 8.5);
	TestEqual(TEXT("After 8 s and the fade: the warning, the more urgent first"), OnCard(Q), FString(TEXT("shallow")));
	Run(Q, T, 17.0);
	TestEqual(TEXT("Then the note"), OnCard(Q), FString(TEXT("gust")));
	Run(Q, T, 26.0);
	TestEqual(TEXT("Then the card is empty"), OnCard(Q), FString());
	TestEqual(TEXT("All three were shown"), Q.GetStats().Shown, 3);
	TestEqual(TEXT("... none dropped"), Q.GetStats().DroppedStale + Q.GetStats().DroppedFull, 0);

	// The same tip twice is one message; a full line drops its least urgent, oldest message.
	FQueue Line;
	Line.Push(EventMsg("a", 0), 0.0);
	Line.Update(0.0);
	Line.Push(EventMsg("a", 0), 0.1);
	TestEqual(TEXT("The tip on the card isn't queued again"), Line.NumWaiting(), 0);
	for (int32 I = 0; I < FQueue::MaxWaiting + 2; ++I)
	{
		const std::string Key = std::string("n") + char('0' + I);
		Line.Push(EventMsg(Key.c_str(), I == 0 ? 2 : 0), 0.2 + 0.1 * I);
	}
	TestEqual(TEXT("The line holds MaxWaiting"), Line.NumWaiting(), FQueue::MaxWaiting);
	TestEqual(TEXT("... the extra notes dropped and counted"), Line.GetStats().DroppedFull, 2);
	// Fades.
	FQueue Fade;
	Fade.Push(EventMsg("a", 0), 0.0);
	Fade.Update(0.0);
	TestTrue(TEXT("Fades in"), Fade.Alpha(0.1) < 0.5f && Fade.Alpha(0.3) == 1.f);
	return true;
}

/** Danger cuts in at once; the tip it cut short goes back to the front of the line. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueueDangerTest, "SailingSim.UI.CoachQueue.Danger", CoachFlags)
bool FSailingCoachQueueDangerTest::RunTest(const FString&)
{
	SailCoach::FQueue Q;
	double T = 0.0;
	Q.Push(EventMsg("rules.crossing", 2), T);
	Q.Push(EventMsg("gust", 0), T);
	Run(Q, T, 3.0);
	TestEqual(TEXT("A warning on the card"), OnCard(Q), FString(TEXT("rules.crossing")));
	Q.Push(EventMsg("aground", 3), T);
	Run(Q, T, 3.15);
	TestEqual(TEXT("Danger cuts in at once"), OnCard(Q), FString(TEXT("aground")));
	TestEqual(TEXT("... counted"), Q.GetStats().CutIn, 1);
	Run(Q, T, 11.6);
	TestEqual(TEXT("The tip it cut short is back next, before the older note"), OnCard(Q), FString(TEXT("rules.crossing")));
	// Danger doesn't cut danger.
	SailCoach::FQueue D;
	double U = 0.0;
	D.Push(EventMsg("storm", 3), U);
	Run(D, U, 1.0);
	D.Push(EventMsg("lightning", 3), U);
	Run(D, U, 5.0);
	TestEqual(TEXT("A second danger waits for the first"), OnCard(D), FString(TEXT("storm")));
	return true;
}

/** Live conditions: a flicker doesn't speak, a warning stays while true and ends with the sorted tick, a note rests. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueueLiveTest, "SailingSim.UI.CoachQueue.Live", CoachFlags)
bool FSailingCoachQueueLiveTest::RunTest(const FString&)
{
	using SailCoach::FQueue;
	const SailCoach::FMessage Irons = LiveMsg("irons", 2);
	FQueue Q;
	double T = 0.0;
	for (; T < 6.0; T += 0.1)
	{
		if (FMath::Fmod(T, 2.0) < 0.6) Q.SetLive({ Irons }, T);   // true for 0.6 s in every 2
		Q.Update(T);
	}
	TestEqual(TEXT("A condition that never holds 1.5 s stays off the card"), OnCard(Q), FString());
	Run(Q, T, T + 1.4, { Irons });
	TestEqual(TEXT("... nor before it has held 1.5 s"), OnCard(Q), FString());
	Run(Q, T, T + 0.3, { Irons });
	TestEqual(TEXT("Held 1.5 s: on the card"), OnCard(Q), FString(TEXT("irons")));
	Run(Q, T, T + 40.0, { Irons });
	TestEqual(TEXT("A warning stays while it is true (no hold runs out)"), OnCard(Q), FString(TEXT("irons")));
	Run(Q, T, T + 1.0);
	TestTrue(TEXT("Fixed: the sorted tick"), Q.IsSorted() && OnCard(Q) == TEXT("irons"));
	Run(Q, T, T + FQueue::SortedSeconds + FQueue::FadeSeconds + 0.2);
	TestEqual(TEXT("... then the card is empty"), OnCard(Q), FString());
	TestEqual(TEXT("... counted"), Q.GetStats().Sorted, 1);

	// A warning that stays true steps aside, after its hold, for a tip waiting its turn, and comes back after it.
	FQueue Y;
	double U = 0.0;
	const SailCoach::FMessage Helm = LiveMsg("helm", 2);
	Run(Y, U, 3.0, { Helm });
	Y.Push(EventMsg("tack.good", 1), U);
	Run(Y, U, 11.5, { Helm });
	TestEqual(TEXT("The waiting tip gets its turn"), OnCard(Y), FString(TEXT("tack.good")));
	Run(Y, U, 21.0, { Helm });
	TestEqual(TEXT("... and the warning, still true, is back"), OnCard(Y), FString(TEXT("helm")));

	// A note (dead downwind: try wing-on-wing) has its say once, then rests while it stays true.
	FQueue N;
	double V = 0.0;
	const SailCoach::FMessage Downwind = LiveMsg("downwind", 0);
	Run(N, V, 3.0, { Downwind });
	TestEqual(TEXT("A note shows"), OnCard(N), FString(TEXT("downwind")));
	Run(N, V, 40.0, { Downwind });
	TestEqual(TEXT("... once, then rests"), OnCard(N), FString());
	// Tied up: the conditions go without a tick.
	FQueue Tied;
	double W = 0.0;
	Run(Tied, W, 3.0, { Irons });
	Tied.DropLive();
	Run(Tied, W, 3.5);
	TestEqual(TEXT("Tied up: no sailing tip left on the card (feedback #488)"), OnCard(Tied), FString());
	return true;
}

/** Paused (another teaching card up): nothing shows, the clock stops; stale tips go; a restart's clock clears. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueuePauseTest, "SailingSim.UI.CoachQueue.Pause", CoachFlags)
bool FSailingCoachQueuePauseTest::RunTest(const FString&)
{
	using SailCoach::FQueue;
	FQueue Q;
	double T = 0.0;
	Q.Push(EventMsg("rules.head_on", 2), T);
	Run(Q, T, 5.0);
	Run(Q, T, 60.0, {}, true);
	TestEqual(TEXT("Paused: the card is down"), OnCard(Q), FString());
	TestEqual(TEXT("... and fully faded"), Q.Alpha(T), 0.f);
	Run(Q, T, T + 2.5);
	TestEqual(TEXT("Unpaused: the same tip, with its time left"), OnCard(Q), FString(TEXT("rules.head_on")));
	Run(Q, T, T + 1.0);
	TestEqual(TEXT("... it had about 3 s left of 8, so it is gone after 3.5"), OnCard(Q), FString());

	FQueue S;
	double U = 0.0;
	S.Push(EventMsg("long", 3, TCHAR_TO_UTF8(*Words(80))), U);   // 36 s on the card
	S.Push(EventMsg("gust", 0), U);
	Run(S, U, FQueue::StaleSeconds + 1.0);
	TestEqual(TEXT("A tip that waited StaleSeconds goes unshown"), S.GetStats().DroppedStale, 1);

	FQueue R;
	R.Push(EventMsg("a", 0), 100.0);
	R.Update(100.0);
	R.Update(3.0);
	TestEqual(TEXT("The boat's clock went back (a restart): the card clears"), OnCard(R), FString());
	return true;
}

/** Trim advice lives only in the telltale panel: every trim line the coach says is known as one, no other line is, and the
 *  learning coach skips the trim events. The learning coach keeps every pick (one fired while another was up was lost). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTipCardNoTrimTest, "SailingSim.UI.TipCardNoTrim", CoachFlags)
bool FSailingTipCardNoTrimTest::RunTest(const FString&)
{
	const FEasyAssists Realistic = FEasyAssists::For(FBoatConfig(), false);
	auto Telemetry = [](int32 NumJib, double TwaDeg, ESailFlow JibFlow, ESailFlow MainFlow)
	{
		FBoatTelemetry T;
		T.TrueWindAngle = FMath::DegreesToRadians(TwaDeg);
		T.ApparentWindAngle = FMath::DegreesToRadians(TwaDeg * 0.66);
		T.Heel = FMath::DegreesToRadians(8.0);
		T.NumJibStrips = NumJib;
		T.NumMainStrips = 4;
		for (int32 I = 0; I < kMaxSailStrips; ++I)
		{
			T.JibStrips[I].Flow = JibFlow;
			T.MainStrips[I].Flow = MainFlow;
		}
		return T;
	};
	int32 TrimLines = 0;
	const ESailFlow Flows[] = { ESailFlow::Attached, ESailFlow::Luffing, ESailFlow::Stalled };
	for (const int32 NumJib : { 0, 5 })
		for (const double Twa : { 45.0, 95.0 })
			for (const ESailFlow Jib : Flows)
				for (const ESailFlow Main : Flows)
				{
					TArray<TPair<FString, int32>> Tips;
					SailingCollectBoatTips(Telemetry(NumJib, Twa, Jib, Main), 1.0, FBoatControls(), Realistic, false, false, Tips);
					for (const TPair<FString, int32>& Tip : Tips)
					{
						const bool bTrimWords = Tip.Key.Contains(TEXT("telltales")) || Tip.Key.Contains(TEXT(" luffing")) || Tip.Key.Contains(TEXT(" stalled"));
						TestEqual(FString::Printf(TEXT("'%s' is a trim line"), *Tip.Key), SailingIsTrimTip(Tip.Key), bTrimWords);
						TrimLines += bTrimWords ? 1 : 0;
					}
				}
	TestTrue(TEXT("The sweep met the trim lines"), TrimLines >= 12);
	TestFalse(TEXT("In irons is not a trim line"), SailingIsTrimTip(TEXT("Stuck head to wind. Push the tiller toward the boom.")));
	TestFalse(TEXT("Heeling is not a trim line (the panel says it, but it's safety)"), SailingIsTrimTip(TEXT("Heeling too much: hike out (F)")));
	for (const TCHAR* Event : { TEXT("jib.luffing"), TEXT("jib.stalled"), TEXT("main.luffing"), TEXT("main.stalled"), TEXT("trim.good") })
		TestTrue(FString::Printf(TEXT("%s is a trim event"), Event), FLearningContent::IsTrimEvent(Event));
	TestFalse(TEXT("pinching is steering, not trim"), FLearningContent::IsTrimEvent(TEXT("pinching")));

	FLearningContent Content;
	if (!TestTrue(TEXT("Content loads"), Content.Load(FLearningContent::Dir()))) return false;
	// A reach with the jib luffing for a long time: no trim tip is picked.
	{
		FLearningCoach Coach;
		FLearningFrame F;
		F.TwaDeg = 95.0;
		F.Knots = 4.0;
		F.TwsKnots = 10.0;
		F.JibLuff = 4;
		F.MainStall = 3;
		for (int32 I = 0; I < 400; ++I) { F.Time = I * 0.05; Coach.Update(F, Content); }
		for (const FLearningCoach::FPick& Pick : Coach.RecentPicks())
			TestFalse(FString::Printf(TEXT("No trim tip picked (%s)"), *Pick.Tip->Id), FLearningContent::IsTrimEvent(Pick.Tip->Event));
	}
	// A crew-overboard start and a fast approach a moment apart: both are picked, numbered in order (the second used to
	// be dropped while the first was up).
	{
		FLearningCoach Coach;
		FLearningFrame F;
		F.Drill = ESailingDrill::CrewOverboardQuickStop;
		F.bDrillActive = true;
		F.DummyDistance = 12.0;
		F.Knots = 3.0;
		F.TwaDeg = 60.0;
		F.TwsKnots = 10.0;
		// The drill starts on the second frame (the events take their first frame as the last one, so a drill already
		// running then has no start).
		for (int32 I = 0; I < 40; ++I) { F.Time = I * 0.05; F.bDrillActive = I > 0; Coach.Update(F, Content); }
		const TArray<FLearningCoach::FPick>& Picks = Coach.RecentPicks();
		if (TestTrue(TEXT("Two tips picked inside 2 s"), Picks.Num() >= 2))
		{
			TestNotEqual(TEXT("... different tips"), Picks[0].Tip->Id, Picks[1].Tip->Id);
			TestTrue(TEXT("... numbered in order"), Picks[1].Serial == Picks[0].Serial + 1 && Coach.PickSerial() == Picks.Last().Serial);
			TestTrue(TEXT("... within 6 s of each other"), Picks[1].Time - Picks[0].Time < 6.0);
		}
	}
	return true;
}

/** The lesson panel folds to its current step, except for 8 s after a change in UI Helpful. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLessonFoldTest, "SailingSim.UI.LessonFold", CoachFlags)
bool FSailingLessonFoldTest::RunTest(const FString&)
{
	const double Open = 10.0 + SSailHud::LessonOpenSeconds;
	TestFalse(TEXT("Helpful, just after a step change: open"), SSailHud::LessonFolded(0, 10.0, Open));
	TestFalse(TEXT("... 7.9 s after"), SSailHud::LessonFolded(0, 17.9, Open));
	TestTrue(TEXT("... 8 s after: folded"), SSailHud::LessonFolded(0, 18.0, Open));
	TestTrue(TEXT("Natural keeps it folded"), SSailHud::LessonFolded(1, 10.0, Open));
	return true;
}

// HUD coaching slice 2 (docs/hud-coaching/): every tip as headline, action and why; the last-tip and Why keys.

namespace
{
	int32 CoachWordCount(const FString& Text)
	{
		// A key token ({key:Action}) is one word, as Inputs/drills/validate.py counts it.
		TArray<FString> Parts;
		Text.ParseIntoArrayWS(Parts);
		return Parts.Num();
	}
}

/** Every event tip carries a short headline and one thing to do, their keys bound; the old text is the why. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTipHeadDoTest, "SailingSim.UI.TipHeadDo", CoachFlags)
bool FSailingTipHeadDoTest::RunTest(const FString&)
{
	FLearningContent Content;
	if (!TestTrue(TEXT("Content loads"), Content.Load(FLearningContent::Dir()))) return false;
	TestTrue(TEXT("Tips loaded"), Content.Tips.Num() >= 60);
	for (const FLearningTip& Tip : Content.Tips)
	{
		TestFalse(FString::Printf(TEXT("%s has a headline"), *Tip.Id), Tip.Head.IsEmpty());
		TestFalse(FString::Printf(TEXT("%s has an action"), *Tip.Id), Tip.Do.IsEmpty());
		TestFalse(FString::Printf(TEXT("%s keeps its why"), *Tip.Id), Tip.Text.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s headline at most 6 words"), *Tip.Id), CoachWordCount(Tip.Head) <= 6);
		TestTrue(FString::Printf(TEXT("%s action at most 14 words"), *Tip.Id), CoachWordCount(Tip.Do) <= 14);
		FString Bad;
		TestTrue(FString::Printf(TEXT("%s headline keys bound (%s)"), *Tip.Id, *Bad), FLearningContent::KeysResolve(Tip.Head, &Bad));
		TestTrue(FString::Printf(TEXT("%s action keys bound (%s)"), *Tip.Id, *Bad), FLearningContent::KeysResolve(Tip.Do, &Bad));
	}
	// The coded tips: every one that reaches the card has a why behind it; trim lines stay the telltale panel's.
	const TCHAR* const Coded[] = {
		TEXT("Stuck head to wind: push the tiller toward the boom and back the jib (B)."),
		TEXT("Too close to the wind: bear away to about 45 degrees."),
		TEXT("Close to the no-go zone: bear away a little before she slows."),
		TEXT("Heavy weather helm: ease the main to balance her."),
		TEXT("Dead downwind: try wing-on-wing (G)."),
		TEXT("Sailing by the lee: steer a few degrees toward the wind."),
	};
	for (const TCHAR* Tip : Coded) TestFalse(FString::Printf(TEXT("A why for \"%s\""), Tip), SailingTipWhy(Tip).IsEmpty());
	TestTrue(TEXT("No why for a trim line"), SailingTipWhy(TEXT("Jib is luffing: trim in")).IsEmpty());
	return true;
}

/** The last-tip key brings the last message back on an empty card, for its reading time; never over a busy card. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueueRecallTest, "SailingSim.UI.CoachQueue.Recall", CoachFlags)
bool FSailingCoachQueueRecallTest::RunTest(const FString&)
{
	SailCoach::FQueue Q;
	TestFalse(TEXT("Nothing shown yet: nothing to recall"), Q.Recall(0.0));
	SailCoach::FMessage M = EventMsg("tip.a", 0);
	M.Why = "Because.";
	Q.Push(M, 0.0);
	Q.Update(0.0, false);
	TestEqual(TEXT("Shown"), OnCard(Q), FString(TEXT("tip.a")));
	TestFalse(TEXT("A busy card: no recall"), Q.Recall(0.1));
	double T = 0.0;
	for (; T < 60.0 && Q.Shown(); T += 0.1) Q.Update(T, false);
	TestTrue(TEXT("Gone after its hold"), Q.Shown() == nullptr);
	TestTrue(TEXT("Recalled"), Q.Recall(T));
	Q.Update(T, false);
	TestEqual(TEXT("Back on the card"), OnCard(Q), FString(TEXT("tip.a")));
	TestTrue(TEXT("With its why"), Q.Shown() && Q.Shown()->Why == "Because.");
	TestEqual(TEXT("Counted"), Q.GetStats().Recalled, 1);
	const double Back = T;
	for (; T < Back + 60.0 && Q.Shown(); T += 0.1) Q.Update(T, false);
	TestTrue(TEXT("Leaves after its reading time"), T - Back >= SailCoach::FQueue::MinSeconds && T - Back < 30.0);

	// A live warning recalled stays an event message: it leaves after its hold even while the condition lasts.
	SailCoach::FQueue L;
	double U = 0.0;
	for (; U < 3.0; U += 0.1) { L.SetLive({ LiveMsg("live.warn", 2) }, U); L.Update(U, false); }
	TestEqual(TEXT("The warning is up"), OnCard(L), FString(TEXT("live.warn")));
	for (; U < 6.0; U += 0.1) L.Update(U, false);   // the condition ended: sorted, then gone
	for (; U < 10.0 && L.Shown(); U += 0.1) L.Update(U, false);
	TestTrue(TEXT("Recalls the warning"), L.Recall(U));
	TestTrue(TEXT("... as an event message"), L.Shown() && L.Shown()->Source == SailCoach::ESource::Event);
	return true;
}

/** The slice 2 keys have keyboard defaults that no other boat command uses. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachKeysTest, "SailingSim.UI.CoachKeys", CoachFlags)
bool FSailingCoachKeysTest::RunTest(const FString&)
{
	const TArray<FSailingKeyBinding>& Defaults = GetDefault<USailingInputSettings>()->GetDefaults();
	auto KeyOf = [&Defaults](const TCHAR* Action)
	{
		for (const FSailingKeyBinding& B : Defaults) if (B.Action == FName(Action) && !B.Key.IsGamepadKey()) return B.Key;
		return FKey();
	};
	auto Users = [&Defaults](const FKey& Key)
	{
		int32 N = 0;
		for (const FSailingKeyBinding& B : Defaults) if (B.Key == Key) ++N;
		return N;
	};
	// Keymap Dec 8 2026 (docs/keymap-dec8/): the help keys moved to F1, F2, F3.
	TestEqual(TEXT("Why on F1"), KeyOf(TEXT("CoachWhy")), EKeys::F1);
	TestEqual(TEXT("Last tip on F2"), KeyOf(TEXT("LastTip")), EKeys::F2);
	TestEqual(TEXT("Lesson steps on F3"), KeyOf(TEXT("LessonSteps")), EKeys::F3);
	TestEqual(TEXT("F1 is the Why key's alone"), Users(EKeys::F1), 1);
	TestEqual(TEXT("F2 is the last-tip key's alone"), Users(EKeys::F2), 1);
	TestEqual(TEXT("F3 is the steps key's alone"), Users(EKeys::F3), 1);
	return true;
}

/** The heading tape and points chip keep a usable gap at 130% HUD on a 4:3 screen (Bean, Dec 3 2026: the points chip). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTopCentreMarginTest, "SailingSim.UI.TopCentreMargin", CoachFlags)
bool FSailingTopCentreMarginTest::RunTest(const FString&)
{
	const float LeftW = 487.f;
	const FMargin Wide = SSailHud::TopCentreMargin(1440.f, LeftW);
	TestTrue(TEXT("1440 wide: centred on the screen"), FMath::IsNearlyEqual(Wide.Left, Wide.Right));
	TestTrue(TEXT("... clear of the left column"), Wide.Left >= SailUI::HudMargin + LeftW);
	TestTrue(TEXT("... room for the tape"), 1440.f - Wide.Left - Wide.Right >= SSailHud::TopCentreMinWidth);
	const float Narrow = 1440.f / 1.3f;   // 130% HUD
	const FMargin Gap = SSailHud::TopCentreMargin(Narrow, LeftW);
	TestTrue(TEXT("130%: clear of the left column"), Gap.Left >= SailUI::HudMargin + LeftW);
	TestTrue(TEXT("... and of the minimap"), Gap.Right >= SailUI::HudMargin + SSailHud::MiniMapWidth);
	TestTrue(TEXT("... the tape keeps its least width"), Narrow - Gap.Left - Gap.Right >= 260.f);
	return true;
}

/** Feedback #38: capsized, the card drops everything under danger (praise, warnings, live lines), waiting or shown. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCoachQueueCapsizedTest, "SailingSim.UI.CoachQueue.Capsized", CoachFlags)
bool FSailingCoachQueueCapsizedTest::RunTest(const FString&)
{
	SailCoach::FQueue Q;
	double T = 0.0;
	Q.Push(EventMsg("tack-done", 1), T);
	Q.Push(EventMsg("gust", 2), T);
	Run(Q, T, 1.0);
	TestFalse(TEXT("A tip on the card"), OnCard(Q).IsEmpty());
	TestEqual(TEXT("One waiting"), Q.NumWaiting(), 1);
	Q.DropBelow(3);
	Run(Q, T, 2.0);
	TestTrue(TEXT("Card empty once she is over"), OnCard(Q).IsEmpty());
	TestEqual(TEXT("Nothing waiting"), Q.NumWaiting(), 0);
	// A danger still gets through.
	Q.Push(EventMsg("storm", 3), T);
	Q.DropBelow(3);
	Run(Q, T, 3.0);
	TestEqual(TEXT("Danger shows"), OnCard(Q), FString(TEXT("storm")));
	// A lesson step's line (it comes once) waits through it.
	Q.Push(CoachMsg("lesson.step", 0, SailCoach::ESource::Lesson), T);
	Q.DropBelow(3);
	TestEqual(TEXT("The lesson line still waits"), Q.NumWaiting(), 1);
	return true;
}
