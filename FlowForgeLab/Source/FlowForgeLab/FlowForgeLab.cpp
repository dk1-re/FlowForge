#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"
#if PLATFORM_WINDOWS && IS_MONOLITHIC
#include "HAL/PlatformOutputDevices.h"
#include "Misc/FeedbackContext.h"

// In a read-only Windows profile UE 5.6 may log a metadata warning before
// installing its feedback device. Use the standard device for early warnings.
// The engine installs its normal output devices during PreInit.
namespace
{
    void PrepareFeedback()
    {
        if (!GWarn) GWarn = FPlatformOutputDevices::GetFeedbackContext();
    }

    const FDelegateHandle FeedbackRegistration =
        FCoreDelegates::GetPreMainInitDelegate().AddStatic(&PrepareFeedback);
}
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FlowForgeLab, "FlowForgeLab");
