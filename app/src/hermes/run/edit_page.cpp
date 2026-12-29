// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/edit_page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/run/format.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

namespace hermes::run {

using namespace ui;

RunEditPage::RunEditPage(FixStore& store, const Recording& run, QQuickItem* parent) : Page(parent), store_(store), run_(run) {
    setBack(titleOf(run_));
    QQuickItem* in = column();
    titleName_ = new Text(QStringLiteral("Title"), type::text(14), colors::Ink3, in);
    title_ = new TextField(in);
    title_->setHeading();
    title_->setText(titleOf(run_));
    sport_ = new gym::Segments(sportNames(), in);
    sport_->select(static_cast<int>(run_.sport));
    noteName_ = new Text(QStringLiteral("Note"), type::text(14), colors::Ink3, in);
    note_ = new TextArea(QStringLiteral("How did it go?"), MOST_NOTE, in);
    note_->setText(run_.note);
    speakAs(title_, titleName_->text());
    speakAs(note_, noteName_->text());
    hush(titleName_);
    hush(noteName_);
    connect(title_, &TextField::submitted, title_, &TextField::leave);
    connect(title_, &TextField::edited, this, [this](const QString& typed) {
        const QString own = typed.simplified().left(MOST_TITLE);
        run_.title = own == plainTitle(run_.sport, run_.startMs) ? QString() : own;
        save();
    });
    connect(title_, &TextField::focusChanged, this, [this](bool focused) {
        if (!focused) title_->setText(titleOf(run_));
    });
    connect(sport_, &gym::Segments::chosen, this, [this](int index) {
        run_.sport = static_cast<Sport>(index);
        save();
        if (!title_->focused()) title_->setText(titleOf(run_));
    });
    connect(note_, &TextArea::edited, this, [this](const QString& typed) {
        run_.note = typed;
        save();
    });
    connect(note_, &TextArea::grown, this, [this] { relay(); });
}

void RunEditPage::save() {
    store_.setDetails(run_.id, run_.sport, run_.title, run_.note);
    setBack(titleOf(run_));
}

double RunEditPage::lay(double width) {
    double y = 6;
    titleName_->setPosition(QPointF(0, y));
    y += titleName_->implicitHeight();
    title_->setPosition(QPointF(0, y));
    title_->setSize(QSizeF(width, touch::TARGET));
    y += touch::TARGET + 12;
    sport_->setPosition(QPointF(0, y));
    sport_->setSize(QSizeF(width, touch::TARGET));
    y += touch::TARGET + 20;
    noteName_->setPosition(QPointF(0, y));
    y += noteName_->implicitHeight() + 8;
    note_->setPosition(QPointF(0, y));
    note_->setSize(QSizeF(width, note_->wrap(width)));
    return y + note_->height();
}

}  // namespace hermes::run
