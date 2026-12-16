#include "L2LandscapeMaterial.h"

#include "Engine/Texture2D.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "Landscape.h"
#include "LandscapeLayerInfoObject.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionFrac.h"
#include "Materials/MaterialExpressionLandscapeLayerBlend.h"
#include "Materials/MaterialExpressionLandscapeLayerCoords.h"
#include "Materials/MaterialExpressionLandscapeVisibilityMask.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureOutput.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureReplace.h"
#include "Materials/MaterialExpressionRuntimeVirtualTextureSample.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "UObject/Package.h"
#include "VT/RuntimeVirtualTexture.h"

namespace
{
const TCHAR* LayerTextureKey = TEXT("L2.LayerTexture"); // object path of the layer's texture
const TCHAR* LayerUvKey = TEXT("L2.LayerUV");           // "su sv": UV per L2 unit
const TCHAR* LayersKey = TEXT("L2.LandscapeLayers");    // what the material was built over
const TCHAR* PatchKey = TEXT("L2.TerrainPatch");         // what the patch material was built over
const TCHAR* VirtualTextureName = TEXT("RVT_L2_Landscape");

struct FLayer
{
	FName Name;
	UTexture2D* Texture = nullptr;
	FVector2D UvPerUnit = FVector2D::ZeroVector;
};

template <typename TProperty, typename TValue>
void SetProperty(UObject* Object, const TCHAR* Name, TValue Value)
{
	TProperty* Property = CastFieldChecked<TProperty>(Object->GetClass()->FindPropertyByName(Name));
	Property->SetPropertyValue_InContainer(Object, Value);
}

UMaterialExpressionConstant2Vector* Const2(FL2MaterialGraph& G, FVector2D V)
{
	UMaterialExpressionConstant2Vector* C = G.Make<UMaterialExpressionConstant2Vector>();
	C->R = static_cast<float>(V.X);
	C->G = static_cast<float>(V.Y);
	return C;
}

UMaterialExpressionConstant* Const(FL2MaterialGraph& G, float V)
{
	UMaterialExpressionConstant* C = G.Make<UMaterialExpressionConstant>();
	C->R = V;
	return C;
}

UMaterialExpressionTextureSample* Sample(FL2MaterialGraph& G, UTexture* Texture, UMaterialExpression* Uv,
                                         ESamplerSourceMode Sampler, EMaterialSamplerType Type = SAMPLERTYPE_Color)
{
	UMaterialExpressionTextureSample* S = G.Make<UMaterialExpressionTextureSample>();
	S->Texture = Texture;
	S->SamplerType = Type;
	S->SamplerSource = Sampler;
	G.Link(Uv, TEXT(""), S, TEXT("UVs"));
	return S;
}

/** Layers' textures share the world's wrap sampler (a Landscape can draw many at once); the hole mask
 *  keeps its own clamped, unfiltered one. */
bool BuildGraph(UMaterial* M, const ALandscape* Landscape, UTexture2D* HoleMask, double CmPerUnit,
                const TArray<FLayer>& Layers)
{
	FL2MaterialGraph G(M);
	M->BlendMode = BLEND_Opaque; // components with holes are drawn masked (UE overrides the blend mode)
	M->OpacityMaskClipValue = 0.5f;
	M->SetShadingModel(MSM_DefaultLit);

	// Local (i, j) in quads, continuous over the whole Landscape.
	UMaterialExpressionLandscapeLayerCoords* Coords = G.Make<UMaterialExpressionLandscapeLayerCoords>();
	const FIntPoint Quads(HoleMask->Source.GetSizeX(), HoleMask->Source.GetSizeY());
	UMaterialExpressionDivide* MaskUv = G.Make<UMaterialExpressionDivide>();
	G.Link(Coords, TEXT(""), MaskUv, TEXT("A"));
	G.Link(Const2(G, FVector2D(Quads)), TEXT(""), MaskUv, TEXT("B"));
	UMaterialExpressionOneMinus* Drawn = G.Make<UMaterialExpressionOneMinus>();
	G.Link(Sample(G, HoleMask, MaskUv, SSM_FromTextureAsset, SAMPLERTYPE_LinearGrayscale), TEXT("R"), Drawn, TEXT(""));
	// Holes are drawn into the virtual texture too: the patches under them read the ground's colour there.
	UMaterialExpressionRuntimeVirtualTextureReplace* Opacity = G.Make<UMaterialExpressionRuntimeVirtualTextureReplace>();
	G.Link(Drawn, TEXT(""), Opacity, TEXT("Default"));
	G.Link(Const(G, 1.f), TEXT(""), Opacity, TEXT("VirtualTextureOutput"));
	G.Output(Opacity, TEXT(""), MP_OpacityMask);
	// Unconnected on purpose: UE paints the visibility layer (collision holes) only on a Landscape whose
	// material has one (FLandscapeEditDataInterface::SetAlphaData). Drawing uses the exact per-quad mask:
	// the visibility weightmap is filtered between vertices.
	G.Make<UMaterialExpressionLandscapeVisibilityMask>();

	// L2 world position (units) = (location + i * X axis + j * Y axis) / k, then its place in its tile.
	const FTransform& T = Landscape->GetActorTransform();
	const FVector Origin = T.GetLocation() / CmPerUnit;
	const FVector AxisI = T.TransformVector(FVector::UnitX()) / CmPerUnit;
	const FVector AxisJ = T.TransformVector(FVector::UnitY()) / CmPerUnit;
	UMaterialExpression* I = G.Mask(Coords, TEXT(""), true, false, false, false);
	UMaterialExpression* J = G.Mask(Coords, TEXT(""), false, true, false, false);
	UMaterialExpression* Position =
		G.Add(Const2(G, FVector2D(Origin.X, Origin.Y)), TEXT(""),
		      G.Add(G.Mul(I, TEXT(""), Const2(G, FVector2D(AxisI.X, AxisI.Y)), TEXT("")), TEXT(""),
		            G.Mul(J, TEXT(""), Const2(G, FVector2D(AxisJ.X, AxisJ.Y)), TEXT("")), TEXT("")),
		      TEXT(""));
	UMaterialExpressionFrac* InTile = G.Make<UMaterialExpressionFrac>();
	G.Link(G.Mul(Position, TEXT(""), Const(G, static_cast<float>(1.0 / L2LandscapeMaterial::TileUnits)), TEXT("")),
	       TEXT(""), InTile, TEXT(""));
	UMaterialExpression* TileUnits =
		G.Mul(InTile, TEXT(""), Const(G, static_cast<float>(L2LandscapeMaterial::TileUnits)), TEXT(""));

	UMaterialExpressionLandscapeLayerBlend* Blend = G.Make<UMaterialExpressionLandscapeLayerBlend>();
	for (const FLayer& Layer : Layers)
	{
		UMaterialExpression* Uv = G.Mul(TileUnits, TEXT(""), Const2(G, Layer.UvPerUnit), TEXT(""));
		FLayerBlendInput& Input = Blend->Layers.AddDefaulted_GetRef();
		Input.LayerName = Layer.Name;
		Input.BlendType = LB_WeightBlend;
		Input.PreviewWeight = 0.f;
		Input.LayerInput.Connect(0, Sample(G, Layer.Texture, Uv, SSM_Wrap_WorldGroupSettings));
	}
	UMaterialExpression* Roughness = Const(G, 0.9f);
	UMaterialExpression* Specular = Const(G, 0.2f);
	G.Output(Blend, TEXT(""), MP_BaseColor);
	G.Output(Roughness, TEXT(""), MP_Roughness);
	G.Output(Specular, TEXT(""), MP_Specular);
	UMaterialExpressionRuntimeVirtualTextureOutput* Rvt = G.Make<UMaterialExpressionRuntimeVirtualTextureOutput>();
	G.Link(Blend, TEXT(""), Rvt, TEXT("BaseColor"));
	G.Link(Roughness, TEXT(""), Rvt, TEXT("Roughness"));
	G.Link(Specular, TEXT(""), Rvt, TEXT("Specular"));
	return G.Ok();
}

/** Every target layer of the Landscape whose layer info this importer made, by name. */
TArray<FLayer> LandscapeLayers(const ALandscape* Landscape, double CmPerUnit, FString& OutKey)
{
	TArray<FLayer> Layers;
	for (const TPair<FName, FLandscapeTargetLayerSettings>& Target : Landscape->GetTargetLayers())
	{
		const ULandscapeLayerInfoObject* Info = Target.Value.LayerInfoObj;
		if (Info == nullptr)
		{
			continue;
		}
		FLayer Layer;
		Layer.Name = Target.Key;
		Layer.Texture = LoadObject<UTexture2D>(nullptr, *L2Metadata::Get(Info, LayerTextureKey));
		FString U, V;
		if (Layer.Texture && L2Metadata::Get(Info, LayerUvKey).Split(TEXT(" "), &U, &V))
		{
			Layer.UvPerUnit = FVector2D(FCString::Atod(*U), FCString::Atod(*V));
			Layers.Add(Layer);
		}
	}
	Layers.Sort([](const FLayer& A, const FLayer& B) { return A.Name.LexicalLess(B.Name); });
	OutKey = FString::Printf(TEXT("v%d k%.9g"), L2LandscapeMaterial::Version, CmPerUnit);
	for (const FLayer& Layer : Layers)
	{
		OutKey += FString::Printf(TEXT(";%s=%s %.9g %.9g"), *Layer.Name.ToString(), *Layer.Texture->GetPathName(),
		                          Layer.UvPerUnit.X, Layer.UvPerUnit.Y);
	}
	return Layers;
}
} // namespace

namespace L2LandscapeMaterial
{
FVector2D UvPerUnit(const FL2RegionLayer& Layer)
{
	return FVector2D(2.0 * Layer.LayerScale.X / (128.0 * 128.0 * Layer.UScale),
	                 2.0 * Layer.LayerScale.Y / (128.0 * 128.0 * Layer.VScale));
}

ULandscapeLayerInfoObject* LayerInfo(const FString& Folder, const FL2RegionLayer& Layer, UTexture2D* Texture)
{
	const FString Name = TEXT("LI_") + Layer.Name;
	UPackage* Package = CreatePackage(*(Folder / TEXT("Layers") / Name));
	Package->FullyLoad();
	ULandscapeLayerInfoObject* Info = FindObject<ULandscapeLayerInfoObject>(Package, *Name);
	if (Info == nullptr)
	{
		Info = NewObject<ULandscapeLayerInfoObject>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Info->SetLayerName(FName(*Layer.Name), false);
		Info->MarkPackageDirty();
	}
	const FVector2D Uv = UvPerUnit(Layer);
	const FString UvText = FString::Printf(TEXT("%.9g %.9g"), Uv.X, Uv.Y);
	if (L2Metadata::Get(Info, LayerTextureKey) != Texture->GetPathName() || L2Metadata::Get(Info, LayerUvKey) != UvText)
	{
		L2Metadata::Set(Info, LayerTextureKey, Texture->GetPathName());
		L2Metadata::Set(Info, LayerUvKey, UvText);
		L2Metadata::Set(Info, L2Metadata::Source, Layer.Texture);
		Info->MarkPackageDirty();
	}
	return Info;
}

UMaterial* Update(ALandscape* Landscape, const FString& Folder, UTexture2D* HoleMask, double CmPerUnit, FString& OutError)
{
	FString Key;
	const TArray<FLayer> Layers = LandscapeLayers(Landscape, CmPerUnit, Key);
	const FString Name = TEXT("M_L2_Landscape");
	UPackage* Package = CreatePackage(*(Folder / Name));
	Package->FullyLoad();
	UMaterial* M = FindObject<UMaterial>(Package, *Name);
	const bool bRebuild = M == nullptr || L2Metadata::Get(M, LayersKey) != Key;
	if (bRebuild)
	{
		if (M == nullptr)
		{
			M = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
		}
		M->PreEditChange(nullptr);
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
		if (!BuildGraph(M, Landscape, HoleMask, CmPerUnit, Layers))
		{
			OutError = FString::Printf(TEXT("%s: a node connection failed while building the graph"), *Package->GetName());
			return nullptr;
		}
		UMaterialEditingLibrary::LayoutMaterialExpressions(M);
		L2Metadata::Set(M, LayersKey, Key);
		M->PostEditChange();
		M->MarkPackageDirty();
	}
	if (Landscape->LandscapeMaterial != M)
	{
		Landscape->Modify();
		Landscape->LandscapeMaterial = M;
		FProperty* Property = FindFProperty<FProperty>(ALandscapeProxy::StaticClass(), TEXT("LandscapeMaterial"));
		FPropertyChangedEvent Event(Property);
		Landscape->PostEditChangeProperty(Event);
	}
	else if (bRebuild) // same asset, new graph: the components' combination instances are stale
	{
		Landscape->UpdateAllComponentMaterialInstances(true);
	}
	return M;
}

URuntimeVirtualTexture* VirtualTexture(const FString& Folder)
{
	UPackage* Package = CreatePackage(*(Folder / VirtualTextureName));
	Package->FullyLoad();
	URuntimeVirtualTexture* Texture = FindObject<URuntimeVirtualTexture>(Package, VirtualTextureName);
	if (Texture == nullptr)
	{
		Texture = NewObject<URuntimeVirtualTexture>(Package, VirtualTextureName, RF_Public | RF_Standalone);
		// Its settings are protected (set in the editor's details panel): set them as the panel does.
		Texture->PreEditChange(nullptr);
		SetProperty<FBoolProperty>(Texture, TEXT("bAdaptive"), true); // pages exist only where patches are seen
		SetProperty<FIntProperty>(Texture, TEXT("TileCount"), 10);    // 1024 tiles of
		SetProperty<FIntProperty>(Texture, TEXT("TileSize"), 2);      // 256 texels
		Texture->PostEditChange();
		Texture->MarkPackageDirty();
	}
	return Texture;
}

UMaterial* PatchMaterial(const FString& Folder, URuntimeVirtualTexture* Texture, FString& OutError)
{
	const FString Name = TEXT("M_L2_TerrainPatch");
	const FString Key = FString::Printf(TEXT("v%d %s"), Version, *Texture->GetPathName());
	UPackage* Package = CreatePackage(*(Folder / Name));
	Package->FullyLoad();
	UMaterial* M = FindObject<UMaterial>(Package, *Name);
	if (M != nullptr && L2Metadata::Get(M, PatchKey) == Key)
	{
		return M;
	}
	if (M == nullptr)
	{
		M = NewObject<UMaterial>(Package, *Name, RF_Public | RF_Standalone);
	}
	M->PreEditChange(nullptr);
	UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
	FL2MaterialGraph G(M);
	M->BlendMode = BLEND_Opaque;
	M->SetShadingModel(MSM_DefaultLit);
	UMaterialExpressionRuntimeVirtualTextureSample* Ground = G.Make<UMaterialExpressionRuntimeVirtualTextureSample>();
	Ground->VirtualTexture = Texture;
	Ground->MaterialType = Texture->GetMaterialType();
	Ground->bAdaptive = Texture->GetAdaptivePageTable();
	G.Output(Ground, TEXT("BaseColor"), MP_BaseColor);
	G.Output(Ground, TEXT("Roughness"), MP_Roughness);
	G.Output(Ground, TEXT("Specular"), MP_Specular);
	if (!G.Ok())
	{
		OutError = FString::Printf(TEXT("%s: a node connection failed while building the graph"), *Package->GetName());
		return nullptr;
	}
	UMaterialEditingLibrary::LayoutMaterialExpressions(M);
	L2Metadata::Set(M, PatchKey, Key);
	M->PostEditChange();
	M->MarkPackageDirty();
	return M;
}
} // namespace L2LandscapeMaterial
