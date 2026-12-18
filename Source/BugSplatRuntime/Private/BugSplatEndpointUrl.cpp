// Copyright BugSplat. All Rights Reserved.

#include "BugSplatEndpointUrl.h"

const TCHAR* FBugSplatEndpointUrl::SchemeVariableName = TEXT("BUGSPLAT_SCHEME");
const TCHAR* FBugSplatEndpointUrl::PortVariableName = TEXT("BUGSPLAT_PORT");

FString FBugSplatEndpointUrl::Create(const FString& Database, const FString& App, const FString& Version, const FString& Scheme, const FString& Port)
{
	const FString UrlScheme = IsValidScheme(Scheme) ? Scheme.ToLower() : FString(TEXT("https"));
	const FString UrlPort = IsValidPort(Port) ? TEXT(":") + Port : FString();

	return FString::Printf(
		TEXT("%s://%s.bugsplat.com%s/post/ue4/%s/%s"),
		*UrlScheme,
		*Database,
		*UrlPort,
		*App.Replace(TEXT(" "), TEXT("%20")),
		*Version.Replace(TEXT(" "), TEXT("%20")));
}

bool FBugSplatEndpointUrl::IsValidScheme(const FString& Scheme)
{
	return Scheme.Equals(TEXT("http"), ESearchCase::IgnoreCase) || Scheme.Equals(TEXT("https"), ESearchCase::IgnoreCase);
}

bool FBugSplatEndpointUrl::IsValidPort(const FString& Port)
{
	if (Port.IsEmpty() || Port.Len() > 5)
	{
		return false;
	}

	int32 Value = 0;
	for (const TCHAR Char : Port)
	{
		if (Char < TEXT('0') || Char > TEXT('9'))
		{
			return false;
		}
		Value = Value * 10 + (Char - TEXT('0'));
	}

	return Value >= 1 && Value <= 65535;
}
