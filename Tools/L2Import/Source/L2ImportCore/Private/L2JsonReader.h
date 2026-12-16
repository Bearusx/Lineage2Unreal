// Strict JSON reading shared by L2ImportCore's manifest parsers: unknown keys, wrong types and
// missing fields are errors naming their JSON path; the first error wins.
#pragma once

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

namespace L2Json
{
/** A UE-safe name: A-Z a-z 0-9 _ only, not empty. */
inline bool IsName(const FString& Name)
{
	return !Name.IsEmpty() && Algo::AllOf(Name, [](TCHAR C) { return FChar::IsAlnum(C) || C == TEXT('_'); });
}

/** Reads one JSON object strictly; the first error wins and names its JSON path. */
class FReader
{
public:
	FString Error;

	bool Failed() const { return !Error.IsEmpty(); }

	bool Fail(const FString& Path, const FString& Message)
	{
		if (Error.IsEmpty())
		{
			Error = Path + TEXT(": ") + Message;
		}
		return false;
	}

	static FString Join(const FString& Path, const TCHAR* Key)
	{
		return Path.IsEmpty() ? FString(Key) : Path + TEXT(".") + Key;
	}

	/** Every key of `Object` must be in `Allowed` (the schema forbids extra keys). */
	bool OnlyKeys(const FJsonObject& Object, const FString& Path, std::initializer_list<const TCHAR*> Allowed)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Object.Values)
		{
			if (!Algo::AnyOf(Allowed, [&](const TCHAR* Key) { return Pair.Key == Key; }))
			{
				return Fail(Join(Path, *Pair.Key), TEXT("unknown field"));
			}
		}
		return true;
	}

	TSharedPtr<FJsonValue> Get(const FJsonObject& Object, const FString& Path, const TCHAR* Key)
	{
		TSharedPtr<FJsonValue> Value = Object.Values.FindRef(Key);
		if (!Value.IsValid())
		{
			Fail(Join(Path, Key), TEXT("missing"));
		}
		return Value;
	}

	bool String(const FJsonObject& Object, const FString& Path, const TCHAR* Key, FString& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Object, Path, Key);
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type != EJson::String || Value->AsString().IsEmpty())
		{
			return Fail(Join(Path, Key), TEXT("not a non-empty string"));
		}
		Out = Value->AsString();
		return true;
	}

	bool OptString(const FJsonObject& Object, const FString& Path, const TCHAR* Key, TOptional<FString>& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Object, Path, Key);
		if (Value.IsValid() && Value->Type == EJson::Null)
		{
			Out.Reset();
			return true;
		}
		FString Text;
		if (!String(Object, Path, Key, Text))
		{
			return false;
		}
		Out = MoveTemp(Text);
		return true;
	}

	bool Bool(const FJsonObject& Object, const FString& Path, const TCHAR* Key, bool& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Object, Path, Key);
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type != EJson::Boolean)
		{
			return Fail(Join(Path, Key), TEXT("not a boolean"));
		}
		Out = Value->AsBool();
		return true;
	}

	bool Number(const FJsonObject& Object, const FString& Path, const TCHAR* Key, double& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Object, Path, Key);
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type != EJson::Number || !FMath::IsFinite(Value->AsNumber()))
		{
			return Fail(Join(Path, Key), TEXT("not a finite number"));
		}
		Out = Value->AsNumber();
		return true;
	}

	bool Float(const FJsonObject& Object, const FString& Path, const TCHAR* Key, float& Out)
	{
		double Value = 0.0;
		if (!Number(Object, Path, Key, Value))
		{
			return false;
		}
		Out = static_cast<float>(Value);
		return true;
	}

	/** `Out` is null when the value is JSON null. */
	bool Object(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, bool bNullable,
	            TSharedPtr<FJsonObject>& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Parent, Path, Key);
		if (!Value.IsValid())
		{
			return false;
		}
		if (bNullable && Value->Type == EJson::Null)
		{
			Out.Reset();
			return true;
		}
		if (Value->Type != EJson::Object)
		{
			return Fail(Join(Path, Key), TEXT("not an object"));
		}
		Out = Value->AsObject();
		return true;
	}

	bool Array(const FJsonObject& Parent, const FString& Path, const TCHAR* Key,
	           const TArray<TSharedPtr<FJsonValue>>*& Out)
	{
		const TSharedPtr<FJsonValue> Value = Get(Parent, Path, Key);
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type != EJson::Array)
		{
			return Fail(Join(Path, Key), TEXT("not an array"));
		}
		Out = &Value->AsArray();
		return true;
	}

	/** A fixed-length array of finite numbers ("expected 3 numbers"). */
	bool Numbers(const FJsonObject& Object, const FString& Path, const TCHAR* Key, int32 Count, TArray<double>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Array(Object, Path, Key, Items))
		{
			return false;
		}
		if (Items->Num() != Count)
		{
			return Fail(Join(Path, Key), FString::Printf(TEXT("expected %d numbers"), Count));
		}
		Out.Reset(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			const TSharedPtr<FJsonValue>& Item = (*Items)[I];
			if (!Item.IsValid() || Item->Type != EJson::Number || !FMath::IsFinite(Item->AsNumber()))
			{
				return Fail(FString::Printf(TEXT("%s[%d]"), *Join(Path, Key), I), TEXT("not a finite number"));
			}
			Out.Add(Item->AsNumber());
		}
		return true;
	}

	/** Like Numbers, each a whole number that fits an int32. */
	bool Integers(const FJsonObject& Object, const FString& Path, const TCHAR* Key, int32 Count, TArray<int32>& Out)
	{
		TArray<double> Values;
		if (!Numbers(Object, Path, Key, Count, Values))
		{
			return false;
		}
		Out.Reset(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			if (Values[I] != FMath::RoundToDouble(Values[I]) || FMath::Abs(Values[I]) > MAX_int32)
			{
				return Fail(FString::Printf(TEXT("%s[%d]"), *Join(Path, Key), I), TEXT("not an integer"));
			}
			Out.Add(static_cast<int32>(Values[I]));
		}
		return true;
	}

	bool Integer(const FJsonObject& Object, const FString& Path, const TCHAR* Key, int32& Out)
	{
		double Value = 0.0;
		if (!Number(Object, Path, Key, Value))
		{
			return false;
		}
		if (Value != FMath::RoundToDouble(Value) || FMath::Abs(Value) > MAX_int32)
		{
			return Fail(Join(Path, Key), TEXT("not an integer"));
		}
		Out = static_cast<int32>(Value);
		return true;
	}

	/** An array of non-empty strings. */
	bool Strings(const FJsonObject& Object, const FString& Path, const TCHAR* Key, TArray<FString>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Array(Object, Path, Key, Items))
		{
			return false;
		}
		Out.Reset(Items->Num());
		for (int32 I = 0; I < Items->Num(); ++I)
		{
			const TSharedPtr<FJsonValue>& Item = (*Items)[I];
			if (!Item.IsValid() || Item->Type != EJson::String || Item->AsString().IsEmpty())
			{
				return Fail(FString::Printf(TEXT("%s[%d]"), *Join(Path, Key), I), TEXT("not a non-empty string"));
			}
			Out.Add(Item->AsString());
		}
		return true;
	}

	/** Calls `Each(object, path)` for every element, which must be an object. */
	template <typename FEach>
	bool Objects(const FJsonObject& Parent, const FString& Path, const TCHAR* Key, FEach&& Each)
	{
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Array(Parent, Path, Key, Items))
		{
			return false;
		}
		for (int32 I = 0; I < Items->Num(); ++I)
		{
			const FString ItemPath = FString::Printf(TEXT("%s[%d]"), *Join(Path, Key), I);
			const TSharedPtr<FJsonValue>& Item = (*Items)[I];
			if (!Item.IsValid() || Item->Type != EJson::Object)
			{
				return Fail(ItemPath, TEXT("not an object"));
			}
			if (!Each(*Item->AsObject(), ItemPath, I))
			{
				return false;
			}
		}
		return true;
	}

	bool Exactly(const FJsonObject& Object, const FString& Path, const TCHAR* Key, const TCHAR* Expected)
	{
		FString Value;
		if (!String(Object, Path, Key, Value))
		{
			return false;
		}
		if (Value != Expected)
		{
			return Fail(Join(Path, Key), FString::Printf(TEXT("expected \"%s\", got \"%s\""), Expected, *Value));
		}
		return true;
	}
};

} // namespace L2Json
