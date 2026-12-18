// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Builds the CrashReportClient DataRouterUrl for desktop crash uploads:
 * {scheme}://{database}.bugsplat.com[:port]/post/ue4/{app}/{version}.
 *
 * BUGSPLAT_SCHEME (http or https) and BUGSPLAT_PORT (1 to 65535) change the scheme and port, for
 * testing against a local BugSplat stack. The server files a report under the database named by
 * the host's first label, so the host never comes from the environment.
 */
class BUGSPLATRUNTIME_API FBugSplatEndpointUrl
{
public:
	static const TCHAR* SchemeVariableName;
	static const TCHAR* PortVariableName;

	/** Spaces in App and Version are encoded. An empty or invalid Scheme means https; an empty or invalid Port is left out. */
	static FString Create(const FString& Database, const FString& App, const FString& Version, const FString& Scheme = FString(), const FString& Port = FString());

	/** True for http and https, in any case. */
	static bool IsValidScheme(const FString& Scheme);

	/** True for 1 to 65535, digits only. */
	static bool IsValidPort(const FString& Port);
};
