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
    /// Changes the length of this rest and the next ones.
    void adjust(int seconds);
    void tick();
    bool running() const { return end_ > 0; }
    /// The last rest ran out and nothing was started or changed since.
    bool over() const { return over_; }
    /// Left while running, else the length of the next rest.
    int seconds() const;
    /// Takes the length from the store again, after a backup was restored.
    void reload();
    /// Seconds of every rest.
    int length() const { return length_; }
    /// How much of the rest is left, from 1 down to 0.
    double part() const;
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
