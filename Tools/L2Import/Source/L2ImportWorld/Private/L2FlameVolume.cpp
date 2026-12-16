#include "L2FlameVolume.h"
#include "Materials/MaterialExpressionObjectRadius.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "L2Effects.h"
#include "FileHelpers.h"
#include "ShaderCompiler.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "NiagaraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "UObject/Package.h"

namespace L2FlameVolume
{
// Front faces of an axis-aligned 1 m cube provide the ray entry. Integrate
// rising, displaced density along the visible chord of the plume.
static const TCHAR* FlameCode = TEXT(R"SHADER(
float3 start = Entry*.01;
float3 dir = -normalize(ViewDir);
float t = Seconds + frac(dot(Centre.xy,float2(.00213,.00317)))*19.;
float3 exitT = ((step(0.,dir)-.5)-start) / (dir+1.e-7);
float span = max(0.,min(exitT.x,min(exitT.y,exitT.z)));
// A cube's edge is 2R/sqrt(3). Respect the actual scale at each placement.
float depthScale = BoundsRadius*1.15470054*max(.001,abs(dot(dir,View.ViewForward)));
span = min(span, max(0.,OpaqueZ-FrontZ)/max(.001,depthScale));
if (span<=0.) return float3(0,0,0);
// Reconstruct a rounded cross-section from the SAME client frame on both axes.
// The source flame spans 222.22 by 449.00 cm with its base UV at .8825.
// Glow spans 284.99 by 560.28 cm. Centre it on the fire instead of the
// separate offset quad used in the original mesh.
float frame = floor(frac(t * (30.0 / 16.0)) * 16.);
float2 cell = float2(fmod(frame,4.),floor(frame*.25));
float ds = span/56.;
float3 peak = 0;
float3 column = 0;
float3 halo = 0;
[loop] for (int j=0; j<56; ++j)
{
    float3 pos = start+dir*((j+.5)*ds);
    float h = pos.z+.5;
    float2 q = pos.xy-Air.xy*Air.z*.018*h*h;
    float radius = length(q);
    if (radius>.32 || h>.965) continue;
    // Tilt the depth axis to avoid mirrored lobes in diagonal views.
    float2 axes = float2(.94*q.x-.342*q.y,.342*q.x+.94*q.y);
    float2 u = .5-axes*float2(1.,1.16)*(440./222.22);
    float v = .8825-h*(440./449.);
    if (all(abs(u-.5)<.492) && v>.004 && v<.996)
    {
        float3 a = Texture2DSampleLevel(Atlas,AtlasSampler,(cell+float2(u.x,v))*.25,0).rgb;
        float3 b = Texture2DSampleLevel(Atlas,AtlasSampler,(cell+float2(u.y,v))*.25,0).rgb;
        float foot = smoothstep(.0,.062,h);
        float3 fire = min(a,b)*foot*(1.-smoothstep(.085+.08*foot,.16+.08*foot,radius));
        peak = max(peak,fire);
        column += ds*fire;
    }
    // Radial integration keeps the soft client glow attached through a full orbit.
    float2 uv = float2(.5+radius*(440./284.99),.758-h*(440./560.28));
    float3 glow = Texture2DSampleLevel(Glow,GlowSampler,uv,0).rgb;
    halo += ds*glow*smoothstep(0.,.09,h)*(1.-smoothstep(.72,.955,h));
}
// Preserve fine tongues from the source even where the volume gets very thin.
return peak*.37+column*2.85+halo*.46;
)SHADER");

UMaterial* Build(const FString& Folder, bool bBrazier)
{
	const FString Name = bBrazier ? TEXT("M_L2_AstralBrazier") : TEXT("M_L2_TorchVolume");
	UPackage* P = CreatePackage(*(Folder / Name));
	P->FullyLoad();
	auto* M = FindObject<UMaterial>(P, *Name);
	if (M && L2Metadata::Get(M, TEXT("L2.Volume")) == TEXT("10")) return M;
	const FString AtlasName = TEXT("/Game/L2/Environment/Props/Common/Default_Flame01/Textures/T_de_fire_0000.T_de_fire_0000");
	auto* Frames = LoadObject<UTexture2D>(nullptr, *AtlasName);
	auto* GlowTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/L2/Environment/Props/Common/Default_Flame01/Textures/T_de_fire_glow.T_de_fire_glow"));
	if (!Frames || !GlowTexture) return nullptr;
	if (!M) M = NewObject<UMaterial>(P, *Name, RF_Public | RF_Standalone);
	M->PreEditChange(nullptr);
	UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
	M->BlendMode = BLEND_Additive;
	M->SetShadingModel(MSM_Unlit);
	M->TwoSided = false;
	FL2MaterialGraph G(M);
	auto* Node = G.Make<UMaterialExpressionCustom>();
	Node->Description = TEXT("L2 plume integration");
	Node->Code = FlameCode;
	Node->OutputType = CMOT_Float3;
	Node->Inputs.Reset();
	auto Input = [Node](FName NameIn, UMaterialExpression* Expr)
	{
		auto& Pin = Node->Inputs.AddDefaulted_GetRef();
		Pin.InputName = NameIn;
		Pin.Input.Connect(0, Expr);
	};
	auto* Atlas = G.Make<UMaterialExpressionTextureObject>();
	Atlas->Texture = Frames;
	Input(TEXT("Atlas"), Atlas);
	auto* Glow = G.Make<UMaterialExpressionTextureObject>();
	Glow->Texture = GlowTexture;
	Input(TEXT("Glow"), Glow);
	Input(TEXT("Entry"), G.Make<UMaterialExpressionLocalPosition>());
	Input(TEXT("ViewDir"), G.Make<UMaterialExpressionCameraVectorWS>());
	Input(TEXT("OpaqueZ"), G.Make<UMaterialExpressionSceneDepth>());
	Input(TEXT("FrontZ"), G.Make<UMaterialExpressionPixelDepth>());
	auto* Clock = G.Make<UMaterialExpressionTime>();
	Clock->bIgnorePause = true;
	Input(TEXT("Seconds"), Clock);
	auto* Wind = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/L2/Materials/Masters/MPC_L2_Wind.MPC_L2_Wind"), nullptr, LOAD_NoWarn);
	if (Wind)
	{
		auto* Air = G.Make<UMaterialExpressionCollectionParameter>();
		Air->Collection = Wind;
		Air->ParameterName = TEXT("Wind");
		Air->ParameterId = Wind->GetParameterId(Air->ParameterName);
		Input(TEXT("Air"), Air);
	}
	else Input(TEXT("Air"), G.Vector(TEXT("FallbackWind"), FLinearColor(1.f,0.f,.5f,0.f)));
	Input(TEXT("Centre"), G.Make<UMaterialExpressionObjectPositionWS>());
	Input(TEXT("BoundsRadius"), G.Make<UMaterialExpressionObjectRadius>());
	G.Output(Node, TEXT(""), MP_EmissiveColor);
	if (!G.Ok()) return nullptr;
	UMaterialEditingLibrary::LayoutMaterialExpressions(M);
	L2Metadata::Set(M, TEXT("L2.Volume"), TEXT("10"));
	M->PostEditChange();
	M->MarkPackageDirty();
	return M;
}

void Attach(ANiagaraActor* Actor, UMaterial* Material, bool bBrazier)
{
	auto* C = NewObject<UStaticMeshComponent>(Actor, TEXT("FlameVolume"), RF_Transactional);
	Actor->AddInstanceComponent(C);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(Actor->GetRootComponent());
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(false);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
	C->SetMaterial(0,Material);
	C->SetUsingAbsoluteRotation(true);
	constexpr float Size = 4.4f;
	C->SetRelativeScale3D(FVector(Size));
	C->SetRelativeLocation(Actor->GetActorQuat().UnrotateVector(FVector(0,0,Size*50.f)));
	C->RegisterComponent();
}
}

// Rebuild the shared materials without touching placements or editor changes.
bool L2Effects::RefreshFlames(const FString& Folder)
{
	TArray<UPackage*> Packages;
	for (bool bBrazier : {false,true})
	{
		UMaterial* M = L2FlameVolume::Build(Folder,bBrazier);
		if (!M) return false;
		Packages.Add(M->GetOutermost());
	}
	GShaderCompilingManager->FinishAllCompilation();
	return UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
}
