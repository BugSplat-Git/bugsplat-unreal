// Copyright BugSplat. All Rights Reserved.

#include "BugSplatHostOverride.h"

#include "HAL/PlatformMisc.h"

const TCHAR* FBugSplatHostOverride::EnvironmentVariableName = TEXT("BUGSPLAT_HOST");

namespace
{
	// The host from scheme://[user@]host[:port][/path][?query], lowercased. Parsed so a path,
	// query or userinfo can't spoof the domain check.
	FString UrlHost(const FString& Url)
	{
		int32 Start = Url.Find(TEXT("://"), ESearchCase::CaseSensitive);
		Start = Start == INDEX_NONE ? 0 : Start + 3;

		int32 AuthorityEnd = Url.Len();
		for (int32 Index = Start; Index < Url.Len(); ++Index)
		{
			const TCHAR Char = Url[Index];
			if (Char == TEXT('/') || Char == TEXT('?') || Char == TEXT('#'))
			{
				AuthorityEnd = Index;
				break;
			}
		}

		FString Authority = Url.Mid(Start, AuthorityEnd - Start);

		int32 At = INDEX_NONE;
		if (Authority.FindChar(TEXT('@'), At))
		{
			Authority.RightChopInline(At + 1);
		}

		int32 Colon = INDEX_NONE;
		if (Authority.FindChar(TEXT(':'), Colon))
		{
			Authority.LeftInline(Colon);
		}

		return Authority.ToLower();
	}
}

FString FBugSplatHostOverride::GetDefaultBaseUrl(const FString& Database)
{
	return FString::Printf(TEXT("https://%s.bugsplat.com"), *Database);
}

FString FBugSplatHostOverride::GetBaseUrl(const FString& Database, const FString& OverrideValue)
{
	const FString Override = SanitizeOverride(OverrideValue);
	return Override.IsEmpty() ? GetDefaultBaseUrl(Database) : Override;
}

FString FBugSplatHostOverride::CreateEndpointUrl(const FString& BaseUrl, const FString& App, const FString& Version)
{
	return FString::Printf(
		TEXT("%s/post/ue4/%s/%s"),
		*BaseUrl,
		*App.Replace(TEXT(" "), TEXT("%20")),
		*Version.Replace(TEXT(" "), TEXT("%20")));
}

FString FBugSplatHostOverride::SanitizeOverride(const FString& OverrideValue)
{
	FString Value = OverrideValue.TrimStartAndEnd();
	while (Value.EndsWith(TEXT("/")))
	{
		Value.LeftChopInline(1);
	}

	if (Value.IsEmpty() || !IsWellFormedBaseUrl(Value) || !IsBugSplatHost(Value))
	{
		return FString();
	}

	return Value;
}

FString FBugSplatHostOverride::ReadOverrideFromEnvironment()
{
	return FPlatformMisc::GetEnvironmentVariable(EnvironmentVariableName);
}

bool FBugSplatHostOverride::IsBugSplatHost(const FString& Url)
{
	const FString Host = UrlHost(Url);
	const FString Suffix = TEXT(".bugsplat.com");
	return Host == TEXT("bugsplat.com")
		|| (Host.Len() > Suffix.Len() && Host.EndsWith(Suffix, ESearchCase::CaseSensitive));
}

bool FBugSplatHostOverride::IsWellFormedBaseUrl(const FString& Url)
{
	const FString Lower = Url.ToLower();

	int32 AuthorityStart;
	if (Lower.StartsWith(TEXT("http://"), ESearchCase::CaseSensitive))
	{
		AuthorityStart = 7;
	}
	else if (Lower.StartsWith(TEXT("https://"), ESearchCase::CaseSensitive))
	{
		AuthorityStart = 8;
	}
	else
	{
		return false;
	}

	const FString Authority = Lower.Mid(AuthorityStart);
	int32 Colon = INDEX_NONE;
	Authority.FindChar(TEXT(':'), Colon);
	const FString Host = Colon == INDEX_NONE ? Authority : Authority.Left(Colon);
	if (Host.IsEmpty())
	{
		return false;
	}

	for (const TCHAR Char : Host)
	{
		const bool bAllowed = (Char >= TEXT('a') && Char <= TEXT('z'))
			|| (Char >= TEXT('0') && Char <= TEXT('9'))
			|| Char == TEXT('-')
			|| Char == TEXT('.');
		if (!bAllowed)
		{
			return false;
		}
	}

	// Every DNS label must be 1 to 63 characters and can't start or end with a hyphen
	TArray<FString> Labels;
	Host.ParseIntoArray(Labels, TEXT("."), false);
	for (const FString& Label : Labels)
	{
		if (Label.IsEmpty() || Label.Len() > 63 || Label.StartsWith(TEXT("-")) || Label.EndsWith(TEXT("-")))
		{
			return false;
		}
	}

	if (Colon != INDEX_NONE)
	{
		const FString Port = Authority.Mid(Colon + 1);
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

		if (Value == 0 || Value > 65535)
		{
			return false;
		}
	}

	return true;
}
