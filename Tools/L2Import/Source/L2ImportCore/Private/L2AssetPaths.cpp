#include "L2AssetPaths.h"

#include "Algo/AllOf.h"
#include "Misc/PackageName.h"

namespace
{
bool IsUeSafe(const FString& Segment)
{
	return !Segment.IsEmpty() && Algo::AllOf(Segment, [](TCHAR C) { return FChar::IsAlnum(C) || C == TEXT('_'); }) &&
	       Algo::AllOf(Segment, [](TCHAR C) { return C < 128; });
}
} // namespace

TValueOrError<FL2ObjectPaths, FString> FL2ObjectPaths::FromManifestPath(const FString& ObjectJsonRel)
{
	// 20_normalized/Environment/<Category>/<Area>/<Object>/object.json -> /Game/L2/Environment/...
	// 20_normalized/World/Tiles/<XX_YY>/<Object>/object.json -> /Game/L2/World/Tiles/<XX_YY>/<Object>
	TArray<FString> Parts;
	ObjectJsonRel.ParseIntoArray(Parts, TEXT("/"));
	const bool bEnvironment = Parts.Num() == 6 && Parts[1] == TEXT("Environment");
	const bool bTile = Parts.Num() == 6 && Parts[1] == TEXT("World") && Parts[2] == TEXT("Tiles");
	if (!(bEnvironment || bTile) || Parts[0] != TEXT("20_normalized") || Parts[5] != TEXT("object.json"))
	{
		return MakeError(FString::Printf(TEXT("%s: expected 20_normalized/Environment/<Category>/<Area>/<Object>/object.json"
		                                      " or 20_normalized/World/Tiles/<XX_YY>/<Object>/object.json"),
		                                 *ObjectJsonRel));
	}
	TArray<TPair<const TCHAR*, const FString*>, TFixedAllocator<3>> Segments;
	if (bTile)
	{
		Segments = {{TEXT("tile"), &Parts[3]}, {TEXT("object"), &Parts[4]}};
	}
	else
	{
		Segments = {{TEXT("category"), &Parts[2]}, {TEXT("area"), &Parts[3]}, {TEXT("object"), &Parts[4]}};
	}
	for (const auto& [What, Segment] : Segments)
	{
		if (!IsUeSafe(*Segment))
		{
			return MakeError(FString::Printf(TEXT("%s \"%s\": only A-Z a-z 0-9 _ allowed"), What, **Segment));
		}
	}
	FL2ObjectPaths Paths;
	Paths.Folder = FString::Printf(TEXT("/Game/L2/%s/%s/%s/%s"), *Parts[1], *Parts[2], *Parts[3], *Parts[4]);
	if (Paths.Folder.Len() > MaxFolderLength)
	{
		return MakeError(FString::Printf(TEXT("%s is %d characters; the limit is %d"), *Paths.Folder,
		                                 Paths.Folder.Len(), MaxFolderLength));
	}
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(Paths.Folder, false, &Reason))
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Paths.Folder, *Reason.ToString()));
	}
	return MakeValue(MoveTemp(Paths));
}
