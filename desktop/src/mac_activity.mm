// CardSpot desktop, macOS: keep the hotspot running at full speed when its window is hidden or behind others.
//
// App Nap and timer coalescing slow down apps that aren't in front. The hotspot has to feed the modem audio every
// 20 ms or so, so a slowed app breaks up and then goes silent. Saying it is doing latency-critical work, for as long
// as it runs, stops that (Info.plist's NSAppSleepDisabled also turns App Nap off).
#include "mac_activity.h"

#import <Foundation/Foundation.h>

namespace desktop {

void keep_running_in_background() {
    static id<NSObject> activity = nil;
    if (activity != nil) return;
    activity = [[NSProcessInfo processInfo]
        beginActivityWithOptions:(NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical)
                          reason:@"Running a radio hotspot"];
#if !__has_feature(objc_arc)
    [activity retain];
#endif
}

} // namespace desktop
