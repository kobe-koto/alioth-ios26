#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

extern "C" __attribute__((used)) void SDK27ChainProbe(void) {
    @autoreleasepool {
        NSString *description = [[NSString alloc] initWithFormat:@"SDK %@ / %@",
            NSProcessInfo.processInfo.operatingSystemVersionString,
            NSStringFromCGRect(CGRectMake(1.0, 2.0, 3.0, 4.0))];
        (void)description;
    }
}
