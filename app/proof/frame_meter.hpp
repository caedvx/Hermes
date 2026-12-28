// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>

#include <mutex>
#include <vector>

class QQuickWindow;

namespace hermes::proof {

struct FrameStats {
    double medianMs = 0, p95Ms = 0, worstMs = 0;
    int frames = 0;
};

FrameStats statsOf(std::vector<double> intervalsMs);

/// Times the frames that reach the screen between start() and stop(). Something must keep asking for frames
/// meanwhile, or the pauses count as slow ones.
class FrameMeter : public QObject {
    Q_OBJECT
public:
    explicit FrameMeter(QQuickWindow& window);
    void start();
    /// The frames since start() or the last take(); goes on timing.
    std::vector<double> take();
    void stop();

private:
    void swapped();

    std::mutex mutex_;
    bool running_ = false;
    QElapsedTimer clock_;
    std::vector<double> intervals_;
};

}  // namespace hermes::proof
