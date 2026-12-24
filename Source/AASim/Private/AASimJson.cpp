#include "AASimJson.h"

#include "AASimLimits.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	struct FParser
	{
		const TCHAR* Text;
		int32 Len;
		int32 Pos = 0;
		FString Error;

		// Nested arrays/objects deeper than this are rejected, so bad input cannot overflow the stack.
		static constexpr int32 MaxDepth = 32;

		bool Fail(const TCHAR* Message)
		{
			if (Error.IsEmpty())
			{
				Error = FString::Printf(TEXT("%s at offset %d"), Message, Pos);
			}
			return false;
		}

		void SkipSpace()
		{
			while (Pos < Len)
			{
				const TCHAR C = Text[Pos];
				if (C == TEXT(' ') || C == TEXT('\t') || C == TEXT('\n') || C == TEXT('\r'))
				{
					++Pos;
				}
				else
				{
					break;
				}
			}
		}

		bool Literal(const TCHAR* Word)
		{
			const int32 WordLen = FCString::Strlen(Word);
			if (Pos + WordLen <= Len && FCString::Strncmp(Text + Pos, Word, WordLen) == 0)
			{
				Pos += WordLen;
				return true;
			}
			return false;
		}

		bool ParseString(FString& Out)
		{
			if (Pos >= Len || Text[Pos] != TEXT('"'))
			{
				return Fail(TEXT("expected '\"'"));
			}
			++Pos;
			Out.Reset();
			while (Pos < Len)
			{
				const TCHAR C = Text[Pos++];
				if (C == TEXT('"'))
				{
					return true;
				}
				if (C != TEXT('\\'))
				{
					Out.AppendChar(C);
					continue;
				}
				if (Pos >= Len)
				{
					break;
				}
				const TCHAR E = Text[Pos++];
				switch (E)
				{
				case TEXT('"'): Out.AppendChar(TEXT('"')); break;
				case TEXT('\\'): Out.AppendChar(TEXT('\\')); break;
				case TEXT('/'): Out.AppendChar(TEXT('/')); break;
				case TEXT('b'): Out.AppendChar(TEXT('\b')); break;
				case TEXT('f'): Out.AppendChar(TEXT('\f')); break;
				case TEXT('n'): Out.AppendChar(TEXT('\n')); break;
				case TEXT('r'): Out.AppendChar(TEXT('\r')); break;
				case TEXT('t'): Out.AppendChar(TEXT('\t')); break;
				case TEXT('u'):
				{
					if (Pos + 4 > Len)
					{
						return Fail(TEXT("short \\u escape"));
					}
					uint32 Code = 0;
					for (int32 Index = 0; Index < 4; ++Index)
					{
						const TCHAR H = Text[Pos++];
						if (!FChar::IsHexDigit(H))
						{
							return Fail(TEXT("bad \\u escape"));
						}
						Code = Code * 16 + static_cast<uint32>(FParse::HexDigit(H));
					}
					Out.AppendChar(static_cast<TCHAR>(Code));
					break;
				}
				default:
					return Fail(TEXT("bad escape"));
				}
			}
			return Fail(TEXT("unterminated string"));
		}

		bool ParseNumber(double& Out)
		{
			const int32 Start = Pos;
			if (Pos < Len && (Text[Pos] == TEXT('-') || Text[Pos] == TEXT('+')))
			{
				++Pos;
			}
			bool bDigits = false;
			while (Pos < Len)
			{
				const TCHAR C = Text[Pos];
				if (FChar::IsDigit(C))
				{
					bDigits = true;
					++Pos;
				}
				else if (C == TEXT('.') || C == TEXT('e') || C == TEXT('E') || C == TEXT('-') || C == TEXT('+'))
				{
					++Pos;
				}
				else
				{
					break;
				}
			}
			if (!bDigits)
			{
				Pos = Start;
				return Fail(TEXT("expected a value"));
			}
			const FString Token(Pos - Start, Text + Start);
			Out = FCString::Atod(*Token);
			if (!FMath::IsFinite(Out))
			{
				return Fail(TEXT("number out of range"));
			}
			return true;
		}

		bool ParseValue(FAAJsonValue& Out, int32 Depth)
		{
			if (Depth > MaxDepth)
			{
				return Fail(TEXT("nested too deeply"));
			}
			SkipSpace();
			if (Pos >= Len)
			{
				return Fail(TEXT("unexpected end of text"));
			}
			const TCHAR C = Text[Pos];
			if (C == TEXT('{'))
			{
				++Pos;
				Out.Type = FAAJsonValue::EType::Object;
				SkipSpace();
				if (Pos < Len && Text[Pos] == TEXT('}'))
				{
					++Pos;
					return true;
				}
				while (true)
				{
					SkipSpace();
					FString Key;
					if (!ParseString(Key))
					{
						return false;
					}
					SkipSpace();
					if (Pos >= Len || Text[Pos] != TEXT(':'))
					{
						return Fail(TEXT("expected ':'"));
					}
					++Pos;
					FAAJsonValue Member;
					if (!ParseValue(Member, Depth + 1))
					{
						return false;
					}
					Out.Keys.Add(MoveTemp(Key));
					Out.Items.Add(MoveTemp(Member));
					SkipSpace();
					if (Pos < Len && Text[Pos] == TEXT(','))
					{
						++Pos;
						continue;
					}
					if (Pos < Len && Text[Pos] == TEXT('}'))
					{
						++Pos;
						return true;
					}
					return Fail(TEXT("expected ',' or '}'"));
				}
			}
			if (C == TEXT('['))
			{
				++Pos;
				Out.Type = FAAJsonValue::EType::Array;
				SkipSpace();
				if (Pos < Len && Text[Pos] == TEXT(']'))
				{
					++Pos;
					return true;
				}
				while (true)
				{
					FAAJsonValue Element;
					if (!ParseValue(Element, Depth + 1))
					{
						return false;
					}
					Out.Items.Add(MoveTemp(Element));
					SkipSpace();
					if (Pos < Len && Text[Pos] == TEXT(','))
					{
						++Pos;
						continue;
					}
					if (Pos < Len && Text[Pos] == TEXT(']'))
					{
						++Pos;
						return true;
					}
					return Fail(TEXT("expected ',' or ']'"));
				}
			}
			if (C == TEXT('"'))
			{
				Out.Type = FAAJsonValue::EType::String;
				return ParseString(Out.String);
			}
			if (Literal(TEXT("true")))
			{
				Out.Type = FAAJsonValue::EType::Bool;
				Out.bValue = true;
				return true;
			}
			if (Literal(TEXT("false")))
			{
				Out.Type = FAAJsonValue::EType::Bool;
				Out.bValue = false;
				return true;
			}
			if (Literal(TEXT("null")))
			{
				Out.Type = FAAJsonValue::EType::Null;
				return true;
			}
			Out.Type = FAAJsonValue::EType::Number;
			return ParseNumber(Out.Number);
		}
	};
}

const FAAJsonValue* FAAJsonValue::Find(const TCHAR* Key) const
{
	if (Type != EType::Object)
	{
		return nullptr;
	}
	for (int32 Index = 0; Index < Keys.Num(); ++Index)
	{
		if (Keys[Index].Equals(Key, ESearchCase::CaseSensitive))
		{
			return &Items[Index];
		}
	}
	return nullptr;
}

bool FAAJsonValue::GetNumber(const TCHAR* Key, double& Out) const
{
	const FAAJsonValue* Value = Find(Key);
	if (Value == nullptr || !Value->IsNumber())
	{
		return false;
	}
	Out = Value->Number;
	return true;
}

bool FAAJsonValue::GetString(const TCHAR* Key, FString& Out) const
{
	const FAAJsonValue* Value = Find(Key);
	if (Value == nullptr || !Value->IsString())
	{
		return false;
	}
	Out = Value->String;
	return true;
}

bool FAAJsonValue::GetBool(const TCHAR* Key, bool& Out) const
{
	const FAAJsonValue* Value = Find(Key);
	if (Value == nullptr || !Value->IsBool())
	{
		return false;
	}
	Out = Value->bValue;
	return true;
}

bool FAAJsonValue::Parse(const FString& Text, FAAJsonValue& OutValue, FString& OutError)
{
	FParser Parser{ *Text, Text.Len() };
	OutValue = FAAJsonValue();
	if (!Parser.ParseValue(OutValue, 0))
	{
		OutError = Parser.Error;
		return false;
	}
	Parser.SkipSpace();
	if (Parser.Pos != Parser.Len)
	{
		Parser.Fail(TEXT("unexpected text after the value"));
		OutError = Parser.Error;
		return false;
	}
	return true;
}

FString AASim::GetDataDir()
{
	return FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"));
}

bool AASim::NameIsUsable(const FString& Name)
{
	for (const TCHAR Letter : Name)
	{
		if (Letter < TEXT(' ') || Letter > TEXT('~'))
		{
			return false;
		}
	}
	return Name.Len() >= 1 && Name.Len() <= 128;
}

bool AASim::TimeScaleIsUsable(double TimeScale)
{
	return AALimits::InRange(TimeScale, AALimits::MinTimeScale, AALimits::MaxTimeScale);
}

bool AASim::ParseTimeScale(const FString& Json, double& OutTimeScale, FString& OutError)
{
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	double Time = 0.0;
	if (!Root.IsObject() || !Root.GetNumber(TEXT("time"), Time) || !TimeScaleIsUsable(Time))
	{
		OutError = FString::Printf(TEXT("scale: 'time' must be a number from %g to %g"), AALimits::MinTimeScale, AALimits::MaxTimeScale);
		return false;
	}
	OutTimeScale = Time;
	return true;
}

bool AASim::LoadTimeScale(double& OutTimeScale, FString& OutError)
{
	const FString Path = FPaths::Combine(GetDataDir(), TEXT("scale.json"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!ParseTimeScale(Text, OutTimeScale, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool AASim::CheckScale(const FAAJsonValue& Root, double TimeScale, const TCHAR* What, FString& OutError)
{
	if (!TimeScaleIsUsable(TimeScale))
	{
		OutError = FString::Printf(TEXT("%s: the time scale must be from %g to %g"), What, AALimits::MinTimeScale, AALimits::MaxTimeScale);
		return false;
	}
	if (Root.IsObject() && Root.Find(TEXT("scale")) != nullptr)
	{
		OutError = FString::Printf(TEXT("%s: a 'scale' block does nothing any more; the one scale is Data/scale.json"), What);
		return false;
	}
	return true;
}

bool AASim::LoadJsonFile(const FString& Path, FAAJsonValue& OutValue, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!FAAJsonValue::Parse(Text, OutValue, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}
