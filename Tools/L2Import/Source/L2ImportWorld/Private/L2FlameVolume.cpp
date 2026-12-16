#include "L2FlameVolume.h"
#include "L2MaterialGraph.h"
#include "L2Metadata.h"
#include "NiagaraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "UObject/Package.h"

namespace L2FlameVolume
{
// Front faces of an axis-aligned 1 m cube provide the ray entry. Integrate
// rising, displaced density along the visible chord of the plume.
static const TCHAR* FlameCode = TEXT(R"SHADER(
float3 start = Entry * 0.01;
float3 dir = -normalize(ViewDir);
float t = Seconds + frac(dot(Centre.xy,float2(0.0173,0.0231))) * 13.0;
float3 endT = (sign(dir)*0.5-start) / (dir + 0.000001);
float span = min(endT.x,min(endT.y,endT.z));
float3 sum = 0;
float tr = 1;
float stepLen = max(0.0,span)/40.0;
float2 swirl = float2(cos(t*2.7),sin(t*2.7));
[loop] for (int j=0;j<40;j++)
{
    float3 p = start + dir * ((j+0.5)*stepLen);
    float h = p.z + 0.5;
    float2 q = p.xy;
    float lift = h*9.0-t*5.3;
    q -= h * float2(0.081*sin(lift+sin(2.1*t)),0.057*cos(1.37*lift+0.9*t));
    float a = h*6.8-t*2.7+0.52*sin(lift*1.14);
    float3 eddy = float3(q*29.0, h*17.0-t*7.3);
    q += sin(eddy.zx + 1.36*sin(eddy.yz))*0.021*(0.5+h);
    q += cos(eddy.yz*2.4+sin(eddy.zx*1.8))*.009;
    float2 arm = float2(cos(a),sin(a))*(0.046+0.097*sin(3.14*h));
    float3 v = float3(q*17.0,h*12.0-t*8.0);
    float turbulence = dot(sin(v+sin(v.yzx*1.63)),cos(v.zxy*1.23)) * 0.32;
    float r = length(q);
    float d = r;
    if (Magic>0.5)
    {
        float filaments = min(length(q-arm),length(q+arm*0.72+0.048*sin(eddy.zx)));
        d = min(r*1.25,filaments*1.48+0.027*sin(eddy.z*1.13));
    }
    else
    {
        float2 fork = swirl*0.095;
        d = min(r,min(length(q-fork),length(q+fork))*1.55+0.045);
    }
    float radius = (0.183-0.155*h)*sqrt(saturate(h*12.0+0.18));
    float heat = saturate(1.0-d/max(radius,0.02)+0.63*turbulence-h*0.19);
    heat *= smoothstep(0.0,0.045,h)*(1.0-smoothstep(0.60,0.94,h));
    float density = smoothstep(0.04,0.75,heat);
    float3 edge = lerp(float3(1.0,0.065,0.003),float3(0.36,0.025,1.0),Magic);
    float3 core = lerp(float3(1.0,0.72,0.265),float3(0.08,0.92,1.0),Magic);
    float3 col = lerp(edge,core,smoothstep(0.18,0.9,heat));
    float alpha = 1.0-exp(-density*stepLen*16.0);
    sum += tr*alpha*col*(0.85+1.85*heat);
    tr *= 1.0-alpha;
}
return sum;
)SHADER");

UMaterial* Build(const FString& Folder, bool bMagic)
{
	const FString Name = bMagic ? TEXT("M_L2_AstralBrazier") : TEXT("M_L2_TorchVolume");
	UPackage* P = CreatePackage(*(Folder / Name));
	P->FullyLoad();
	auto* M = FindObject<UMaterial>(P, *Name);
	if (M && L2Metadata::Get(M, TEXT("L2.Volume")) == TEXT("2")) return M;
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
	Input(TEXT("Entry"), G.Make<UMaterialExpressionLocalPosition>());
	Input(TEXT("ViewDir"), G.Make<UMaterialExpressionCameraVectorWS>());
	Input(TEXT("Seconds"), G.Make<UMaterialExpressionTime>());
	Input(TEXT("Centre"), G.Make<UMaterialExpressionObjectPositionWS>());
	Input(TEXT("Magic"), G.Scalar(TEXT("Magic"), bMagic ? 1.f : 0.f));
	G.Output(Node, TEXT(""), MP_EmissiveColor);
	if (!G.Ok()) return nullptr;
	UMaterialEditingLibrary::LayoutMaterialExpressions(M);
	L2Metadata::Set(M, TEXT("L2.Volume"), TEXT("2"));
	M->PostEditChange();
	M->MarkPackageDirty();
	return M;
}

void Attach(ANiagaraActor* Actor, UMaterial* Material, bool bMagic)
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
	const float Size = bMagic ? 1.94f : 1.46f;
	C->SetRelativeScale3D(FVector(Size));
	C->SetRelativeLocation(FVector(0,0,Size*50.f));
	C->RegisterComponent();
}
}
