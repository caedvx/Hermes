// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>

namespace hermes::run {

/// What happens on any page of a run, for those who do not make the pages. Outlives them, as an undo does.
class Events : public QObject {
    Q_OBJECT
signals:
    /// A finished recording was edited, deleted or brought back.
    void changed();
    void sendGpx(qint64 recording);
};
Events& events();

}  // namespace hermes::run
