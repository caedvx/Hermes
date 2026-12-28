// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/android/android_source.hpp"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QPermissions>

#include <iterator>
#include <mutex>

namespace hermes {

namespace {

constexpr char SERVICE[] = "com/caedvx/hermes/LocationService";

std::mutex liveMutex;
AndroidSource* live = nullptr;

/// Runs `act` on the source's thread, unless the source is gone by then.
template <typename Act>
void post(Act act) {
    const std::scoped_lock lock(liveMutex);
    if (live) QMetaObject::invokeMethod(live, [source = live, act] { act(*source); }, Qt::QueuedConnection);
}

QLocationPermission permission(QLocationPermission::Accuracy accuracy) {
    QLocationPermission wanted;
    wanted.setAccuracy(accuracy);
    wanted.setAvailability(QLocationPermission::WhenInUse);
    return wanted;
}

QJniObject activity() { return QNativeInterface::QAndroidApplication::context(); }

}  // namespace

struct Natives {
    static void fix(JNIEnv*, jclass, jlong timeMs, jdouble lat, jdouble lon, jdouble accuracy, jboolean hasAltitude,
                    jdouble altitude, jboolean hasSpeed, jdouble speed) {
        const Fix at{.timeMs = timeMs,
                     .lat = lat,
                     .lon = lon,
                     .accuracy = accuracy,
                     .altitude = hasAltitude ? std::optional(altitude) : std::nullopt,
                     .speed = hasSpeed ? std::optional(speed) : std::nullopt};
        post([at](AndroidSource& source) {
            if (source.state() != LocationState::Stopped) emit source.fix(at);
        });
    }
    static void provider(JNIEnv*, jclass, jboolean on) {
        post([on](AndroidSource& source) { source.providerChanged(on); });
    }
};

AndroidSource::AndroidSource() {
    static std::once_flag once;
    std::call_once(once, [] {
        const JNINativeMethod methods[] = {
            {"nativeFix", "(JDDDZDZD)V", reinterpret_cast<void*>(&Natives::fix)},
            {"nativeProvider", "(Z)V", reinterpret_cast<void*>(&Natives::provider)},
        };
        QJniEnvironment env;
        if (!env.registerNativeMethods(SERVICE, methods, std::size(methods)))
            qFatal("Hermes: the location service's native methods are missing");
    });
    const std::scoped_lock lock(liveMutex);
    live = this;
}

AndroidSource::~AndroidSource() {
    const std::scoped_lock lock(liveMutex);
    live = nullptr;
}

void AndroidSource::start() {
    if (state_ == LocationState::Starting || state_ == LocationState::Recording || state_ == LocationState::ServicesOff)
        return;
    setState(LocationState::Starting);
    qApp->requestPermission(permission(QLocationPermission::Precise), this, [this] { permitted(); });
}

void AndroidSource::permitted() {
    if (state_ != LocationState::Starting) return;
    const auto granted = [](QLocationPermission::Accuracy accuracy) {
        return qApp->checkPermission(permission(accuracy)) == Qt::PermissionStatus::Granted;
    };
    if (!granted(QLocationPermission::Precise)) {
        setState(granted(QLocationPermission::Approximate) ? LocationState::Approximate : LocationState::Denied);
        return;
    }
    QJniObject::callStaticMethod<void>(SERVICE, "start", "(Landroid/content/Context;)V", activity().object());
}

void AndroidSource::providerChanged(bool on) {
    if (state_ == LocationState::Stopped) return;
    setState(on ? LocationState::Recording : LocationState::ServicesOff);
}

void AndroidSource::stop() {
    if (state_ == LocationState::Stopped) return;
    QJniObject::callStaticMethod<void>(SERVICE, "stop", "()V");
    setState(LocationState::Stopped);
}

void AndroidSource::showProgress(const QString& text) {
    if (state_ != LocationState::Recording) return;
    QJniObject::callStaticMethod<void>(SERVICE, "show", "(Ljava/lang/String;)V",
                                       QJniObject::fromString(text).object<jstring>());
}

void AndroidSource::openSettings() {
    QJniObject::callStaticMethod<void>(SERVICE, "openSettings", "(Landroid/content/Context;)V", activity().object());
}

void AndroidSource::setState(LocationState state) {
    if (state_ == state) return;
    state_ = state;
    emit stateChanged(state);
}

}  // namespace hermes
