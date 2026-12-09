#pragma once

#include <string>
#include <vector>

// Exported member by member (not the class: its std members would want a dll interface on MSVC, C4251) so the tests
// module links on Windows; plain builds (the standalone check) define it empty.
#ifndef SAILINGSIM_API
#define SAILINGSIM_API
#endif

/**
 * HUD coaching slice 1 (docs/hud-coaching/, Bean Dec 2 2026): the tip card's one message queue. Plain C++ (no Unreal
 * headers) so the tests drive it on a clock of their own.
 *
 * - A message stays for HoldSeconds: 4 s plus 0.4 s a word, never under 8 s (the old card gave 6 to 9 s and any warning
 *   replaced it at once).
 * - Only danger (level 3) cuts in. Everything else waits its turn, the most urgent first, then the oldest; a message cut
 *   short goes back to the front of the line. Nothing is thrown away unless it waited StaleSeconds or the line is full.
 * - A live condition (in irons, too close to the wind) speaks only once it has held LiveSettleSeconds, so a flicker on
 *   the edge doesn't blink the card; a warning then stays while it is true and ends with a short "sorted" tick.
 * - It fades in and out (Alpha), and it can be paused (another teaching card is up): the clock stops for it.
 */
namespace SailCoach
{
	enum class ESource : unsigned char
	{
		Live,     // a condition the coach sees now (SailingCollectTips): passed in every look with SetLive
		Event,    // a tip the learning coach raised on an event (learning-tips.json): Push
		Lesson    // a lesson step's coaching line, once on the step change: Push
	};

	struct FMessage
	{
		std::string Key;       // identity: one message per key on the card or in the line
		std::string Head, Body;   // on the water: what is happening, and the one thing to do (slice 2)
		std::string Why;          // the reason, on request (the Why key); not counted in the hold
		int Level = 0;         // 0 info, 1 good, 2 warning, 3 danger (the tip card's severities)
		ESource Source = ESource::Event;
	};

	/** What the queue did, for the tests and the debug log ("too fast" as numbers). */
	struct FStats
	{
		int Shown = 0;          // messages put on the card
		int CutIn = 0;          // times danger cut in over another message
		int DroppedStale = 0;   // waited StaleSeconds and went unshown
		int DroppedFull = 0;    // pushed out of a full line (the least urgent, oldest)
		int Sorted = 0;         // warnings that ended with the sorted tick
		int Recalled = 0;       // brought back by the last-tip key
	};

	class FQueue
	{
	public:
		static constexpr double MinSeconds = 8.0;
		static constexpr double BaseSeconds = 4.0;
		static constexpr double PerWordSeconds = 0.4;
		static constexpr double LiveSettleSeconds = 1.5;
		static constexpr double LiveClearSeconds = 0.75;
		static constexpr double SortedSeconds = 1.5;
		static constexpr double LiveRestSeconds = 60.0;
		static constexpr double StaleSeconds = 30.0;
		static constexpr double FadeSeconds = 0.25;
		static constexpr int MaxWaiting = 4;

		/** Words in the text (runs of non-space characters). */
		SAILINGSIM_API static int Words(const std::string& Text);
		/** How long the message stays: BaseSeconds + PerWordSeconds a word of its head and body, at least MinSeconds. */
		SAILINGSIM_API static double HoldSeconds(const FMessage& M);

		/** An event or lesson message joins the line (or is ignored: the same key is on the card or already waiting). */
		SAILINGSIM_API void Push(const FMessage& M, double Now);
		/** The live conditions true now (every look; one missing from the list for LiveClearSeconds has ended). */
		SAILINGSIM_API void SetLive(const std::vector<FMessage>& Live, double Now);
		/** Advance to Now. Paused: nothing shows and the clock stops for every message (the card keeps its place). */
		SAILINGSIM_API void Update(double Now, bool bPaused = false);
		/** Everything goes, unseen (tips muted, turned off, a restart). */
		SAILINGSIM_API void Clear();
		/** The live conditions go without a sorted tick (tied up: the lines hold her, feedback #488). */
		SAILINGSIM_API void DropLive();
		/** Everything under MinLevel goes, unseen: the waiting line, the live lines and the card (capsized, feedback #38: no
		 *  praise or trim talk while she lies on her side; a danger still shows). A lesson step's line stays. */
		SAILINGSIM_API void DropBelow(int MinLevel);

		/** The last-tip key: the last message shown comes back on an empty card (timed as an event message). False if the
		 *  card is busy or nothing has been shown. */
		SAILINGSIM_API bool Recall(double Now);
		/** The last message put on the card (null before the first); the Why key reads it when the card is empty. */
		const FMessage* LastMessage() const { return bHasLast ? &Last : nullptr; }

		/** The message on the card (also while it fades out); null for none. */
		SAILINGSIM_API const FMessage* Shown() const;
		/** The card shows the sorted tick for its warning. */
		SAILINGSIM_API bool IsSorted() const;
		/** The card's opacity, 0..1, for the fades. */
		SAILINGSIM_API float Alpha(double Now) const;
		int NumWaiting() const { return static_cast<int>(Waiting.size()); }
		const FStats& GetStats() const { return Stats; }

	private:
		struct FWait { FMessage M; double Since = 0.0; bool bFront = false; };
		struct FLive { FMessage M; double Since = 0.0; double Seen = 0.0; };
		struct FRest { std::string Key; double Until = 0.0; };

		std::vector<FWait> Waiting;
		std::vector<FLive> Live;
		std::vector<FRest> Rested;
		FMessage Cur;
		bool bHas = false;
		double ShownAt = 0.0;
		double Hold = 0.0;
		bool bSorted = false;
		double SortedAt = 0.0;
		FMessage Out;
		FMessage Last;
		bool bHasLast = false;
		bool bLeaving = false;
		bool bOutSorted = false;
		double LeftAt = 0.0;
		double LastTime = -1.0;
		bool bStarted = false;
		bool bPausedNow = false;
		FStats Stats;

		const FLive* FindLive(const std::string& Key) const;
		bool IsRested(const std::string& Key, double Now) const;
		bool LiveReady(const FLive& L, double Now) const;
		/** The next message to show: -1 none; Waiting index, or Live index + Waiting.size(). */
		int BestCandidate(double Now, int MinLevel) const;
		void Show(int Candidate, double Now);
		void End(double Now);
	};
}
