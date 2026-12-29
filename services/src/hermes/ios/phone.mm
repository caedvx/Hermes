// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/phone.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>

/// Without a delegate iOS keeps a notification to itself while the app is in front.
@interface HermesNotifications : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation HermesNotifications
+ (void)load {
    [NSNotificationCenter.defaultCenter addObserver:self
                                           selector:@selector(launched:)
                                               name:UIApplicationDidFinishLaunchingNotification
                                             object:nil];
}

+ (void)launched:(NSNotification*)notification {
    static HermesNotifications* mine;
    UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
    if (center.delegate) return;
    mine = [[HermesNotifications alloc] init];
    center.delegate = mine;
}

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions options))completionHandler {
    completionHandler(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList |
                      UNNotificationPresentationOptionSound);
}
@end

@interface HermesPick : NSObject <UIDocumentPickerDelegate>
@property(nonatomic) std::function<void(const QStringList&)> picked;
@end

/// The picker itself does not keep its delegate.
static HermesPick* currentPick = nil;

@implementation HermesPick
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    const auto picked = self.picked;
    if (currentPick == self) currentPick = nil;
    QStringList paths;
    for (NSURL* url in urls)
        if (url.path) paths << QString::fromNSString(url.path);
    if (!paths.isEmpty()) picked(paths);
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    if (currentPick == self) currentPick = nil;
}
@end

namespace hermes::phone {

namespace {

UIViewController* top() {
    UIWindow* window = nil;
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        UIWindowScene* windows = (UIWindowScene*)scene;
        window = windows.keyWindow ? windows.keyWindow : windows.windows.firstObject;
        if (window) break;
    }
    UIViewController* controller = window.rootViewController;
    while (controller.presentedViewController && !controller.presentedViewController.isBeingDismissed)
        controller = controller.presentedViewController;
    return controller;
}

void share(id item) {
    UIViewController* below = top();
    if (!below) return;
    UIActivityViewController* sheet = [[UIActivityViewController alloc] initWithActivityItems:@[ item ]
                                                                       applicationActivities:nil];
    // An iPad shows it as a bubble and stops the app when that has no place to point at.
    UIPopoverPresentationController* bubble = sheet.popoverPresentationController;
    bubble.sourceView = below.view;
    bubble.sourceRect = CGRectMake(CGRectGetMidX(below.view.bounds), CGRectGetMidY(below.view.bounds), 1, 1);
    bubble.permittedArrowDirections = 0;
    [below presentViewController:sheet animated:YES completion:nil];
}

/// `picked` gets temporary copies that are ours to move.
void pick(BOOL several, std::function<void(const QStringList&)> picked) {
    UIViewController* below = top();
    if (!below) return;
    UIDocumentPickerViewController* picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeData ] asCopy:YES];
    picker.allowsMultipleSelection = several;
    currentPick = [[HermesPick alloc] init];
    currentPick.picked = picked;
    picker.delegate = currentPick;
    [below presentViewController:picker animated:YES completion:nil];
}

QString unused(const QDir& folder, const QString& name) {
    QString path = folder.filePath(name);
    for (int copy = 2; QFileInfo::exists(path); ++copy) path = folder.filePath(QStringLiteral("%1-%2").arg(copy).arg(name));
    return path;
}

/// Replaces the notification with the same name; a time that has passed only takes it back. Main thread only.
void notifyAt(NSString* name, qint64 atMs, NSString* title, NSString* text) {
    // Counts the changes of each name, so an answer about permission that comes late does not bring an old one back.
    static NSMutableDictionary<NSString*, NSNumber*>* turns = [[NSMutableDictionary alloc] init];
    NSNumber* turn = @(turns[name].integerValue + 1);
    turns[name] = turn;

    UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
    [center removeDeliveredNotificationsWithIdentifiers:@[ name ]];
    const auto left = [atMs] { return static_cast<double>(atMs) / 1000 - [NSDate date].timeIntervalSince1970; };
    if (left() <= 0) {
        [center removePendingNotificationRequestsWithIdentifiers:@[ name ]];
        return;
    }
    // Asks the user the first time only.
    [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                          completionHandler:^(BOOL granted, NSError*) {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (![turns[name] isEqualToNumber:turn]) return;
            const double seconds = left();
            if (!granted || seconds <= 0) {
                [center removePendingNotificationRequestsWithIdentifiers:@[ name ]];
                return;
            }
            UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
            content.title = title;
            content.body = text;
            content.sound = UNNotificationSound.defaultSound;
            UNTimeIntervalNotificationTrigger* trigger =
                [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:seconds repeats:NO];
            [center addNotificationRequest:[UNNotificationRequest requestWithIdentifier:name
                                                                                content:content
                                                                                trigger:trigger]
                     withCompletionHandler:nil];
        });
    }];
}

}  // namespace

void restEndsAt(qint64 endMs) { notifyAt(@"hermes.rest", endMs, @"Rest over", @"Next set"); }

bool saveToDownloads(const QString& path, const QString& name) {
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/Hermes"));
    QFile from(path);
    if (!folder.mkpath(QStringLiteral(".")) || !from.open(QIODevice::ReadOnly)) return false;
    QSaveFile to(folder.filePath(QFileInfo(name).fileName()));
    if (!to.open(QIODevice::WriteOnly)) return false;
    while (!from.atEnd()) {
        const QByteArray part = from.read(1 << 20);
        if (part.isEmpty() || to.write(part) != part.size()) return false;
    }
    return to.commit();
}

void pickFile(const QString& path, std::function<void(bool copied)> done) {
    pick(NO, [path, done](const QStringList& files) {
        QFile::remove(path);
        const bool copied = QFile::rename(files.front(), path);
        QMetaObject::invokeMethod(qApp, [done, copied] { done(copied); }, Qt::QueuedConnection);
    });
}

void pickFiles(const QString& folder, std::function<void(const QStringList& paths)> done) {
    pick(YES, [folder, done](const QStringList& files) {
        QDir().mkpath(folder);
        QStringList copies;
        for (const QString& file : files) {
            const QString to = unused(QDir(folder), QFileInfo(file).fileName());
            if (QFile::rename(file, to)) copies << to;
        }
        QMetaObject::invokeMethod(qApp, [done, copies] { done(copies); }, Qt::QueuedConnection);
    });
}

void shareText(const QString& text) { share(text.toNSString()); }

void shareFile(const QString& path, const QString&) {
    if (QFileInfo::exists(path)) share([NSURL fileURLWithPath:path.toNSString()]);
}

void remindAt(int number, qint64 atMs, const QString& title, const QString& text) {
    notifyAt([NSString stringWithFormat:@"hermes.plan.%d", number], atMs, title.toNSString(), text.toNSString());
}

double textScale() { return [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize / 17; }

void tick() {
    UIView* view = top().view;
    if (!view) return;
    static UIImpactFeedbackGenerator* light;
    if (!light) light = [UIImpactFeedbackGenerator feedbackGeneratorWithStyle:UIImpactFeedbackStyleLight forView:view];
    [light impactOccurred];
}

}  // namespace hermes::phone
