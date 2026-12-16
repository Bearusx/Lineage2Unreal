// Master materials made in code: one per kind, parameters, blend modes, version-driven rebuild.
#include "L2MasterMaterials.h"
#include "L2Metadata.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
const EL2MaterialKind AllKinds[] = {EL2MaterialKind::Opaque,   EL2MaterialKind::Masked,   EL2MaterialKind::Translucent,
                                    EL2MaterialKind::Additive, EL2MaterialKind::Modulate, EL2MaterialKind::Invisible};
const TCHAR* TestFolder = TEXT("/Temp/L2ImportTests/Masters");
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2MastersTest, "L2Import.Assets.Masters",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FL2MastersTest::RunTest(const FString& Parameters)
{
	FL2MasterMaterials Masters(TestFolder);
	TMap<EL2MaterialKind, EBlendMode> Blend = {
		{EL2MaterialKind::Opaque, BLEND_Opaque},     {EL2MaterialKind::Masked, BLEND_Masked},
		{EL2MaterialKind::Translucent, BLEND_Translucent}, {EL2MaterialKind::Additive, BLEND_Additive},
		{EL2MaterialKind::Modulate, BLEND_Modulate}, {EL2MaterialKind::Invisible, BLEND_Masked}};
	for (const EL2MaterialKind Kind : AllKinds)
	{
		FString Error;
		UMaterial* M = Masters.Get(Kind, Error);
		if (!TestNotNull(LexToString(Kind), M))
		{
			AddError(Error);
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s name"), LexToString(Kind)), M->GetName(),
		          FString::Printf(TEXT("M_L2_%s"), LexToString(Kind)));
		TestTrue(FString::Printf(TEXT("%s blend"), LexToString(Kind)), M->BlendMode == Blend[Kind]);
		TestEqual(FString::Printf(TEXT("%s version"), LexToString(Kind)), L2Metadata::Get(M, L2Metadata::MasterVersion),
		          FString::FromInt(FL2MasterMaterials::Version));
		TArray<FName> Textures, Vectors, Switches;
		UMaterialEditingLibrary::GetTextureParameterNames(M, Textures);
		UMaterialEditingLibrary::GetVectorParameterNames(M, Vectors);
		UMaterialEditingLibrary::GetStaticSwitchParameterNames(M, Switches);
		if (Kind == EL2MaterialKind::Invisible)
		{
			TestEqual(TEXT("invisible has no textures"), Textures.Num(), 0);
			continue;
		}
		for (const TCHAR* Name : {L2MasterParams::BaseColor, L2MasterParams::Emissive, L2MasterParams::EmissiveMask})
		{
			TestTrue(FString::Printf(TEXT("%s has %s"), LexToString(Kind), Name), Textures.Contains(FName(Name)));
		}
		const bool bHasOpacity = Kind == EL2MaterialKind::Masked || Kind == EL2MaterialKind::Translucent;
		TestEqual(FString::Printf(TEXT("%s opacity param"), LexToString(Kind)),
		          Textures.Contains(FName(L2MasterParams::Opacity)), bHasOpacity);
		for (const TCHAR* Name :
		     {L2MasterParams::BaseColorTint, L2MasterParams::UVScaleOffset, L2MasterParams::UVPan, L2MasterParams::Flipbook})
		{
			TestTrue(FString::Printf(TEXT("%s has %s"), LexToString(Kind), Name), Vectors.Contains(FName(Name)));
		}
		TestTrue(FString::Printf(TEXT("%s has HasEmissive"), LexToString(Kind)),
		         Switches.Contains(FName(L2MasterParams::HasEmissive)));
		// A mask may only pick channels its input's pin carries (a VectorParameter's default pin is RGB,
		// so `.a` from it fails to compile on a renderer — which this headless pass has not got).
		for (UMaterialExpression* E : M->GetExpressions())
		{
			const UMaterialExpressionComponentMask* Mask = Cast<UMaterialExpressionComponentMask>(E);
			if (!Mask || !Mask->Input.Expression)
			{
				continue;
			}
			const FExpressionOutput& Pin = Mask->Input.Expression->GetOutputs()[Mask->Input.OutputIndex];
			const bool bAll = Pin.Mask == 0 || ((!Mask->R || Pin.MaskR) && (!Mask->G || Pin.MaskG) &&
			                                    (!Mask->B || Pin.MaskB) && (!Mask->A || Pin.MaskA));
			TestTrue(FString::Printf(TEXT("%s: mask %s reads only channels pin '%s' of %s has"), LexToString(Kind),
			                         *Mask->GetName(), *Pin.OutputName.ToString(), *Mask->Input.Expression->GetName()),
			         bAll);
		}
	}

	// Same version: the same object, untouched. Older version stored: rebuilt in place.
	FString Error;
	UMaterial* Opaque = Masters.Get(EL2MaterialKind::Opaque, Error);
	TestTrue(TEXT("cached"), Masters.Get(EL2MaterialKind::Opaque, Error) == Opaque);
	L2Metadata::Set(Opaque, L2Metadata::MasterVersion, TEXT("0"));
	FL2MasterMaterials Fresh(TestFolder);
	UMaterial* Rebuilt = Fresh.Get(EL2MaterialKind::Opaque, Error);
	TestTrue(TEXT("rebuilt in place"), Rebuilt == Opaque);
	TestEqual(TEXT("version updated"), L2Metadata::Get(Rebuilt, L2Metadata::MasterVersion),
	          FString::FromInt(FL2MasterMaterials::Version));
	TArray<FName> Textures;
	UMaterialEditingLibrary::GetTextureParameterNames(Rebuilt, Textures);
	TestEqual(TEXT("no duplicated nodes"), Textures.Num(), 3);

	// What needs saving (2B M1, M13): a master made or rebuilt is handed out once, so the run saves it
	// right away; one found up to date is never handed out (not re-saved every run).
	TestEqual(TEXT("rebuilt master to save"), Fresh.TakeChanged(), TArray<UPackage*>{Rebuilt->GetPackage()});
	TestEqual(TEXT("handed out once"), Fresh.TakeChanged().Num(), 0);
	FL2MasterMaterials Again(TestFolder);
	Again.Get(EL2MaterialKind::Opaque, Error);
	TestEqual(TEXT("up to date: nothing to save"), Again.TakeChanged().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FL2MastersCompileTest, "L2Import.Render.Masters",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Needs a renderer (test.sh runs L2Import.Render.* without -nullrhi): every master compiles cleanly. */
bool FL2MastersCompileTest::RunTest(const FString& Parameters)
{
	if (!FApp::CanEverRender())
	{
		AddError(TEXT("no renderer: run with unreal/scripts/test.sh, which runs L2Import.Render.* with one"));
		return false;
	}
	FL2MasterMaterials Masters(TestFolder);
	for (const EL2MaterialKind Kind : AllKinds)
	{
		FString Error;
		UMaterial* M = Masters.Get(Kind, Error);
		if (!TestNotNull(LexToString(Kind), M))
		{
			AddError(Error);
			continue;
		}
		const TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(M);
		for (const FString& E : Errors)
		{
			AddError(FString::Printf(TEXT("%s: %s"), LexToString(Kind), *E));
		}
		TestEqual(FString::Printf(TEXT("%s compiles"), LexToString(Kind)), Errors.Num(), 0);
	}
	return true;
}

#endif
