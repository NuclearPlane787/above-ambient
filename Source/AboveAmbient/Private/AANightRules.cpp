#include "AANightRules.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	/** Clock hours closer to each other than this are the same: the clock adds up thousands of small steps. */
	constexpr double SameHours = 1.0e-7;
	constexpr double SameShare = 1.0e-9;
	/** The test still begins if the first step seen after 17:30 is this late at most. Later is the middle of the night. */
	constexpr double LatestBeginHours = 0.25;
	/** A step of the sim is a thousandth of an hour. A clock that moved on by more than this was set, and what lies between was not seen. */
	constexpr double LongestStepHours = AANight::SlotHours;
	/** A shorter stop between two blooms counts in the share of the night, but is not worth a word. */
	constexpr double ShortestGapHours = 1.0 / 60.0;
	/** The board tells of so many nights, and shows the strips of so many. */
	constexpr int32 NightsKept = 40;
	constexpr int32 StripsKept = 7;
	/** So many machines are named among what went wrong; the rest are counted. */
	constexpr int32 MachinesNamed = 3;

	double ClockTimeOf(double HoursSinceStart)
	{
		const double Time = FMath::Fmod(HoursSinceStart, 24.0);
		return Time < 0.0 ? Time + 24.0 : Time;
	}

	/** The latest 17:30 that is not after this time. Both since the start. */
	double LatestEvening(double HoursSinceStart)
	{
		return AANight::FromHour + 24.0 * FMath::FloorToDouble((HoursSinceStart - AANight::FromHour + SameHours) / 24.0);
	}

	/** What held a gap up the longest, or empty if nobody could tell. */
	FText ReasonOfGap(const FAANightGap& Gap)
	{
		const FAANightGap::FReason* Longest = nullptr;
		for (const FAANightGap::FReason& Reason : Gap.Reasons)
		{
			if (Reason.Why != EAANoIron::NotSaid && (Longest == nullptr || Reason.Hours > Longest->Hours + SameHours))
			{
				Longest = &Reason;
			}
		}
		if (Longest == nullptr)
		{
			return FText::GetEmpty();
		}
		const FText Who = Longest->Bloomery.IsEmpty() ? NSLOCTEXT("AboveAmbient", "Night_TheBloomery", "the bloomery") : FText::FromString(Longest->Bloomery);
		switch (Longest->Why)
		{
		case EAANoIron::NoBloomery: return NSLOCTEXT("AboveAmbient", "Night_NoBloomery", "no bloomery was set up");
		case EAANoIron::SwitchedOff: return FText::Format(NSLOCTEXT("AboveAmbient", "Night_SwitchedOff", "{0} was switched off"), Who);
		case EAANoIron::NothingToMake: return FText::Format(NSLOCTEXT("AboveAmbient", "Night_NothingToMake", "{0} had nothing set to make"), Who);
		case EAANoIron::NoStore: return FText::Format(NSLOCTEXT("AboveAmbient", "Night_NoStore", "{0} had no store within 40 m"), Who);
		case EAANoIron::NoGoods:
			return Longest->Item.IsNone()
				? FText::Format(NSLOCTEXT("AboveAmbient", "Night_WaitedForGoods", "{0} waited for goods"), Who)
				: FText::Format(NSLOCTEXT("AboveAmbient", "Night_NoGoods", "{0} had no {1}"), Who, AAGoods::ItemName(Longest->Item, /*bMany*/ true));
		case EAANoIron::HeatingUp: return FText::Format(NSLOCTEXT("AboveAmbient", "Night_HeatingUp", "{0} was heating up"), Who);
		default: return FText::GetEmpty();
		}
	}

	/** "No iron from 22:10 to 23:40: the bloomery had no charcoal. One shorter gap besides." OutHours: when it began, since the start. */
	FText LineAboutIron(const FAANightResult& Night, double& OutHours)
	{
		const FAANightGap* Longest = nullptr;
		for (const FAANightGap& Gap : Night.Gaps)
		{
			if (Longest == nullptr || Gap.Length() > Longest->Length() + SameHours)
			{
				Longest = &Gap;
			}
		}
		if (Longest == nullptr)
		{
			OutHours = TNumericLimits<double>::Max();
			return FText::Format(NSLOCTEXT("AboveAmbient", "Night_IronForShare", "Iron for only {0} of the night, with many short stops."), AANight::PercentText(Night.IronShare));
		}
		OutHours = Longest->From;
		const FText Reason = ReasonOfGap(*Longest);
		if (Night.bOver && Night.IronShare <= 0.0)
		{
			return Reason.IsEmpty()
				? NSLOCTEXT("AboveAmbient", "Night_NoIronAtAll", "No iron all night.")
				: FText::Format(NSLOCTEXT("AboveAmbient", "Night_NoIronAtAllBecause", "No iron all night: {0}."), Reason);
		}
		const FText GapFrom = AANight::ClockText(Longest->From);
		const FText GapTo = AANight::ClockText(Longest->To);
		const FText Line = Reason.IsEmpty()
			? FText::Format(NSLOCTEXT("AboveAmbient", "Night_NoIron", "No iron from {0} to {1}."), GapFrom, GapTo)
			: FText::Format(NSLOCTEXT("AboveAmbient", "Night_NoIronBecause", "No iron from {0} to {1}: {2}."), GapFrom, GapTo, Reason);
		const int32 Others = Night.Gaps.Num() - 1;
		if (Others <= 0)
		{
			return Line;
		}
		return FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Line, Others == 1
			? NSLOCTEXT("AboveAmbient", "Night_OneMoreGap", "One shorter gap besides.")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Night_MoreGaps", "{0} shorter gaps besides."), FText::AsNumber(Others)));
	}

	/** "Press: stood still at 03:12, too cold at -20 °C. Slow from 01:50." */
	FText LineAboutMachine(const FAANightStrip& Strip)
	{
		const FText When = AANight::ClockText(Strip.LowestHours);
		const FText Why = FText::Format(Strip.bCold
			? NSLOCTEXT("AboveAmbient", "Night_TooColdAt", "too cold at {0}")
			: NSLOCTEXT("AboveAmbient", "Night_TooHotAt", "too hot at {0}"), AANight::CelsiusText(Strip.LowestCelsius));
		const FText Line = Strip.LowestSpeed <= 0.0
			? FText::Format(NSLOCTEXT("AboveAmbient", "Night_StoodStill", "{0}: stood still at {1}, {2}."), Strip.Name, When, Why)
			: FText::Format(NSLOCTEXT("AboveAmbient", "Night_DownTo", "{0}: down to {1} at {2}, {3}."), Strip.Name, AANight::PercentText(Strip.LowestSpeed), When, Why);
		// At its lowest in the very first slot in which it was slow: once is enough.
		if (AANight::HoursIntoNight(Strip.LowestHours) - AANight::HoursIntoNight(Strip.SlowFromHours) < AANight::SlotHours)
		{
			return Line;
		}
		return FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Line,
			FText::Format(NSLOCTEXT("AboveAmbient", "Night_SlowFrom", "Slow from {0}."), AANight::ClockText(Strip.SlowFromHours)));
	}

	FText LineAboutFrames(int32 Frames)
	{
		// The test asks for three: there are only these.
		static_assert(AANight::LeastFrames == 3, "These lines say three");
		return Frames <= 0 ? NSLOCTEXT("AboveAmbient", "Night_NoFrame", "Not one frame of three.")
			: Frames == 1 ? NSLOCTEXT("AboveAmbient", "Night_OneFrame", "One frame of three.")
			: NSLOCTEXT("AboveAmbient", "Night_TwoFrames", "Two frames of three.");
	}

	/** The three things in a few words. The exact numbers are on the notice board. */
	FText AskedInShort()
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Night_InShort", "iron without a break, {0} frames, no working machine below {1} speed"),
			FText::AsNumber(AANight::LeastFrames), AANight::PercentText(AANight::LeastSpeed));
	}

	// ---- Saving ----

	/** In the runs of a saved strip: added to the speed in percent where the heat slowed the machine. */
	constexpr int32 HotCode = 200;

	/** Reads a number within limits; false if it is missing, no number, or outside them. */
	bool ReadNightNumber(const FJsonObject& Saved, const TCHAR* Field, double Min, double Max, double& Out)
	{
		return Saved.TryGetNumberField(Field, Out) && FMath::IsFinite(Out) && Out >= Min && Out <= Max;
	}

	bool ReadNightWhole(const FJsonObject& Saved, const TCHAR* Field, double Min, double Max, int32& Out)
	{
		double Value = 0.0;
		if (!ReadNightNumber(Saved, Field, Min, Max, Value) || FMath::FloorToDouble(Value) != Value)
		{
			return false;
		}
		Out = static_cast<int32>(Value);
		return true;
	}

	/** Reads a yes or no. The engine takes any text for one, too. */
	bool ReadNightFlag(const FJsonObject& Saved, const TCHAR* Field, bool& Out)
	{
		return Saved.HasTypedField<EJson::Boolean>(Field) && Saved.TryGetBoolField(Field, Out);
	}

	TSharedRef<FJsonObject> SaveStrip(const FAANightStrip& Strip)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetNumberField(TEXT("piece"), Strip.PieceId);
		Out->SetStringField(TEXT("name"), Strip.Name.ToString());
		Out->SetNumberField(TEXT("first"), Strip.FirstSlot);
		// The slots as runs, value and count by turns: most of a night is the same for long stretches.
		TArray<TSharedPtr<FJsonValue>> Runs;
		auto CodeOf = [&Strip](int32 Slot) { return FMath::RoundToInt32(Strip.Speed[Slot] * 100.0f) + (Strip.Hot[Slot] ? HotCode : 0); };
		for (int32 Slot = 0; Slot < Strip.Speed.Num();)
		{
			const int32 Code = Strip.Speed[Slot] < 0.0f ? -1 : CodeOf(Slot);
			int32 Next = Slot + 1;
			while (Next < Strip.Speed.Num() && (Strip.Speed[Next] < 0.0f ? -1 : CodeOf(Next)) == Code)
			{
				++Next;
			}
			Runs.Add(MakeShared<FJsonValueNumber>(Code));
			Runs.Add(MakeShared<FJsonValueNumber>(Next - Slot));
			Slot = Next;
		}
		Out->SetArrayField(TEXT("speed"), Runs);
		if (Strip.GoneHours >= 0.0)
		{
			Out->SetNumberField(TEXT("gone"), Strip.GoneHours);
		}
		if (Strip.bWorked)
		{
			Out->SetNumberField(TEXT("low"), Strip.LowestSpeed);
			Out->SetNumberField(TEXT("low_at"), Strip.LowestHours);
			Out->SetNumberField(TEXT("low_felt"), Strip.LowestCelsius);
			Out->SetBoolField(TEXT("low_cold"), Strip.bCold);
		}
		if (Strip.bWasSlow)
		{
			Out->SetNumberField(TEXT("slow_from"), Strip.SlowFromHours);
		}
		if (Strip.Now.Work > 0.0)
		{
			TArray<TSharedPtr<FJsonValue>> Now;
			for (const double Sum : { Strip.Now.Work, Strip.Now.ColdLost, Strip.Now.HotLost, Strip.Now.ColdFelt, Strip.Now.HotFelt })
			{
				Now.Add(MakeShared<FJsonValueNumber>(Sum));
			}
			Out->SetArrayField(TEXT("now"), Now);
		}
		return Out;
	}

	/** Reads the slot under way. A strip without one had nothing to do in it, or was saved before slots were added up. */
	bool LoadSum(const FJsonObject& Saved, FAANightStrip::FSum& Out)
	{
		if (!Saved.HasField(TEXT("now")))
		{
			return true;
		}
		const TArray<TSharedPtr<FJsonValue>>* Now = nullptr;
		if (!Saved.TryGetArrayField(TEXT("now"), Now) || Now == nullptr || Now->Num() != 5)
		{
			return false;
		}
		int32 Index = 0;
		for (double* Sum : { &Out.Work, &Out.ColdLost, &Out.HotLost, &Out.ColdFelt, &Out.HotFelt })
		{
			if (!(*Now)[Index].IsValid() || !(*Now)[Index]->TryGetNumber(*Sum) || !FMath::IsFinite(*Sum))
			{
				return false;
			}
			++Index;
		}
		// No slot is longer than a slot, and nothing loses more than all of its speed.
		return Out.Work > 0.0 && Out.Work <= AANight::SlotHours * 1.01 && Out.ColdLost >= 0.0 && Out.HotLost >= 0.0 && Out.ColdLost + Out.HotLost <= Out.Work * 1.000001
			&& FMath::Abs(Out.ColdFelt) <= Out.ColdLost * 1.0e6 && FMath::Abs(Out.HotFelt) <= Out.HotLost * 1.0e6;
	}

	bool LoadStrip(const FJsonObject& Saved, FAANightStrip& Out)
	{
		FString Name;
		const TArray<TSharedPtr<FJsonValue>>* Runs = nullptr;
		if (!ReadNightWhole(Saved, TEXT("piece"), 0.0, MAX_int32, Out.PieceId) || !Saved.TryGetStringField(TEXT("name"), Name)
			|| !ReadNightWhole(Saved, TEXT("first"), 0.0, AANight::Slots, Out.FirstSlot)
			|| !Saved.TryGetArrayField(TEXT("speed"), Runs) || Runs == nullptr || Runs->Num() % 2 != 0)
		{
			return false;
		}
		Out.Name = FText::FromString(Name);
		for (int32 Index = 0; Index < Runs->Num(); Index += 2)
		{
			double Code = 0.0;
			double Count = 0.0;
			if (!(*Runs)[Index].IsValid() || !(*Runs)[Index]->TryGetNumber(Code) || !(*Runs)[Index + 1].IsValid() || !(*Runs)[Index + 1]->TryGetNumber(Count)
				|| !(Count >= 1.0 && Count <= AANight::Slots) || FMath::FloorToDouble(Count) != Count || FMath::FloorToDouble(Code) != Code
				|| !(Code == -1.0 || (Code >= 0.0 && Code <= 100.0) || (Code >= HotCode && Code <= HotCode + 100.0))
				|| Out.Speed.Num() + static_cast<int32>(Count) > AANight::Slots)
			{
				return false;
			}
			const bool bHot = Code >= HotCode;
			const float Speed = Code < 0.0 ? -1.0f : static_cast<float>(bHot ? Code - HotCode : Code) / 100.0f;
			for (int32 Slot = 0; Slot < static_cast<int32>(Count); ++Slot)
			{
				Out.Speed.Add(Speed);
				Out.Hot.Add(bHot);
			}
		}
		if (Saved.HasField(TEXT("gone")) && !ReadNightNumber(Saved, TEXT("gone"), 0.0, 24.0, Out.GoneHours))
		{
			return false;
		}
		Out.bWorked = Saved.HasField(TEXT("low"));
		if (Out.bWorked && (!ReadNightNumber(Saved, TEXT("low"), 0.0, 1.0, Out.LowestSpeed) || !ReadNightNumber(Saved, TEXT("low_at"), 0.0, 24.0, Out.LowestHours)
			|| !ReadNightNumber(Saved, TEXT("low_felt"), -300.0, 1.0e6, Out.LowestCelsius) || !ReadNightFlag(Saved, TEXT("low_cold"), Out.bCold)))
		{
			return false;
		}
		Out.bWasSlow = Saved.HasField(TEXT("slow_from"));
		return (!Out.bWasSlow || (Out.bWorked && ReadNightNumber(Saved, TEXT("slow_from"), 0.0, 24.0, Out.SlowFromHours))) && LoadSum(Saved, Out.Now);
	}

	TSharedRef<FJsonObject> SaveGap(const FAANightGap& Gap)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetNumberField(TEXT("from"), Gap.From);
		Out->SetNumberField(TEXT("to"), Gap.To);
		TArray<TSharedPtr<FJsonValue>> Reasons;
		for (const FAANightGap::FReason& Reason : Gap.Reasons)
		{
			const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
			Entry->SetNumberField(TEXT("why"), static_cast<int32>(Reason.Why));
			Entry->SetStringField(TEXT("item"), Reason.Item.IsNone() ? FString() : Reason.Item.ToString());
			Entry->SetStringField(TEXT("who"), Reason.Bloomery);
			Entry->SetNumberField(TEXT("hours"), Reason.Hours);
			Reasons.Add(MakeShared<FJsonValueObject>(Entry));
		}
		Out->SetArrayField(TEXT("why"), Reasons);
		return Out;
	}

	bool LoadGap(const FJsonObject& Saved, FAANightGap& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Reasons = nullptr;
		if (!ReadNightNumber(Saved, TEXT("from"), 0.0, 1.0e9, Out.From) || !ReadNightNumber(Saved, TEXT("to"), Out.From, Out.From + 24.0, Out.To)
			|| !Saved.TryGetArrayField(TEXT("why"), Reasons) || Reasons == nullptr)
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Reasons)
		{
			const TSharedPtr<FJsonObject>* Entry = nullptr;
			FAANightGap::FReason Reason;
			int32 Why = 0;
			FString Item;
			if (!Value.IsValid() || !Value->TryGetObject(Entry) || Entry == nullptr || !Entry->IsValid()
				|| !ReadNightWhole(**Entry, TEXT("why"), 0.0, static_cast<double>(EAANoIron::Count) - 1.0, Why) || !(*Entry)->TryGetStringField(TEXT("item"), Item)
				|| !(*Entry)->TryGetStringField(TEXT("who"), Reason.Bloomery) || !ReadNightNumber(**Entry, TEXT("hours"), 0.0, 24.0, Reason.Hours))
			{
				return false;
			}
			Reason.Why = static_cast<EAANoIron>(Why);
			// Only names the game knows: a name made from the file's text would stay in memory for good.
			for (const FName Known : AAGoods::AllItems())
			{
				if (Item == Known.ToString())
				{
					Reason.Item = Known;
				}
			}
			Out.Reasons.Add(Reason);
		}
		return true;
	}

	TSharedRef<FJsonObject> SaveNight(const FAANightResult& Night)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetNumberField(TEXT("day"), Night.Day);
		Out->SetBoolField(TEXT("passed"), Night.bPassed);
		Out->SetNumberField(TEXT("iron_share"), Night.IronShare);
		Out->SetNumberField(TEXT("frames"), Night.Frames);
		Out->SetNumberField(TEXT("slowest"), Night.SlowestSpeed);
		Out->SetBoolField(TEXT("worked"), Night.bWorked);
		Out->SetNumberField(TEXT("so_far"), Night.SoFarHours);
		TArray<TSharedPtr<FJsonValue>> Strips;
		for (const FAANightStrip& Strip : Night.Strips)
		{
			Strips.Add(MakeShared<FJsonValueObject>(SaveStrip(Strip)));
		}
		Out->SetArrayField(TEXT("strips"), Strips);
		TArray<TSharedPtr<FJsonValue>> Gaps;
		for (const FAANightGap& Gap : Night.Gaps)
		{
			Gaps.Add(MakeShared<FJsonValueObject>(SaveGap(Gap)));
		}
		Out->SetArrayField(TEXT("gaps"), Gaps);
		TArray<TSharedPtr<FJsonValue>> Lines;
		for (const FText& Line : Night.Lines)
		{
			Lines.Add(MakeShared<FJsonValueString>(Line.ToString()));
		}
		Out->SetArrayField(TEXT("lines"), Lines);
		return Out;
	}

	/** Reads a list of objects with a function for one of them; false if the list is missing, too long or one entry is damaged. */
	template <typename TItem, typename TLoad>
	bool LoadNightList(const FJsonObject& Saved, const TCHAR* Field, int32 Most, TArray<TItem>& Out, TLoad&& LoadOne)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Saved.TryGetArrayField(Field, Values) || Values == nullptr || Values->Num() > Most)
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			TItem Item;
			if (!Value.IsValid() || !Value->TryGetObject(Object) || Object == nullptr || !Object->IsValid() || !LoadOne(**Object, Item))
			{
				return false;
			}
			Out.Add(MoveTemp(Item));
		}
		return true;
	}

	bool LoadNight(const FJsonObject& Saved, FAANightResult& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
		if (!ReadNightWhole(Saved, TEXT("day"), 1.0, 1.0e8, Out.Day) || !ReadNightFlag(Saved, TEXT("passed"), Out.bPassed)
			|| !ReadNightNumber(Saved, TEXT("iron_share"), 0.0, 1.0, Out.IronShare) || !ReadNightWhole(Saved, TEXT("frames"), 0.0, 1.0e9, Out.Frames)
			|| !ReadNightNumber(Saved, TEXT("slowest"), 0.0, 1.0, Out.SlowestSpeed) || !ReadNightNumber(Saved, TEXT("so_far"), 0.0, AANight::LengthHours + SameHours, Out.SoFarHours)
			|| !LoadNightList(Saved, TEXT("strips"), 10000, Out.Strips, &LoadStrip) || !LoadNightList(Saved, TEXT("gaps"), 10000, Out.Gaps, &LoadGap)
			|| !Saved.TryGetArrayField(TEXT("lines"), Lines) || Lines == nullptr || Lines->Num() > 100)
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Lines)
		{
			FString Line;
			if (!Value.IsValid() || !Value->TryGetString(Line))
			{
				return false;
			}
			Out.Lines.Add(FText::FromString(Line));
		}
		// Older saves don't say whether a machine had work. One had where iron or a frame was made, or one was slow.
		Out.bWorked = Out.IronShare > 0.0 || Out.Frames > 0 || Out.SlowestSpeed < 1.0 || Out.FindSlowest() != nullptr;
		return !Saved.HasField(TEXT("worked")) || ReadNightFlag(Saved, TEXT("worked"), Out.bWorked);
	}
}

// ---------------------------------------------------------------------------------------------
// Words
// ---------------------------------------------------------------------------------------------

double AANight::HoursIntoNight(double ClockTime)
{
	return ClockTimeOf(ClockTime - FromHour + 24.0);
}

FText AANight::ClockText(double Hours)
{
	// Down to the minute, as the clock on the screen does, so that the board names the minute one saw there.
	const int32 Minutes = FMath::Clamp(FMath::FloorToInt32(ClockTimeOf(Hours) * 60.0 + 1.0e-5), 0, 24 * 60) % (24 * 60);
	return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60));
}

FText AANight::PercentText(double Share)
{
	const int32 Percent = FMath::FloorToInt32(FMath::Clamp(Share, 0.0, 1.0) * 100.0 + 1.0e-6);
	return FText::Format(NSLOCTEXT("AboveAmbient", "Percent", "{0} %"), FText::AsNumber(Percent));
}

FText AANight::CelsiusText(double Celsius)
{
	return FText::Format(NSLOCTEXT("AboveAmbient", "Celsius", "{0} \u00B0C"), FText::AsNumber(FMath::RoundToInt32(Celsius)));
}

TArray<FText> AANight::WhatIsAsked()
{
	return {
		FText::Format(NSLOCTEXT("AboveAmbient", "Night_Asked", "Every night is a test, from {0} to {1}. It asks for three things."), ClockText(FromHour), ClockText(ToHour)),
		FText::Format(NSLOCTEXT("AboveAmbient", "Night_AskedIron", "Iron all night: a bloomery makes some for at least {0} of the time."), PercentText(IronShare)),
		FText::Format(NSLOCTEXT("AboveAmbient", "Night_AskedFrames", "{0} frames, finished during the night."), FText::AsNumber(LeastFrames)),
		FText::Format(NSLOCTEXT("AboveAmbient", "Night_AskedSpeed", "No machine with work to do falls below {0} of its speed."), PercentText(LeastSpeed)),
	};
}

FText AANight::AnnouncementText()
{
	return FText::Format(NSLOCTEXT("AboveAmbient", "Night_Announced", "Tonight from {0} to {1} the survey tests the workshop: {2}. The notice board in the hut, on the right as you come in, keeps count."),
		ClockText(FromHour), ClockText(ToHour), AskedInShort());
}

FText AANight::FirstBeginsText()
{
	return FText::Format(NSLOCTEXT("AboveAmbient", "Night_FirstBegins", "The night's test has begun. It goes on until {0}: {1}."), ClockText(ToHour), AskedInShort());
}

FText AANight::FramesText()
{
	return FText::Format(NSLOCTEXT("AboveAmbient", "Night_HasItsFrames", "{0} frames: what the night asks for."), FText::AsNumber(LeastFrames));
}

FText AANight::VerdictInShort(const FAANightResult& Night)
{
	return FText::Format(Night.bPassed ? NSLOCTEXT("AboveAmbient", "Night_Passed", "Night {0} passed.") : NSLOCTEXT("AboveAmbient", "Night_Failed", "Night {0} not passed."),
		FText::AsNumber(Night.Day));
}

FText AANight::VerdictText(const FAANightResult& Night, bool bFirstToPass)
{
	const FText Verdict = FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), VerdictInShort(Night), Night.Lines.Num() > 0 ? Night.Lines[0] : FText::GetEmpty());
	return Night.bPassed && bFirstToPass
		? FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Verdict, NSLOCTEXT("AboveAmbient", "Night_EraPassed", "That was the survey's test. The nights go on."))
		: Verdict;
}

FAANightMachineSample AANight::LookAt(const FAAMachineView& View)
{
	FAANightMachineSample Sample;
	Sample.PieceId = View.PieceId;
	Sample.FeltCelsius = View.FeltCelsius;
	const bool bStopped = View.Work == EAAWork::TooCold || View.Work == EAAWork::TooHot;
	// A machine without goods, fuel, a store or a recipe, or one that is switched off, isn't judged: it has
	// a gap in its strip there, whatever the temperature. As in the mockup. A stove has no batches: its
	// work is to burn.
	Sample.bHasWork = View.bOn && (View.bHasWork || View.Type == EAAPieceType::Stove)
		&& (bStopped || View.Work == EAAWork::Working || View.Work == EAAWork::HeatingUp);
	if (View.bHasLimits)
	{
		Sample.Speed = bStopped ? 0.0 : FMath::IsFinite(View.Speed) ? FMath::Clamp(View.Speed, 0.0, 1.0) : 0.0;
		Sample.bCold = View.Work == EAAWork::TooCold
			|| (View.Work != EAAWork::TooHot && View.FeltCelsius < (View.SlowColdCelsius + View.SlowHotCelsius) * 0.5);
	}
	return Sample;
}

EAANoIron AANight::WhyNoIron(const FAAMachineView& Bloomery, FName& OutMissing)
{
	OutMissing = NAME_None;
	switch (Bloomery.Work)
	{
	case EAAWork::Off: return EAANoIron::SwitchedOff;
	case EAAWork::NoRecipe: return EAANoIron::NothingToMake;
	case EAAWork::NoStore: return EAANoIron::NoStore;
	case EAAWork::NoFuel:
		OutMissing = TEXT("charcoal");  // the only thing a bloomery burns
		return EAANoIron::NoGoods;
	case EAAWork::WaitingForGoods:
		if (Bloomery.Missing.IsEmpty())
		{
			return EAANoIron::NotSaid;
		}
		OutMissing = Bloomery.Missing.Lines[0].Item;
		return EAANoIron::NoGoods;
	case EAAWork::HeatingUp: return EAANoIron::HeatingUp;
	default: return EAANoIron::NotSaid;
	}
}

// ---------------------------------------------------------------------------------------------
// The verdict
// ---------------------------------------------------------------------------------------------

const FAANightStrip* FAANightResult::FindSlowest() const
{
	const FAANightStrip* Slowest = nullptr;
	for (const FAANightStrip& Strip : Strips)
	{
		if (Strip.bWorked && (Slowest == nullptr || Strip.LowestSpeed < Slowest->LowestSpeed))
		{
			Slowest = &Strip;
		}
	}
	return Slowest;
}

bool FAANightResult::HasLostIron() const
{
	return SoFarHours * (1.0 - IronShare) > AANight::LengthHours * (1.0 - AANight::IronShare) + SameHours;
}

bool FAANightResult::IsLost() const
{
	return HasLostIron() || Strips.ContainsByPredicate([](const FAANightStrip& Strip) { return Strip.bWasSlow; });
}

namespace
{
	/** What went wrong, in the order in which it began: the iron, and each machine that was too slow. */
	TArray<FText> LinesAboutWhatWentWrong(const FAANightResult& Night, bool bIron)
	{
		struct FNote
		{
			double Hours = 0.0;  // into the night
			FText Text;
		};
		TArray<FNote> Notes;
		if (!bIron)
		{
			double GapFrom = 0.0;
			const FText Line = LineAboutIron(Night, GapFrom);
			Notes.Add({ GapFrom >= TNumericLimits<double>::Max() ? AANight::LengthHours : AANight::HoursIntoNight(ClockTimeOf(GapFrom)), Line });
		}
		TArray<const FAANightStrip*> Slow;
		for (const FAANightStrip& Strip : Night.Strips)
		{
			if (Strip.bWasSlow)
			{
				Slow.Add(&Strip);
			}
		}
		Slow.StableSort([](const FAANightStrip& A, const FAANightStrip& B) { return AANight::HoursIntoNight(A.SlowFromHours) < AANight::HoursIntoNight(B.SlowFromHours) - SameHours; });
		for (int32 Index = 0; Index < FMath::Min(Slow.Num(), MachinesNamed); ++Index)
		{
			Notes.Add({ AANight::HoursIntoNight(Slow[Index]->SlowFromHours), LineAboutMachine(*Slow[Index]) });
		}
		Notes.StableSort([](const FNote& A, const FNote& B) { return A.Hours < B.Hours - SameHours; });
		TArray<FText> Lines;
		for (const FNote& Note : Notes)
		{
			Lines.Add(Note.Text);
		}
		const int32 NotNamed = Slow.Num() - MachinesNamed;
		if (NotNamed > 0)
		{
			Lines.Add(FText::Format(NotNamed == 1
				? NSLOCTEXT("AboveAmbient", "Night_OneMoreSlow", "One more machine fell below {1}.")
				: NSLOCTEXT("AboveAmbient", "Night_MoreSlow", "{0} more machines fell below {1}."), FText::AsNumber(NotNamed), AANight::PercentText(AANight::LeastSpeed)));
		}
		return Lines;
	}
}

TArray<FText> AANight::WhatWentWrong(const FAANightResult& Tonight)
{
	return Tonight.IsLost() ? LinesAboutWhatWentWrong(Tonight, !Tonight.HasLostIron()) : TArray<FText>();
}

FText AANight::LostText(const FAANightResult& Tonight)
{
	FText Line;
	FText Limit;
	if (Tonight.HasLostIron())
	{
		double NotUsed = 0.0;
		Line = LineAboutIron(Tonight, NotUsed);
		Limit = FText::Format(NSLOCTEXT("AboveAmbient", "Night_LostIron", "That is more than {0} of the night"), PercentText(1.0 - IronShare));
	}
	else if (const FAANightStrip* Slowest = Tonight.FindSlowest())
	{
		Line = LineAboutMachine(*Slowest);
		Limit = FText::Format(NSLOCTEXT("AboveAmbient", "Night_LostSpeed", "That is below {0}"), PercentText(LeastSpeed));
	}
	return FText::Format(NSLOCTEXT("AboveAmbient", "Night_Lost", "{0} {1}: tonight's test can't be passed any more. The night goes on until {2}."), Line, Limit, ClockText(ToHour));
}

void AANight::Judge(FAANightResult& Night)
{
	const bool bIron = Night.IronShare >= AANight::IronShare - SameShare;
	const bool bFrames = Night.Frames >= AANight::LeastFrames;
	Night.Lines.Reset();
	Night.bPassed = bIron && bFrames && !Night.Strips.ContainsByPredicate([](const FAANightStrip& Strip) { return Strip.bWasSlow; });
	if (Night.bPassed)
	{
		// All three things that were asked for. "All night" only beside a share that reads 100 %.
		const FText Frames = FText::AsNumber(Night.Frames);
		Night.Lines.Add(PercentText(Night.IronShare).EqualTo(PercentText(1.0))
			? FText::Format(NSLOCTEXT("AboveAmbient", "Night_AllWell", "Iron all night, {1} frames, and no machine below {0}."), PercentText(LeastSpeed), Frames)
			: FText::Format(NSLOCTEXT("AboveAmbient", "Night_AllWellNearly", "Iron for {0} of the night, {2} frames, and no machine below {1}."), PercentText(Night.IronShare), PercentText(LeastSpeed), Frames));
		return;
	}

	Night.Lines = LinesAboutWhatWentWrong(Night, bIron);
	if (!bFrames)
	{
		Night.Lines.Add(LineAboutFrames(Night.Frames));
	}
}

// ---------------------------------------------------------------------------------------------
// The nights
// ---------------------------------------------------------------------------------------------

bool FAANightBook::LooksAtMachines(double HoursSinceStart)
{
	// A little more than the night itself: the step that ends just after 07:30 still belongs to it.
	const double Time = ClockTimeOf(HoursSinceStart);
	return Time >= AANight::FromHour - LongestStepHours || Time <= AANight::ToHour + LongestStepHours;
}

FAANightBook::EEvent FAANightBook::Step(const FAANightSample& Sample)
{
	const double Now = Sample.Hours;
	if (!FMath::IsFinite(Now) || Now < 0.0)
	{
		return EEvent::None;
	}
	double Before = LastHours;
	LastHours = Now;
	if (Before >= 0.0 && Now < Before - SameHours)
	{
		// The clock was set back, which only tools and tests do: the night under way can't be judged any more.
		bOn = false;
		Before = -1.0;
	}

	EEvent Event = EEvent::None;
	if (!bOn)
	{
		const double Evening = LatestEvening(Now);
		if (Now - Evening > LatestBeginHours)
		{
			return EEvent::None;  // day, or a game that began in the middle of the night
		}
		Begin(Evening, Sample.Frames);
		Event = EEvent::Began;
	}

	const double To = From + AANight::LengthHours;
	const double Until = FMath::Min(Now, To);
	const double Since = FMath::Max3(Before, From, Until - LongestStepHours);
	const bool bSlotEnded = Until - Since > SameHours && Add(Sample, Since, Until);
	if (bSlotEnded && Event == EEvent::None && !Tonight.bLost && Tonight.IsLost())
	{
		Tonight.bLost = true;
		Event = EEvent::Lost;
	}
	if (Now >= To - SameHours)
	{
		End();
		Event = EEvent::Ended;
	}
	return Event;
}

void FAANightBook::Begin(double Evening, double FramesMade)
{
	bOn = true;
	Tonight = FAANightResult();
	Tonight.Day = AANight::DayOf(Evening);
	From = Evening;
	IronHours = 0.0;
	FramesBefore = FramesMade;
	SlotNow = 0;
}

bool FAANightBook::Add(const FAANightSample& Sample, double Start, double End)
{
	// A step belongs to the slot in which it began.
	const int32 Slot = FMath::Clamp(FMath::FloorToInt32((Start - From) / AANight::SlotHours + 1.0e-5), 0, AANight::Slots - 1);
	bool bSlotEnded = false;
	if (Slot > SlotNow)
	{
		EndSlot();
		bSlotEnded = true;
		SlotNow = Slot;
	}

	Tonight.SoFarHours = End - From;
	if (Sample.bIron)
	{
		IronHours += End - Start;
		if (Tonight.Gaps.Num() > 0 && Tonight.Gaps.Last().To >= Start - SameHours && Tonight.Gaps.Last().Length() < ShortestGapHours)
		{
			Tonight.Gaps.Pop();
		}
	}
	else
	{
		AddMissingIron(Sample, Start, End);
	}
	Tonight.IronShare = FMath::Clamp(IronHours / Tonight.SoFarHours, 0.0, 1.0);
	Tonight.Frames = FMath::Max(0, FMath::FloorToInt32(Sample.Frames - FramesBefore + AAGoods::Tolerance));

	TArray<bool, TInlineAllocator<64>> Stands;
	Stands.Init(false, Tonight.Strips.Num());
	int32 Next = 0;
	for (const FAANightMachineSample& Machine : Sample.Machines)
	{
		// Strips and samples are both in the order the machines came, so it is nearly always the next one.
		int32 Index = Next;
		if (!Tonight.Strips.IsValidIndex(Index) || Tonight.Strips[Index].PieceId != Machine.PieceId)
		{
			Index = Tonight.Strips.IndexOfByPredicate([&Machine](const FAANightStrip& Strip) { return Strip.PieceId == Machine.PieceId; });
		}
		if (Index == INDEX_NONE)
		{
			Index = Tonight.Strips.AddDefaulted();
			Tonight.Strips[Index].PieceId = Machine.PieceId;
			Tonight.Strips[Index].Name = Machine.Name;
			Tonight.Strips[Index].FirstSlot = Slot;
			Stands.Add(true);
		}
		Stands[Index] = true;
		Next = Index + 1;

		FAANightStrip& Strip = Tonight.Strips[Index];
		if (!Machine.bHasWork)
		{
			continue;
		}
		const double Speed = FMath::IsFinite(Machine.Speed) ? FMath::Clamp(Machine.Speed, 0.0, 1.0) : 0.0;
		const double Lost = (End - Start) * (1.0 - Speed);
		Strip.bWorked = Tonight.bWorked = true;
		Strip.Now.Work += End - Start;
		(Machine.bCold ? Strip.Now.ColdLost : Strip.Now.HotLost) += Lost;
		(Machine.bCold ? Strip.Now.ColdFelt : Strip.Now.HotFelt) += Lost * (FMath::IsFinite(Machine.FeltCelsius) ? Machine.FeltCelsius : 0.0);
	}
	for (int32 Index = 0; Index < Stands.Num(); ++Index)
	{
		if (!Stands[Index] && Tonight.Strips[Index].GoneHours < 0.0)
		{
			Tonight.Strips[Index].GoneHours = ClockTimeOf(Start);
		}
	}

	if (End - From >= (Slot + 1) * AANight::SlotHours - SameHours)
	{
		EndSlot();
		bSlotEnded = true;
		SlotNow = Slot + 1;
	}
	return bSlotEnded;
}

void FAANightBook::EndSlot()
{
	for (FAANightStrip& Strip : Tonight.Strips)
	{
		const FAANightStrip::FSum Sum = Strip.Now;
		Strip.Now = FAANightStrip::FSum();
		if (Sum.Work <= 0.0 && Strip.GoneHours >= 0.0)
		{
			continue;  // it was taken down before: its strip has ended
		}
		while (Strip.Speed.Num() <= SlotNow)
		{
			Strip.Speed.Add(-1.0f);
			Strip.Hot.Add(false);
		}
		if (Sum.Work <= 0.0)
		{
			continue;
		}
		const double Speed = FMath::Clamp(FMath::RoundToDouble((1.0 - (Sum.ColdLost + Sum.HotLost) / Sum.Work) * 100.0) / 100.0, 0.0, 1.0);
		const bool bHot = Speed < 1.0 && Sum.HotLost > Sum.ColdLost;
		Strip.Speed[SlotNow] = static_cast<float>(Speed);
		Strip.Hot[SlotNow] = bHot;
		if (Speed < Strip.LowestSpeed)
		{
			Strip.LowestSpeed = Speed;
			Strip.LowestHours = ClockTimeOf(From + (SlotNow + 0.5) * AANight::SlotHours);
			Strip.LowestCelsius = bHot ? Sum.HotFelt / Sum.HotLost : Sum.ColdFelt / Sum.ColdLost;
			Strip.bCold = !bHot;
		}
		if (!Strip.bWasSlow && Speed < AANight::LeastSpeed - SameShare)
		{
			Strip.bWasSlow = true;
			Strip.SlowFromHours = ClockTimeOf(From + SlotNow * AANight::SlotHours);
		}
		Tonight.SlowestSpeed = FMath::Min(Tonight.SlowestSpeed, Speed);
	}
}

void FAANightBook::AddMissingIron(const FAANightSample& Sample, double Start, double End)
{
	if (Tonight.Gaps.Num() == 0 || Tonight.Gaps.Last().To < Start - SameHours)
	{
		Tonight.Gaps.AddDefaulted_GetRef().From = Start;
	}
	FAANightGap& Gap = Tonight.Gaps.Last();
	Gap.To = End;
	FAANightGap::FReason* Reason = Gap.Reasons.FindByPredicate([&Sample](const FAANightGap::FReason& Candidate)
	{
		return Candidate.Why == Sample.NoIron && Candidate.Item == Sample.Missing && Candidate.Bloomery == Sample.Bloomery;
	});
	if (Reason == nullptr)
	{
		Reason = &Gap.Reasons.AddDefaulted_GetRef();
		Reason->Why = Sample.NoIron;
		Reason->Item = Sample.Missing;
		Reason->Bloomery = Sample.Bloomery;
	}
	Reason->Hours += End - Start;
}

void FAANightBook::End()
{
	bOn = false;
	if (Tonight.Gaps.Num() > 0 && Tonight.Gaps.Last().Length() < ShortestGapHours)
	{
		Tonight.Gaps.Pop();
	}
	Tonight.bOver = true;
	AANight::Judge(Tonight);
	++Judged;
	Passed += Tonight.bPassed ? 1 : 0;
	Nights.Add(MoveTemp(Tonight));
	Tonight = FAANightResult();
	if (Nights.Num() > StripsKept)
	{
		FAANightResult& Old = Nights[Nights.Num() - 1 - StripsKept];
		Old.Strips.Empty();
		Old.Gaps.Empty();
	}
	if (Nights.Num() > NightsKept)
	{
		Nights.RemoveAt(0);
	}
}

void FAANightBook::Save(FJsonObject& Out) const
{
	Out.SetNumberField(TEXT("last_hours"), LastHours);
	Out.SetNumberField(TEXT("judged"), Judged);
	Out.SetNumberField(TEXT("passed"), Passed);
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FAANightResult& Night : Nights)
	{
		Values.Add(MakeShared<FJsonValueObject>(SaveNight(Night)));
	}
	Out.SetArrayField(TEXT("nights"), Values);
	if (bOn)
	{
		const TSharedRef<FJsonObject> Running = SaveNight(Tonight);
		Running->SetNumberField(TEXT("from"), From);
		Running->SetNumberField(TEXT("iron_hours"), IronHours);
		Running->SetNumberField(TEXT("frames_before"), FramesBefore);
		Running->SetNumberField(TEXT("slot"), SlotNow);
		Running->SetBoolField(TEXT("lost"), Tonight.bLost);
		Out.SetObjectField(TEXT("tonight"), Running);
	}
}

bool FAANightBook::Load(const FJsonObject& Saved, FAANightBook& Out, FString& OutError)
{
	Out = FAANightBook();
	if (!ReadNightNumber(Saved, TEXT("last_hours"), -1.0, 1.0e9, Out.LastHours))
	{
		OutError = TEXT("the time of the last step is missing");
		return false;
	}
	if (!LoadNightList(Saved, TEXT("nights"), NightsKept, Out.Nights, &LoadNight))
	{
		OutError = TEXT("the list of nights is damaged");
		return false;
	}
	int32 PassedInList = 0;
	for (FAANightResult& Night : Out.Nights)
	{
		Night.bOver = true;
		PassedInList += Night.bPassed ? 1 : 0;
	}
	// The list ends with the latest nights: what is counted can't be less than what it shows.
	if (!ReadNightWhole(Saved, TEXT("judged"), Out.Nights.Num(), 1.0e8, Out.Judged)
		|| !ReadNightWhole(Saved, TEXT("passed"), PassedInList, Out.Judged, Out.Passed))
	{
		OutError = TEXT("the count of nights is damaged");
		return false;
	}
	if (Saved.HasField(TEXT("tonight")))
	{
		const TSharedPtr<FJsonObject>* Running = nullptr;
		if (!Saved.TryGetObjectField(TEXT("tonight"), Running) || Running == nullptr || !Running->IsValid() || !LoadNight(**Running, Out.Tonight)
			|| !ReadNightNumber(**Running, TEXT("from"), 0.0, 1.0e9, Out.From) || !ReadNightNumber(**Running, TEXT("iron_hours"), 0.0, AANight::LengthHours + SameHours, Out.IronHours)
			|| !ReadNightNumber(**Running, TEXT("frames_before"), 0.0, 1.0e12, Out.FramesBefore))
		{
			OutError = TEXT("the night under way is damaged");
			return false;
		}
		// Older saves don't have these two: each step was judged by itself then. What it wrote down stays.
		Out.SlotNow = FMath::Clamp(FMath::FloorToInt32(Out.Tonight.SoFarHours / AANight::SlotHours + 1.0e-5), 0, AANight::Slots);
		if (((*Running)->HasField(TEXT("slot")) && !ReadNightWhole(**Running, TEXT("slot"), 0.0, AANight::Slots, Out.SlotNow))
			|| ((*Running)->HasField(TEXT("lost")) && !ReadNightFlag(**Running, TEXT("lost"), Out.Tonight.bLost)))
		{
			OutError = TEXT("the night under way is damaged");
			return false;
		}
		Out.bOn = true;
	}
	return true;
}
