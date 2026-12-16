#include "L2EffectManifest.h"

#include "Dom/JsonObject.h"
#include "L2JsonReader.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using L2Json::FReader;
using L2Json::IsName;

bool Vector(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FVector& Out)
{
	TArray<double> V;
	return R.Numbers(O, Path, Key, 3, V) && (Out = FVector(V[0], V[1], V[2]), true);
}

/** (min, max), min <= max; `bPositive`: min > 0. */
bool Range(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FVector2f& Out, bool bPositive = false)
{
	TArray<double> V;
	if (!R.Numbers(O, Path, Key, 2, V))
	{
		return false;
	}
	if (V[0] > V[1])
	{
		return R.Fail(FReader::Join(Path, Key), TEXT("min is above max"));
	}
	if (bPositive && V[0] <= 0.0)
	{
		return R.Fail(FReader::Join(Path, Key), TEXT("must be > 0"));
	}
	Out = FVector2f(static_cast<float>(V[0]), static_cast<float>(V[1]));
	return true;
}

/** A curve: at least one key of `Width` numbers (t first), t within 0..1 and rising. */
bool Curve(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, int32 Width, TArray<TArray<double>>& Out)
{
	const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
	if (!R.Array(O, Path, Key, Keys))
	{
		return false;
	}
	const FString Here = FReader::Join(Path, Key);
	if (Keys->IsEmpty())
	{
		return R.Fail(Here, TEXT("needs at least one key"));
	}
	double Last = 0.0;
	for (int32 I = 0; I < Keys->Num(); ++I)
	{
		const TSharedPtr<FJsonValue>& Item = (*Keys)[I];
		const FString At = FString::Printf(TEXT("%s[%d]"), *Here, I);
		if (!Item.IsValid() || Item->Type != EJson::Array || Item->AsArray().Num() != Width)
		{
			return R.Fail(At, FString::Printf(TEXT("expected %d numbers"), Width));
		}
		TArray<double>& Values = Out.AddDefaulted_GetRef();
		for (const TSharedPtr<FJsonValue>& V : Item->AsArray())
		{
			if (!V.IsValid() || V->Type != EJson::Number || !FMath::IsFinite(V->AsNumber()))
			{
				return R.Fail(At, TEXT("not a finite number"));
			}
			Values.Add(V->AsNumber());
		}
		if (Values[0] < Last || Values[0] > 1.0)
		{
			return R.Fail(At, TEXT("times must rise within 0..1"));
		}
		Last = Values[0];
	}
	return true;
}

bool ParseSubUv(FReader& R, const FJsonObject& O, const FString& Path, FL2SubUv& S)
{
	FString Mode;
	double Fps = 0.0;
	if (!R.OnlyKeys(O, Path, {TEXT("columns"), TEXT("rows"), TEXT("frames"), TEXT("first_frame"), TEXT("mode"), TEXT("fps")}) ||
	    !R.Integer(O, Path, TEXT("columns"), S.Columns) || !R.Integer(O, Path, TEXT("rows"), S.Rows) ||
	    !R.Integer(O, Path, TEXT("frames"), S.Frames) || !R.String(O, Path, TEXT("mode"), Mode))
	{
		return false;
	}
	if (O.HasField(TEXT("fps")) && !R.Number(O, Path, TEXT("fps"), Fps))
	{
		return false;
	}
	if (O.HasField(TEXT("first_frame")) && !R.Integer(O, Path, TEXT("first_frame"), S.FirstFrame))
	{
		return false;
	}
	S.Fps = static_cast<float>(Fps);
	if (S.Columns < 1 || S.Rows < 1 || S.Frames < 1 || S.FirstFrame < 0 || S.FirstFrame + S.Frames > S.Columns * S.Rows)
	{
		return R.Fail(Path, TEXT("needs frames >= 1, first_frame >= 0 and first_frame + frames <= columns * rows"));
	}
	if (Mode == TEXT("loop") || Mode == TEXT("life") || Mode == TEXT("random"))
	{
		S.Mode = Mode == TEXT("loop") ? EL2SubUvMode::Loop : Mode == TEXT("life") ? EL2SubUvMode::Life : EL2SubUvMode::Random;
		if (S.Mode == EL2SubUvMode::Loop && (S.FirstFrame != 0 || S.Frames != S.Columns * S.Rows))
		{
			return R.Fail(Path, TEXT("a loop plays the whole sheet (Niagara wraps over it)"));
		}
		return S.Mode != EL2SubUvMode::Loop || S.Fps > 0.f || R.Fail(FReader::Join(Path, TEXT("fps")), TEXT("a loop needs fps > 0"));
	}
	return R.Fail(FReader::Join(Path, TEXT("mode")), TEXT("expected loop, life or random"));
}

bool ParseEmitter(FReader& R, const FJsonObject& O, const FString& Path, FL2SpriteEmitter& E)
{
	FString Blend;
	double Rate = 0.0;
	TSharedPtr<FJsonObject> SubUv;
	TArray<TArray<double>> Sizes, Colors;
	FVector2f Ignored;
	const bool bOk =
		R.OnlyKeys(O, Path,
		           {TEXT("name"), TEXT("texture_png"), TEXT("blend"), TEXT("sub_uv"), TEXT("rate_per_s"), TEXT("lifetime_s"),
		            TEXT("location_cm"), TEXT("box_cm"), TEXT("velocity_min_cm_s"), TEXT("velocity_max_cm_s"),
		            TEXT("acceleration_cm_s2"), TEXT("size_cm"), TEXT("size_over_life"), TEXT("color_over_life"),
		            TEXT("rotation_deg"), TEXT("spin_deg_s")}) &&
		R.String(O, Path, TEXT("name"), E.Name) &&
		(IsName(E.Name) || R.Fail(FReader::Join(Path, TEXT("name")), TEXT("only A-Z a-z 0-9 _ allowed"))) &&
		R.String(O, Path, TEXT("texture_png"), E.TexturePng) && R.String(O, Path, TEXT("blend"), Blend) &&
		(Blend == TEXT("additive") || Blend == TEXT("translucent") ||
		 R.Fail(FReader::Join(Path, TEXT("blend")), TEXT("expected additive or translucent"))) &&
		R.Object(O, Path, TEXT("sub_uv"), true, SubUv) &&
		(!SubUv.IsValid() || ParseSubUv(R, *SubUv, FReader::Join(Path, TEXT("sub_uv")), E.SubUv.Emplace())) &&
		R.Number(O, Path, TEXT("rate_per_s"), Rate) &&
		(Rate > 0.0 || R.Fail(FReader::Join(Path, TEXT("rate_per_s")), TEXT("must be > 0"))) &&
		Range(R, O, Path, TEXT("lifetime_s"), E.LifetimeS, true) && Vector(R, O, Path, TEXT("location_cm"), E.LocationCm) &&
		Vector(R, O, Path, TEXT("box_cm"), E.BoxCm) && Vector(R, O, Path, TEXT("velocity_min_cm_s"), E.VelocityMinCmS) &&
		Vector(R, O, Path, TEXT("velocity_max_cm_s"), E.VelocityMaxCmS) &&
		Vector(R, O, Path, TEXT("acceleration_cm_s2"), E.AccelerationCmS2) && Range(R, O, Path, TEXT("size_cm"), E.SizeCm, true) &&
		Curve(R, O, Path, TEXT("size_over_life"), 2, Sizes) && Curve(R, O, Path, TEXT("color_over_life"), 5, Colors) &&
		Range(R, O, Path, TEXT("rotation_deg"), E.RotationDeg) && Range(R, O, Path, TEXT("spin_deg_s"), E.SpinDegS);
	if (!bOk)
	{
		return false;
	}
	E.Blend = Blend == TEXT("additive") ? EL2SpriteBlend::Additive : EL2SpriteBlend::Translucent;
	E.RatePerS = static_cast<float>(Rate);
	for (const TArray<double>& K : Sizes)
	{
		E.SizeOverLife.Add(FVector2f(static_cast<float>(K[0]), static_cast<float>(K[1])));
	}
	for (const TArray<double>& K : Colors)
	{
		E.ColorOverLife.Emplace(static_cast<float>(K[0]), FLinearColor(K[1], K[2], K[3], K[4]));
	}
	return true;
}
} // namespace

TValueOrError<FL2Effect, FString> ParseEffect(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return MakeError(TEXT("not a JSON object"));
	}
	FReader R;
	FL2Effect E;
	double Warmup = 0.0;
	const FString Top;
	const bool bOk =
		R.OnlyKeys(*Root, Top,
		           {TEXT("schema_version"), TEXT("name"), TEXT("source"), TEXT("emitters"), TEXT("warmup_s"), TEXT("notes")}) &&
		R.Exactly(*Root, Top, TEXT("schema_version"), TEXT("1")) && R.String(*Root, Top, TEXT("name"), E.Name) &&
		((E.Name.StartsWith(TEXT("FX_"), ESearchCase::CaseSensitive) && IsName(E.Name)) ||
		 R.Fail(TEXT("name"), TEXT("expected FX_ and A-Z a-z 0-9 _"))) &&
		R.String(*Root, Top, TEXT("source"), E.Source) &&
		R.Objects(*Root, Top, TEXT("emitters"),
		          [&](const FJsonObject& O, const FString& P, int32) { return ParseEmitter(R, O, P, E.Emitters.AddDefaulted_GetRef()); }) &&
		(!E.Emitters.IsEmpty() || R.Fail(TEXT("emitters"), TEXT("needs at least one emitter"))) &&
		(!Root->HasField(TEXT("warmup_s")) || (R.Number(*Root, Top, TEXT("warmup_s"), Warmup) &&
		                                        (Warmup >= 0.0 || R.Fail(TEXT("warmup_s"), TEXT("needs >= 0"))))) &&
		(!Root->HasField(TEXT("notes")) || R.Strings(*Root, Top, TEXT("notes"), E.Notes));
	if (!bOk || R.Failed())
	{
		return MakeError(R.Failed() ? R.Error : FString(TEXT("invalid effect")));
	}
	E.WarmupS = static_cast<float>(Warmup);
	return MakeValue(MoveTemp(E));
}

TValueOrError<FL2Effect, FString> LoadEffect(const FString& Path)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read"), *Path));
	}
	TValueOrError<FL2Effect, FString> Result = ParseEffect(Json);
	if (Result.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Path, *Result.GetError()));
	}
	return Result;
}
