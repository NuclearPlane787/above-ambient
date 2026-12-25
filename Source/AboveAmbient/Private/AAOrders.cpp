#include "AAOrders.h"

#include "AANightRules.h"
#include "Dom/JsonObject.h"

namespace
{
	/** One order as it is written down, with the words that go with it. */
	struct FOrderPlan
	{
		FName Id;
		FText Title;
		FText Text;
		FText Said;              // when it is given, if that is not the text: the board shows the text for as long as the order stands
		FText Answer;            // when it is met
		FText Thanks;            // and with it, if something comes along
		FAAGoods Want;
		bool bStays = false;     // what is asked for stays here: being made is enough
		double AtLeastHours = 0.0;  // the time there is for it, on the clock; 0: no end
		FAAGoods Goods;
		TArray<TPair<EAAPieceType, int32>> Crates;
	};

	const TArray<FOrderPlan>& OrderPlans()
	{
		static const TArray<FOrderPlan> Plans = []
		{
			TArray<FOrderPlan> Result;

			FOrderPlan& Iron = Result.AddDefaulted_GetRef();
			Iron.Id = TEXT("iron");
			Iron.Title = NSLOCTEXT("AboveAmbient", "Order_IronTitle", "The first iron");
			Iron.Text = NSLOCTEXT("AboveAmbient", "Order_Iron", "The survey asks for a first bloom of iron. It stays here.");
			Iron.Said = NSLOCTEXT("AboveAmbient", "Order_IronSaid", "Make iron. You have one of each machine, ready to place (B). Ore, charcoal and timber are in the store.");
			Iron.Answer = NSLOCTEXT("AboveAmbient", "Order_IronMet", "That is iron.");
			Iron.Want = { { TEXT("iron_bloom"), 1.0 } };
			Iron.bStays = true;

			FOrderPlan& Ten = Result.AddDefaulted_GetRef();
			Ten.Id = TEXT("ten_frames");
			Ten.Title = NSLOCTEXT("AboveAmbient", "Order_TenTitle", "Ten frames");
			Ten.Text = NSLOCTEXT("AboveAmbient", "Order_Ten", "The survey asks for ten frames, for its relay masts. It takes them from the store when all ten are there.");
			Ten.Answer = NSLOCTEXT("AboveAmbient", "Order_TenMet", "Ten frames received.");
			Ten.Thanks = NSLOCTEXT("AboveAmbient", "Order_TenThanks", "Sent with thanks: a bloomery and a press, ready to place (B), and 600 kg timber in the station's store.");
			Ten.Want = { { TEXT("frame"), 10.0 } };
			Ten.Goods = { { TEXT("timber"), 600.0 } };
			Ten.Crates = { { EAAPieceType::Bloomery, 1 }, { EAAPieceType::Press, 1 } };

			FOrderPlan& Twenty = Result.AddDefaulted_GetRef();
			Twenty.Id = TEXT("twenty_frames");
			Twenty.Title = NSLOCTEXT("AboveAmbient", "Order_TwentyTitle", "Twenty more frames");
			Twenty.Text = NSLOCTEXT("AboveAmbient", "Order_Twenty", "The survey asks for twenty more frames before its party leaves. It takes all twenty from the store, or leaves with none.");
			Twenty.Said = NSLOCTEXT("AboveAmbient", "Order_TwentySaid", "The survey asks for twenty more frames before its party leaves.");
			Twenty.Answer = NSLOCTEXT("AboveAmbient", "Order_TwentyMet", "Twenty more frames received.");
			Twenty.Thanks = NSLOCTEXT("AboveAmbient", "Order_TwentyThanks", "Sent with thanks: 600 kg timber and 40 rods in the station's store.");
			Twenty.Want = { { TEXT("frame"), 20.0 } };
			// The ore sets the pace, not the machines: a frame takes 40 kg, and the sledge brings 300 kg a day. In the 30 hours
			// there were first it came for 13 frames, with one bloomery or with five. Three days bring it for 28.
			Twenty.AtLeastHours = 72.0;
			Twenty.Goods = { { TEXT("timber"), 600.0 }, { TEXT("iron_rod"), 40.0 } };
			return Result;
		}();
		return Plans;
	}

	/** What is said when an order is given. */
	const FText& SaidOf(const FOrderPlan& Plan)
	{
		return Plan.Said.IsEmpty() ? Plan.Text : Plan.Said;
	}

	/** All that is said when an order is met. */
	FText AnswerOf(const FOrderPlan& Plan)
	{
		return Plan.Thanks.IsEmpty() ? Plan.Answer : FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Plan.Answer, Plan.Thanks);
	}
}

int32 FAAOrderBook::Num()
{
	return OrderPlans().Num();
}

bool FAAOrderBook::AsksFor(FName Item)
{
	return OrderPlans().ContainsByPredicate([Item](const FOrderPlan& Plan) { return Plan.Want.Count(Item) > 0.0; });
}

double FAAOrderBook::DueAfter(double Hours, double AtLeast)
{
	const double Earliest = Hours + AtLeast;
	const double Midnight = 24.0 * FMath::FloorToDouble(Earliest / 24.0);
	for (const double Time : { AANight::ToHour, AANight::FromHour, 24.0 + AANight::ToHour })
	{
		if (Midnight + Time >= Earliest - 1.0e-6)
		{
			return Midnight + Time;
		}
	}
	return Midnight + 24.0 + AANight::FromHour;  // never reached: 07:30 of the next day is always late enough
}

FText FAAOrderBook::TimeLeftText(double Hours)
{
	if (Hours >= 1.0)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Order_HoursLeft", "{0} h left"), FText::AsNumber(FMath::FloorToInt32(Hours + 1.0e-6)));
	}
	return FText::Format(NSLOCTEXT("AboveAmbient", "Order_MinutesLeft", "{0} min left"), FText::AsNumber(FMath::Max(0, FMath::CeilToInt32(Hours * 60.0 - 1.0e-4))));
}

FText FAAOrderBook::NoMoreText()
{
	return NSLOCTEXT("AboveAmbient", "Orders_Done", "That is as far as the orders go for now. The nights go on, and the board keeps count of them.");
}

FText FAAOrderBook::LastOrderText() const
{
	if (LastAnswer.IsEmpty() || !OrderPlans().IsValidIndex(Index - 1))
	{
		return FText::GetEmpty();
	}
	const FOrderPlan& Before = OrderPlans()[Index - 1];
	if (LastAnswer.ToString() != AnswerOf(Before).ToString())
	{
		// Its time was up; or it is an older save, with the words of then.
		return FText::Format(NSLOCTEXT("AboveAmbient", "Order_BeforeMissed", "The order before: {0}. {1}"), Before.Title.ToLower(), LastAnswer);
	}
	const FText Done = FText::Format(NSLOCTEXT("AboveAmbient", "Order_BeforeDone", "The order before: {0}, done."), Before.Title.ToLower());
	return Before.Thanks.IsEmpty() ? Done : FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Done, Before.Thanks);
}

void FAAOrderBook::Give(int32 InIndex, double Hours, FCount Made)
{
	bBegun = true;
	Index = InIndex;
	bStands = OrderPlans().IsValidIndex(Index);
	Order = FAAOrder();
	MadeBefore = FAAGoods();
	Due = -1.0;
	if (!bStands)
	{
		return;
	}
	const FOrderPlan& Plan = OrderPlans()[Index];
	Order.Id = Plan.Id;
	Order.Number = Index + 1;
	Order.Title = Plan.Title;
	Order.Text = Plan.Text;
	Order.Want = Plan.Want;
	Due = Plan.AtLeastHours > 0.0 ? DueAfter(Hours, Plan.AtLeastHours) : -1.0;
	Order.DueHours = Due >= 0.0 ? Due - Hours : -1.0;
	for (const FAAGoodsLine& Line : Plan.Want.Lines)
	{
		MadeBefore.Add(Line.Item, Made(Line.Item));
	}
}

bool FAAOrderBook::Step(double Hours, FCount Made, FCount InStores, TFunctionRef<bool(const FAAGoods&)> Take, FAAOrderNews& OutNews)
{
	OutNews = FAAOrderNews();
	if (!bBegun)
	{
		Give(0, Hours, Made);
		OutNews.Text = SaidOf(OrderPlans()[0]);
		// The first evening is short: what it asks for is said at once, not when it has begun.
		const double Clock = FMath::Fmod(Hours, 24.0);
		if (Clock >= AANight::ToHour && Clock < AANight::FromHour)
		{
			OutNews.Besides = AANight::AnnouncementText();
		}
		return true;
	}
	if (!bStands)
	{
		return false;
	}

	const FOrderPlan& Plan = OrderPlans()[Index];
	Order.Have = FAAGoods();
	Order.DueHours = Due >= 0.0 ? FMath::Max(0.0, Due - Hours) : -1.0;
	bool bAll = true;
	for (const FAAGoodsLine& Line : Plan.Want.Lines)
	{
		double Have = Made(Line.Item) - MadeBefore.Count(Line.Item);
		if (!Plan.bStays)
		{
			Have = FMath::Min(Have, InStores(Line.Item));
		}
		Have = FMath::Clamp(AAGoods::WholeQuantity(Line.Item, Have), 0.0, Line.Quantity);
		Order.Have.Add(Line.Item, Have);
		bAll &= Have >= Line.Quantity - AAGoods::Tolerance;
	}

	FText Answer;
	if (bAll && (Plan.bStays || Take(Plan.Want)))
	{
		Answer = AnswerOf(Plan);
		OutNews.Ended = FText::Format(NSLOCTEXT("AboveAmbient", "Order_Done", "Order done: {0}."), Plan.Title.ToLower());
		OutNews.Goods = Plan.Goods;
		OutNews.Crates = Plan.Crates;
	}
	else if (Due >= 0.0 && Hours >= Due - 1.0e-6)
	{
		// Its time is up. What there is stays here.
		const FAAGoodsLine& First = Plan.Want.Lines[0];
		const int32 Ready = FMath::FloorToInt32(Order.Have.Count(First.Item) + AAGoods::Tolerance);
		Answer = FText::Format(Ready == 1 ? NSLOCTEXT("AboveAmbient", "Order_MissedOne", "The survey party has left. {0} of {1} {2} was ready.")
			: NSLOCTEXT("AboveAmbient", "Order_Missed", "The survey party has left. {0} of {1} {2} were ready."),
			FText::AsNumber(Ready), FText::AsNumber(FMath::RoundToInt32(First.Quantity)), AAGoods::ItemName(First.Item, /*bMany*/ true));
		OutNews.Ended = Answer;
	}
	else
	{
		return false;
	}
	LastAnswer = Answer;
	Give(Index + 1, Hours, Made);
	OutNews.Text = FText::Format(NSLOCTEXT("AboveAmbient", "Night_TwoSentences", "{0} {1}"), Answer, bStands ? SaidOf(OrderPlans()[Index]) : NoMoreText());
	return true;
}

void FAAOrderBook::Save(FJsonObject& Out) const
{
	Out.SetBoolField(TEXT("begun"), bBegun);
	Out.SetNumberField(TEXT("order"), Index);
	Out.SetNumberField(TEXT("due"), Due);
	Out.SetNumberField(TEXT("hours_left"), Order.DueHours);
	Out.SetStringField(TEXT("last_answer"), LastAnswer.ToString());
	const TSharedRef<FJsonObject> Before = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> Have = MakeShared<FJsonObject>();
	for (const FAAGoodsLine& Line : Order.Want.Lines)
	{
		Before->SetNumberField(Line.Item.ToString(), MadeBefore.Count(Line.Item));
		Have->SetNumberField(Line.Item.ToString(), Order.Have.Count(Line.Item));
	}
	Out.SetObjectField(TEXT("made_before"), Before);
	Out.SetObjectField(TEXT("have"), Have);
}

bool FAAOrderBook::Load(const FJsonObject& Saved, FAAOrderBook& Out, FString& OutError)
{
	Out = FAAOrderBook();
	OutError = TEXT("the order that stands is damaged");
	auto InRange = [](double Value, double Min, double Max) { return Value >= Min && Value <= Max; };  // false for no number, too
	double SavedIndex = 0.0;
	double SavedDue = -1.0;
	double SavedLeft = -1.0;
	bool bSavedBegun = false;
	FString Answer;
	const TSharedPtr<FJsonObject>* Before = nullptr;
	const TSharedPtr<FJsonObject>* Have = nullptr;
	if (!Saved.HasTypedField<EJson::Boolean>(TEXT("begun")) || !Saved.TryGetBoolField(TEXT("begun"), bSavedBegun) || !Saved.TryGetNumberField(TEXT("order"), SavedIndex) || !Saved.TryGetNumberField(TEXT("due"), SavedDue)
		|| !Saved.TryGetNumberField(TEXT("hours_left"), SavedLeft) || !Saved.TryGetStringField(TEXT("last_answer"), Answer)
		|| !Saved.TryGetObjectField(TEXT("made_before"), Before) || Before == nullptr || !Before->IsValid()
		|| !Saved.TryGetObjectField(TEXT("have"), Have) || Have == nullptr || !Have->IsValid()
		|| !InRange(SavedIndex, 0.0, Num()) || FMath::FloorToDouble(SavedIndex) != SavedIndex || !InRange(SavedDue, -1.0, 1.0e9) || !InRange(SavedLeft, -1.0, 1.0e9))
	{
		return false;
	}
	if (bSavedBegun)
	{
		Out.Give(static_cast<int32>(SavedIndex), 0.0, [](FName) { return 0.0; });
		Out.Due = SavedDue;
		Out.Order.DueHours = SavedLeft;
		Out.LastAnswer = FText::FromString(Answer);
		for (const FAAGoodsLine& Line : Out.Order.Want.Lines)
		{
			double MadeThen = 0.0;
			double HaveNow = 0.0;
			if (!(*Before)->TryGetNumberField(Line.Item.ToString(), MadeThen) || !InRange(MadeThen, 0.0, 1.0e12)
				|| !(*Have)->TryGetNumberField(Line.Item.ToString(), HaveNow) || !InRange(HaveNow, 0.0, Line.Quantity))
			{
				return false;
			}
			Out.MadeBefore.Add(Line.Item, MadeThen);
			Out.Order.Have.Add(Line.Item, HaveNow);
		}
	}
	OutError.Reset();
	return true;
}
