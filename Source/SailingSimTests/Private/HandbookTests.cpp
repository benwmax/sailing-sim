#include "Misc/AutomationTest.h"
#include "Handbook.h"
#include "Learning.h"
#include "SailSave.h"
#include "UI/SailFrontEnd.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

// The sailor's handbook (HUD coaching plan slice 4, docs/game-menu/): the tips met by ASA topic and the glossary.
namespace
{
	constexpr EAutomationTestFlags HandbookFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void HandbookTexts(const TSharedRef<SWidget>& W, TArray<FString>& Out)
	{
		if (W->GetType() == TEXT("STextBlock")) Out.Add(StaticCastSharedRef<STextBlock>(W)->GetText().ToString().ToUpper());
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I) HandbookTexts(Children->GetChildAt(I), Out);
	}

	const FLearningTip* FirstOfTopic(const FLearningContent& C, const TCHAR* Topic)
	{
		return C.Tips.FindByPredicate([Topic](const FLearningTip& T) { return T.Topic == Topic; });
	}

	int32 TermIndex(const TCHAR* Term)
	{
		return SailHandbook::Glossary().IndexOfByPredicate([Term](const SailHandbook::FTerm& T) { return T.Term == Term; });
	}

	/** The save's handbook lists, put back as they were when the test ends. */
	struct FKeepHandbookProgress
	{
		TArray<FString> Seen = SailSaveStore::Progress().TipsSeen, Read = SailSaveStore::Progress().TipsRead;
		~FKeepHandbookProgress() { SailSaveStore::Progress().TipsSeen = Seen; SailSaveStore::Progress().TipsRead = Read; }
	};
}

// The content and the glossary: every tip's topic is one of the handbook's, every tip has a title of nine words at most,
// the glossary is alphabetical with one entry a term, and words match whole.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHandbookContentTest, "SailingSim.UI.Handbook.Content", HandbookFlags)
bool FSailingHandbookContentTest::RunTest(const FString&)
{
	const FLearningContent& Content = FLearningContent::Get();
	if (!TestTrue(TEXT("Learning content loads"), Content.IsLoaded() && Content.Tips.Num() > 0)) return false;
	for (const FLearningTip& T : Content.Tips)
	{
		const bool bFiled = SailHandbook::Topics().ContainsByPredicate([&T](const SailHandbook::FTopic& X) { return X.Id == T.Topic; });
		TestTrue(FString::Printf(TEXT("%s: its topic '%s' has a heading"), *T.Id, *T.Topic), bFiled && T.Topic != TEXT("other"));
		const FString Title = SailHandbook::TitleOf(T);
		TArray<FString> Words;
		Title.ParseIntoArrayWS(Words);
		TestTrue(FString::Printf(TEXT("%s: a title (%s)"), *T.Id, *Title), Words.Num() >= 1 && Words.Num() <= (T.Class == TEXT("dinghy") ? 10 : 9) && !Title.Contains(TEXT("{key:")));
	}
	const TArray<SailHandbook::FTerm>& G = SailHandbook::Glossary();
	TestTrue(TEXT("A glossary of 40 words or more"), G.Num() >= 40);
	TSet<FString> Forms;
	for (int32 I = 0; I < G.Num(); ++I)
	{
		if (I > 0) TestTrue(FString::Printf(TEXT("Alphabetical: %s after %s"), *G[I].Term, *G[I - 1].Term), G[I - 1].Term.Compare(G[I].Term, ESearchCase::IgnoreCase) < 0);
		TestTrue(FString::Printf(TEXT("%s: a meaning, a full sentence"), *G[I].Term), G[I].Meaning.EndsWith(TEXT(".")) || G[I].Meaning.EndsWith(TEXT(".\"")));
		TestTrue(FString::Printf(TEXT("%s: the forms it is found by"), *G[I].Term), G[I].Forms.Num() > 0);
		for (const FString& F : G[I].Forms)
		{
			TestEqual(FString::Printf(TEXT("%s: '%s' is lower case"), *G[I].Term, *F), F, F.ToLower());
			bool bAlready = false;
			Forms.Add(F, &bAlready);
			TestFalse(FString::Printf(TEXT("'%s' belongs to one term"), *F), bAlready);
		}
	}
	const TArray<int32> Luff = SailHandbook::TermsIn(TEXT("The jib is luffing: trim it in."));
	TestTrue(TEXT("'luffing' is Luff"), Luff.Contains(TermIndex(TEXT("Luff"))));
	TestTrue(TEXT("'jib' is Jib"), Luff.Contains(TermIndex(TEXT("Jib"))));
	TestTrue(TEXT("'trim' is Trim"), Luff.Contains(TermIndex(TEXT("Trim"))));
	TestFalse(TEXT("'jib' is not Jibe"), Luff.Contains(TermIndex(TEXT("Jibe"))));
	TestTrue(TEXT("Nothing in a trunk or a bowl"), SailHandbook::TermsIn(TEXT("Stow it in the trunk, not the bowl.")).Num() == 0);
	TestTrue(TEXT("Two-word forms: 'head up'"), SailHandbook::TermsIn(TEXT("Head up a little.")).Contains(TermIndex(TEXT("Head up"))));
	TestTrue(TEXT("Hyphenated forms: 'close-hauled'"), SailHandbook::TermsIn(TEXT("Sail close-hauled.")).Contains(TermIndex(TEXT("Close-hauled"))));
	return true;
}

// The handbook's sections: today's first, then the topics in their order, each topic's tips in the content's order;
// unknown ids skipped; new until read.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHandbookSectionsTest, "SailingSim.UI.Handbook.Sections", HandbookFlags)
bool FSailingHandbookSectionsTest::RunTest(const FString&)
{
	const FLearningContent& Content = FLearningContent::Get();
	const FLearningTip* Trim = FirstOfTopic(Content, TEXT("trim"));
	const FLearningTip* Rules = FirstOfTopic(Content, TEXT("rules"));
	const FLearningTip* Sail = FirstOfTopic(Content, TEXT("sail"));
	if (!TestTrue(TEXT("Tips on sail, trim and the rules"), Trim && Rules && Sail)) return false;
	TestTrue(TEXT("Nothing met: no sections"), SailHandbook::Build(Content, {}, {}, {}).Num() == 0);
	const TArray<FString> Seen = { Rules->Id, TEXT("a-tip-from-a-later-version"), Trim->Id, Sail->Id };
	const TArray<SailHandbook::FSection> S = SailHandbook::Build(Content, Seen, { Trim->Id }, { Rules->Id, TEXT("gone") });
	TestEqual(TEXT("Three tips met (the unknown id doesn't count)"), SailHandbook::CountMet(Content, Seen), 3);
	if (!TestEqual(TEXT("Today, then three topics"), S.Num(), 4)) return false;
	TestEqual(TEXT("Today first"), S[0].Id, FString(TEXT("today")));
	TestTrue(TEXT("Today holds the tip met today only"), S[0].Entries.Num() == 1 && S[0].Entries[0].Tip == Rules);
	TestEqual(TEXT("Then points of sail"), S[1].Id, FString(TEXT("sail")));
	TestEqual(TEXT("Then trim"), S[2].Id, FString(TEXT("trim")));
	TestEqual(TEXT("Then the rules of the road"), S[3].Id, FString(TEXT("rules")));
	TestFalse(TEXT("The trim tip has been read"), S[2].Entries[0].bNew);
	TestTrue(TEXT("The rules tip is new"), S[3].Entries[0].bNew);
	TestEqual(TEXT("A topic's heading"), S[3].Name, SailHandbook::TopicName(TEXT("rules")));
	TestEqual(TEXT("Each entry's title"), S[2].Entries[0].Title, SailHandbook::TitleOf(*Trim));
	TestEqual(TEXT("An unknown topic files under Other"), SailHandbook::TopicName(TEXT("astronomy")), SailHandbook::TopicName(TEXT("other")));
	// Two tips sharing a head in one section: the second is numbered.
	const FLearningTip* First = nullptr;
	const FLearningTip* Second = nullptr;
	for (int32 A = 0; A < Content.Tips.Num() && !Second; ++A)
	{
		for (int32 B = A + 1; B < Content.Tips.Num(); ++B)
		{
			const FLearningTip& TA = Content.Tips[A];
			const FLearningTip& TB = Content.Tips[B];
			if (TA.Topic == TB.Topic && SailHandbook::TitleOf(TA) == SailHandbook::TitleOf(TB)) { First = &TA; Second = &TB; break; }
		}
	}
	if (First && Second)
	{
		const TArray<SailHandbook::FSection> Twin = SailHandbook::Build(Content, { First->Id, Second->Id }, {}, {});
		if (TestEqual(TEXT("One topic for the twins"), Twin.Num(), 1) && TestEqual(TEXT("Both tips listed"), Twin[0].Entries.Num(), 2))
		{
			TestEqual(TEXT("The first keeps its title"), Twin[0].Entries[0].Title, SailHandbook::TitleOf(*First));
			TestEqual(TEXT("The second is numbered"), Twin[0].Entries[1].Title, SailHandbook::TitleOf(*First) + TEXT(" (2)"));
		}
	}
	else
	{
		AddInfo(TEXT("No two tips share a title: the numbering check is skipped"));
	}
	return true;
}

// The tab: the tips met with their count, a tip opened by id (the "Why" of a tip on the water), G and the pad's X to the
// glossary and back; from the pause menu it is a screen of its own with a header.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHandbookWidgetTest, "SailingSim.UI.Handbook.Widget", HandbookFlags)
bool FSailingHandbookWidgetTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the widget checks are skipped"));
		return true;
	}
	const FLearningContent& Content = FLearningContent::Get();
	if (!TestTrue(TEXT("Learning content loads"), Content.Tips.Num() >= 3)) return false;
	FKeepHandbookProgress Keep;
	SailHandbook::StartSail();   // nothing met today
	FSailSave::FProgress& Prog = SailSaveStore::Progress();
	Prog.TipsSeen = { Content.Tips[0].Id, Content.Tips[1].Id, Content.Tips[2].Id };
	Prog.TipsRead.Reset();
	// The list's first page: the first tip of the first topic met.
	const TArray<SailHandbook::FSection> Sections = SailHandbook::Build(Content, Prog.TipsSeen, {}, {});
	if (!TestTrue(TEXT("The three tips are listed"), Sections.Num() > 0)) return false;
	const FString FirstPage = TEXT("tip:") + Sections[0].Entries[0].Tip->Id;
	{
		TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(ESailScreen::Handbook).GameMenu(true);
		TestTrue(TEXT("The Handbook is a game menu tab"), F->IsGameMenu() && F->Current() == ESailScreen::Handbook);
		TArray<FString> Texts;
		HandbookTexts(F, Texts);
		TestTrue(TEXT("The count of tips met"), Texts.Contains(FString(TEXT("TIPS MET · 3"))));
		TestTrue(TEXT("A tip's title in the list"), Texts.Contains(SailHandbook::TitleOf(Content.Tips[0]).ToUpper()));
		TestEqual(TEXT("Opens on the first page"), F->GetHandbookPick(), FirstPage);
		TestFalse(TEXT("... of the tips, not the glossary"), F->ShowsGlossary());
		TestTrue(TEXT("The page on show is read"), Prog.TipsRead.Num() == 1);
		const FGeometry G;
		TestTrue(TEXT("G: the glossary"), F->OnKeyDown(G, FKeyEvent(EKeys::G, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled() && F->ShowsGlossary());
		TestTrue(TEXT("... on its first word"), F->GetHandbookPick() == TEXT("term:") + SailHandbook::Glossary()[0].Term);
		F->OnKeyDown(G, FKeyEvent(EKeys::Right, FModifierKeysState(), 0, false, 0, 0));
		const FString SecondLetter = F->GetHandbookPick();
		TestTrue(TEXT("Right jumps to the next letter"), SecondLetter.StartsWith(TEXT("term:")) && SecondLetter[5] != SailHandbook::Glossary()[0].Term[0]);
		TestTrue(TEXT("Page Down scrolls the article"), F->OnKeyDown(G, FKeyEvent(EKeys::PageDown, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled());
		F->OnKeyDown(G, FKeyEvent(EKeys::Gamepad_FaceButton_Left, FModifierKeysState(), 0, false, 0, 0));
		TestTrue(TEXT("The pad's X: back to the tips"), !F->ShowsGlossary() && F->GetHandbookPick().StartsWith(TEXT("tip:")));
		TestEqual(TEXT("Switching back restores the tip"), F->GetHandbookPick(), FirstPage);
		F->OnKeyDown(G, FKeyEvent(EKeys::G, FModifierKeysState(), 0, false, 0, 0));
		TestEqual(TEXT("Glossary restores its own position"), F->GetHandbookPick(), SecondLetter);
		F->OnKeyDown(G, FKeyEvent(EKeys::Gamepad_DPad_Left, FModifierKeysState(), 0, false, 0, 0));
		TestEqual(TEXT("Controller returns to first letter"), F->GetHandbookPick(), TEXT("term:") + SailHandbook::Glossary()[0].Term);
		TestTrue(TEXT("Still the Handbook tab"), F->Current() == ESailScreen::Handbook && F->IsGameMenu());
	}
	{
		const FString Id = Content.Tips[2].Id;
		TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(ESailScreen::Handbook).GameMenu(true).HandbookTip(Id);
		TestEqual(TEXT("Opened at a tip's page"), F->GetHandbookPick(), TEXT("tip:") + Id);
		TestTrue(TEXT("... and it is read"), Prog.TipsRead.Contains(Id));
		TSharedRef<SSailFrontEnd> Unmet = SNew(SSailFrontEnd).Start(ESailScreen::Handbook).GameMenu(true).HandbookTip(TEXT("no-such-tip"));
		TestEqual(TEXT("An unknown tip opens the first page"), Unmet->GetHandbookPick(), FirstPage);
	}
	{
		Prog.TipsSeen.Reset();
		Prog.TipsRead.Reset();
		SailHandbook::NoteShown(Content.Tips[0].Id);
		TSharedRef<SSailFrontEnd> Today = SNew(SSailFrontEnd).Start(ESailScreen::Handbook);
		TArray<FString> TodayTexts;
		HandbookTexts(Today, TodayTexts);
		const FString Title = SailHandbook::TitleOf(Content.Tips[0]).ToUpper();
		TestEqual(TEXT("One row and one title for a tip from this sail"), TodayTexts.FilterByPredicate([&Title](const FString& S) { return S == Title; }).Num(), 2);
		SailHandbook::StartSail();
		Prog.TipsSeen.Reset();
		TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(ESailScreen::Handbook);
		TestFalse(TEXT("From the pause menu it is its own screen"), F->IsGameMenu());
		TArray<FString> Texts;
		HandbookTexts(F, Texts);
		TestTrue(TEXT("Nothing met: the count says none"), Texts.Contains(FString(TEXT("TIPS MET · 0"))));
		TestTrue(TEXT("Its header"), Texts.Contains(FString(TEXT("TIPS AND WORDS"))));
		TestTrue(TEXT("It says how to go back"), Texts.Contains(FString(TEXT("BACK"))));
	}
	return true;
}

#endif
