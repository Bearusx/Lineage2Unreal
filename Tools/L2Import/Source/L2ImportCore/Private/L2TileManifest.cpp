#include "L2TileManifest.h"

#include "Dom/JsonObject.h"
#include "L2JsonReader.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using L2Json::FReader;
using L2Json::IsName;

bool IsTile(const FString& Tile)
{
	return Tile.Len() == 5 && Tile[2] == TEXT('_') && FChar::IsDigit(Tile[0]) && FChar::IsDigit(Tile[1]) &&
	       FChar::IsDigit(Tile[3]) && FChar::IsDigit(Tile[4]);
}

bool Vector(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FVector& Out)
{
	TArray<double> V;
	if (!R.Numbers(O, Path, Key, 3, V))
	{
		return false;
	}
	Out = FVector(V[0], V[1], V[2]);
	return true;
}

bool Name(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FString& Out)
{
	return R.String(O, Path, Key, Out) && (IsName(Out) || R.Fail(FReader::Join(Path, Key), TEXT("only A-Z a-z 0-9 _ allowed")));
}

/** skins: one entry per mesh slot, a UE2 material reference or null (the mesh's own). */
bool Skins(FReader& R, const FJsonObject& O, const FString& Path, int32& Overrides)
{
	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (!R.Array(O, Path, TEXT("skins"), Items))
	{
		return false;
	}
	Overrides = 0;
	for (int32 I = 0; I < Items->Num(); ++I)
	{
		const TSharedPtr<FJsonValue>& Item = (*Items)[I];
		if (Item.IsValid() && Item->Type == EJson::String && !Item->AsString().IsEmpty())
		{
			++Overrides;
		}
		else if (!Item.IsValid() || Item->Type != EJson::Null)
		{
			return R.Fail(FString::Printf(TEXT("%s[%d]"), *FReader::Join(Path, TEXT("skins")), I), TEXT("not a string or null"));
		}
	}
	return true;
}

bool Color(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FLinearColor& Out)
{
	TArray<double> V;
	if (!R.Numbers(O, Path, Key, 3, V))
	{
		return false;
	}
	Out = FLinearColor(V[0], V[1], V[2]);
	return true;
}

bool Rotator(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FRotator& Out)
{
	TArray<double> V;
	if (!R.Numbers(O, Path, Key, 3, V))
	{
		return false;
	}
	Out = FRotator(V[0], V[1], V[2]);
	return true;
}

/** An integer or null. */
bool OptInteger(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, TOptional<int32>& Out)
{
	const TSharedPtr<FJsonValue> V = R.Get(O, Path, Key);
	if (!V.IsValid())
	{
		return false;
	}
	if (V->Type == EJson::Null)
	{
		return true;
	}
	int32 Value = 0;
	if (!R.Integer(O, Path, Key, Value))
	{
		return false;
	}
	Out = Value;
	return true;
}

bool ParseLight(FReader& R, const FJsonObject& O, const FString& Path, FL2TileLight& L)
{
	FString Kind, Effect;
	if (!R.OnlyKeys(O, Path,
	                {TEXT("actor"), TEXT("kind"), TEXT("location_cm"), TEXT("rotation_deg"), TEXT("color"), TEXT("intensity_cd"),
	                 TEXT("radius_cm"), TEXT("cone_deg"), TEXT("effect"), TEXT("on_hour"), TEXT("off_hour"), TEXT("fire")}) ||
	    !Name(R, O, Path, TEXT("actor"), L.Actor) || !R.String(O, Path, TEXT("kind"), Kind) ||
	    !Vector(R, O, Path, TEXT("location_cm"), L.LocationCm) || !Rotator(R, O, Path, TEXT("rotation_deg"), L.Rotation) ||
	    !Color(R, O, Path, TEXT("color"), L.Color) || !R.Float(O, Path, TEXT("intensity_cd"), L.IntensityCd) ||
	    !R.Float(O, Path, TEXT("radius_cm"), L.RadiusCm) || !R.Float(O, Path, TEXT("cone_deg"), L.ConeDeg) ||
	    !R.String(O, Path, TEXT("effect"), Effect) || !OptInteger(R, O, Path, TEXT("on_hour"), L.OnHour) ||
	    !OptInteger(R, O, Path, TEXT("off_hour"), L.OffHour))
	{
		return false;
	}
	if (O.HasField(TEXT("fire")) && !R.Bool(O, Path, TEXT("fire"), L.bFire))
	{
		return false;
	}
	if (Kind != TEXT("point") && Kind != TEXT("spot"))
	{
		return R.Fail(FReader::Join(Path, TEXT("kind")), TEXT("expected point or spot"));
	}
	L.bSpot = Kind == TEXT("spot");
	if (Effect == TEXT("steady") || Effect == TEXT("flicker") || Effect == TEXT("pulse"))
	{
		L.Effect = Effect == TEXT("steady") ? EL2LightEffect::Steady
		         : Effect == TEXT("flicker") ? EL2LightEffect::Flicker
		                                     : EL2LightEffect::Pulse;
		return L.RadiusCm > 0.f || R.Fail(FReader::Join(Path, TEXT("radius_cm")), TEXT("must be > 0"));
	}
	return R.Fail(FReader::Join(Path, TEXT("effect")), TEXT("expected steady, flicker or pulse"));
}

/** The scene keys (lights, unlit_lights, sun, fog, emitters); each may be absent (an older tile.json). */
bool ParseScene(FReader& R, const FJsonObject& Root, FL2TileManifest& T)
{
	const FString Top;
	if (Root.HasField(TEXT("lights")) &&
	    !R.Objects(Root, Top, TEXT("lights"),
	               [&](const FJsonObject& O, const FString& P, int32) { return ParseLight(R, O, P, T.Lights.AddDefaulted_GetRef()); }))
	{
		return false;
	}
	if (Root.HasField(TEXT("unlit_lights")) && !R.Integer(Root, Top, TEXT("unlit_lights"), T.UnlitLights))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Sun, Fog;
	if (Root.HasField(TEXT("sun")) && !R.Object(Root, Top, TEXT("sun"), true, Sun))
	{
		return false;
	}
	if (Sun.IsValid())
	{
		FL2TileSun& S = T.Sun.Emplace();
		if (!R.OnlyKeys(*Sun, TEXT("sun"), {TEXT("actor"), TEXT("rotation_deg"), TEXT("color"), TEXT("brightness")}) ||
		    !R.String(*Sun, TEXT("sun"), TEXT("actor"), S.Actor) || !Rotator(R, *Sun, TEXT("sun"), TEXT("rotation_deg"), S.Rotation) ||
		    !Color(R, *Sun, TEXT("sun"), TEXT("color"), S.Color) || !R.Float(*Sun, TEXT("sun"), TEXT("brightness"), S.Brightness))
		{
			return false;
		}
	}
	if (Root.HasField(TEXT("fog")) && !R.Object(Root, Top, TEXT("fog"), true, Fog))
	{
		return false;
	}
	if (Fog.IsValid())
	{
		FL2TileFog& F = T.Fog.Emplace();
		if (!R.OnlyKeys(*Fog, TEXT("fog"), {TEXT("zone"), TEXT("color"), TEXT("start_cm"), TEXT("end_cm")}) ||
		    !R.String(*Fog, TEXT("fog"), TEXT("zone"), F.Zone) || !R.Float(*Fog, TEXT("fog"), TEXT("start_cm"), F.StartCm) ||
		    !R.Float(*Fog, TEXT("fog"), TEXT("end_cm"), F.EndCm))
		{
			return false;
		}
		const TSharedPtr<FJsonValue> C = R.Get(*Fog, TEXT("fog"), TEXT("color"));
		if (!C.IsValid())
		{
			return false;
		}
		if (C->Type != EJson::Null && !Color(R, *Fog, TEXT("fog"), TEXT("color"), F.Color.Emplace()))
		{
			return false;
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Emitters = nullptr;
	if (Root.HasField(TEXT("emitters")))
	{
		if (!R.Array(Root, Top, TEXT("emitters"), Emitters))
		{
			return false;
		}
		T.Emitters = Emitters->Num();
	}
	return true;
}

bool ParseEffect(FReader& R, const FJsonObject& O, const FString& Path, FL2TileEffect& E)
{
	double Scale = 0.0;
	return R.OnlyKeys(O, Path, {TEXT("actor"), TEXT("effect"), TEXT("location_cm"), TEXT("rotation_deg"), TEXT("scale")}) &&
	       Name(R, O, Path, TEXT("actor"), E.Actor) && R.String(O, Path, TEXT("effect"), E.EffectJson) &&
	       Vector(R, O, Path, TEXT("location_cm"), E.LocationCm) && Rotator(R, O, Path, TEXT("rotation_deg"), E.Rotation) &&
	       R.Number(O, Path, TEXT("scale"), Scale) && (Scale > 0.0 || R.Fail(FReader::Join(Path, TEXT("scale")), TEXT("must be > 0"))) &&
	       (E.Scale = static_cast<float>(Scale), true);
}

bool ParsePlacement(FReader& R, const FJsonObject& O, const FString& Path, FL2Placement& P)
{
	TArray<double> Rotation;
	return R.OnlyKeys(O, Path,
	                  {TEXT("actor"), TEXT("object_json"), TEXT("mesh"), TEXT("source_mesh"), TEXT("location_cm"),
	                   TEXT("rotation_deg"), TEXT("scale"), TEXT("skins"), TEXT("hidden"), TEXT("collide_actors"),
	                   TEXT("block_actors"), TEXT("block_players"), TEXT("replaced")}) &&
	       Name(R, O, Path, TEXT("actor"), P.Actor) && R.String(O, Path, TEXT("object_json"), P.ObjectJson) &&
	       Name(R, O, Path, TEXT("mesh"), P.Mesh) && R.String(O, Path, TEXT("source_mesh"), P.SourceMesh) &&
	       Vector(R, O, Path, TEXT("location_cm"), P.LocationCm) && R.Numbers(O, Path, TEXT("rotation_deg"), 3, Rotation) &&
	       Vector(R, O, Path, TEXT("scale"), P.Scale) &&
	       Skins(R, O, Path, P.SkinOverrides) && R.Bool(O, Path, TEXT("hidden"), P.bHidden) &&
	       R.Bool(O, Path, TEXT("collide_actors"), P.bCollideActors) && R.Bool(O, Path, TEXT("block_actors"), P.bBlockActors) &&
	       R.Bool(O, Path, TEXT("block_players"), P.bBlockPlayers) &&
	       (!O.HasField(TEXT("replaced")) || R.Bool(O, Path, TEXT("replaced"), P.bReplaced)) &&
	       (P.Rotation = FRotator(Rotation[0], Rotation[1], Rotation[2]), true);
}
} // namespace

TValueOrError<FL2TileManifest, FString> ParseTileManifest(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return MakeError(TEXT("not a JSON object"));
	}
	FReader R;
	FL2TileManifest T;
	const FString Top;
	FString Source;
	double Deleted = 0.0;
	TSharedPtr<FJsonObject> Terrain, Bsp;
	const TArray<TSharedPtr<FJsonValue>>* Unresolved = nullptr;
	const bool bOk =
		R.OnlyKeys(*Root, Top,
		           {TEXT("schema_version"), TEXT("tile"), TEXT("map"), TEXT("source_manifest"), TEXT("scale_cm_per_unit"),
		            TEXT("terrain"), TEXT("placements"), TEXT("unresolved"), TEXT("deleted_actors"), TEXT("bsp"), TEXT("lights"),
		            TEXT("unlit_lights"), TEXT("sun"), TEXT("fog"), TEXT("emitters"), TEXT("effects")}) &&
		R.Exactly(*Root, Top, TEXT("schema_version"), TEXT("1")) && R.String(*Root, Top, TEXT("tile"), T.Tile) &&
		(IsTile(T.Tile) || R.Fail(TEXT("tile"), TEXT("expected XX_YY"))) && R.String(*Root, Top, TEXT("map"), T.Map) &&
		R.String(*Root, Top, TEXT("source_manifest"), Source) &&
		R.Number(*Root, Top, TEXT("scale_cm_per_unit"), T.ScaleCmPerUnit) &&
		(T.ScaleCmPerUnit > 0.0 || R.Fail(TEXT("scale_cm_per_unit"), TEXT("must be > 0"))) &&
		R.Object(*Root, Top, TEXT("terrain"), false, Terrain) &&
		R.Objects(*Root, Top, TEXT("placements"),
		          [&](const FJsonObject& O, const FString& P, int32) { return ParsePlacement(R, O, P, T.Placements.AddDefaulted_GetRef()); }) &&
		R.Array(*Root, Top, TEXT("unresolved"), Unresolved) && R.Number(*Root, Top, TEXT("deleted_actors"), Deleted) &&
		R.Object(*Root, Top, TEXT("bsp"), true, Bsp) && ParseScene(R, *Root, T) &&
		(!Root->HasField(TEXT("effects")) ||
		 R.Objects(*Root, Top, TEXT("effects"),
		           [&](const FJsonObject& O, const FString& P, int32) { return ParseEffect(R, O, P, T.Effects.AddDefaulted_GetRef()); }));
	if (bOk && Bsp.IsValid())
	{
		FL2TileBsp& B = T.Bsp.Emplace();
		R.OnlyKeys(*Bsp, TEXT("bsp"), {TEXT("object_json"), TEXT("location_cm")}) &&
			R.String(*Bsp, TEXT("bsp"), TEXT("object_json"), B.ObjectJson) && Vector(R, *Bsp, TEXT("bsp"), TEXT("location_cm"), B.LocationCm);
	}
	if (!bOk || R.Failed())
	{
		return MakeError(R.Failed() ? R.Error : FString(TEXT("invalid tile manifest")));
	}
	T.Unresolved = Unresolved->Num();
	return MakeValue(MoveTemp(T));
}

TValueOrError<FL2TileManifest, FString> LoadTileManifest(const FString& Path)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read"), *Path));
	}
	TValueOrError<FL2TileManifest, FString> Result = ParseTileManifest(Json);
	if (Result.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Path, *Result.GetError()));
	}
	return Result;
}
