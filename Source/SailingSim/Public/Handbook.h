#pragma once

#include "CoreMinimal.h"

class FLearningContent;
struct FLearningTip;

/**
 * The sailor's handbook (HUD coaching plan slice 4, docs/game-menu/): a tab of the game menu that keeps every learning
 * tip the player has met, filed by its ASA topic with the whole text, and a plain-language glossary of the words the tips
 * use. Plain logic over FLearningContent and the save's progress (FSailSave::FProgress::TipsSeen, TipsRead), for the
 * tests; SSailFrontEnd::BuildHandbook draws it.
 */
namespace SailHandbook
{
	struct FTopic
	{
		FString Id;     // the tip's asa_topic
		FString Name;   // the heading the player reads
	};
	/** The topics in the handbook's order. A tip whose asa_topic is not here files under "other". */
	SAILINGSIM_API const TArray<FTopic>& Topics();
	SAILINGSIM_API FString TopicName(const FString& Id);

	struct FTerm
	{
		FString Term;            // as the list shows it
		FString Meaning;         // one or two plain sentences
		TArray<FString> Forms;   // the words that count as this term in a tip, lower case ("luff", "luffing", "luffs")
	};
	/** The glossary, alphabetical. */
	SAILINGSIM_API const TArray<FTerm>& Glossary();
	/** The glossary terms a text uses (whole words, any case, any of a term's forms), as indices in glossary order. */
	SAILINGSIM_API TArray<int32> TermsIn(const FString& Text);

	/** A tip's line in the list: its head (the card's headline), or for content without one the first clause of its text
	 *  (to the first ':', '.', '!', '?' or ';'); at most nine words, and "(dinghy)" after a dinghy's wording. Key tokens
	 *  are resolved. Build numbers a repeated title within a section ("Jib luffing (2)"). */
	SAILINGSIM_API FString TitleOf(const FLearningTip& Tip);

	struct FEntry
	{
		const FLearningTip* Tip = nullptr;
		FString Title;
		bool bNew = false;     // met and not yet read here
	};
	struct FSection
	{
		FString Id;            // "today", or a topic id
		FString Name;
		TArray<FEntry> Entries;
	};
	/**
	 * The tips met, by topic in Topics() order (each topic's tips in the content's order), after a "Today" section for
	 * those met on this sail when there are any. Ids the content no longer has are skipped. A topic with no tip met is
	 * left out.
	 */
	SAILINGSIM_API TArray<FSection> Build(const FLearningContent& Content, const TArray<FString>& Seen, const TArray<FString>& Read,
		const TArray<FString>& TodayIds);
	/** How many of the content's tips the player has met (ids it no longer has don't count). */
	SAILINGSIM_API int32 CountMet(const FLearningContent& Content, const TArray<FString>& Seen);

	/** A tip came up on the water: into the save's TipsSeen (written with the save's next commit) and today's list. */
	SAILINGSIM_API void NoteShown(const FString& TipId);
	/** The player opened the tip's page. */
	SAILINGSIM_API void NoteRead(const FString& TipId);
	/** A new sail: today's list starts empty. */
	SAILINGSIM_API void StartSail();
	SAILINGSIM_API const TArray<FString>& Today();
}
