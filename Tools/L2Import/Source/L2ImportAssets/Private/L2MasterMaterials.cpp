#include "L2MasterMaterials.h"

#include "Engine/Texture2D.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionFloor.h"
#include "Materials/MaterialExpressionFrac.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "UObject/Package.h"

namespace
{
using FGraph = FL2MaterialGraph;

UTexture* EngineTexture(const TCHAR* Path)
{
	return LoadObject<UTexture2D>(nullptr, Path);
}

/** uv' = uv * scale + offset + pan * time (UE2 TexScaler/TexPanner as S3 describes them). */
UMaterialExpression* MakeUv(FGraph& G)
{
	UMaterialExpression* Coord = G.Make<UMaterialExpressionTextureCoordinate>();
	UMaterialExpressionVectorParameter* ScaleOffset =
		G.Vector(L2MasterParams::UVScaleOffset, FLinearColor(1.f, 1.f, 0.f, 0.f));
	UMaterialExpressionVectorParameter* Pan = G.Vector(L2MasterParams::UVPan, FLinearColor(0.f, 0.f, 0.f, 0.f));
	UMaterialExpression* Scaled = G.Mul(Coord, TEXT(""), G.Mask(ScaleOffset, TEXT("RGBA"), true, true, false, false), TEXT(""));
	UMaterialExpression* Offset = G.Add(Scaled, TEXT(""), G.Mask(ScaleOffset, TEXT("RGBA"), false, false, true, true), TEXT(""));
	UMaterialExpression* Moved = G.Mul(G.Make<UMaterialExpressionTime>(), TEXT(""), G.Mask(Pan, TEXT("RGBA"), true, true, false, false), TEXT(""));
	return G.Add(Offset, TEXT(""), Moved, TEXT(""));
}

template <typename T>
UMaterialExpression* Unary(FGraph& G, UMaterialExpression* In)
{
	T* Op = G.Make<T>();
	G.Link(In, TEXT(""), Op, TEXT(""));
	return Op;
}

template <typename T>
UMaterialExpression* Binary(FGraph& G, UMaterialExpression* A, UMaterialExpression* B)
{
	T* Op = G.Make<T>();
	G.Link(A, TEXT(""), Op, TEXT("A"));
	G.Link(B, TEXT(""), Op, TEXT("B"));
	return Op;
}

/** A flipbook atlas (UE2 AnimNext frames, S3 Flipbook): with Flipbook = (columns, rows, frames, fps),
 *  frame f = floor(frac(time * fps / frames) * frames) is cell (f % columns, f / columns), and
 *  uv' = (frac(uv) + cell) / (columns, rows). Frames 1 (the default) leaves `Uv` as it is. */
UMaterialExpression* MakeFlipbook(FGraph& G, UMaterialExpression* Uv)
{
	UMaterialExpressionVectorParameter* P = G.Vector(L2MasterParams::Flipbook, FLinearColor(1.f, 1.f, 1.f, 0.f));
	UMaterialExpression* Columns = G.Mask(P, TEXT("RGBA"), true, false, false, false);
	UMaterialExpression* Frames = G.Mask(P, TEXT("RGBA"), false, false, true, false);
	UMaterialExpression* Fps = G.Mask(P, TEXT("RGBA"), false, false, false, true);
	UMaterialExpression* Grid = G.Mask(P, TEXT("RGBA"), true, true, false, false);
	UMaterialExpression* Played = G.Mul(G.Make<UMaterialExpressionTime>(), TEXT(""), Fps, TEXT(""));
	UMaterialExpression* Cycle = Unary<UMaterialExpressionFrac>(G, Binary<UMaterialExpressionDivide>(G, Played, Frames));
	UMaterialExpression* Frame = Unary<UMaterialExpressionFloor>(G, G.Mul(Cycle, TEXT(""), Frames, TEXT("")));
	UMaterialExpression* Row = Unary<UMaterialExpressionFloor>(G, Binary<UMaterialExpressionDivide>(G, Frame, Columns));
	UMaterialExpression* Column = Binary<UMaterialExpressionSubtract>(G, Frame, G.Mul(Row, TEXT(""), Columns, TEXT("")));
	UMaterialExpression* Cell = Binary<UMaterialExpressionAppendVector>(G, Column, Row);
	UMaterialExpression* InCell = G.Add(Unary<UMaterialExpressionFrac>(G, Uv), TEXT(""), Cell, TEXT(""));
	UMaterialExpression* Atlas = Binary<UMaterialExpressionDivide>(G, InCell, Grid);
	UMaterialExpressionConstant* One = G.Make<UMaterialExpressionConstant>();
	One->R = 1.f;
	UMaterialExpression* Animated = Unary<UMaterialExpressionSaturate>(G, Binary<UMaterialExpressionSubtract>(G, Frames, One));
	UMaterialExpressionLinearInterpolate* Pick = G.Make<UMaterialExpressionLinearInterpolate>();
	G.Link(Uv, TEXT(""), Pick, TEXT("A"));
	G.Link(Atlas, TEXT(""), Pick, TEXT("B"));
	G.Link(Animated, TEXT(""), Pick, TEXT("Alpha"));
	return Pick;
}

/** Builds the graph for `Kind` into an empty material. */
bool BuildGraph(UMaterial* M, EL2MaterialKind Kind)
{
	FGraph G(M);
	M->TwoSided = false; // instances override it
	M->SetShadingModel(MSM_DefaultLit);
	M->OpacityMaskClipValue = 0.5f;
	if (Kind == EL2MaterialKind::Invisible) // collision-only faces: never drawn
	{
		M->BlendMode = BLEND_Masked;
		M->SetShadingModel(MSM_Unlit);
		UMaterialExpressionConstant* Zero = G.Make<UMaterialExpressionConstant>();
		Zero->R = 0.f;
		G.Output(Zero, TEXT(""), MP_OpacityMask);
		return G.Ok();
	}
	UTexture* White = EngineTexture(TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	UTexture* Black = EngineTexture(TEXT("/Engine/EngineResources/Black.Black"));
	UMaterialExpression* Uv = MakeFlipbook(G, MakeUv(G));
	UMaterialExpression* Base = G.Texture(L2MasterParams::BaseColor, White, Uv);
	UMaterialExpression* Tint = G.Vector(L2MasterParams::BaseColorTint, FLinearColor::White);
	UMaterialExpression* Color = G.Mul(Base, TEXT("RGB"), Tint, TEXT("RGB"));

	UMaterialExpression* Glow = G.Mul(G.Texture(L2MasterParams::Emissive, Black, Uv), TEXT("RGB"),
	                                  G.Texture(L2MasterParams::EmissiveMask, White, Uv), TEXT("A"));
	UMaterialExpressionStaticSwitchParameter* HasEmissive = G.Make<UMaterialExpressionStaticSwitchParameter>();
	HasEmissive->ParameterName = L2MasterParams::HasEmissive;
	HasEmissive->DefaultValue = false;
	UMaterialExpressionConstant* NoGlow = G.Make<UMaterialExpressionConstant>();
	NoGlow->R = 0.f;
	G.Link(Glow, TEXT(""), HasEmissive, TEXT("True"));
	G.Link(NoGlow, TEXT(""), HasEmissive, TEXT("False"));

	switch (Kind)
	{
	case EL2MaterialKind::Additive:
	case EL2MaterialKind::Modulate: // unlit: the colour is what gets added or multiplied
		M->BlendMode = Kind == EL2MaterialKind::Additive ? BLEND_Additive : BLEND_Modulate;
		M->SetShadingModel(MSM_Unlit);
		G.Output(G.Add(Color, TEXT(""), HasEmissive, TEXT("")), TEXT(""), MP_EmissiveColor);
		return G.Ok();
	default:
		break;
	}
	G.Output(Color, TEXT(""), MP_BaseColor);
	G.Output(HasEmissive, TEXT(""), MP_EmissiveColor);
	G.Output(G.Scalar(L2MasterParams::Roughness, 0.9f), TEXT(""), MP_Roughness);
	G.Output(G.Scalar(L2MasterParams::Specular, 0.2f), TEXT(""), MP_Specular);
	if (Kind == EL2MaterialKind::Masked || Kind == EL2MaterialKind::Translucent)
	{
		M->BlendMode = Kind == EL2MaterialKind::Masked ? BLEND_Masked : BLEND_Translucent;
		G.Output(G.Texture(L2MasterParams::Opacity, White, Uv), TEXT("A"),
		         Kind == EL2MaterialKind::Masked ? MP_OpacityMask : MP_Opacity);
	}
	else
	{
		M->BlendMode = BLEND_Opaque;
	}
	return G.Ok();
}
} // namespace

FL2MasterMaterials::FL2MasterMaterials(FString InFolder) : Folder(MoveTemp(InFolder)) {}

UMaterial* FL2MasterMaterials::Get(EL2MaterialKind Kind, FString& OutError)
{
	if (const TStrongObjectPtr<UMaterial>* Hit = Cache.Find(Kind))
	{
		return Hit->Get();
	}
	const FString Name = FString::Printf(TEXT("M_L2_%s"), LexToString(Kind));
	const FString PackageName = Folder / Name;
	UPackage* Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	UMaterial* M = FindObject<UMaterial>(Package, *Name);
	const FString Wanted = FString::FromInt(Version);
	if (M == nullptr || L2Metadata::Get(M, L2Metadata::MasterVersion) != Wanted)
	{
		if (M == nullptr)
		{
			M = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
		}
		M->PreEditChange(nullptr);
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
		if (!BuildGraph(M, Kind))
		{
			OutError = FString::Printf(TEXT("%s: a node connection failed while building the graph"), *PackageName);
			return nullptr;
		}
		UMaterialEditingLibrary::LayoutMaterialExpressions(M);
		L2Metadata::Set(M, L2Metadata::MasterVersion, Wanted);
		M->PostEditChange();
		M->MarkPackageDirty();
		Changed.Add(Package);
	}
	Cache.Add(Kind, TStrongObjectPtr<UMaterial>(M));
	return M;
}

TArray<UPackage*> FL2MasterMaterials::TakeChanged()
{
	return MoveTemp(Changed);
}
