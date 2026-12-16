#include "L2LandscapeRegion.h"

#include "Dom/JsonObject.h"
#include "L2JsonReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using L2Json::FReader;
using L2Json::IsName;

/** A file beside region.json: relative, no "..", no drive or root. */
bool IsInside(const FString& Rel)
{
	return !Rel.IsEmpty() && FPaths::IsRelative(Rel) && !Rel.Contains(TEXT("..")) && !Rel.StartsWith(TEXT("/")) &&
	       !Rel.Contains(TEXT("\\")) && !Rel.Contains(TEXT(":"));
}

bool File(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FString& Out)
{
	return R.String(O, Path, Key, Out) &&
	       (IsInside(Out) || R.Fail(FReader::Join(Path, Key), TEXT("must stay inside the region's folder")));
}

bool Vec3(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FVector& Out)
{
	TArray<double> V;
	if (!R.Numbers(O, Path, Key, 3, V))
	{
		return false;
	}
	Out = FVector(V[0], V[1], V[2]);
	return true;
}

bool Point(FReader& R, const FJsonObject& O, const FString& Path, const TCHAR* Key, FIntPoint& Out)
{
	TArray<int32> V;
	if (!R.Integers(O, Path, Key, 2, V))
	{
		return false;
	}
	Out = FIntPoint(V[0], V[1]);
	return true;
}

bool ParseLayout(FReader& R, const FJsonObject& O, const FString& P, FL2LandscapeLayout& L)
{
	FVector Rotation;
	int32 Sections = 0;
	const bool bOk =
		R.OnlyKeys(O, P,
		           {TEXT("location_cm"), TEXT("rotation_deg"), TEXT("scale"), TEXT("quads"), TEXT("component_quads"),
		            TEXT("sections_per_component")}) &&
		Vec3(R, O, P, TEXT("location_cm"), L.LocationCm) && Vec3(R, O, P, TEXT("rotation_deg"), Rotation) &&
		Vec3(R, O, P, TEXT("scale"), L.Scale) &&
		(L.Scale.GetMin() > 0.0 || R.Fail(FReader::Join(P, TEXT("scale")), TEXT("must be > 0"))) &&
		Point(R, O, P, TEXT("quads"), L.Quads) &&
		(L.Quads.GetMin() > 0 || R.Fail(FReader::Join(P, TEXT("quads")), TEXT("must be > 0"))) &&
		R.Integer(O, P, TEXT("component_quads"), L.ComponentQuads) &&
		// UE's component sizes with one section: 2^n - 1 quads.
		((L.ComponentQuads >= 7 && L.ComponentQuads <= 255 && FMath::IsPowerOfTwo(L.ComponentQuads + 1)) ||
		 R.Fail(FReader::Join(P, TEXT("component_quads")), TEXT("must be 7, 15, 31, 63, 127 or 255"))) &&
		R.Integer(O, P, TEXT("sections_per_component"), Sections) &&
		(Sections == 1 || R.Fail(FReader::Join(P, TEXT("sections_per_component")), TEXT("must be 1")));
	L.Rotation = FRotator(Rotation.X, Rotation.Y, Rotation.Z); // pitch, yaw, roll
	return bOk;
}

bool ParseLayer(FReader& R, const FJsonObject& O, const FString& P, FL2RegionLayer& L)
{
	return R.OnlyKeys(O, P,
	                  {TEXT("name"), TEXT("texture"), TEXT("texture_png"), TEXT("u_scale"), TEXT("v_scale"), TEXT("u_pan"),
	                   TEXT("v_pan"), TEXT("texture_rotation"), TEXT("texture_map_axis"), TEXT("layer_scale"),
	                   TEXT("weights")}) &&
	       R.String(O, P, TEXT("name"), L.Name) &&
	       (IsName(L.Name) || R.Fail(FReader::Join(P, TEXT("name")), TEXT("only A-Z a-z 0-9 _ allowed"))) &&
	       R.String(O, P, TEXT("texture"), L.Texture) && R.String(O, P, TEXT("texture_png"), L.TexturePng) &&
	       R.Number(O, P, TEXT("u_scale"), L.UScale) && R.Number(O, P, TEXT("v_scale"), L.VScale) &&
	       (L.UScale > 0.0 && L.VScale > 0.0 ||
	        R.Fail(FReader::Join(P, TEXT("u_scale")), TEXT("u_scale and v_scale must be > 0"))) &&
	       R.Number(O, P, TEXT("u_pan"), L.UPan) && R.Number(O, P, TEXT("v_pan"), L.VPan) &&
	       R.Number(O, P, TEXT("texture_rotation"), L.TextureRotation) &&
	       R.Integer(O, P, TEXT("texture_map_axis"), L.TextureMapAxis) &&
	       (L.TextureMapAxis >= 0 && L.TextureMapAxis <= 2 ||
	        R.Fail(FReader::Join(P, TEXT("texture_map_axis")), TEXT("must be 0, 1 or 2"))) &&
	       Vec3(R, O, P, TEXT("layer_scale"), L.LayerScale) && File(R, O, P, TEXT("weights"), L.Weights);
}

bool ParseSeamOwners(FReader& R, const FJsonObject& O, const FString& P)
{
	TOptional<FString> East, North;
	FString NorthEast;
	return R.OnlyKeys(O, P, {TEXT("east"), TEXT("north"), TEXT("north_east")}) &&
	       R.OptString(O, P, TEXT("east"), East) && R.OptString(O, P, TEXT("north"), North) &&
	       R.String(O, P, TEXT("north_east"), NorthEast);
}
} // namespace

FString FL2LandscapeLayout::Describe() const
{
	return FString::Printf(TEXT("at (%.1f, %.1f, %.1f) cm, rotation (%.1f, %.1f, %.1f), scale (%.1f, %.1f, %.1f), "
	                            "%d x %d quads in components of %d"),
	                       LocationCm.X, LocationCm.Y, LocationCm.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll, Scale.X,
	                       Scale.Y, Scale.Z, Quads.X, Quads.Y, ComponentQuads);
}

TValueOrError<FL2LandscapeRegion, FString> ParseLandscapeRegion(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return MakeError(TEXT("not a JSON object"));
	}
	FReader R;
	FL2LandscapeRegion G;
	const FString Top;
	FString SourceTile;
	TArray<double> Snapped;
	TSharedPtr<FJsonObject> Landscape, Owners;
	const bool bOk =
		R.OnlyKeys(*Root, Top,
		           {TEXT("schema_version"), TEXT("tile"), TEXT("source_tile"), TEXT("scale_cm_per_unit"), TEXT("landscape"),
		            TEXT("first_vertex"), TEXT("vertices"), TEXT("heights"), TEXT("height_rounding_cm"), TEXT("snapped_cm"),
		            TEXT("holes"), TEXT("seam_owners"), TEXT("layers"), TEXT("skipped_layers"), TEXT("weight_loss_mean"),
		            TEXT("weight_loss_max"), TEXT("turned"), TEXT("turned_quads"), TEXT("turned_over_tolerance")}) &&
		R.Exactly(*Root, Top, TEXT("schema_version"), TEXT("1")) && R.String(*Root, Top, TEXT("tile"), G.Tile) &&
		(IsName(G.Tile) || R.Fail(TEXT("tile"), TEXT("only A-Z a-z 0-9 _ allowed"))) &&
		R.String(*Root, Top, TEXT("source_tile"), SourceTile) &&
		R.Number(*Root, Top, TEXT("scale_cm_per_unit"), G.ScaleCmPerUnit) &&
		(G.ScaleCmPerUnit > 0.0 || R.Fail(TEXT("scale_cm_per_unit"), TEXT("must be > 0"))) &&
		R.Object(*Root, Top, TEXT("landscape"), false, Landscape) &&
		ParseLayout(R, *Landscape, TEXT("landscape"), G.Landscape) &&
		Point(R, *Root, Top, TEXT("first_vertex"), G.FirstVertex) && Point(R, *Root, Top, TEXT("vertices"), G.Vertices) &&
		(G.Vertices.GetMin() >= 2 || R.Fail(TEXT("vertices"), TEXT("must be >= 2"))) &&
		((G.FirstVertex.GetMin() >= 0 && G.FirstVertex.X + G.Vertices.X - 1 <= G.Landscape.Quads.X &&
		  G.FirstVertex.Y + G.Vertices.Y - 1 <= G.Landscape.Quads.Y) ||
		 R.Fail(TEXT("first_vertex"), FString::Printf(TEXT("the region leaves the Landscape (%d x %d quads)"),
		                                              G.Landscape.Quads.X, G.Landscape.Quads.Y))) &&
		File(R, *Root, Top, TEXT("heights"), G.Heights) &&
		R.Number(*Root, Top, TEXT("height_rounding_cm"), G.HeightRoundingCm) &&
		R.Numbers(*Root, Top, TEXT("snapped_cm"), 2, Snapped) && File(R, *Root, Top, TEXT("holes"), G.Holes) &&
		R.Object(*Root, Top, TEXT("seam_owners"), false, Owners) &&
		ParseSeamOwners(R, *Owners, TEXT("seam_owners")) &&
		R.Objects(*Root, Top, TEXT("layers"),
		          [&](const FJsonObject& O, const FString& P, int32) { return ParseLayer(R, O, P, G.Layers.AddDefaulted_GetRef()); }) &&
		R.Strings(*Root, Top, TEXT("skipped_layers"), G.SkippedLayers) &&
		R.Number(*Root, Top, TEXT("weight_loss_mean"), G.WeightLossMean) &&
		R.Number(*Root, Top, TEXT("weight_loss_max"), G.WeightLossMax) && File(R, *Root, Top, TEXT("turned"), G.Turned) &&
		R.Integer(*Root, Top, TEXT("turned_quads"), G.TurnedQuads) &&
		R.Integer(*Root, Top, TEXT("turned_over_tolerance"), G.TurnedOverTolerance);
	if (!bOk)
	{
		return MakeError(R.Failed() ? R.Error : FString(TEXT("invalid region")));
	}
	return MakeValue(MoveTemp(G));
}

TValueOrError<FL2LandscapeRegion, FString> LoadLandscapeRegion(const FString& Path)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read"), *Path));
	}
	TValueOrError<FL2LandscapeRegion, FString> Result = ParseLandscapeRegion(Json);
	if (Result.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Path, *Result.GetError()));
	}
	return Result;
}

TValueOrError<TArray<FL2TurnedQuad>, FString> ParseTurnedQuads(const FString& Json, const FL2LandscapeRegion& Region)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return MakeError(TEXT("not a JSON object"));
	}
	FReader R;
	FString Tile;
	TArray<FL2TurnedQuad> Quads;
	const FIntRect Inside(Region.FirstVertex, Region.FirstVertex + Region.RegionQuads());
	const auto Quad = [&](const FJsonObject& O, const FString& P, int32)
	{
		FL2TurnedQuad& Q = Quads.AddDefaulted_GetRef();
		int32 X = 0, Y = 0;
		return R.OnlyKeys(O, P, {TEXT("x"), TEXT("y"), TEXT("i"), TEXT("j"), TEXT("difference_cm")}) &&
		       R.Integer(O, P, TEXT("x"), X) && R.Integer(O, P, TEXT("y"), Y) && R.Integer(O, P, TEXT("i"), Q.Quad.X) &&
		       R.Integer(O, P, TEXT("j"), Q.Quad.Y) &&
		       (Inside.Contains(Q.Quad) || R.Fail(P, FString::Printf(TEXT("(%d, %d) is outside the region"), Q.Quad.X, Q.Quad.Y))) &&
		       R.Number(O, P, TEXT("difference_cm"), Q.DifferenceCm) &&
		       (Q.DifferenceCm >= 0.0 || R.Fail(FReader::Join(P, TEXT("difference_cm")), TEXT("must be >= 0")));
	};
	const bool bOk = R.OnlyKeys(*Root, FString(), {TEXT("schema_version"), TEXT("tile"), TEXT("quads")}) &&
	                 R.Exactly(*Root, FString(), TEXT("schema_version"), TEXT("1")) &&
	                 R.String(*Root, FString(), TEXT("tile"), Tile) &&
	                 (Tile == Region.Tile ||
	                  R.Fail(TEXT("tile"), FString::Printf(TEXT("%s, the region is %s's"), *Tile, *Region.Tile))) &&
	                 R.Objects(*Root, FString(), TEXT("quads"), Quad);
	if (!bOk)
	{
		return MakeError(R.Failed() ? R.Error : FString(TEXT("invalid turned quads")));
	}
	return MakeValue(MoveTemp(Quads));
}

TValueOrError<TArray<FL2TurnedQuad>, FString> LoadTurnedQuads(const FString& Path, const FL2LandscapeRegion& Region)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read"), *Path));
	}
	TValueOrError<TArray<FL2TurnedQuad>, FString> Result = ParseTurnedQuads(Json, Region);
	if (Result.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Path, *Result.GetError()));
	}
	return Result;
}
