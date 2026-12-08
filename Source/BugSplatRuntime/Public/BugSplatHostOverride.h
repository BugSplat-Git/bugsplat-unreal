// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Builds the CrashReportClient DataRouterUrl for desktop crash uploads and honours the
 * BUGSPLAT_HOST environment variable, so a game can post its crashes to a local BugSplat
 * backend (for example http://local.bugsplat.com:8080) instead of https://{database}.bugsplat.com.
 *
 * BUGSPLAT_HOST must be exactly http[s]://host[:port] (no path, query or userinfo); it replaces
 * the scheme and host and the /post/ue4/{app}/{version} path is unchanged. The server
 * reads the database from the host's first label, so the override host should keep it
 * (for a local stack, map local.bugsplat.com to 127.0.0.1 for a database named "local").
 *
 * SECURITY: the override's host must be bugsplat.com or a subdomain of it. Crash reports carry
 * process memory, so an unrestricted override would let anyone able to set an environment
 * variable redirect them to an arbitrary host. A value with any other host, or a malformed
 * value, is ignored and the default is used. Without BUGSPLAT_HOST nothing changes.
 *
 * Same semantics as BUGSPLAT_HOST in bugsplat-windows (BugSplatMonitor CrashApiHost.h).
 */
class BUGSPLATRUNTIME_API FBugSplatHostOverride
{
public:
	static const TCHAR* EnvironmentVariableName;

	/** https://{Database}.bugsplat.com */
	static FString GetDefaultBaseUrl(const FString& Database);

	/** The base URL to post to: the sanitized override when it is accepted, otherwise the default. */
	static FString GetBaseUrl(const FString& Database, const FString& OverrideValue);

	/** {BaseUrl}/post/ue4/{App}/{Version}, with spaces in App and Version encoded. */
	static FString CreateEndpointUrl(const FString& BaseUrl, const FString& App, const FString& Version);

	/** The override trimmed of trailing '/', or empty when it is unset, malformed or not a bugsplat.com host. */
	static FString SanitizeOverride(const FString& OverrideValue);

	/** The raw value of the BUGSPLAT_HOST environment variable (empty when unset). */
	static FString ReadOverrideFromEnvironment();

	/** True when Url's host is bugsplat.com or *.bugsplat.com (parsed, not a raw suffix check). */
	static bool IsBugSplatHost(const FString& Url);

	/** True when Url is exactly http[s]://host[:port]. */
	static bool IsWellFormedBaseUrl(const FString& Url);
};
