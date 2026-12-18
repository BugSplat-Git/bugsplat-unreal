// Copyright BugSplat. All Rights Reserved.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "BugSplatFeedback.generated.h"

DECLARE_DELEGATE_TwoParams(FBugSplatFeedbackComplete, bool /* bSuccess */, int32 /* HttpStatusCode */);

UCLASS()
class BUGSPLATRUNTIME_API UBugSplatFeedback : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Submit user feedback to BugSplat.
	 * Reads Database, Application, and Version from plugin settings.
	 * Crash context attributes (engine, platform, CPU, GPU, memory, OS) are included automatically.
	 *
	 * @param Group              Required. The category the feedback is filed under, such as "Bug", "Friction", "Configuration" or "Idea".
	 * @param Description        Optional. The specifics of this report.
	 * @param Attachments        Optional. Array of absolute file paths to attach to the report.
	 * @param User               Optional. Username of the person submitting feedback.
	 * @param Email              Optional. Email of the person submitting feedback.
	 * @param AppKey             Optional. Application key.
	 * @param CustomAttributes   Optional. Key-value pairs merged with crash context attributes.
	 */
	UFUNCTION(BlueprintCallable, Category = "BugSplat", meta = (AdvancedDisplay = "User,Email,AppKey,CustomAttributes"))
	static void PostFeedback(const FString& Group, const FString& Description, const TArray<FString>& Attachments, const FString& User, const FString& Email, const FString& AppKey, const TMap<FString, FString>& CustomAttributes);

	/** Same as PostFeedback but with a completion callback for C++ callers. */
	static void PostFeedbackWithCallback(const FString& Group, const FString& Description, const TArray<FString>& Attachments, const FString& User, const FString& Email, const FString& AppKey, const TMap<FString, FString>& CustomAttributes, const FBugSplatFeedbackComplete& OnComplete);

	/** Returns the full path to the current Unreal Engine log file. Useful for passing to PostFeedback Attachments. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "BugSplat")
	static FString GetLogFilePath();
};
