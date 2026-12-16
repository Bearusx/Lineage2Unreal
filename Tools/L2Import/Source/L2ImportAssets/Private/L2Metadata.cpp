#include "L2Metadata.h"

#include "UObject/MetaData.h"
#include "UObject/Package.h"

namespace L2Metadata
{
void Set(UObject* Object, const TCHAR* Key, const FString& Value)
{
	Object->GetPackage()->GetMetaData().SetValue(Object, Key, *Value);
}

FString Get(const UObject* Object, const TCHAR* Key)
{
	const FString* Value = Object->GetPackage()->GetMetaData().FindValue(Object, Key);
	return Value ? *Value : FString();
}
} // namespace L2Metadata
