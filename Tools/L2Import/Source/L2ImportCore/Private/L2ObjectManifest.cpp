#include "L2ObjectManifest.h"

#include "L2JsonReader.h"

#include "Algo/AnyOf.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using L2Json::FReader;

bool ParseKind(FReader& R, const FString& Path, const FString& Text, EL2MaterialKind& Out)
{
	static const TMap<FString, EL2MaterialKind> Kinds = {
		{TEXT("opaque"), EL2MaterialKind::Opaque},         {TEXT("masked"), EL2MaterialKind::Masked},
		{TEXT("translucent"), EL2MaterialKind::Translucent}, {TEXT("additive"), EL2MaterialKind::Additive},
		{TEXT("modulate"), EL2MaterialKind::Modulate},     {TEXT("invisible"), EL2MaterialKind::Invisible},
	};
	const EL2MaterialKind* Kind = Kinds.Find(Text);
	if (Kind == nullptr)
	{
		return R.Fail(Path, FString::Printf(TEXT("unknown \"%s\""), *Text));
	}
	Out = *Kind;
	return true;
}

bool ParseTexUse(FReader& R, const FJsonObject& Parent, const FString& Path, const TCHAR* Key,
                 TOptional<FL2TexUse>& Out)
{
	TSharedPtr<FJsonObject> Object;
	if (!R.Object(Parent, Path, Key, true, Object))
	{
		return false;
	}
	if (!Object.IsValid())
	{
		Out.Reset();
		return true;
	}
	const FString UsePath = FReader::Join(Path, Key);
	FL2TexUse Use;
	FString Channel;
	if (!R.OnlyKeys(*Object, UsePath, {TEXT("texture"), TEXT("channel")}) ||
	    !R.String(*Object, UsePath, TEXT("texture"), Use.Texture) ||
	    !R.String(*Object, UsePath, TEXT("channel"), Channel))
	{
		return false;
	}
	if (Channel != TEXT("rgb") && Channel != TEXT("a"))
	{
		return R.Fail(FReader::Join(UsePath, TEXT("channel")), FString::Printf(TEXT("unknown \"%s\""), *Channel));
	}
	Use.Channel = Channel == TEXT("a") ? EL2Channel::A : EL2Channel::Rgb;
	Out = Use;
	return true;
}

bool ParseMesh(FReader& R, const FJsonObject& O, const FString& Path, FL2ObjectMesh& Mesh)
{
	if (!R.OnlyKeys(O, Path, {TEXT("name"), TEXT("ue_name"), TEXT("gltf"), TEXT("slots")}) ||
	    !R.String(O, Path, TEXT("name"), Mesh.Name) || !R.String(O, Path, TEXT("ue_name"), Mesh.UeName) ||
	    !R.String(O, Path, TEXT("gltf"), Mesh.Gltf))
	{
		return false;
	}
	return R.Objects(O, Path, TEXT("slots"), [&](const FJsonObject& S, const FString& SlotPath, int32 I) {
		FL2MeshSlot& Slot = Mesh.Slots.AddDefaulted_GetRef();
		double Index = 0.0;
		if (!R.OnlyKeys(S, SlotPath, {TEXT("index"), TEXT("material"), TEXT("collision")}) ||
		    !R.Number(S, SlotPath, TEXT("index"), Index) || !R.OptString(S, SlotPath, TEXT("material"), Slot.Material) ||
		    !R.Bool(S, SlotPath, TEXT("collision"), Slot.bCollision))
		{
			return false;
		}
		if (Index != static_cast<double>(I)) // glTF primitive k is slot k (docs/formats/material-graph.md)
		{
			return R.Fail(FReader::Join(SlotPath, TEXT("index")),
			              FString::Printf(TEXT("expected %d, got %s"), I, *FString::SanitizeFloat(Index, 0)));
		}
		Slot.Index = I;
		return true;
	});
}

/** "flipbook": null, or {columns, rows, frames >= 2 that fit the grid, fps > 0}. */
bool ParseFlipbook(FReader& R, const FJsonObject& O, const FString& Path, TOptional<FL2Flipbook>& Out)
{
	TSharedPtr<FJsonObject> F;
	if (!R.Object(O, Path, TEXT("flipbook"), true, F))
	{
		return false;
	}
	if (!F.IsValid())
	{
		return true;
	}
	const FString At = FReader::Join(Path, TEXT("flipbook"));
	FL2Flipbook B;
	if (!R.OnlyKeys(*F, At, {TEXT("columns"), TEXT("rows"), TEXT("frames"), TEXT("fps")}) ||
	    !R.Integer(*F, At, TEXT("columns"), B.Columns) || !R.Integer(*F, At, TEXT("rows"), B.Rows) ||
	    !R.Integer(*F, At, TEXT("frames"), B.Frames) || !R.Float(*F, At, TEXT("fps"), B.Fps))
	{
		return false;
	}
	if (B.Columns < 1 || B.Rows < 1 || B.Frames < 2 || B.Frames > B.Columns * B.Rows || !(B.Fps > 0.f))
	{
		return R.Fail(At, TEXT("needs columns, rows >= 1, 2 <= frames <= columns * rows, fps > 0"));
	}
	Out = B;
	return true;
}

bool ParseMaterial(FReader& R, const FJsonObject& O, const FString& Path, FL2MaterialInstance& Mi)
{
	FString Kind;
	if (!R.OnlyKeys(O, Path,
	                {TEXT("ue_name"), TEXT("source"), TEXT("kind"), TEXT("two_sided"), TEXT("alpha_cutoff"),
	                 TEXT("base_color"), TEXT("opacity"), TEXT("emissive"), TEXT("emissive_mask"), TEXT("uv"),
	                 TEXT("approximations"), TEXT("flipbook")}) ||
	    !R.String(O, Path, TEXT("ue_name"), Mi.UeName) || !R.String(O, Path, TEXT("source"), Mi.Source) ||
	    !R.String(O, Path, TEXT("kind"), Kind) || !ParseKind(R, FReader::Join(Path, TEXT("kind")), Kind, Mi.Kind) ||
	    !R.Bool(O, Path, TEXT("two_sided"), Mi.bTwoSided))
	{
		return false;
	}
	const TSharedPtr<FJsonValue> Cutoff = R.Get(O, Path, TEXT("alpha_cutoff"));
	if (!Cutoff.IsValid())
	{
		return false;
	}
	if (Cutoff->Type != EJson::Null)
	{
		float Value = 0.f;
		if (!R.Float(O, Path, TEXT("alpha_cutoff"), Value))
		{
			return false;
		}
		if (Value < 0.f || Value > 1.f)
		{
			return R.Fail(FReader::Join(Path, TEXT("alpha_cutoff")), TEXT("must be in [0, 1]"));
		}
		Mi.AlphaCutoff = Value;
	}
	if (!ParseTexUse(R, O, Path, TEXT("base_color"), Mi.BaseColor) || !ParseTexUse(R, O, Path, TEXT("opacity"), Mi.Opacity) ||
	    !ParseTexUse(R, O, Path, TEXT("emissive"), Mi.Emissive) ||
	    !ParseTexUse(R, O, Path, TEXT("emissive_mask"), Mi.EmissiveMask))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Uv;
	if (!R.Object(O, Path, TEXT("uv"), true, Uv))
	{
		return false;
	}
	if (Uv.IsValid())
	{
		const FString UvPath = FReader::Join(Path, TEXT("uv"));
		FL2UvTransform T;
		if (!R.OnlyKeys(*Uv, UvPath,
		                {TEXT("pan_u"), TEXT("pan_v"), TEXT("scale_u"), TEXT("scale_v"), TEXT("offset_u"), TEXT("offset_v")}) ||
		    !R.Float(*Uv, UvPath, TEXT("pan_u"), T.PanU) || !R.Float(*Uv, UvPath, TEXT("pan_v"), T.PanV) ||
		    !R.Float(*Uv, UvPath, TEXT("scale_u"), T.ScaleU) || !R.Float(*Uv, UvPath, TEXT("scale_v"), T.ScaleV) ||
		    !R.Float(*Uv, UvPath, TEXT("offset_u"), T.OffsetU) || !R.Float(*Uv, UvPath, TEXT("offset_v"), T.OffsetV))
		{
			return false;
		}
		Mi.Uv = T;
	}
	const TArray<TSharedPtr<FJsonValue>>* Notes = nullptr;
	if (!R.Array(O, Path, TEXT("approximations"), Notes))
	{
		return false;
	}
	for (int32 I = 0; I < Notes->Num(); ++I)
	{
		if (!(*Notes)[I].IsValid() || (*Notes)[I]->Type != EJson::String)
		{
			return R.Fail(FString::Printf(TEXT("%s.approximations[%d]"), *Path, I), TEXT("not a string"));
		}
		Mi.Approximations.Add((*Notes)[I]->AsString());
	}
	return !O.HasField(TEXT("flipbook")) || ParseFlipbook(R, O, Path, Mi.Flipbook);
}

bool ParseTexture(FReader& R, const FJsonObject& O, const FString& Path, FL2ObjectTexture& T)
{
	return R.OnlyKeys(O, Path,
	                  {TEXT("ue_name"), TEXT("source"), TEXT("png"), TEXT("srgb"), TEXT("clamp_u"), TEXT("clamp_v")}) &&
	       R.String(O, Path, TEXT("ue_name"), T.UeName) && R.String(O, Path, TEXT("source"), T.Source) &&
	       R.String(O, Path, TEXT("png"), T.Png) && R.Bool(O, Path, TEXT("srgb"), T.bSrgb) &&
	       R.Bool(O, Path, TEXT("clamp_u"), T.bClampU) && R.Bool(O, Path, TEXT("clamp_v"), T.bClampV);
}

/** Every MI_ a slot names and every T_ a material uses must exist in the same object. */
bool CheckReferences(FReader& R, const FL2ObjectManifest& M)
{
	for (int32 MeshIndex = 0; MeshIndex < M.Meshes.Num(); ++MeshIndex)
	{
		for (const FL2MeshSlot& Slot : M.Meshes[MeshIndex].Slots)
		{
			if (Slot.Material.IsSet() && M.FindMaterial(*Slot.Material) == nullptr)
			{
				return R.Fail(FString::Printf(TEXT("meshes[%d].slots[%d].material"), MeshIndex, Slot.Index),
				              FString::Printf(TEXT("no material %s"), **Slot.Material));
			}
		}
	}
	for (int32 I = 0; I < M.Materials.Num(); ++I)
	{
		const FL2MaterialInstance& Mi = M.Materials[I];
		const TPair<const TCHAR*, const TOptional<FL2TexUse>*> Uses[] = {
			{TEXT("base_color"), &Mi.BaseColor}, {TEXT("opacity"), &Mi.Opacity},
			{TEXT("emissive"), &Mi.Emissive},     {TEXT("emissive_mask"), &Mi.EmissiveMask}};
		for (const auto& [Key, Use] : Uses)
		{
			if (Use->IsSet() && M.FindTexture((*Use)->Texture) == nullptr)
			{
				return R.Fail(FString::Printf(TEXT("materials[%d].%s.texture"), I, Key),
				              FString::Printf(TEXT("no texture %s"), *(*Use)->Texture));
			}
		}
	}
	return true;
}
} // namespace

const FL2MaterialInstance* FL2ObjectManifest::FindMaterial(const FString& UeName) const
{
	return Materials.FindByPredicate([&](const FL2MaterialInstance& Mi) { return Mi.UeName == UeName; });
}

const FL2ObjectTexture* FL2ObjectManifest::FindTexture(const FString& UeName) const
{
	return Textures.FindByPredicate([&](const FL2ObjectTexture& T) { return T.UeName == UeName; });
}

TValueOrError<FL2ObjectManifest, FString> ParseObjectManifest(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return MakeError(TEXT("not a JSON object"));
	}
	FReader R;
	FL2ObjectManifest M;
	const FString Top;
	const bool bOk =
		R.OnlyKeys(*Root, Top,
		           {TEXT("schema_version"), TEXT("object"), TEXT("category"), TEXT("area"), TEXT("source_package"),
		            TEXT("scale_cm_per_unit"), TEXT("source_frame"), TEXT("meshes"), TEXT("materials"), TEXT("textures")}) &&
		R.Exactly(*Root, Top, TEXT("schema_version"), TEXT("1")) && R.String(*Root, Top, TEXT("object"), M.Object) &&
		R.String(*Root, Top, TEXT("category"), M.Category) && R.String(*Root, Top, TEXT("area"), M.Area) &&
		R.String(*Root, Top, TEXT("source_package"), M.SourcePackage) &&
		R.Number(*Root, Top, TEXT("scale_cm_per_unit"), M.ScaleCmPerUnit) &&
		(M.ScaleCmPerUnit > 0.0 || R.Fail(TEXT("scale_cm_per_unit"), TEXT("must be > 0"))) &&
		R.Exactly(*Root, Top, TEXT("source_frame"), TEXT("umodel_gltf_yup_m100")) &&
		R.Objects(*Root, Top, TEXT("meshes"),
		          [&](const FJsonObject& O, const FString& P, int32) { return ParseMesh(R, O, P, M.Meshes.AddDefaulted_GetRef()); }) &&
		(!M.Meshes.IsEmpty() || R.Fail(TEXT("meshes"), TEXT("empty"))) &&
		R.Objects(*Root, Top, TEXT("materials"),
		          [&](const FJsonObject& O, const FString& P, int32) {
			          return ParseMaterial(R, O, P, M.Materials.AddDefaulted_GetRef());
		          }) &&
		R.Objects(*Root, Top, TEXT("textures"),
		          [&](const FJsonObject& O, const FString& P, int32) {
			          return ParseTexture(R, O, P, M.Textures.AddDefaulted_GetRef());
		          }) &&
		CheckReferences(R, M);
	if (!bOk)
	{
		return MakeError(R.Error);
	}
	return MakeValue(MoveTemp(M));
}

TValueOrError<FL2ObjectManifest, FString> LoadObjectManifest(const FString& Path)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return MakeError(FString::Printf(TEXT("%s: cannot read"), *Path));
	}
	TValueOrError<FL2ObjectManifest, FString> Result = ParseObjectManifest(Json);
	if (Result.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Path, *Result.GetError()));
	}
	return Result;
}

const TCHAR* LexToString(EL2MaterialKind Kind)
{
	switch (Kind)
	{
	case EL2MaterialKind::Opaque: return TEXT("Opaque");
	case EL2MaterialKind::Masked: return TEXT("Masked");
	case EL2MaterialKind::Translucent: return TEXT("Translucent");
	case EL2MaterialKind::Additive: return TEXT("Additive");
	case EL2MaterialKind::Modulate: return TEXT("Modulate");
	case EL2MaterialKind::Invisible: return TEXT("Invisible");
	}
	return TEXT("Unknown");
}
