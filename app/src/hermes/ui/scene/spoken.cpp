// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/spoken.hpp"

#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/text.hpp"

#include <QAccessibleActionInterface>
#include <QAccessibleObject>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <utility>

namespace hermes::ui {

namespace {

constexpr int LOOK_MS = 400;

struct Entry {
    std::function<Speech()> how;
    QString name;
    QString about;
    bool heading = false;
    bool hushed = false;
    bool covers = false;
};

QHash<const QObject*, Entry>& entries() {
    static QHash<const QObject*, Entry> all;
    return all;
}

Entry& entryOf(QQuickItem* item) {
    if (!entries().contains(item)) QObject::connect(item, &QObject::destroyed, [item] { entries().remove(item); });
    return entries()[item];
}

const Entry* found(const QQuickItem* item) {
    const auto at = entries().constFind(item);
    return at == entries().constEnd() ? nullptr : &at.value();
}

bool hushed(const QQuickItem* item) {
    const Entry* entry = found(item);
    return entry && entry->hushed;
}

/// Nothing for an item that only holds others.
std::optional<Speech> speechOf(const QQuickItem* item) {
    const Entry* entry = found(item);
    std::optional<Speech> speech;
    if (entry && entry->how) {
        speech = entry->how();
    } else if (const auto* text = qobject_cast<const Text*>(item)) {
        speech = Speech{.name = text->text()};
    } else if (auto* pressable = qobject_cast<const Pressable*>(item)) {
        speech = Speech{.name = wordsOn(item)};
        if (pressable->acceptedMouseButtons() != Qt::NoButton) {
            speech->role = QAccessible::Button;
            speech->press = [at = QPointer(const_cast<Pressable*>(pressable))] { if (at) emit at->clicked(); };
        }
    }
    if (!speech || !entry) return speech;
    if (!entry->name.isEmpty()) speech->name = entry->name;
    if (!entry->about.isEmpty()) speech->name = QStringLiteral("%1, %2").arg(speech->name, entry->about);
    if (entry->heading) speech->role = QAccessible::Heading;
    return speech;
}

bool usable(const Speech& speech) { return speech.press || speech.step || speech.role == QAccessible::EditableText; }

bool seen(const QQuickItem* item) { return item->isVisible() && item->opacity() > 0.01; }

QRectF placeOf(const QQuickItem* item) {
    const QSizeF size(item->width() > 0 ? item->width() : item->implicitWidth(), item->height() > 0 ? item->height() : item->implicitHeight());
    return item->mapRectToScene(QRectF(QPointF(), size));
}

struct Node {
    QQuickItem* item;
    std::vector<Node> inside;
};

/// Rows from the top down, each from left to right.
void sortAsRead(std::vector<Node>& nodes) {
    std::vector<std::pair<QRectF, Node>> left;
    for (Node& each : nodes) left.emplace_back(placeOf(each.item), std::move(each));
    std::ranges::stable_sort(left, {}, [](const auto& each) { return each.first.top(); });
    nodes.clear();
    while (!left.empty()) {
        const QRectF first = left.front().first;
        const auto beside = [&](const auto& each) {
            const double middle = each.first.center().y();
            return middle > first.top() && middle < first.bottom() && first.center().y() > each.first.top() && first.center().y() < each.first.bottom();
        };
        std::vector<std::pair<QRectF, Node>> row;
        std::vector<std::pair<QRectF, Node>> rest;
        for (std::size_t i = 0; i < left.size(); ++i) (i == 0 || beside(left[i]) ? row : rest).push_back(std::move(left[i]));
        std::ranges::stable_sort(row, {}, [](const auto& each) { return each.first.left(); });
        for (auto& [place, node] : row) nodes.push_back(std::move(node));
        left = std::move(rest);
    }
}

void collect(const QQuickItem* parent, bool usableOnly, std::vector<Node>& out) {
    QList<QQuickItem*> children = parent->childItems();
    std::ranges::stable_sort(children, {}, &QQuickItem::z);
    const auto top = std::ranges::find_if(children.rbegin(), children.rend(), [](const QQuickItem* each) {
        const Entry* entry = found(each);
        return entry && entry->covers && seen(each);
    });
    if (top != children.rend()) children.erase(children.begin(), std::prev(top.base()));
    for (QQuickItem* child : children) {
        if (!seen(child) || hushed(child)) continue;
        const std::optional<Speech> speech = speechOf(child);
        if (!speech) {
            collect(child, usableOnly, out);
            continue;
        }
        Node node{child, {}};
        if (speech->role == QAccessible::Pane) {
            out.push_back(std::move(node));
            continue;
        }
        collect(child, true, node.inside);
        if (usable(*speech) || (!usableOnly && !speech->name.isEmpty())) out.push_back(std::move(node));
        else std::ranges::move(node.inside, std::back_inserter(out));
    }
}

void flatten(std::vector<Node>& nodes, std::vector<QQuickItem*>& out) {
    sortAsRead(nodes);
    for (Node& each : nodes) {
        out.push_back(each.item);
        flatten(each.inside, out);
    }
}

/// What a reader finds in the window or in a pane, in the order it reads.
std::vector<QQuickItem*> itemsIn(const QQuickItem* root) {
    std::vector<Node> nodes;
    collect(root, false, nodes);
    std::vector<QQuickItem*> all;
    flatten(nodes, all);
    return all;
}

QQuickItem* paneOf(const QQuickItem* item) {
    for (QQuickItem* each = item->parentItem(); each; each = each->parentItem()) {
        const Entry* entry = found(each);
        if (entry && entry->how && entry->how().role == QAccessible::Pane) return each;
    }
    return nullptr;
}

QRect onScreen(const QQuickItem* item) {
    const QRectF place = placeOf(item);
    return QRectF(item->window()->mapToGlobal(place.topLeft()), place.size()).toRect();
}

/// The part both the window and an item share: what they hold.
class Holder : public QAccessibleObject {
public:
    using QAccessibleObject::QAccessibleObject;
    virtual std::vector<QQuickItem*> held() const = 0;
    int childCount() const override { return static_cast<int>(held().size()); }
    QAccessibleInterface* child(int index) const override {
        const std::vector<QQuickItem*> all = held();
        return index >= 0 && index < std::ssize(all) ? QAccessible::queryAccessibleInterface(all[static_cast<std::size_t>(index)]) : nullptr;
    }
    int indexOfChild(const QAccessibleInterface* child) const override {
        const std::vector<QQuickItem*> all = held();
        const auto at = std::ranges::find(all, child->object(), [](QQuickItem* each) { return static_cast<QObject*>(each); });
        return at == all.end() ? -1 : static_cast<int>(at - all.begin());
    }
    QAccessibleInterface* childAt(int x, int y) const override {
        const QQuickItem* best = nullptr;
        double least = 0;
        for (const QQuickItem* each : held()) {
            const QRect place = onScreen(each);
            const double area = static_cast<double>(place.width()) * place.height();
            if (!place.contains(x, y) || (best && area >= least)) continue;
            best = each;
            least = area;
        }
        return best ? QAccessible::queryAccessibleInterface(const_cast<QQuickItem*>(best)) : nullptr;
    }
};

class WindowVoice final : public Holder {
public:
    explicit WindowVoice(QQuickWindow* window) : Holder(window) {}
    QQuickWindow* window() const override { return static_cast<QQuickWindow*>(object()); }
    std::vector<QQuickItem*> held() const override { return isValid() ? itemsIn(window()->contentItem()) : std::vector<QQuickItem*>(); }
    QAccessibleInterface* parent() const override { return QAccessible::queryAccessibleInterface(qApp); }
    QString text(QAccessible::Text) const override { return {}; }
    QAccessible::Role role() const override { return QAccessible::Window; }
    QAccessible::State state() const override {
        QAccessible::State state;
        state.active = window()->isActive();
        return state;
    }
    QRect rect() const override { return window()->geometry(); }
};

class ItemVoice final : public Holder,
                        public QAccessibleActionInterface,
                        public QAccessibleValueInterface,
                        public QAccessibleTextInterface,
                        public QAccessibleEditableTextInterface {
public:
    explicit ItemVoice(QQuickItem* item) : Holder(item) {}
    QQuickItem* item() const { return static_cast<QQuickItem*>(object()); }
    Speech speech() const { return isValid() ? speechOf(item()).value_or(Speech{}) : Speech{}; }

    QWindow* window() const override { return isValid() ? item()->window() : nullptr; }
    std::vector<QQuickItem*> held() const override {
        return speech().role == QAccessible::Pane ? itemsIn(item()) : std::vector<QQuickItem*>();
    }
    QAccessibleInterface* parent() const override {
        if (!isValid()) return nullptr;
        if (QQuickItem* pane = paneOf(item())) return QAccessible::queryAccessibleInterface(pane);
        return QAccessible::queryAccessibleInterface(item()->window());
    }
    QString text(QAccessible::Text kind) const override {
        if (kind == QAccessible::Name) return speech().name;
        return kind == QAccessible::Value ? speech().value : QString();
    }
    QAccessible::Role role() const override { return speech().role; }
    QAccessible::State state() const override {
        QAccessible::State state;
        if (!isValid()) return state;
        const Speech now = speech();
        state.disabled = !item()->isEnabled();
        state.invisible = !item()->isVisible();
        state.checkable = now.on.has_value();
        state.checked = now.on.value_or(false);
        state.selected = now.role == QAccessible::RadioButton && now.on.value_or(false);
        state.focusable = usable(now) && now.role != QAccessible::Pane;
        state.editable = now.role == QAccessible::EditableText;
        const QQuickItem* focus = item()->window() ? item()->window()->activeFocusItem() : nullptr;
        state.focused = state.editable && focus && item()->isAncestorOf(focus);
        return state;
    }
    QRect rect() const override { return isValid() && item()->window() ? onScreen(item()) : QRect(); }

    void* interface_cast(QAccessible::InterfaceType type) override {
        const Speech now = speech();
        if (type == QAccessible::ActionInterface) return static_cast<QAccessibleActionInterface*>(this);
        if (type == QAccessible::ValueInterface && now.step && now.role != QAccessible::Pane) return static_cast<QAccessibleValueInterface*>(this);
        if (now.role != QAccessible::EditableText) return nullptr;
        if (type == QAccessible::TextInterface) return static_cast<QAccessibleTextInterface*>(this);
        if (type == QAccessible::EditableTextInterface) return static_cast<QAccessibleEditableTextInterface*>(this);
        return nullptr;
    }

    QStringList actionNames() const override {
        const Speech now = speech();
        QStringList all;
        if (!isValid() || !item()->isEnabled()) return all;
        if (now.press) all << pressAction();
        if (now.step) all << increaseAction() << decreaseAction();
        if (paneOf(item())) all << showOnScreenAction();
        return all;
    }
    void doAction(const QString& action) override {
        const Speech before = speech();
        // It may be gone once it has acted.
        const QPointer<QQuickItem> at = isValid() ? item() : nullptr;
        if (!at || !at->isEnabled()) return;
        if (action == showOnScreenAction()) return showOnScreen(at);
        const int by = action == increaseAction() ? 1 : action == decreaseAction() ? -1 : 0;
        if (action == pressAction() && before.press) before.press();
        else if (by != 0 && before.step) before.step(by);
        else return scroll(at, action);
        if (!at || !QAccessible::isActive() || before.role == QAccessible::Pane) return;
        const Speech now = speechOf(at).value_or(Speech{});
        if (now.name != before.name) {
            QAccessibleEvent event(at, QAccessible::NameChanged);
            QAccessible::updateAccessibility(&event);
        }
        if (now.on == before.on && now.value == before.value) return;
        QAccessibleValueChangeEvent event(at, now.value);
        QAccessible::updateAccessibility(&event);
#ifdef Q_OS_ANDROID
        // Qt does not pass on there what is new about it.
        announce(at->window(), now.on ? (*now.on ? QStringLiteral("On") : QStringLiteral("Off")) : now.value);
#endif
    }
    QStringList keyBindingsForAction(const QString&) const override { return {}; }

    // Words such as "62.5 kg" rather than a number.
    QVariant currentValue() const override { return speech().value; }
    void setCurrentValue(const QVariant&) override {}
    QVariant maximumValue() const override { return {}; }
    QVariant minimumValue() const override { return {}; }
    QVariant minimumStepSize() const override { return {}; }

    QString text(int from, int to) const override { return speech().value.mid(from, to - from); }
    int characterCount() const override { return static_cast<int>(speech().value.size()); }
    int selectionCount() const override { return 0; }
    void selection(int, int* from, int* to) const override { *from = *to = 0; }
    void addSelection(int, int) override {}
    void removeSelection(int) override {}
    void setSelection(int, int, int) override {}
    int cursorPosition() const override { return characterCount(); }
    void setCursorPosition(int) override {}
    QRect characterRect(int) const override { return rect(); }
    int offsetAtPoint(const QPoint&) const override { return 0; }
    void scrollToSubstring(int, int) override {}
    QString attributes(int, int* from, int* to) const override {
        *from = 0;
        *to = characterCount();
        return {};
    }
    void deleteText(int, int) override {}
    void insertText(int, const QString&) override {}
    void replaceText(int, int, const QString&) override {}

private:
    static void showOnScreen(const QQuickItem* item) {
        for (const QQuickItem* pane = paneOf(item); pane; pane = paneOf(pane))
            if (const auto speech = speechOf(pane); speech && speech->reveal) speech->reveal(item);
    }
    /// Three fingers on anything inside a pane move the pane.
    static void scroll(const QQuickItem* item, const QString& action) {
        const int by = action == scrollDownAction() || action == nextPageAction()     ? 1
                       : action == scrollUpAction() || action == previousPageAction() ? -1
                                                                                      : 0;
        const QQuickItem* pane = by == 0 ? nullptr : paneOf(item);
        const auto speech = pane ? speechOf(pane) : std::nullopt;
        if (speech && speech->step) speech->step(by);
    }
};

QAccessibleInterface* voiceFor(const QString&, QObject* object) {
    if (auto* window = qobject_cast<QQuickWindow*>(object)) return new WindowVoice(window);
    auto* item = qobject_cast<QQuickItem*>(object);
    return item && speechOf(item) ? new ItemVoice(item) : nullptr;
}

/// Looks at the window from time to time while a reader is on, and says when something else is there.
class Watch final : public QObject, public QAccessible::ActivationObserver {
public:
    explicit Watch(QQuickWindow* window) : QObject(window), window_(window) {
        timer_.setInterval(LOOK_MS);
        connect(&timer_, &QTimer::timeout, this, &Watch::look);
        QAccessible::installActivationObserver(this);
        if (QAccessible::isActive()) timer_.start();
    }
    ~Watch() override { QAccessible::removeActivationObserver(this); }
    void accessibilityActiveChanged(bool active) override { active ? timer_.start() : timer_.stop(); }

private:
    struct Known {
        QQuickItem* item;
        QString name;
    };
    void add(const QQuickItem* root, std::vector<Known>& all) const {
        for (QQuickItem* each : itemsIn(root)) {
            const auto speech = speechOf(each);
            // What only tells, such as a clock, changes without a word.
            all.push_back({each, speech && usable(*speech) ? speech->name : QString()});
            if (speech && speech->role == QAccessible::Pane) add(each, all);
        }
    }
    void look() {
        std::vector<Known> now;
        add(window_->contentItem(), now);
        const std::vector<Known> before = std::exchange(known_, now);
        QQuickItem* stayed = nullptr;
        std::ptrdiff_t same = 0;
        std::vector<QQuickItem*> renamed;
        for (const Known& each : now) {
            const auto was = std::ranges::find(before, each.item, &Known::item);
            if (was == before.end()) continue;
            ++same;
            stayed = each.item;
            if (was->name != each.name) renamed.push_back(each.item);
        }
        for (QQuickItem* each : renamed) tell(each, QAccessible::NameChanged);
        if (std::ranges::equal(before, now, {}, &Known::item, &Known::item)) return;
        // Another page starts from its top; after a smaller change the reader stays where it is.
        const bool page = same * 2 < std::ssize(before) || !stayed;
        tell(page ? static_cast<QObject*>(window_) : stayed, QAccessible::ObjectShow);
    }
    static void tell(QObject* object, QAccessible::Event what) {
        QAccessibleEvent event(object, what);
        QAccessible::updateAccessibility(&event);
    }

    QQuickWindow* window_;
    QTimer timer_;
    std::vector<Known> known_;
};

}  // namespace

void speak(QQuickItem* item, std::function<Speech()> how) { entryOf(item).how = std::move(how); }
void speakAs(QQuickItem* item, const QString& name) { entryOf(item).name = name; }
void speakAbout(QQuickItem* item, const QString& what) { entryOf(item).about = what; }
void speakWhole(QQuickItem* item) {
    speak(item, [item] { return Speech{.name = wordsOn(item)}; });
}
void speakTogether(const std::vector<QQuickItem*>& items, const QString& between) {
    std::vector<QPointer<QQuickItem>> all(items.begin(), items.end());
    speak(items.front(), [all = std::move(all), between] {
        QStringList words;
        for (const QPointer<QQuickItem>& each : all)
            if (const auto* text = qobject_cast<const Text*>(each.data()); text && seen(text) && !text->text().isEmpty()) words << text->text();
        return Speech{.name = words.join(between)};
    });
    for (std::size_t i = 1; i < items.size(); ++i) hush(items[i]);
}
void speakAsHeading(QQuickItem* item) { entryOf(item).heading = true; }
void hush(QQuickItem* item) { entryOf(item).hushed = true; }
void coverOthers(QQuickItem* item) { entryOf(item).covers = true; }

QString wordsOn(const QQuickItem* item) {
    QStringList all;
    for (const QQuickItem* child : item->childItems()) {
        if (!seen(child) || hushed(child) || qobject_cast<const Pressable*>(child)) continue;
        const std::optional<Speech> speech = speechOf(child);
        const QString words = !speech ? wordsOn(child) : usable(*speech) ? QString() : speech->name;
        if (!words.isEmpty()) all << words;
    }
    return all.join(QStringLiteral(", "));
}

void makeReadable(QQuickWindow* window) {
    // The latest installed is asked first, and Qt Quick installs its own with the first window.
    QAccessible::removeFactory(voiceFor);
    QAccessible::installFactory(voiceFor);
    new Watch(window);
}

void announce(QQuickWindow* window, const QString& words) {
    if (!window || !QAccessible::isActive() || words.isEmpty()) return;
    QAccessibleAnnouncementEvent event(window, words);
    QAccessible::updateAccessibility(&event);
}

}  // namespace hermes::ui
