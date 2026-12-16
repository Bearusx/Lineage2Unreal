#include "TestGltf.h"

#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/Base64.h"
#include "Modules/ModuleManager.h"
#include "Misc/FileHelper.h"

namespace L2TestGltf
{
bool Write(const FString& Path, const TArray<FPrimitive>& Primitives)
{
	TArray<uint8> Bytes;
	auto Put = [&Bytes](const void* Data, int32 Size) { Bytes.Append(static_cast<const uint8*>(Data), Size); };
	FString Accessors, Views, Meshes, Materials;
	int32 Accessor = 0;
	auto AddView = [&](int32 Offset, int32 Length, int32 Count, const TCHAR* Type, const FString& MinMax) {
		Views += FString::Printf(TEXT("%s{\"buffer\":0,\"byteOffset\":%d,\"byteLength\":%d}"), Views.IsEmpty() ? TEXT("") : TEXT(","),
		                         Offset, Length);
		Accessors += FString::Printf(TEXT("%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%d,\"type\":\"%s\"%s}"),
		                             Accessors.IsEmpty() ? TEXT("") : TEXT(","), Accessor, Count, Type, *MinMax);
		return Accessor++;
	};
	FString Prims;
	for (int32 M = 0; M < Primitives.Num(); ++M)
	{
		const TArray<FTriangle>& Tris = Primitives[M].Triangles;
		const int32 Count = Tris.Num() * 3;
		FVector3f Min(FLT_MAX), Max(-FLT_MAX);
		int32 Offset = Bytes.Num();
		for (const FTriangle& T : Tris)
		{
			for (const FVector3f& P : T.P)
			{
				Put(&P, sizeof(P));
				Min = Min.ComponentMin(P);
				Max = Max.ComponentMax(P);
			}
		}
		const FString MinMax = Count == 0 ? FString()
		                                  : FString::Printf(TEXT(",\"min\":[%g,%g,%g],\"max\":[%g,%g,%g]"), Min.X, Min.Y,
		                                                    Min.Z, Max.X, Max.Y, Max.Z);
		const int32 Pos = AddView(Offset, Bytes.Num() - Offset, Count, TEXT("VEC3"), MinMax);
		Offset = Bytes.Num();
		for (const FTriangle& T : Tris)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				Put(&T.Normal, sizeof(T.Normal));
			}
		}
		const int32 Nrm = AddView(Offset, Bytes.Num() - Offset, Count, TEXT("VEC3"), TEXT(""));
		Offset = Bytes.Num();
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector4f Tangent(1.f, 0.f, 0.f, 1.f);
			Put(&Tangent, sizeof(Tangent));
		}
		const int32 Tan = AddView(Offset, Bytes.Num() - Offset, Count, TEXT("VEC4"), TEXT(""));
		Offset = Bytes.Num();
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector2f Uv(static_cast<float>(I % 3) * 0.5f, 0.25f);
			Put(&Uv, sizeof(Uv));
		}
		const int32 Uv = AddView(Offset, Bytes.Num() - Offset, Count, TEXT("VEC2"), TEXT(""));
		Prims += FString::Printf(
			TEXT("%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TANGENT\":%d,\"TEXCOORD_0\":%d},\"material\":%d,\"mode\":4}"),
			M == 0 ? TEXT("") : TEXT(","), Pos, Nrm, Tan, Uv, M);
		Materials += FString::Printf(TEXT("%s{\"name\":\"%s\"}"), M == 0 ? TEXT("") : TEXT(","), *Primitives[M].Material);
	}
	const FString Json = FString::Printf(
		TEXT("{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],")
			TEXT("\"meshes\":[{\"name\":\"test\",\"primitives\":[%s]}],\"materials\":[%s],")
			TEXT("\"buffers\":[{\"byteLength\":%d,\"uri\":\"data:application/octet-stream;base64,%s\"}],")
			TEXT("\"bufferViews\":[%s],\"accessors\":[%s]}"),
		*Prims, *Materials, Bytes.Num(), *FBase64::Encode(Bytes), *Views, *Accessors);
	return FFileHelper::SaveStringToFile(Json, *Path);
}

bool WritePng(const FString& Path, FColor Color)
{
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
	TArray<FColor> Pixels;
	Pixels.Init(Color, 16);
	Png->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), 4, 4, ERGBFormat::BGRA, 8);
	return FFileHelper::SaveArrayToFile(Png->GetCompressed(), *Path);
}
} // namespace L2TestGltf
