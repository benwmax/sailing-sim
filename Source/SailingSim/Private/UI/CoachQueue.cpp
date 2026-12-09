#include "UI/CoachQueue.h"

#include <algorithm>

namespace SailCoach
{
	/** A live warning that steps aside for a waiting message rests this long, so the line moves on before it is back. */
	static constexpr double CoachYieldRestSeconds = 1.0;
	static bool CoachIsSpace(char C) { return C == ' ' || C == '\t' || C == '\n' || C == '\r'; }

	int FQueue::Words(const std::string& Text)
	{
		int Count = 0;
		bool bInWord = false;
		for (const char C : Text)
		{
			const bool bSpace = CoachIsSpace(C);
			if (!bSpace && !bInWord) ++Count;
			bInWord = !bSpace;
		}
		return Count;
	}

	double FQueue::HoldSeconds(const FMessage& M)
	{
		return std::max(MinSeconds, BaseSeconds + PerWordSeconds * static_cast<double>(Words(M.Head) + Words(M.Body)));
	}

	void FQueue::Push(const FMessage& M, double Now)
	{
		if (bHas && Cur.Key == M.Key) return;
		for (const FWait& W : Waiting) if (W.M.Key == M.Key) return;
		if (static_cast<int>(Waiting.size()) >= MaxWaiting)
		{
			// The line is full: the least urgent, oldest message goes (the new one, if it is less urgent than all of them).
			size_t Worst = 0;
			for (size_t I = 1; I < Waiting.size(); ++I)
			{
				const FWait& A = Waiting[I];
				const FWait& B = Waiting[Worst];
				if (A.M.Level < B.M.Level || (A.M.Level == B.M.Level && A.Since < B.Since)) Worst = I;
			}
			++Stats.DroppedFull;
			if (Waiting[Worst].M.Level > M.Level) return;
			Waiting.erase(Waiting.begin() + static_cast<std::ptrdiff_t>(Worst));
		}
		FWait W;
		W.M = M;
		W.Since = Now;
		Waiting.push_back(W);
	}

	void FQueue::SetLive(const std::vector<FMessage>& Conditions, double Now)
	{
		for (const FMessage& M : Conditions)
		{
			bool bFound = false;
			for (FLive& L : Live)
			{
				if (L.M.Key != M.Key) continue;
				L.M = M;
				L.Seen = Now;
				bFound = true;
				break;
			}
			if (!bFound)
			{
				FLive L;
				L.M = M;
				L.Since = Now;
				L.Seen = Now;
				Live.push_back(L);
			}
		}
	}

	const FQueue::FLive* FQueue::FindLive(const std::string& Key) const
	{
		for (const FLive& L : Live) if (L.M.Key == Key) return &L;
		return nullptr;
	}

	bool FQueue::IsRested(const std::string& Key, double Now) const
	{
		for (const FRest& R : Rested) if (R.Key == Key && Now < R.Until) return true;
		return false;
	}

	bool FQueue::LiveReady(const FLive& L, double Now) const
	{
		return Now - L.Seen <= LiveClearSeconds && Now - L.Since >= LiveSettleSeconds && !IsRested(L.M.Key, Now)
			&& !(bHas && Cur.Key == L.M.Key);
	}

	int FQueue::BestCandidate(double Now, int MinLevel) const
	{
		// The most urgent first; then a message cut short; then the one that has waited (or held) longest.
		int Best = -1, BestLevel = -1;
		bool bBestFront = false;
		double BestSince = 0.0;
		auto Better = [&](int Level, bool bFront, double Since)
		{
			if (Best < 0 || Level != BestLevel) return Best < 0 || Level > BestLevel;
			if (bFront != bBestFront) return bFront;
			return Since < BestSince;
		};
		for (size_t I = 0; I < Waiting.size(); ++I)
		{
			const FWait& W = Waiting[I];
			if (W.M.Level < MinLevel || !Better(W.M.Level, W.bFront, W.Since)) continue;
			Best = static_cast<int>(I); BestLevel = W.M.Level; bBestFront = W.bFront; BestSince = W.Since;
		}
		for (size_t I = 0; I < Live.size(); ++I)
		{
			const FLive& L = Live[I];
			if (L.M.Level < MinLevel || !LiveReady(L, Now) || !Better(L.M.Level, false, L.Since)) continue;
			Best = static_cast<int>(Waiting.size() + I); BestLevel = L.M.Level; bBestFront = false; BestSince = L.Since;
		}
		return Best;
	}

	void FQueue::Show(int Candidate, double Now)
	{
		const size_t C = static_cast<size_t>(Candidate);
		if (C < Waiting.size())
		{
			Cur = Waiting[C].M;
			Waiting.erase(Waiting.begin() + static_cast<std::ptrdiff_t>(C));
		}
		else Cur = Live[C - Waiting.size()].M;
		bHas = true;
		bSorted = false;
		bLeaving = false;
		ShownAt = Now;
		Hold = HoldSeconds(Cur);
		Last = Cur;
		bHasLast = true;
		++Stats.Shown;
	}

	bool FQueue::Recall(double Now)
	{
		if (bHas || !bHasLast) return false;
		Cur = Last;
		Cur.Source = ESource::Event;   // back for its reading time, not while a condition lasts
		bHas = true;
		bSorted = false;
		bLeaving = false;
		ShownAt = Now;
		Hold = HoldSeconds(Cur);
		++Stats.Recalled;
		return true;
	}

	void FQueue::End(double Now)
	{
		Out = Cur;
		bOutSorted = bSorted;
		bLeaving = true;
		LeftAt = Now;
		bHas = false;
		bSorted = false;
	}

	void FQueue::Update(double Now, bool bPaused)
	{
		if (bStarted && Now < LastTime - 0.5) Clear();   // the clock went back (a restart): start over
		const double Dt = bStarted ? std::max(0.0, Now - LastTime) : 0.0;
		bStarted = true;
		LastTime = Now;
		bPausedNow = bPaused;
		Rested.erase(std::remove_if(Rested.begin(), Rested.end(), [Now](const FRest& R) { return Now >= R.Until; }), Rested.end());
		if (bPaused)
		{
			// The clock stops for every message: the card, its sorted tick, a fade and the line's waits.
			ShownAt += Dt;
			SortedAt += Dt;
			LeftAt += Dt;
			for (FWait& W : Waiting) W.Since += Dt;
			return;
		}

		// The card's message: done?
		if (bHas)
		{
			if (Cur.Source == ESource::Live)
			{
				const FLive* L = FindLive(Cur.Key);
				const bool bGone = !L || Now - L->Seen > LiveClearSeconds;
				if (bSorted)
				{
					if (Now - SortedAt >= SortedSeconds) End(Now);
				}
				else if (bGone)
				{
					// Fixed: a warning ends with its sorted tick, a note just goes.
					if (Cur.Level >= 2) { bSorted = true; SortedAt = Now; ++Stats.Sorted; }
					else End(Now);
				}
				else if (Now - ShownAt >= Hold)
				{
					if (Cur.Level < 2)
					{
						// A note has had its say: it rests while it stays true.
						Rested.push_back({ Cur.Key, Now + LiveRestSeconds });
						End(Now);
					}
					else if (BestCandidate(Now, 0) >= 0)
					{
						// A warning stays while it is true, but steps aside for a message waiting its turn (and is back after).
						Rested.push_back({ Cur.Key, Now + CoachYieldRestSeconds });
						End(Now);
					}
				}
			}
			else if (Now - ShownAt >= Hold) End(Now);
		}

		// Danger cuts in; what it cut short goes back to the front of the line.
		if (bHas && Cur.Level < 3)
		{
			const int C = BestCandidate(Now, 3);
			if (C >= 0)
			{
				const FMessage CutShort = Cur;
				++Stats.CutIn;
				bHas = false;
				Show(C, Now);
				if (CutShort.Source != ESource::Live)
				{
					FWait W;
					W.M = CutShort;
					W.Since = Now;
					W.bFront = true;
					Waiting.insert(Waiting.begin(), W);
				}
			}
		}

		// The line: stale messages go; ended conditions go.
		const size_t Before = Waiting.size();
		Waiting.erase(std::remove_if(Waiting.begin(), Waiting.end(), [Now](const FWait& W) { return Now - W.Since > StaleSeconds; }), Waiting.end());
		Stats.DroppedStale += static_cast<int>(Before - Waiting.size());
		const std::string CurKey = bHas ? Cur.Key : std::string();
		Live.erase(std::remove_if(Live.begin(), Live.end(), [Now, &CurKey](const FLive& L)
			{ return Now - L.Seen > LiveClearSeconds && L.M.Key != CurKey; }), Live.end());

		// The next message, once the last one has faded (danger doesn't wait for the fade).
		if (!bHas)
		{
			if (bLeaving && Now - LeftAt >= FadeSeconds) bLeaving = false;
			const int C = BestCandidate(Now, bLeaving ? 3 : 0);
			if (C >= 0) Show(C, Now);
		}
	}

	void FQueue::Clear()
	{
		Waiting.clear();
		Live.clear();
		Rested.clear();
		bHas = bSorted = bLeaving = bOutSorted = false;
		bStarted = false;
	}

	void FQueue::DropLive()
	{
		Live.clear();
		if (bHas && Cur.Source == ESource::Live)
		{
			End(LastTime);
			bOutSorted = false;
		}
	}

	void FQueue::DropBelow(int MinLevel)
	{
		// A lesson step's line waits (it comes once, on the step change, and isn't praise or advice).
		Waiting.erase(std::remove_if(Waiting.begin(), Waiting.end(), [MinLevel](const FWait& W) { return W.M.Level < MinLevel && W.M.Source != ESource::Lesson; }), Waiting.end());
		Live.erase(std::remove_if(Live.begin(), Live.end(), [MinLevel](const FLive& L) { return L.M.Level < MinLevel; }), Live.end());
		if (bHas && Cur.Level < MinLevel && Cur.Source != ESource::Lesson)
		{
			End(LastTime);
			bOutSorted = false;
		}
	}

	const FMessage* FQueue::Shown() const
	{
		if (bPausedNow) return nullptr;
		if (bHas) return &Cur;
		if (bLeaving && LastTime - LeftAt < FadeSeconds) return &Out;
		return nullptr;
	}

	bool FQueue::IsSorted() const
	{
		return bHas ? bSorted : (bLeaving && bOutSorted);
	}

	float FQueue::Alpha(double Now) const
	{
		if (bPausedNow) return 0.f;
		double A = 0.0;
		if (bHas) A = (Now - ShownAt) / FadeSeconds;
		else if (bLeaving) A = 1.0 - (Now - LeftAt) / FadeSeconds;
		return static_cast<float>(std::min(1.0, std::max(0.0, A)));
	}
}
