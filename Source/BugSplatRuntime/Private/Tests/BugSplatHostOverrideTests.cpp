// Copyright BugSplat. All Rights Reserved.

#include "BugSplatHostOverride.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBugSplatHostOverrideTest,
	"BugSplat.HostOverride",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBugSplatHostOverrideTest::RunTest(const FString& Parameters)
{
	const FString Database = TEXT("fred");

	// No override: identical to the URL the plugin has always written.
	TestEqual(TEXT("unset uses the default"),
		FBugSplatHostOverride::CreateEndpointUrl(FBugSplatHostOverride::GetBaseUrl(Database, TEXT("")), TEXT("My Game"), TEXT("1.0 beta")),
		FString(TEXT("https://fred.bugsplat.com/post/ue4/My%20Game/1.0%20beta")));

	// Accepted overrides replace scheme and host only.
	TestEqual(TEXT("local http with port"),
		FBugSplatHostOverride::CreateEndpointUrl(FBugSplatHostOverride::GetBaseUrl(Database, TEXT("http://local.bugsplat.com:8080")), TEXT("app"), TEXT("1.0")),
		FString(TEXT("http://local.bugsplat.com:8080/post/ue4/app/1.0")));
	TestEqual(TEXT("trailing slashes trimmed"), FBugSplatHostOverride::GetBaseUrl(Database, TEXT("https://fred.bugsplat.com//")), FString(TEXT("https://fred.bugsplat.com")));
	TestEqual(TEXT("apex domain"), FBugSplatHostOverride::GetBaseUrl(Database, TEXT("https://bugsplat.com")), FString(TEXT("https://bugsplat.com")));
	TestEqual(TEXT("upper-case scheme and host"), FBugSplatHostOverride::GetBaseUrl(Database, TEXT("HTTP://Local.BugSplat.com:8080")), FString(TEXT("HTTP://Local.BugSplat.com:8080")));

	// Refused overrides fall back to the default.
	const FString Default = FBugSplatHostOverride::GetDefaultBaseUrl(Database);
	const TCHAR* Refused[] = {
		TEXT("http://evil.com"),
		TEXT("http://evilbugsplat.com"),
		TEXT("http://bugsplat.com.evil.com"),
		TEXT("http://evil.com/.bugsplat.com"),
		TEXT("http://evil.com?.bugsplat.com"),
		TEXT("http://evil.com#.bugsplat.com"),
		TEXT("http://fred.bugsplat.com@evil.com"),
		TEXT("http://user@fred.bugsplat.com"),
		TEXT("http://.bugsplat.com"),
		TEXT("http://foo..bugsplat.com"),
		TEXT("http://..bugsplat.com"),
		TEXT("http://-fred.bugsplat.com"),
		TEXT("http://fred-.bugsplat.com"),
		TEXT("http://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.bugsplat.com"),
		TEXT("http://fred.bugsplat.com/path"),
		TEXT("http://fred.bugsplat.com?x=1"),
		TEXT("http://fred.bugsplat.com:"),
		TEXT("http://fred.bugsplat.com:0"),
		TEXT("http://fred.bugsplat.com:65536"),
		TEXT("http://fred.bugsplat.com:80a"),
		TEXT("ftp://fred.bugsplat.com"),
		TEXT("fred.bugsplat.com"),
		TEXT("http://"),
		TEXT("not a url"),
	};
	for (const TCHAR* Value : Refused)
	{
		TestEqual(FString::Printf(TEXT("refused: %s"), Value), FBugSplatHostOverride::GetBaseUrl(Database, Value), Default);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
