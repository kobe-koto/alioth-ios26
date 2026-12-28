#import <UIKit/UIKit.h>

%hook UIApplication
- (void)sendEvent:(UIEvent *)event {
    %orig;
}
%end
