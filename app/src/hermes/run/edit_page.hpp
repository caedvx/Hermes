// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"
#include "hermes/gym/page.hpp"

namespace hermes::ui {
class TextArea;
class TextField;
}  // namespace hermes::ui

namespace hermes::gym {
class Segments;
}

namespace hermes::run {

/// Title, sport and note of a finished run. Every change is stored at once.
class RunEditPage : public gym::Page {
    Q_OBJECT
public:
    RunEditPage(FixStore& store, const Recording& run, QQuickItem* parent);
    static constexpr int MOST_TITLE = 60;
    static constexpr int MOST_NOTE = 1000;
    ui::TextField* title() const { return title_; }
    ui::TextArea* note() const { return note_; }
    gym::Segments* sport() const { return sport_; }

protected:
    double lay(double width) override;

private:
    void save();

    FixStore& store_;
    Recording run_;
    ui::Text* titleName_;
    ui::TextField* title_;
    ui::Text* noteName_;
    gym::Segments* sport_;
    ui::TextArea* note_;
};

}  // namespace hermes::run
