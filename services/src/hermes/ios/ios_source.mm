// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ios/ios_source.hpp"

#import <CoreLocation/CoreLocation.h>
#import <UIKit/UIKit.h>

#include <functional>

using hermes::Fix;

@interface HermesLocationDelegate : NSObject <CLLocationManagerDelegate>
@property(nonatomic) std::function<void()> authorizationChanged;
@property(nonatomic) std::function<void(const Fix&)> fix;
@property(nonatomic, strong) NSDate* since;
@end

@implementation HermesLocationDelegate
- (void)locationManagerDidChangeAuthorization:(CLLocationManager*)manager {
    if (self.authorizationChanged) self.authorizationChanged();
}

- (void)locationManager:(CLLocationManager*)manager didUpdateLocations:(NSArray<CLLocation*>*)locations {
    for (CLLocation* at in locations) {
        // The first one can be an old position from before Start.
        if (at.horizontalAccuracy < 0 || [at.timestamp compare:self.since] == NSOrderedAscending) continue;
        Fix fix{.timeMs = static_cast<std::int64_t>(at.timestamp.timeIntervalSince1970 * 1000),
                .lat = at.coordinate.latitude,
                .lon = at.coordinate.longitude,
                .accuracy = at.horizontalAccuracy};
        if (at.verticalAccuracy > 0) fix.altitude = at.altitude;
        if (at.speed >= 0) fix.speed = at.speed;
        self.fix(fix);
    }
}

- (void)locationManager:(CLLocationManager*)manager didFailWithError:(NSError*)error {
    // A lost signal repairs itself and a refusal arrives as an authorization change.
}
@end

namespace hermes {

struct IosSource::Private {
    CLLocationManager* manager = [[CLLocationManager alloc] init];
    HermesLocationDelegate* delegate = [[HermesLocationDelegate alloc] init];
    /// Counts starts and stops, so a late answer about a finished one is ignored.
    int turn = 0;
};

IosSource::IosSource() : d_(std::make_unique<Private>()) {
    CLLocationManager* manager = d_->manager;
    manager.desiredAccuracy = kCLLocationAccuracyBest;
    manager.distanceFilter = kCLDistanceFilterNone;
    manager.activityType = CLActivityTypeFitness;
    manager.pausesLocationUpdatesAutomatically = NO;
    manager.allowsBackgroundLocationUpdates = YES;
    manager.showsBackgroundLocationIndicator = YES;

    d_->delegate.fix = [this](const Fix& at) {
        if (state_ == LocationState::Recording) emit fix(at);
    };
    d_->delegate.authorizationChanged = [this] {
        if (state_ == LocationState::Stopped) return;
        CLLocationManager* m = d_->manager;
        switch (m.authorizationStatus) {
            case kCLAuthorizationStatusNotDetermined: return;
            case kCLAuthorizationStatusAuthorizedWhenInUse:
            case kCLAuthorizationStatusAuthorizedAlways:
                if (m.accuracyAuthorization == CLAccuracyAuthorizationReducedAccuracy) {
                    [m stopUpdatingLocation];
                    setState(LocationState::Approximate);
                } else {
                    [m startUpdatingLocation];
                    setState(LocationState::Recording);
                }
                return;
            default: break;
        }
        // Refused for this app and switched off for the whole phone look the same here, and asking which may block.
        const int turn = d_->turn;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            const bool on = [CLLocationManager locationServicesEnabled];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (turn != d_->turn) return;
                setState(on ? LocationState::Denied : LocationState::ServicesOff);
            });
        });
    };
    manager.delegate = d_->delegate;
}

IosSource::~IosSource() {
    d_->manager.delegate = nil;
    [d_->manager stopUpdatingLocation];
}

void IosSource::start() {
    if (state_ == LocationState::Starting || state_ == LocationState::Recording) return;
    ++d_->turn;
    d_->delegate.since = [NSDate date];
    setState(LocationState::Starting);
    if (d_->manager.authorizationStatus == kCLAuthorizationStatusNotDetermined)
        [d_->manager requestWhenInUseAuthorization];
    else
        d_->delegate.authorizationChanged();
}

void IosSource::stop() {
    if (state_ == LocationState::Stopped) return;
    ++d_->turn;
    [d_->manager stopUpdatingLocation];
    setState(LocationState::Stopped);
}

void IosSource::openSettings() {
    [UIApplication.sharedApplication openURL:[NSURL URLWithString:UIApplicationOpenSettingsURLString]
                                     options:@{}
                           completionHandler:nil];
}

void IosSource::setState(LocationState state) {
    if (state_ == state) return;
    state_ = state;
    emit stateChanged(state);
}

}  // namespace hermes
