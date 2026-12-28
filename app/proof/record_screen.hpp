// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <array>

namespace hermes {
class Recorder;
struct TrackReport;
}

namespace hermes::ui {
class Button;
class Text;
}  // namespace hermes::ui

namespace hermes::proof {

/// "12:34, 2.41 km"
QString progressText(const TrackReport& report);

class RecordScreen : public QQuickItem {
    Q_OBJECT
public:
    explicit RecordScreen(Recorder& recorder, QQuickItem* parent = nullptr);
    QString title() const;
    bool offersSettings() const;

signals:
    void openSettings();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void refresh();
    void place();

    struct Fact {
        ui::Text* name;
        ui::Text* value;
    };
    Recorder& recorder_;
    ui::Text* title_;
    ui::Text* distance_;
    ui::Text* unit_;
    std::array<Fact, 4> facts_;
    ui::Button* start_;
    ui::Button* resume_;
    ui::Button* settings_;
    ui::Button* retry_;
    ui::Button* finish_;
    ui::Button* crash_;
};

}  // namespace hermes::proof
