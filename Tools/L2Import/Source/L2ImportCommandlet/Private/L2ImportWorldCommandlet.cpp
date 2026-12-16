#include "L2ImportWorldCommandlet.h"

#include "HAL/IConsoleManager.h"
#include "L2WorldRun.h"
#include "L2Effects.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(L2ImportWorldCommandlet)

UL2ImportWorldCommandlet::UL2ImportWorldCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UL2ImportWorldCommandlet::Main(const FString& Params)
{
	if (FParse::Param(*Params, TEXT("FlamesOnly")))
	{
		return L2Effects::RefreshFlames(TEXT("/Game/L2/FX")) ? 0 : 1;
	}
	const auto Args = L2WorldRun::ParseArgs(Params);
	if (Args.HasError())
	{
		UE_LOG(LogTemp, Error, TEXT("L2ImportWorld: %s"), *Args.GetError());
		return 2;
	}
	// The Landscape merge renders a view; in a commandlet the volumetric fog part of a view is never
	// set up, and reading it crashes the render thread (UE 5.9, FViewInfo::SetupVolumetricFogUniform-
	// BufferParameters). Nothing here needs fog.
	if (IConsoleVariable* Fog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog")))
	{
		Fog->Set(0, ECVF_SetByCode);
	}
	const auto Report = L2WorldRun::Run(Args.GetValue().Options);
	if (Report.HasError())
	{
		UE_LOG(LogTemp, Error, TEXT("L2ImportWorld: %s"), *Report.GetError());
		return 2;
	}
	FString Error;
	if (!Report.GetValue().WriteAtomic(Args.GetValue().ReportPath, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("L2ImportWorld: %s"), *Error);
		return 2;
	}
	const int32 Failed = Report.GetValue().FailedCount();
	UE_LOG(LogTemp, Display, TEXT("L2ImportWorld: %s %d tiles, %d failed, %d packages saved, %.1f s, report %s"),
	       *Report.GetValue().Mode, Report.GetValue().Tiles.Num(), Failed, Report.GetValue().Saved.Num(),
	       Report.GetValue().Seconds, *Args.GetValue().ReportPath);
	if (const TOptional<FIntPoint>& Daylight = Report.GetValue().Daylight)
	{
		UE_LOG(LogTemp, Display, TEXT("L2ImportWorld: daylight rig: %d actors made, %d stray removed"), Daylight->X, Daylight->Y);
	}
	return Failed == 0 ? 0 : 1;
}
