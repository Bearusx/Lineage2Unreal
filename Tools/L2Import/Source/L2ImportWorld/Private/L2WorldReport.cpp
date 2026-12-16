#include "L2WorldReport.h"

#include "Algo/Count.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace
{
using FWriter = TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>;

void WriteStrings(FWriter& W, const TCHAR* Key, const TArray<FString>& Values)
{
	W.WriteArrayStart(Key);
	for (const FString& Value : Values)
	{
		W.WriteValue(Value);
	}
	W.WriteArrayEnd();
}

void WriteImport(FWriter& W, const FL2TileImport& I)
{
	W.WriteObjectStart(TEXT("import"));
	W.WriteValue(TEXT("placed"), I.Placed);
	W.WriteValue(TEXT("removed"), I.Removed);
	WriteStrings(W, TEXT("skipped"), I.Skipped);
	W.WriteValue(TEXT("bsp"), I.bBsp);
	W.WriteValue(TEXT("components_added"), I.ComponentsAdded);
	W.WriteValue(TEXT("holes"), I.Holes);
	W.WriteValue(TEXT("patched"), I.Patched);
	W.WriteValue(TEXT("lights"), I.Lights);
	W.WriteValue(TEXT("fires"), I.Fires);
	W.WriteValue(TEXT("replaced"), I.Replaced);
	W.WriteValue(TEXT("effects"), I.Effects);
	WriteStrings(W, TEXT("layers_added"), I.LayersAdded);
	W.WriteObjectEnd();
}

void WriteCheck(FWriter& W, const FL2TileCheck& C)
{
	W.WriteObjectStart(TEXT("check"));
	W.WriteValue(TEXT("placeable"), C.Placeable);
	W.WriteValue(TEXT("actors_found"), C.ActorsFound);
	WriteStrings(W, TEXT("missing_actors"), C.MissingActors);
	W.WriteValue(TEXT("transform_max_cm"), C.TransformMaxCm);
	W.WriteValue(TEXT("transform_max_deg"), C.TransformMaxDeg);
	W.WriteValue(TEXT("scale_max"), C.ScaleMax);
	W.WriteValue(TEXT("ground_samples"), C.GroundSamples);
	W.WriteValue(TEXT("ground_misses"), C.GroundMisses);
	W.WriteValue(TEXT("ground_max_cm"), C.GroundMaxCm);
	W.WriteValue(TEXT("patch_samples"), C.PatchSamples);
	W.WriteValue(TEXT("patch_max_cm"), C.PatchMaxCm);
	W.WriteValue(TEXT("hole_samples"), C.HoleSamples);
	W.WriteValue(TEXT("holes_closed"), C.HolesClosed);
	W.WriteValue(TEXT("lights"), C.Lights);
	W.WriteValue(TEXT("lights_found"), C.LightsFound);
	W.WriteValue(TEXT("effects"), C.Effects);
	W.WriteValue(TEXT("effects_found"), C.EffectsFound);
	W.WriteObjectEnd();
}
} // namespace

int32 FL2WorldReport::FailedCount() const
{
	return Algo::CountIf(Tiles, [](const FL2TileResult& T) { return !T.Ok(); });
}

FString FL2WorldReport::ToJson() const
{
	FString Out;
	const TSharedRef<FWriter> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	W->WriteObjectStart();
	W->WriteValue(TEXT("schema_version"), TEXT("1"));
	W->WriteValue(TEXT("map"), Map);
	W->WriteValue(TEXT("mode"), Mode);
	W->WriteValue(TEXT("seconds"), Seconds);
	W->WriteValue(TEXT("peak_memory_mib"), PeakMemoryMiB);
	WriteStrings(*W, TEXT("saved"), Saved);
	if (Daylight)
	{
		W->WriteObjectStart(TEXT("daylight"));
		W->WriteValue(TEXT("made"), Daylight->X);
		W->WriteValue(TEXT("removed"), Daylight->Y);
		W->WriteObjectEnd();
	}
	else
	{
		W->WriteNull(TEXT("daylight"));
	}
	W->WriteArrayStart(TEXT("tiles"));
	for (const FL2TileResult& T : Tiles)
	{
		W->WriteObjectStart();
		W->WriteValue(TEXT("tile"), T.Tile);
		W->WriteValue(TEXT("ok"), T.Ok());
		WriteStrings(*W, TEXT("errors"), T.Errors);
		WriteStrings(*W, TEXT("warnings"), T.Warnings);
		if (T.Import)
		{
			WriteImport(*W, *T.Import);
		}
		else
		{
			W->WriteNull(TEXT("import"));
		}
		if (T.Check)
		{
			WriteCheck(*W, *T.Check);
		}
		else
		{
			W->WriteNull(TEXT("check"));
		}
		W->WriteObjectEnd();
	}
	W->WriteArrayEnd();
	W->WriteObjectEnd();
	W->Close();
	return Out;
}

bool FL2WorldReport::WriteAtomic(const FString& Path, FString& Error) const
{
	const FString Part = Path + TEXT(".part");
	if (!FFileHelper::SaveStringToFile(ToJson(), *Part, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Error = FString::Printf(TEXT("cannot write %s"), *Part);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Part, true, true))
	{
		IFileManager::Get().Delete(*Part);
		Error = FString::Printf(TEXT("cannot move %s to %s"), *Part, *Path);
		return false;
	}
	return true;
}
