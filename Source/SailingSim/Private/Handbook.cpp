#include "Handbook.h"
#include "Learning.h"
#include "SailSave.h"

namespace HandbookLocal
{
	/** Today's tips, met on this sail (strings only: nothing here outlives a map reload badly). */
	TArray<FString>& TodayList()
	{
		static TArray<FString> List;
		return List;
	}

	bool IsWordChar(TCHAR C) { return FChar::IsAlnum(C) || C == TEXT('-') || C == TEXT('\''); }
}

const TArray<SailHandbook::FTopic>& SailHandbook::Topics()
{
	// The tips' asa_topic values (Content/Learning/learning-tips.json), in the order a beginner meets them.
	static const TArray<FTopic> List = {
		{ TEXT("sail"), TEXT("Points of sail and steering") },
		{ TEXT("trim"), TEXT("Sail trim") },
		{ TEXT("dock"), TEXT("Docking and lines") },
		{ TEXT("rules"), TEXT("Rules of the road") },
		{ TEXT("safety"), TEXT("Safety and crew overboard") },
		{ TEXT("weather"), TEXT("Weather") },
		{ TEXT("nav"), TEXT("Navigation") },
		{ TEXT("lights"), TEXT("Lights and signals") },
		{ TEXT("knots"), TEXT("Knots") },
		{ TEXT("other"), TEXT("Other tips") },
	};
	return List;
}

FString SailHandbook::TopicName(const FString& Id)
{
	for (const FTopic& T : Topics()) if (T.Id == Id) return T.Name;
	return Topics().Last().Name;
}

const TArray<SailHandbook::FTerm>& SailHandbook::Glossary()
{
	// Plain-language meanings of the words the tips use (written for the game; the lessons' own wording wins where they
	// differ). Forms are the words that count as the term in a tip's text. Keep it alphabetical (the test checks).
	static const TArray<FTerm> List = {
		{ TEXT("Aground"), TEXT("The keel or hull is touching the bottom and the boat is stuck. Ease the sheets, heel her and back off the way you came."), { TEXT("aground") } },
		{ TEXT("Backing a sail"), TEXT("Holding a sail out on the side the wind would not put it, so the wind presses on its back. A backed jib pushes the bow away from the wind; it is how you get out of irons and how you heave to."), { TEXT("backed"), TEXT("backing"), TEXT("backjib") } },
		{ TEXT("Beam reach"), TEXT("Sailing with the wind coming straight across the side of the boat, at about 90 degrees. Usually the fastest and easiest point of sail."), { TEXT("beam") } },
		{ TEXT("Bear away"), TEXT("Turn away from the wind (also \"bear off\"). The sails need easing as you turn."), { TEXT("bear"), TEXT("bearing away"), TEXT("bears") } },
		{ TEXT("Boom"), TEXT("The pole along the bottom of the mainsail. It swings across the boat in a tack or a jibe: keep your head low."), { TEXT("boom") } },
		{ TEXT("Bow"), TEXT("The front of the boat."), { TEXT("bow"), TEXT("bows") } },
		{ TEXT("Broad reach"), TEXT("Sailing with the wind coming over the back corner of the boat, between a beam reach and a run."), { TEXT("broad") } },
		{ TEXT("Cleat"), TEXT("A fitting that holds a line. On a horn cleat: a turn round the base, a figure eight over the horns, then a locking hitch."), { TEXT("cleat"), TEXT("cleated"), TEXT("cleats") } },
		{ TEXT("Close-hauled"), TEXT("Sailing as close to the wind as the boat can, about 45 degrees off it, with the sails trimmed in tight."), { TEXT("close-hauled") } },
		{ TEXT("Cockpit"), TEXT("The well in the deck where the crew sit and steer."), { TEXT("cockpit") } },
		{ TEXT("Crew overboard"), TEXT("Someone has fallen in. Shout \"crew overboard\", throw them something that floats, keep pointing at them, and turn back at once."), { TEXT("overboard") } },
		{ TEXT("Daggerboard"), TEXT("A board that slides down through a dinghy's hull. It stops the boat sliding sideways; raise it partway when sailing downwind or in shallow water."), { TEXT("daggerboard") } },
		{ TEXT("Downwind"), TEXT("Away from where the wind is coming from, or sailing with the wind behind you."), { TEXT("downwind") } },
		{ TEXT("Ease"), TEXT("Let a sheet or line out, so the sail goes further out."), { TEXT("ease"), TEXT("eased"), TEXT("easing"), TEXT("eases") } },
		{ TEXT("Fender"), TEXT("A soft cushion hung over the side to keep the hull off the dock or another boat."), { TEXT("fender"), TEXT("fenders"), TEXT("fend") } },
		{ TEXT("Figure-eight return"), TEXT("One way back to a person in the water: sail away on a beam reach for a few boat lengths, tack, come back on a broad reach, then head up so the sails luff and the boat stops beside them."), { TEXT("figure-eight") } },
		{ TEXT("Give-way vessel"), TEXT("The boat the rules say must keep clear. Act early and make your turn obvious."), { TEXT("give-way"), TEXT("give way") } },
		{ TEXT("Hard a-lee"), TEXT("The helm's call as the tack starts: the tiller goes over and the bow turns through the wind."), { TEXT("a-lee") } },
		{ TEXT("Head up"), TEXT("Turn toward the wind. The sails need trimming in as you turn."), { TEXT("head up"), TEXT("heads up"), TEXT("heading up") } },
		{ TEXT("Heave to"), TEXT("Park the boat under sail: back the jib, ease the main and hold the tiller to leeward. She drifts slowly and stays steady."), { TEXT("hove"), TEXT("heave"), TEXT("heave-to") } },
		{ TEXT("Heel"), TEXT("The boat leaning over in the wind. A little is normal; too much makes her slow and hard to steer."), { TEXT("heel"), TEXT("heeling"), TEXT("heels"), TEXT("heeled") } },
		{ TEXT("Helm"), TEXT("The tiller or wheel, and the person steering with it."), { TEXT("helm"), TEXT("helmsman") } },
		{ TEXT("Hike"), TEXT("Lean out over the windward side to hold the boat flat."), { TEXT("hike"), TEXT("hiking"), TEXT("hiked") } },
		{ TEXT("In irons"), TEXT("Stopped with the bow pointing into the wind, sails flapping, and no steering. Back the jib and push the tiller toward the boom until the bow falls off."), { TEXT("irons") } },
		{ TEXT("Jib"), TEXT("The smaller sail in front of the mast."), { TEXT("jib") } },
		{ TEXT("Jibe"), TEXT("Turn the stern through the wind, so the wind comes over the other side and the boom swings across. Control it: sheet the main in first, call \"jibe-ho\"."), { TEXT("jibe"), TEXT("jibing"), TEXT("jibed"), TEXT("jibe-ho") } },
		{ TEXT("Keel"), TEXT("The heavy fin under a keelboat. It keeps her upright and stops her sliding sideways."), { TEXT("keel") } },
		{ TEXT("Leech"), TEXT("The back edge of a sail."), { TEXT("leech") } },
		{ TEXT("Leeward"), TEXT("The side away from the wind (said \"loo-ard\"). The boom lies to leeward."), { TEXT("leeward") } },
		{ TEXT("Luff"), TEXT("The front edge of a sail. A sail is luffing when that edge flaps or bubbles: it is eased too far, or you are pointing too close to the wind."), { TEXT("luff"), TEXT("luffing"), TEXT("luffs") } },
		{ TEXT("Mainsail"), TEXT("The big sail behind the mast, set on the boom."), { TEXT("main"), TEXT("mainsail") } },
		{ TEXT("No-go zone"), TEXT("The angle either side of the wind, about 45 degrees, where no sailboat can sail. Turn through it (a tack), never stop in it."), { TEXT("no-go") } },
		{ TEXT("Overtaking"), TEXT("Coming up from behind on another vessel. The boat overtaking keeps clear, whatever kind of boat it is."), { TEXT("overtaking") } },
		{ TEXT("Pinching"), TEXT("Steering a little too close to the wind. The sails soften and the boat slows; bear away a touch."), { TEXT("pinching") } },
		{ TEXT("Port"), TEXT("The left side, looking forward. On port tack the wind comes over the left side."), { TEXT("port") } },
		{ TEXT("Puff"), TEXT("A patch of stronger wind, seen as a darker patch on the water. Ease or feather up as it hits."), { TEXT("puff"), TEXT("puffs") } },
		{ TEXT("Quick-stop"), TEXT("A crew overboard return: turn toward the wind at once and keep turning, sailing a small circle back to the person."), { TEXT("quick-stop") } },
		{ TEXT("Ready about"), TEXT("The helm's call before a tack, so the crew are ready with the sheets."), { TEXT("ready about") } },
		{ TEXT("Reef"), TEXT("Make the mainsail smaller for strong wind."), { TEXT("reef"), TEXT("reefed") } },
		{ TEXT("Rudder"), TEXT("The blade under the stern that steers. It only works while water flows past it."), { TEXT("rudder") } },
		{ TEXT("Run"), TEXT("Sailing with the wind from behind. Watch for an accidental jibe."), { TEXT("running") } },
		{ TEXT("Sheet"), TEXT("The line that pulls a sail in or lets it out: the mainsheet for the main, the jib sheet for the jib."), { TEXT("sheet"), TEXT("sheets"), TEXT("mainsheet"), TEXT("jibsheet") } },
		{ TEXT("Shoal"), TEXT("Shallow water. Lake levels change, so a cove you sailed in spring may be too shallow in late summer."), { TEXT("shoal"), TEXT("shallow") } },
		{ TEXT("Stall"), TEXT("A sail trimmed in too tight: the air stops flowing smoothly round it and the boat slows. The leeward telltales droop."), { TEXT("stall"), TEXT("stalled"), TEXT("stalls") } },
		{ TEXT("Stand-on vessel"), TEXT("The boat the rules say keeps her course and speed, so the other can plan round her."), { TEXT("stand-on") } },
		{ TEXT("Starboard"), TEXT("The right side, looking forward. A boat on starboard tack (wind over her right side) has right of way over one on port tack."), { TEXT("starboard") } },
		{ TEXT("Stern"), TEXT("The back of the boat."), { TEXT("stern") } },
		{ TEXT("Tack"), TEXT("Turn the bow through the wind so it comes over the other side. Also which side the wind is on: port tack or starboard tack."), { TEXT("tack"), TEXT("tacking"), TEXT("tacked"), TEXT("tacks") } },
		{ TEXT("Telltales"), TEXT("Short strips of yarn on the sails that show the air flowing. Both streaming back: trimmed right."), { TEXT("telltale"), TEXT("telltales") } },
		{ TEXT("Tiller"), TEXT("The bar that turns the rudder. The bow turns the opposite way: push the tiller to the left and the bow goes right."), { TEXT("tiller") } },
		{ TEXT("Trim"), TEXT("Pull a sheet in, so the sail comes in. Also how the sails are set."), { TEXT("trim"), TEXT("trimmed"), TEXT("trimming") } },
		{ TEXT("Upwind"), TEXT("Toward where the wind is coming from."), { TEXT("upwind") } },
		{ TEXT("Windward"), TEXT("The side the wind is coming from."), { TEXT("windward") } },
	};
	return List;
}

TArray<int32> SailHandbook::TermsIn(const FString& Text)
{
	using namespace HandbookLocal;
	const FString Lower = Text.ToLower();
	// A form matches at word edges only ("run" must not match "running" through "run", which has its own form, nor
	// "trunk"). Forms may be two words ("head up").
	auto Has = [&Lower](const FString& Form)
	{
		int32 From = 0;
		while (true)
		{
			const int32 At = Lower.Find(Form, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE) return false;
			const int32 End = At + Form.Len();
			const bool bStart = At == 0 || !IsWordChar(Lower[At - 1]);
			const bool bEnd = End >= Lower.Len() || !IsWordChar(Lower[End]);
			if (bStart && bEnd) return true;
			From = At + 1;
		}
	};
	TArray<int32> Out;
	const TArray<FTerm>& G = Glossary();
	for (int32 I = 0; I < G.Num(); ++I)
	{
		for (const FString& F : G[I].Forms)
		{
			if (Has(F)) { Out.Add(I); break; }
		}
	}
	return Out;
}

FString SailHandbook::TitleOf(const FLearningTip& Tip)
{
	// The card's head when the content has one (HUD coaching slice 2); older content falls back to the text's first clause.
	const FString Text = FLearningContent::ResolveKeys(Tip.Head.IsEmpty() ? Tip.Text : Tip.Head).TrimStartAndEnd();
	int32 Cut = Text.Len();
	for (int32 I = 0; I < Text.Len(); ++I)
	{
		const TCHAR C = Text[I];
		if (C == TEXT(':') || C == TEXT('!') || C == TEXT('?') || C == TEXT(';') || (C == TEXT('.') && (I + 1 >= Text.Len() || FChar::IsWhitespace(Text[I + 1]))))
		{
			Cut = I;
			break;
		}
	}
	TArray<FString> Words;
	Text.Left(Cut).ParseIntoArrayWS(Words);
	const bool bLong = Words.Num() > 9;
	if (bLong) Words.SetNum(9);
	FString Title = FString::Join(Words, TEXT(" "));
	if (bLong) Title += TEXT("…");
	if (Title.IsEmpty()) return Tip.Id;
	// A dinghy's wording of a keelboat tip opens with the same words: the list tells them apart.
	return Tip.Class == TEXT("dinghy") ? Title + TEXT(" (dinghy)") : Title;
}

TArray<SailHandbook::FSection> SailHandbook::Build(const FLearningContent& Content, const TArray<FString>& Seen, const TArray<FString>& Read,
	const TArray<FString>& TodayIds)
{
	auto FindTip = [&Content](const FString& Id) { return Content.Tips.FindByPredicate([&Id](const FLearningTip& T) { return T.Id == Id; }); };
	auto MakeEntry = [&Read](const FLearningTip& T)
	{
		FEntry E;
		E.Tip = &T;
		E.Title = TitleOf(T);
		E.bNew = !Read.Contains(T.Id);
		return E;
	};
	TArray<FSection> Out;
	// Today's, in the order met.
	FSection TodaySection;
	TodaySection.Id = TEXT("today");
	TodaySection.Name = TEXT("Came up today");
	for (const FString& Id : TodayIds)
	{
		if (const FLearningTip* T = FindTip(Id)) TodaySection.Entries.Add(MakeEntry(*T));
	}
	if (TodaySection.Entries.Num()) Out.Add(MoveTemp(TodaySection));
	// By topic, in the content's order.
	for (const FTopic& Topic : Topics())
	{
		FSection S;
		S.Id = Topic.Id;
		S.Name = Topic.Name;
		for (const FLearningTip& T : Content.Tips)
		{
			if (!Seen.Contains(T.Id)) continue;
			const bool bKnown = Topics().ContainsByPredicate([&T](const FTopic& X) { return X.Id == T.Topic; });
			const FString TopicId = bKnown ? T.Topic : FString(TEXT("other"));
			if (TopicId == Topic.Id) S.Entries.Add(MakeEntry(T));
		}
		if (S.Entries.Num()) Out.Add(MoveTemp(S));
	}
	// Two tips with the same head (one reaching, one upwind) read "Jib luffing" and "Jib luffing (2)" in a section.
	for (FSection& Section : Out)
	{
		TArray<FString> PlainTitles;
		for (const FEntry& E : Section.Entries) PlainTitles.Add(E.Title);
		for (int32 EntryIndex = 1; EntryIndex < Section.Entries.Num(); ++EntryIndex)
		{
			int32 SameCount = 1;
			for (int32 Earlier = 0; Earlier < EntryIndex; ++Earlier) if (PlainTitles[Earlier] == PlainTitles[EntryIndex]) ++SameCount;
			if (SameCount > 1) Section.Entries[EntryIndex].Title += FString::Printf(TEXT(" (%d)"), SameCount);
		}
	}
	return Out;
}

int32 SailHandbook::CountMet(const FLearningContent& Content, const TArray<FString>& Seen)
{
	int32 N = 0;
	for (const FLearningTip& T : Content.Tips) if (Seen.Contains(T.Id)) ++N;
	return N;
}

void SailHandbook::NoteShown(const FString& TipId)
{
	if (TipId.IsEmpty()) return;
	SailSaveStore::Progress().TipsSeen.AddUnique(TipId);
	HandbookLocal::TodayList().AddUnique(TipId);
}

void SailHandbook::NoteRead(const FString& TipId)
{
	if (!TipId.IsEmpty()) SailSaveStore::Progress().TipsRead.AddUnique(TipId);
}

void SailHandbook::StartSail() { HandbookLocal::TodayList().Reset(); }

const TArray<FString>& SailHandbook::Today() { return HandbookLocal::TodayList(); }
