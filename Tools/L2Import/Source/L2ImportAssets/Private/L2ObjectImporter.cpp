#include "L2ObjectImporter.h"

#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "L2AssetPaths.h"
#include "L2MasterMaterials.h"
#include "L2Metadata.h"
#include "L2ObjectManifest.h"
#include "L2StaticMeshBuilder.h"
#include "L2TextureImporter.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

namespace
{
/** Grey for a material S3 found no texture for (a neutral stand-in, never black or a checkerboard). */
const FLinearColor StandInTint(0.5f, 0.5f, 0.5f, 1.f);

bool UsesOpacity(EL2MaterialKind Kind)
{
	return Kind == EL2MaterialKind::Masked || Kind == EL2MaterialKind::Translucent;
}

bool CastsShadow(EL2MaterialKind Kind)
{
	return Kind == EL2MaterialKind::Opaque || Kind == EL2MaterialKind::Masked;
}

/** "/Game/L2/…" with "/Game" replaced by the importer's content root. */
FString Rooted(const FString& ContentRoot, const FString& GamePath)
{
	check(GamePath.StartsWith(TEXT("/Game/")));
	return ContentRoot + GamePath.Mid(5);
}

template <typename T>
T* FindOrCreate(UPackage* Package, const FString& Name)
{
	if (T* Existing = FindObject<T>(Package, *Name))
	{
		return Existing;
	}
	return NewObject<T>(Package, *Name, RF_Public | RF_Standalone);
}
} // namespace

FL2ObjectImporter::FL2ObjectImporter(FString InWorkspace, FString InContentRoot, FL2MasterMaterials& InMasters)
	: Workspace(MoveTemp(InWorkspace)), ContentRoot(MoveTemp(InContentRoot)), Masters(InMasters)
{
}

FL2ObjectResult FL2ObjectImporter::Import(const FString& ObjectJsonRel, TArray<UPackage*>& OutPackages)
{
	FL2ObjectResult Result;
	Result.ObjectJson = ObjectJsonRel;
	TArray<UPackage*> Packages;
	ON_SCOPE_EXIT { OutPackages.Append(Packages); }; // on every return, failed or not
	auto Fail = [&Result](const FString& Error) {
		Result.Errors.Add(Error);
		Result.Assets.Reset();
		Result.Meshes.Reset();
		return Result;
	};
	const auto Loaded = LoadObjectManifest(Workspace / ObjectJsonRel);
	if (Loaded.HasError())
	{
		return Fail(Loaded.GetError());
	}
	const FL2ObjectManifest& Object = Loaded.GetValue();
	const auto Paths = FL2ObjectPaths::FromManifestPath(ObjectJsonRel);
	if (Paths.HasError())
	{
		return Fail(Paths.GetError());
	}
	auto PackageFor = [&](const FString& GamePath) {
		const FString Path = Rooted(ContentRoot, GamePath);
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		Packages.Add(Package);
		Result.Assets.Add(Path);
		return Package;
	};

	TMap<FString, UTexture2D*> Textures;
	for (const FL2ObjectTexture& Spec : Object.Textures)
	{
		FString Error;
		UTexture2D* Texture =
			L2Texture::Import(PackageFor(Paths.GetValue().Texture(Spec.UeName)), *Spec.UeName, Workspace / Spec.Png, Spec, Error);
		if (Texture == nullptr)
		{
			return Fail(Error);
		}
		Textures.Add(Spec.UeName, Texture);
	}

	TMap<FString, UMaterialInterface*> Instances;
	for (const FL2MaterialInstance& Mi : Object.Materials)
	{
		FString Error;
		const bool bWind = Object.Category == TEXT("Vegetation") && !Object.Object.StartsWith(TEXT("Brokentree"))
			&& (Mi.Kind == EL2MaterialKind::Opaque || Mi.Kind == EL2MaterialKind::Masked || Mi.Kind == EL2MaterialKind::Translucent);
		UMaterial* Parent = Masters.Get(Mi.Kind, Error, bWind);
		if (Parent == nullptr)
		{
			return Fail(Error);
		}
		UMaterialInstanceConstant* Instance =
			FindOrCreate<UMaterialInstanceConstant>(PackageFor(Paths.GetValue().Material(Mi.UeName)), Mi.UeName);
		Instance->PreEditChange(nullptr);
		UMaterialEditingLibrary::SetMaterialInstanceParent(Instance, Parent);
		UMaterialEditingLibrary::ClearAllMaterialInstanceParameters(Instance);
		Instance->BasePropertyOverrides = FMaterialInstanceBasePropertyOverrides();
		Instance->BasePropertyOverrides.bOverride_TwoSided = true;
		Instance->BasePropertyOverrides.TwoSided = Mi.bTwoSided || (bWind && Mi.Kind == EL2MaterialKind::Masked);
		if (Mi.Kind == EL2MaterialKind::Masked && Mi.AlphaCutoff.IsSet())
		{
			Instance->BasePropertyOverrides.bOverride_OpacityMaskClipValue = true;
			Instance->BasePropertyOverrides.OpacityMaskClipValue = *Mi.AlphaCutoff;
		}
		if (Mi.Kind != EL2MaterialKind::Invisible)
		{
			auto SetTexture = [&](const TCHAR* Param, const TOptional<FL2TexUse>& Use) {
				if (Use.IsSet())
				{
					UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, Param, Textures[Use->Texture]);
				}
			};
			SetTexture(L2MasterParams::BaseColor, Mi.BaseColor);
			if (!Mi.BaseColor.IsSet())
			{
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Instance, L2MasterParams::BaseColorTint, StandInTint);
			}
			if (UsesOpacity(Mi.Kind))
			{
				SetTexture(L2MasterParams::Opacity, Mi.Opacity);
			}
			SetTexture(L2MasterParams::Emissive, Mi.Emissive);
			SetTexture(L2MasterParams::EmissiveMask, Mi.EmissiveMask);
			UMaterialEditingLibrary::SetMaterialInstanceStaticSwitchParameterValue(Instance, L2MasterParams::HasEmissive,
			                                                                       Mi.Emissive.IsSet(),
			                                                                       EMaterialParameterAssociation::GlobalParameter, false);
			const FL2Flipbook Book = Mi.Flipbook.Get(FL2Flipbook());
			UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(
				Instance, L2MasterParams::Flipbook, FLinearColor(Book.Columns, Book.Rows, Book.Frames, Book.Fps));
			if (Mi.Uv.IsSet())
			{
				const FL2UvTransform& Uv = *Mi.Uv;
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(
					Instance, L2MasterParams::UVScaleOffset, FLinearColor(Uv.ScaleU, Uv.ScaleV, Uv.OffsetU, Uv.OffsetV));
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Instance, L2MasterParams::UVPan,
				                                                                 FLinearColor(Uv.PanU, Uv.PanV, 0.f, 0.f));
			}
		}
		L2Metadata::Set(Instance, L2Metadata::Source, Mi.Source);
		L2Metadata::Set(Instance, L2Metadata::Approximations, FString::Join(Mi.Approximations, TEXT("\n")));
		for (const FString& Note : Mi.Approximations)
		{
			Result.Warnings.Add(FString::Printf(TEXT("%s: %s"), *Mi.UeName, *Note));
		}
		UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
		Instance->PostEditChange();
		Instance->MarkPackageDirty();
		Instances.Add(Mi.UeName, Instance);
	}

	FString Error;
	UMaterial* Invisible = Masters.Get(EL2MaterialKind::Invisible, Error);
	if (Invisible == nullptr)
	{
		return Fail(Error);
	}
	for (const FL2ObjectMesh& Mesh : Object.Meshes)
	{
		auto Description = L2StaticMesh::Describe(Workspace / Mesh.Gltf, Object, Mesh, Result.Warnings);
		if (Description.HasError())
		{
			return Fail(Description.GetError());
		}
		TArray<FL2SectionSetup> Sections;
		for (const FL2MeshSlot& Slot : Mesh.Slots)
		{
			const FL2MaterialInstance* Mi = Slot.Material.IsSet() ? Object.FindMaterial(*Slot.Material) : nullptr;
			Sections.Add({Mi ? Instances[Mi->UeName] : Invisible, Slot.bCollision,
			              Mi != nullptr && CastsShadow(Mi->Kind)});
		}
		UStaticMesh* Built = L2StaticMesh::Build(PackageFor(Paths.GetValue().Mesh(Mesh.UeName)), *Mesh.UeName,
		                                         Description.StealValue(), Sections, Error);
		if (Built == nullptr)
		{
			return Fail(Error);
		}
		L2Metadata::Set(Built, L2Metadata::Source, Object.SourcePackage + TEXT(".") + Mesh.Name);
		const FBox Box = Built->GetBoundingBox();
		Result.Meshes.Add({Mesh.UeName, FVector3f(Box.Min), FVector3f(Box.Max),
		                   Built->GetRenderData()->LODResources[0].Sections.Num()});
	}
	return Result;
}
