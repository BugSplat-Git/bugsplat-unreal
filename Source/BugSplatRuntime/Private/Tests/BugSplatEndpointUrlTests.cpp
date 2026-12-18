// Copyright BugSplat. All Rights Reserved.

#include "BugSplatEndpointUrl.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBugSplatEndpointUrlTest,
	"BugSplat.EndpointUrl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FBugSplatEndpointUrlTest::RunTest(const FString& Parameters)
{
	const auto Url = [](const TCHAR* Scheme, const TCHAR* Port)
	{
		return FBugSplatEndpointUrl::Create(TEXT("local"), TEXT("app"), TEXT("1.0"), Scheme, Port);
	};

	// No override: identical to the URL the plugin has always written.
	TestEqual(TEXT("default"),
		FBugSplatEndpointUrl::Create(TEXT("fred"), TEXT("My Game"), TEXT("1.0 beta")),
		FString(TEXT("https://fred.bugsplat.com/post/ue4/My%20Game/1.0%20beta")));

	const FString Default = TEXT("https://local.bugsplat.com/post/ue4/app/1.0");
	TestEqual(TEXT("both empty"), Url(TEXT(""), TEXT("")), Default);
	TestEqual(TEXT("scheme and port"), Url(TEXT("http"), TEXT("8080")), FString(TEXT("http://local.bugsplat.com:8080/post/ue4/app/1.0")));
	TestEqual(TEXT("scheme only"), Url(TEXT("http"), TEXT("")), FString(TEXT("http://local.bugsplat.com/post/ue4/app/1.0")));
	TestEqual(TEXT("port only"), Url(TEXT(""), TEXT("8443")), FString(TEXT("https://local.bugsplat.com:8443/post/ue4/app/1.0")));
	// TestEqual ignores case.
	TestTrue(TEXT("scheme in any case, written in lower case"), Url(TEXT("HtTp"), TEXT("")).Equals(TEXT("http://local.bugsplat.com/post/ue4/app/1.0"), ESearchCase::CaseSensitive));
	TestEqual(TEXT("https in upper case"), Url(TEXT("HTTPS"), TEXT("")), Default);
	TestEqual(TEXT("lowest port"), Url(TEXT(""), TEXT("1")), FString(TEXT("https://local.bugsplat.com:1/post/ue4/app/1.0")));
	TestEqual(TEXT("highest port"), Url(TEXT(""), TEXT("65535")), FString(TEXT("https://local.bugsplat.com:65535/post/ue4/app/1.0")));

	const TCHAR* InvalidSchemes[] = {
		TEXT("ftp"),
		TEXT("file"),
		TEXT("httpss"),
		TEXT("http:"),
		TEXT("http://"),
		TEXT(" http"),
		TEXT("http "),
		TEXT("http://evil.com"),
		TEXT("http://evil.com/"),
		TEXT("http://evil.com?"),
		TEXT("http://evil.com#"),
		TEXT("http://user@"),
		TEXT("http://other.bugsplat.com:8080"),
	};
	for (const TCHAR* Scheme : InvalidSchemes)
	{
		TestFalse(FString::Printf(TEXT("invalid scheme: %s"), Scheme), FBugSplatEndpointUrl::IsValidScheme(Scheme));
		TestEqual(FString::Printf(TEXT("port still applies with scheme: %s"), Scheme), Url(Scheme, TEXT("8080")), FString(TEXT("https://local.bugsplat.com:8080/post/ue4/app/1.0")));
	}

	const TCHAR* InvalidPorts[] = {
		TEXT("0"),
		TEXT("65536"),
		TEXT("99999"),
		TEXT("4294967376"),
		TEXT("-1"),
		TEXT("+80"),
		TEXT("80a"),
		TEXT("0x50"),
		TEXT(" 80"),
		TEXT("80 "),
		TEXT(":80"),
		TEXT("80/x"),
		TEXT("80?x"),
		TEXT("80#x"),
		TEXT("@evil.com"),
		TEXT("80@evil.com"),
		TEXT("80@e"),
		TEXT(".evil.com"),
	};
	for (const TCHAR* Port : InvalidPorts)
	{
		TestFalse(FString::Printf(TEXT("invalid port: %s"), Port), FBugSplatEndpointUrl::IsValidPort(Port));
		TestEqual(FString::Printf(TEXT("scheme still applies with port: %s"), Port), Url(TEXT("http"), Port), FString(TEXT("http://local.bugsplat.com/post/ue4/app/1.0")));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
