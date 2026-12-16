#include "L2ImportCommandlet.h"

#include "L2ImportRun.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(L2ImportCommandlet)

UL2ImportCommandlet::UL2ImportCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UL2ImportCommandlet::Main(const FString& Params)
{
	const auto Args = L2ImportRun::ParseArgs(Params);
	if (Args.HasError())
	{
		UE_LOG(LogTemp, Error, TEXT("L2Import: %s"), *Args.GetError());
		return 2;
	}
	const auto Report = L2ImportRun::Run(Args.GetValue().Options);
	if (Report.HasError())
	{
		UE_LOG(LogTemp, Error, TEXT("L2Import: %s"), *Report.GetError());
		return 2;
	}
	FString Error;
	if (!Report.GetValue().WriteAtomic(Args.GetValue().ReportPath, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("L2Import: %s"), *Error);
		return 2;
	}
	const int32 Failed = Report.GetValue().FailedCount();
	UE_LOG(LogTemp, Display, TEXT("L2Import: %d objects, %d failed, %.1f s, report %s"), Report.GetValue().Objects.Num(),
	       Failed, Report.GetValue().Seconds, *Args.GetValue().ReportPath);
	return Failed == 0 ? 0 : 1;
}
