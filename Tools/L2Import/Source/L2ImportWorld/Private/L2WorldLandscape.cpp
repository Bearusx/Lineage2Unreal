#include "L2WorldLandscape.h"

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/RuntimeVirtualTextureComponent.h"
#include "L2LandscapeMaterial.h"
#include "L2ObjectManifest.h"
#include "L2TerrainPatch.h"
#include "L2TextureImporter.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureCompiler.h"
#include "UObject/Package.h"
#include "VT/RuntimeVirtualTexture.h"
#include "VT/RuntimeVirtualTextureVolume.h"

namespace
{
const TCHAR* HoleMaskName = TEXT("T_L2_LandscapeHoles");
constexpr uint8 Hole = 255;
constexpr uint16 MidHeight = 32768; // a Landscape height value of 0 cm

/** The frame `Landscape` is in, in the region's terms (its quads are its hole mask's size). */
FL2LandscapeLayout FrameOf(const ALandscape* Landscape, const UTexture2D* Mask)
{
	FL2LandscapeLayout L;
	L.LocationCm = Landscape->GetActorLocation();
	L.Rotation = Landscape->GetActorRotation();
	L.Scale = Landscape->GetActorScale3D();
	L.Quads = Mask ? FIntPoint(Mask->Source.GetSizeX(), Mask->Source.GetSizeY()) : FIntPoint::ZeroValue;
	L.ComponentQuads = Landscape->ComponentSizeQuads;
	return L;
}

bool SameFrame(const FL2LandscapeLayout& A, const FL2LandscapeLayout& B)
{
	return A.LocationCm.Equals(B.LocationCm, 0.01) && A.Rotation.Equals(B.Rotation, 0.001) &&
	       A.Scale.Equals(B.Scale, 0.0001) && A.Quads == B.Quads && A.ComponentQuads == B.ComponentQuads;
}

/** Creates or resizes the hole mask: all holes until regions say otherwise. */
UTexture2D* MakeHoleMask(const FString& Folder, FIntPoint Quads)
{
	UPackage* Package = CreatePackage(*(Folder / HoleMaskName));
	Package->FullyLoad();
	UTexture2D* Mask = FindObject<UTexture2D>(Package, HoleMaskName);
	if (Mask && Mask->Source.GetSizeX() == Quads.X && Mask->Source.GetSizeY() == Quads.Y)
	{
		return Mask;
	}
	if (Mask == nullptr)
	{
		Mask = NewObject<UTexture2D>(Package, HoleMaskName, RF_Public | RF_Standalone);
	}
	TArray<uint8> Texels;
	Texels.Init(Hole, Quads.X * Quads.Y);
	Mask->PreEditChange(nullptr);
	Mask->Source.Init(Quads.X, Quads.Y, 1, 1, TSF_G8, Texels.GetData());
	Mask->SRGB = false;
	Mask->CompressionSettings = TC_Grayscale;
	Mask->MipGenSettings = TMGS_NoMipmaps;
	Mask->Filter = TF_Nearest;
	Mask->AddressX = TA_Clamp;
	Mask->AddressY = TA_Clamp;
	Mask->PostEditChange();
	FTextureCompilingManager::Get().FinishCompilation({Mask}); // the material samples it next
	Mask->MarkPackageDirty();
	return Mask;
}

FIntRect VertexRect(const FL2LandscapeRegion& R)
{
	return FIntRect(R.FirstVertex, R.FirstVertex + R.Vertices - FIntPoint(1, 1)); // inclusive
}

FIntRect QuadRect(const FL2LandscapeRegion& R)
{
	return FIntRect(R.FirstVertex, R.FirstVertex + R.Vertices - FIntPoint(2, 2)); // inclusive
}

/** The region's grids, size-checked. */
struct FGrids
{
	TArray<uint16> Heights;
	TArray<uint8> Visibility; // per region quad
	TArray<TArray<uint8>> Weights;
	int32 Holes = 0;
};

TValueOrError<FGrids, FString> ReadGrids(const FL2LandscapeRegion& R, const FString& Dir)
{
	FGrids G;
	const int32 Vertices = R.Vertices.X * R.Vertices.Y;
	const int32 Quads = R.RegionQuads().X * R.RegionQuads().Y;
	const auto Load = [&Dir](const FString& Rel, int64 Expected, TArray<uint8>& Out) -> TOptional<FString>
	{
		const FString Path = Dir / Rel;
		if (!FFileHelper::LoadFileToArray(Out, *Path))
		{
			return FString::Printf(TEXT("%s: cannot read"), *Path);
		}
		if (Out.Num() != Expected)
		{
			return FString::Printf(TEXT("%s: %d bytes, expected %lld"), *Path, Out.Num(), Expected);
		}
		return {};
	};
	TArray<uint8> Bytes;
	if (TOptional<FString> Error = Load(R.Heights, 2LL * Vertices, Bytes))
	{
		return MakeError(*Error);
	}
	G.Heights.SetNumUninitialized(Vertices);
	for (int32 K = 0; K < Vertices; ++K)
	{
		G.Heights[K] = static_cast<uint16>(Bytes[2 * K] | (Bytes[2 * K + 1] << 8)); // little-endian
	}
	if (TOptional<FString> Error = Load(R.Holes, Quads, G.Visibility))
	{
		return MakeError(*Error);
	}
	for (uint8& V : G.Visibility)
	{
		G.Holes += V != 0;
		V = V ? Hole : 0;
	}
	for (const FL2RegionLayer& Layer : R.Layers)
	{
		if (TOptional<FString> Error = Load(Layer.Weights, Vertices, G.Weights.AddDefaulted_GetRef()))
		{
			return MakeError(*Error);
		}
	}
	if (!G.Weights.IsEmpty())
	{
		for (int32 K = 0; K < Vertices; ++K)
		{
			int32 Sum = 0;
			for (const TArray<uint8>& W : G.Weights)
			{
				Sum += W[K];
			}
			if (Sum != 255)
			{
				return MakeError(FString::Printf(TEXT("%s: the layer weights at vertex (%d, %d) sum to %d, not 255"), *Dir,
				                                 R.FirstVertex.X + K % R.Vertices.X, R.FirstVertex.Y + K / R.Vertices.X, Sum));
			}
		}
	}
	return MakeValue(MoveTemp(G));
}

/** The components covering `Quads` (inclusive) that the Landscape lacks. */
TArray<FIntPoint> MissingComponents(const ALandscape* Landscape, const FIntRect& Quads)
{
	const ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	const int32 Size = Landscape->ComponentSizeQuads;
	TArray<FIntPoint> Keys;
	for (int32 CY = Quads.Min.Y / Size; CY <= Quads.Max.Y / Size; ++CY)
	{
		for (int32 CX = Quads.Min.X / Size; CX <= Quads.Max.X / Size; ++CX)
		{
			if (!Info->XYtoComponentMap.Contains(FIntPoint(CX, CY)))
			{
				Keys.Emplace(CX, CY);
			}
		}
	}
	return Keys;
}

/** Adds components at `Keys`, as the editor's New Landscape tool adds them region by region
 *  (LandscapeEditorDetailCustomization_NewLandscape.cpp). */
TArray<ULandscapeComponent*> AddComponents(ALandscape* Landscape, const TArray<FIntPoint>& Keys)
{
	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	ULandscapeSubsystem* Subsystem = Landscape->GetWorld()->GetSubsystem<ULandscapeSubsystem>();
	const int32 Size = Landscape->ComponentSizeQuads;
	TArray<ULandscapeComponent*> Added;
	Info->Modify();
	{
		for (const FIntPoint& Key : Keys)
		{
			const FIntPoint Base = Key * Size;
			ALandscapeProxy* Proxy = Subsystem->FindOrAddLandscapeProxy(Info, Base);
			if (Proxy == nullptr)
			{
				continue;
			}
			ULandscapeComponent* Component = NewObject<ULandscapeComponent>(Proxy, NAME_None, RF_Transactional);
			Component->Init(Base.X, Base.Y, Proxy->ComponentSizeQuads, Proxy->NumSubsections, Proxy->SubsectionSizeQuads);
			TArray<FColor> Heights;
			Heights.Init(LandscapeDataAccess::GetDefaultPackedHeightColor(),
			             FMath::Square((Component->SubsectionSizeQuads + 1) * Component->NumSubsections));
			Component->InitHeightmapData(Heights, true);
			Component->UpdateMaterialInstances();
			Info->XYtoComponentMap.Add(Key, Component);
			Info->XYtoAddCollisionMap.Remove(Key);
			Added.Add(Component);
		}
	}
	for (ULandscapeComponent* Component : Added)
	{
		Component->RegisterComponent();
	}
	for (ULandscapeComponent* Component : Added)
	{
		for (const ULandscapeEditLayerBase* EditLayer : Landscape->GetEditLayersConst())
		{
			TMap<UTexture2D*, UTexture2D*> Created;
			Component->AddDefaultLayerData(EditLayer->GetGuid(), {Component}, Created);
		}
		Component->UpdateCachedBounds();
		Component->UpdateBounds();
		Component->MarkRenderStateDirty();
	}
	return Added;
}

void SetMaskTexels(UTexture2D* Mask, const FIntRect& Quads, const TArray<uint8>& Values)
{
	const int32 Width = Mask->Source.GetSizeX();
	const int32 RowLength = Quads.Width() + 1;
	Mask->PreEditChange(nullptr);
	uint8* Texels = Mask->Source.LockMip(0);
	for (int32 J = Quads.Min.Y; J <= Quads.Max.Y; ++J)
	{
		FMemory::Memcpy(Texels + J * Width + Quads.Min.X, Values.GetData() + (J - Quads.Min.Y) * RowLength, RowLength);
	}
	Mask->Source.UnlockMip(0);
	Mask->PostEditChange();
	FTextureCompilingManager::Get().FinishCompilation({Mask});
	Mask->MarkPackageDirty();
}

/** Writes `Values` (row-major over `Rect`, inclusive vertices) into every component holding one of
 *  those vertices. UE's writes skip the left/top neighbour of a rect that starts on its edge, and that
 *  neighbour's copy is the one the merge keeps: left and top components have authority on a shared
 *  edge (ULandscapeEditLayerPersistent::GetRenderItems). So the rect grows by the neighbour's last
 *  interior column/row, which is read and written back unchanged. */
template <typename T, typename FRead, typename FWrite>
void WriteEveryCopy(int32 ComponentQuads, const FIntRect& Rect, const TArray<T>& Values, FRead&& Read, FWrite&& Write)
{
	FIntRect Grown = Rect;
	Grown.Min.X -= Rect.Min.X > 0 && Rect.Min.X % ComponentQuads == 0 ? 1 : 0;
	Grown.Min.Y -= Rect.Min.Y > 0 && Rect.Min.Y % ComponentQuads == 0 ? 1 : 0;
	const int32 Width = Rect.Width() + 1;
	if (Grown == Rect)
	{
		Write(Rect, Values.GetData(), Width);
		return;
	}
	const int32 GrownWidth = Grown.Width() + 1;
	TArray<T> Buffer;
	Buffer.SetNumZeroed(GrownWidth * (Grown.Height() + 1));
	TMap<FIntPoint, T> Current;
	Read(Grown, Current);
	for (const TPair<FIntPoint, T>& Pair : Current)
	{
		Buffer[(Pair.Key.Y - Grown.Min.Y) * GrownWidth + Pair.Key.X - Grown.Min.X] = Pair.Value;
	}
	for (int32 Row = 0; Row <= Rect.Height(); ++Row)
	{
		FMemory::Memcpy(&Buffer[(Rect.Min.Y - Grown.Min.Y + Row) * GrownWidth + Rect.Min.X - Grown.Min.X],
		                &Values[Row * Width], Width * sizeof(T));
	}
	Write(Grown, Buffer.GetData(), GrownWidth);
}

/** Heights or one weight layer (the visibility layer too) of the edit layer `Edit` works on. */
class FChannels
{
public:
	FChannels(FLandscapeEditDataInterface& InEdit, int32 InComponentQuads) : Edit(InEdit), ComponentQuads(InComponentQuads) {}

	void Heights(const FIntRect& Rect, const TArray<uint16>& Values)
	{
		WriteEveryCopy(ComponentQuads, Rect, Values,
		               [this](const FIntRect& R, TMap<FIntPoint, uint16>& Out) { Edit.GetHeightDataFast(R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, Out); },
		               [this](const FIntRect& R, const uint16* Data, int32 Stride)
		               { Edit.SetHeightData(R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, Data, Stride, true); });
	}

	void Weights(ULandscapeLayerInfoObject* Layer, const FIntRect& Rect, const TArray<uint8>& Values,
	             ELandscapeLayerPaintingRestriction Restriction = ELandscapeLayerPaintingRestriction::None)
	{
		WriteEveryCopy(ComponentQuads, Rect, Values,
		               [this, Layer](const FIntRect& R, TMap<FIntPoint, uint8>& Out)
		               { Edit.GetWeightDataFast(Layer, R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, Out); },
		               [this, Layer, Restriction](const FIntRect& R, const uint8* Data, int32 Stride)
		               { Edit.SetAlphaData(Layer, R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, Data, Stride, Restriction); });
	}

	/** What the components already there hold over `Rect`, `Default` where none is. */
	template <typename T>
	TArray<T> Existing(const FIntRect& Rect, T Default, ULandscapeLayerInfoObject* Layer) const
	{
		const int32 Width = Rect.Width() + 1;
		TArray<T> Values;
		Values.Init(Default, Width * (Rect.Height() + 1));
		TMap<FIntPoint, T> Current;
		if constexpr (std::is_same_v<T, uint16>)
		{
			Edit.GetHeightDataFast(Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y, Current);
		}
		else
		{
			Edit.GetWeightDataFast(Layer, Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y, Current);
		}
		for (const TPair<FIntPoint, T>& Pair : Current)
		{
			Values[(Pair.Key.Y - Rect.Min.Y) * Width + Pair.Key.X - Rect.Min.X] = Pair.Value;
		}
		return Values;
	}

private:
	FLandscapeEditDataInterface& Edit;
	int32 ComponentQuads;
};

/** The weight layers allocated in the edit layer `Guid` of the components around `Vertices`. */
TSet<ULandscapeLayerInfoObject*> AllocatedLayers(ULandscapeInfo* Info, const FIntRect& Vertices, const FGuid& Guid)
{
	TSet<ULandscapeComponent*> Components;
	Info->GetComponentsInRegion(Vertices.Min.X - 1, Vertices.Min.Y - 1, Vertices.Max.X, Vertices.Max.Y, Components);
	TSet<ULandscapeLayerInfoObject*> Layers;
	for (ULandscapeComponent* Component : Components)
	{
		for (const FWeightmapLayerAllocationInfo& Allocation : Component->GetWeightmapLayerAllocations(Guid))
		{
			if (Allocation.LayerInfo && Allocation.LayerInfo != ALandscapeProxy::VisibilityLayer)
			{
				Layers.Add(Allocation.LayerInfo);
			}
		}
	}
	return Layers;
}

/** A new component's data before it exists: its neighbours' values on the edges it will share with them
 *  (it takes authority over their right/bottom ones), a hole at the default height everywhere else. */
struct FSeed
{
	FIntRect Vertices;
	TArray<uint16> Heights;
	TArray<uint8> Visibility;
	TArray<TPair<ULandscapeLayerInfoObject*, TArray<uint8>>> Weights;
};

/** Merges the edit layer into the final heights, weights and collision of the components touching
 *  `Vertices` (inclusive): only those, so a region costs the same however large the Landscape gets. */
void Merge(ALandscape* Landscape, const FIntRect& Vertices)
{
	TSet<ULandscapeComponent*> Components; // a component whose last vertex row is Min.Y counts too
	Landscape->GetLandscapeInfo()->GetComponentsInRegion(Vertices.Min.X - 1, Vertices.Min.Y - 1, Vertices.Max.X, Vertices.Max.Y,
	                                                    Components);
	for (ULandscapeComponent* Component : Components)
	{
		Component->RequestHeightmapUpdate(true);
		Component->RequestWeightmapUpdate(true);
	}
	Landscape->ForceUpdateLayersContent();
	// Holes reach collision through the dominant-layer data, which the merge refreshes only for paint
	// strokes (GetPendingLayerCollisionDataUpdate): refresh it from the merged weights here.
	for (ULandscapeComponent* Component : Components)
	{
		Component->UpdateCollisionLayerData();
		if (ULandscapeHeightfieldCollisionComponent* Collision = Component->GetCollisionComponent())
		{
			Collision->RecreateCollision();
		}
	}
}

/** A layer's texture: `Folder`/Textures/T_<package>_<name>. */
/** The Landscape renders into RVT_L2_Landscape over the whole layout (not its current components: the
 *  volume stays put as batches add tiles), heights 0..65535 included. One volume, tagged. */
void VirtualTextureVolume(UWorld* World, ALandscape* Landscape, const FL2LandscapeLayout& Layout, const FString& Folder)
{
	URuntimeVirtualTexture* Texture = L2LandscapeMaterial::VirtualTexture(Folder);
	ARuntimeVirtualTextureVolume* Volume = nullptr;
	for (TActorIterator<ARuntimeVirtualTextureVolume> It(World); It && !Volume; ++It)
	{
		Volume = It->Tags.Contains(L2WorldLandscape::VirtualTextureTag) ? *It : nullptr;
	}
	if (Volume == nullptr)
	{
		Volume = World->SpawnActor<ARuntimeVirtualTextureVolume>();
		Volume->Tags.Add(L2WorldLandscape::VirtualTextureTag);
		Volume->SetActorLabel(TEXT("L2World_LandscapeRVT"));
	}
	const FTransform Box(Layout.Rotation, Landscape->GetActorTransform().TransformPosition(FVector(0.0, 0.0, -256.0)),
	                     FVector(Layout.Quads.X * Layout.Scale.X, Layout.Quads.Y * Layout.Scale.Y, 512.0 * Layout.Scale.Z));
	if (Volume->VirtualTextureComponent->GetVirtualTexture() != Texture ||
	    !Volume->GetActorTransform().Equals(Box, 1.0e-3))
	{
		Volume->VirtualTextureComponent->SetVirtualTexture(Texture);
		Volume->SetActorTransform(Box);
	}
	if (!Landscape->RuntimeVirtualTextures.Contains(Texture))
	{
		Landscape->Modify();
		Landscape->RuntimeVirtualTextures.Add(Texture);
		FProperty* Property = FindFProperty<FProperty>(ALandscapeProxy::StaticClass(), TEXT("RuntimeVirtualTextures"));
		FPropertyChangedEvent Event(Property);
		Landscape->PostEditChangeProperty(Event);
	}
}

UTexture2D* LayerTexture(const FString& Folder, const FL2RegionLayer& Layer, const FString& Workspace, FString& OutError)
{
	FString Name = TEXT("T_") + Layer.Texture.Replace(TEXT("."), TEXT("_"));
	Name = FPaths::MakeValidFileName(Name, TEXT('_'));
	FL2ObjectTexture Spec;
	Spec.UeName = Name;
	Spec.Source = Layer.Texture;
	Spec.Png = Layer.TexturePng;
	UPackage* Package = CreatePackage(*(Folder / TEXT("Textures") / Name));
	UTexture2D* Texture = L2Texture::Import(Package, FName(*Name), Workspace / Layer.TexturePng, Spec, OutError);
	if (Texture != nullptr)
	{
		FTextureCompilingManager::Get().FinishCompilation({Texture}); // the material samples it next
	}
	return Texture;
}
} // namespace

namespace L2WorldLandscape
{
TValueOrError<TArray<FIntPoint>, FString> PatchQuads(const FL2LandscapeRegion& Region, const FString& RegionDir,
                                                     TFunctionRef<bool(FIntPoint)> IsHole)
{
	TValueOrError<TArray<FL2TurnedQuad>, FString> Turned = LoadTurnedQuads(RegionDir / Region.Turned, Region);
	if (Turned.HasError())
	{
		return MakeError(Turned.StealError());
	}
	TArray<FIntPoint> Quads;
	for (const FL2TurnedQuad& Q : Turned.GetValue())
	{
		if (Q.DifferenceCm > L2Landscape::PatchToleranceCm && !IsHole(Q.Quad - Region.FirstVertex))
		{
			Quads.Add(Q.Quad);
		}
	}
	return MakeValue(MoveTemp(Quads));
}

UTexture2D* HoleMask(const FString& Folder)
{
	return LoadObject<UTexture2D>(nullptr, *(Folder / HoleMaskName + TEXT(".") + HoleMaskName), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

ALandscape* FindOrCreate(UWorld* World, const FL2LandscapeLayout& Layout, double CmPerUnit, const FString& Folder,
                         FString& OutError)
{
	for (TActorIterator<ALandscape> It(World); It; ++It)
	{
		if (It->Tags.Contains(Tag))
		{
			const FL2LandscapeLayout Found = FrameOf(*It, HoleMask(Folder));
			if (!SameFrame(Found, Layout))
			{
				OutError = FString::Printf(TEXT("the Landscape of %s is %s; this region's is %s"), *World->GetName(),
				                           *Found.Describe(), *Layout.Describe());
				return nullptr;
			}
			VirtualTextureVolume(World, *It, Layout, Folder);
			return *It;
		}
	}
	const int32 Size = Layout.ComponentQuads;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(Layout.LocationCm, Layout.Rotation);
	Landscape->SetActorRelativeScale3D(Layout.Scale);
	TMap<FGuid, TArray<uint16>> Heights;
	Heights.Add(FGuid(), {});
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> Layers;
	Layers.Add(FGuid(), {});
	// One component, in the world's corner: the editor's tool, too, imports a first block and adds the rest.
	Landscape->Import(FGuid::NewGuid(), 0, 0, Size, Size, 1, Size, Heights, nullptr, Layers,
	                  ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	Landscape->Tags.Add(Tag);
	Landscape->SetActorLabel(TEXT("L2World_Landscape"));
	UTexture2D* Mask = MakeHoleMask(Folder, Layout.Quads);
	if (L2LandscapeMaterial::Update(Landscape, Folder, Mask, CmPerUnit, OutError) == nullptr) // before any hole
	{
		Landscape->Destroy();
		return nullptr;
	}
	{
		FLandscapeEditDataInterface Edit(Landscape->GetLandscapeInfo());
		FScopedSetLandscapeEditingLayer Scope(Landscape, Landscape->GetEditLayerConst(0)->GetGuid());
		TArray<uint8> Holes;
		Holes.Init(Hole, FMath::Square(Size + 1));
		FChannels(Edit, Size).Weights(ALandscapeProxy::VisibilityLayer, FIntRect(0, 0, Size, Size), Holes);
	}
	Merge(Landscape, FIntRect(0, 0, Size, Size));
	VirtualTextureVolume(World, Landscape, Layout, Folder);
	return Landscape;
}

TValueOrError<FRegionResult, FString> WriteRegion(ALandscape* Landscape, const FL2LandscapeRegion& Region,
                                                  const FString& RegionDir, const FString& Workspace, const FString& Folder)
{
	UTexture2D* Mask = HoleMask(Folder);
	const FL2LandscapeLayout Frame = FrameOf(Landscape, Mask);
	if (!SameFrame(Frame, Region.Landscape))
	{
		return MakeError(FString::Printf(TEXT("%s: the Landscape is %s; the region's is %s"), *Region.Tile,
		                                 *Frame.Describe(), *Region.Landscape.Describe()));
	}
	TValueOrError<FGrids, FString> Read = ReadGrids(Region, RegionDir);
	if (Read.HasError())
	{
		return MakeError(Read.StealError());
	}
	FGrids Grids = Read.StealValue();
	FRegionResult Result;
	Result.Holes = Grids.Holes;
	TValueOrError<TArray<FIntPoint>, FString> Patches = L2WorldLandscape::PatchQuads(
		Region, RegionDir, [&](FIntPoint In) { return Grids.Visibility[In.Y * Region.RegionQuads().X + In.X] == Hole; });
	if (Patches.HasError())
	{
		return MakeError(FString::Printf(TEXT("%s: %s"), *Region.Tile, *Patches.GetError()));
	}
	for (const FIntPoint& Q : Patches.GetValue()) // holes in the Landscape, drawn by the patch
	{
		const FIntPoint In = Q - Region.FirstVertex;
		Grids.Visibility[In.Y * Region.RegionQuads().X + In.X] = Hole;
	}
	Result.Patched = Patches.GetValue().Num();

	ULandscapeInfo* Info = Landscape->GetLandscapeInfo();
	TArray<ULandscapeLayerInfoObject*> LayerInfos;
	for (const FL2RegionLayer& Layer : Region.Layers)
	{
		FString Error;
		UTexture2D* Texture = LayerTexture(Folder, Layer, Workspace, Error);
		if (Texture == nullptr)
		{
			return MakeError(FString::Printf(TEXT("%s: layer %s: %s"), *Region.Tile, *Layer.Name, *Error));
		}
		ULandscapeLayerInfoObject* LayerInfo = L2LandscapeMaterial::LayerInfo(Folder, Layer, Texture);
		LayerInfos.Add(LayerInfo);
		const FName Name(*Layer.Name);
		if (!Landscape->HasTargetLayer(Name))
		{
			Landscape->AddTargetLayer(Name, FLandscapeTargetLayerSettings(LayerInfo));
			Result.LayersAdded.Add(Layer.Name);
		}
		if (Layer.TextureMapAxis != 0 || Layer.UPan != 0.0 || Layer.VPan != 0.0 || Layer.TextureRotation != 0.0)
		{
			Result.Warnings.Add(FString::Printf(TEXT("%s: layer %s is drawn as an XY layer without pan or rotation "
			                                         "(axis %d, pan %g/%g, rotation %g: only that mapping is verified)"),
			                                    *Region.Tile, *Layer.Name, Layer.TextureMapAxis, Layer.UPan, Layer.VPan,
			                                    Layer.TextureRotation));
		}
	}
	if (!Result.LayersAdded.IsEmpty())
	{
		Info->UpdateLayerInfoMap(Landscape);
		for (int32 K = 0; K < Region.Layers.Num(); ++K)
		{
			const int32 Index = Info->GetLayerInfoIndex(FName(*Region.Layers[K].Name));
			if (Index != INDEX_NONE)
			{
				Info->Layers[Index].LayerInfoObj = LayerInfos[K];
			}
		}
	}

	const FIntRect Vertices = VertexRect(Region), Quads = QuadRect(Region);
	const int32 Size = Landscape->ComponentSizeQuads;
	const FGuid EditLayer = Landscape->GetEditLayerConst(0)->GetGuid();
	const TArray<FIntPoint> Missing = MissingComponents(Landscape, Quads);
	TArray<FSeed> Seeds;
	FIntRect Touched = Vertices;
	{
		FLandscapeEditDataInterface Edit(Info);
		FScopedSetLandscapeEditingLayer Scope(Landscape, EditLayer);
		const FChannels Channels(Edit, Size);
		for (const FIntPoint& Key : Missing)
		{
			FSeed& Seed = Seeds.AddDefaulted_GetRef();
			Seed.Vertices = FIntRect(Key * Size, Key * Size + FIntPoint(Size));
			Seed.Heights = Channels.Existing<uint16>(Seed.Vertices, MidHeight, nullptr);
			Seed.Visibility = Channels.Existing<uint8>(Seed.Vertices, Hole, ALandscapeProxy::VisibilityLayer);
			for (ULandscapeLayerInfoObject* Layer : AllocatedLayers(Info, Seed.Vertices, EditLayer))
			{
				Seed.Weights.Emplace(Layer, Channels.Existing<uint8>(Seed.Vertices, 0, Layer));
			}
			Touched.Union(Seed.Vertices);
		}
	}
	Result.ComponentsAdded = AddComponents(Landscape, Missing).Num();
	{
		FLandscapeEditDataInterface Edit(Info);
		FScopedSetLandscapeEditingLayer Scope(Landscape, EditLayer);
		FChannels Channels(Edit, Size);
		for (const FSeed& Seed : Seeds)
		{
			Channels.Heights(Seed.Vertices, Seed.Heights);
			Channels.Weights(ALandscapeProxy::VisibilityLayer, Seed.Vertices, Seed.Visibility);
			for (const TPair<ULandscapeLayerInfoObject*, TArray<uint8>>& Weights : Seed.Weights)
			{
				Channels.Weights(Weights.Key, Seed.Vertices, Weights.Value);
			}
		}
		Channels.Heights(Vertices, Grids.Heights);
		for (int32 K = 0; K < LayerInfos.Num(); ++K)
		{
			Channels.Weights(LayerInfos[K], Vertices, Grids.Weights[K]);
		}
		// A layer painted here before but not in this region: zero (a re-built region may have lost it).
		TArray<uint8> Zeros;
		Zeros.SetNumZeroed(Region.Vertices.X * Region.Vertices.Y);
		for (ULandscapeLayerInfoObject* Other : AllocatedLayers(Info, Vertices, EditLayer))
		{
			if (!LayerInfos.Contains(Other))
			{
				Channels.Weights(Other, Vertices, Zeros, ELandscapeLayerPaintingRestriction::ExistingOnly);
			}
		}
		Channels.Weights(ALandscapeProxy::VisibilityLayer, Quads, Grids.Visibility);
	}
	SetMaskTexels(Mask, Quads, Grids.Visibility);
	FString Error;
	if (L2LandscapeMaterial::Update(Landscape, Folder, Mask, Region.ScaleCmPerUnit, Error) == nullptr)
	{
		return MakeError(Error);
	}
	Merge(Landscape, Touched);
	UMaterial* PatchMaterial = L2LandscapeMaterial::PatchMaterial(Folder, L2LandscapeMaterial::VirtualTexture(Folder), Error);
	if (PatchMaterial == nullptr ||
	    !L2TerrainPatch::Update(Landscape, Region, Grids.Heights, Patches.GetValue(), Folder, PatchMaterial, Error))
	{
		return MakeError(FString::Printf(TEXT("%s: patch: %s"), *Region.Tile, *Error));
	}
	return MakeValue(MoveTemp(Result));
}
} // namespace L2WorldLandscape
