// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QTimer>

#include <cstdint>
#include <functional>

namespace hermes {

class GymStore;

/// The pause between sets. It keeps the time it ends, so it stays right however long the app slept or was gone.
class RestTimer : public QObject {
    Q_OBJECT
public:
    static constexpr int STEP = 15;
    explicit RestTimer(GymStore& store, std::function<std::int64_t()> nowMs = {});

    void start();
    void stop();
    /// Moves the end of a running rest, or the length of the next ones.
    void adjust(int seconds);
    void tick();
    bool running() const { return end_ > 0; }
    /// The last rest ran out and nothing was started or changed since.
    bool over() const { return over_; }
    /// Left while running, else the length of the next rest.
    int seconds() const;
    std::int64_t endMs() const { return end_; }

signals:
    void changed();
    /// Rest now ends at this time; 0 when it was stopped early.
    void scheduled(qint64 endMs);

private:
    void setEnd(std::int64_t end);

    GymStore& store_;
    std::function<std::int64_t()> now_;
    QTimer timer_;
    std::int64_t end_ = 0;
    int length_;
    bool over_ = false;
};

}  // namespace hermes
