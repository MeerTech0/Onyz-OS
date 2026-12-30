/* Looks inside a running Calamares, for check-pages.py.
 *
 * A Qt "generic plugin", which Qt loads into any program when
 * QT_QPA_GENERIC_PLUGINS names it, so the real installer is tested unchanged.
 * It listens on the socket in WILDOS_PROBE and answers one JSON request per
 * line:
 *   {"do": "eval", "page": "licence", "js": "..."}  in that page's own scope
 *   {"do": "show", "page": "finishedq"}  brings a page up without the steps before
 *   {"do": "choose", "last": true}  picks the first or last visible radio button
 *   {"do": "choose", "at": 1}  the second one
 *   {"do": "press", "name": "half"}  a visible button, by its object name or text
 *   {"do": "role", "row": 0, "role": "system"}  the disk editor's menus, from the top
 *   {"do": "rows"}      the disk editor's list: names, jobs, which is picked, and its note
 *   {"do": "row", "row": 0}   clicks a part in that list
 *   {"do": "disk", "at": 1}   the editor's or Where to install's other disk
 *   {"do": "size", "text": "20"}  types a size, without Enter
 *   {"do": "texts"}     every text on screen, and what is wrong with its fit
 *   {"do": "shot", "file": "..."}
 *   {"do": "pseudo", "on": true}  every translated text gets marks round it
 *                       and grows by half or more, as if in a long language
 */
#include <QApplication>
#include <QAbstractButton>
#include <QAccessible>
#include <QComboBox>
#include <QEvent>
#include <QGenericPlugin>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMouseEvent>
#include <QPainter>
#include <QRadioButton>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QStackedWidget>
#include <QTranslator>

class Pseudo : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char *, const char *source, const char *, int n) const override
    {
        QString text = QString::fromUtf8(source);
        // Calamares asks for these to find out things, not to show them.
        if (text.isEmpty() || text == QLatin1String("QT_LAYOUT_DIRECTION"))
            return QString();
        if (n >= 0)
            text.replace(QLatin1String("%n"), QString::number(n));
        const qsizetype length = text.size();
        qsizetype extra = length < 10 ? length : length < 30 ? length * 7 / 10 : length / 2;
        QString pad;
        while (extra > 0) {
            pad += QStringLiteral(" ") + QString(qMin<qsizetype>(extra, 7), u'\u00eb');
            extra -= 8;
        }
        return u'\u27e6' + text + pad + u'\u27e7';
    }
};

class Probe : public QObject
{
    Q_OBJECT
public:
    Probe()
    {
        const QString path = qEnvironmentVariable("WILDOS_PROBE");
        QLocalServer::removeServer(path);
        m_server.listen(path);
        connect(&m_server, &QLocalServer::newConnection, this, [this] {
            QLocalSocket *socket = m_server.nextPendingConnection();
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
                while (socket->canReadLine()) {
                    const QJsonObject answer = handle(QJsonDocument::fromJson(socket->readLine()).object());
                    socket->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
                }
            });
        });
    }

private:
    QJsonObject handle(const QJsonObject &request)
    {
        const QString what = request["do"].toString();
        if (what == "eval")
            return eval(request["page"].toString(), request["js"].toString());
        if (what == "show")
            return {{"ok", show(request["page"].toString())}};
        if (what == "choose") {
            QList<QRadioButton *> found;
            for (QWidget *widget : QApplication::allWidgets()) {
                if (auto *radio = qobject_cast<QRadioButton *>(widget); radio && radio->isVisible())
                    found.append(radio);
            }
            std::sort(found.begin(), found.end(), [](QWidget *a, QWidget *b) {
                return a->mapToGlobal(QPoint()).y() < b->mapToGlobal(QPoint()).y();
            });
            if (found.isEmpty())
                return {{"error", "nothing to choose"}};
            const int at = request["last"].toBool() ? int(found.size()) - 1 : request["at"].toInt();
            if (at >= found.size())
                return {{"error", "no such choice"}};
            found[at]->click();
            return {{"ok", found.size()}};
        }
        if (what == "press") {
            for (QWidget *widget : QApplication::allWidgets()) {
                auto *button = qobject_cast<QAbstractButton *>(widget);
                if (button && button->isVisible()
                    && (button->objectName() == request["name"].toString() || button->text() == request["name"].toString())) {
                    if (!button->isEnabled())
                        return {{"error", "disabled"}};
                    button->click();
                    return {{"ok", button->text()}};
                }
            }
            return {{"error", "no such button"}};
        }
        if (what == "role") {
            QList<QComboBox *> found;
            for (QWidget *widget : QApplication::allWidgets()) {
                if (auto *menu = qobject_cast<QComboBox *>(widget); menu && menu->isVisible() && menu->objectName() == "roleMenu")
                    found.append(menu);
            }
            std::sort(found.begin(), found.end(), [](QWidget *a, QWidget *b) {
                return a->mapToGlobal(QPoint()).y() < b->mapToGlobal(QPoint()).y();
            });
            const int row = request["row"].toInt();
            if (row >= found.size())
                return {{"error", "no such menu"}, {"menus", found.size()}};
            const int index = found[row]->findData(request["role"].toString());
            if (index < 0)
                return {{"error", "no such role"}};
            found[row]->setCurrentIndex(index);
            emit found[row]->activated(index);
            return {{"ok", found.size()}};
        }
        if (what == "rows" || what == "row") {
            QList<QWidget *> rows;
            QString note;
            for (QWidget *widget : QApplication::allWidgets()) {
                if (widget->isVisible() && widget->objectName() == "partRow")
                    rows.append(widget);
                if (auto *label = qobject_cast<QLabel *>(widget); label && label->isVisible()
                    && label->objectName() == "wildNote" && !label->text().isEmpty())
                    note = label->text();
            }
            std::sort(rows.begin(), rows.end(), [](QWidget *a, QWidget *b) {
                return a->mapToGlobal(QPoint()).y() < b->mapToGlobal(QPoint()).y();
            });
            if (what == "row") {
                const int row = request["row"].toInt();
                if (row >= rows.size())
                    return {{"error", "no such part"}};
                const QPointF at(8, 8);
                QMouseEvent press(QEvent::MouseButtonPress, at, rows[row]->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, {});
                QApplication::sendEvent(rows[row], &press);
                return {{"ok", rows.size()}};
            }
            QJsonArray list;
            for (QWidget *row : rows) {
                auto *menu = row->findChild<QComboBox *>("roleMenu");
                auto *name = row->findChild<QLabel *>("rowName");
                auto *detail = row->findChild<QLabel *>("rowDetail");
                list.append(QString("%1%2 | %3 | %4").arg(row->property("picked").toBool() ? "> " : "  ", name ? name->text() : "",
                    detail ? detail->text() : "", menu ? menu->currentText() : "fixed"));
            }
            return {{"rows", list}, {"note", note}};
        }
        if (what == "disk") {
            for (QWidget *widget : QApplication::allWidgets()) {
                auto *menu = qobject_cast<QComboBox *>(widget);
                if (menu && menu->isVisible() && menu->objectName() != "roleMenu" && menu->count() > request["at"].toInt()) {
                    menu->setCurrentIndex(request["at"].toInt());
                    emit menu->activated(request["at"].toInt());
                    return {{"ok", menu->currentText()}};
                }
            }
            return {{"error", "no such disk"}};
        }
        if (what == "size") {
            for (QWidget *widget : QApplication::allWidgets()) {
                auto *field = qobject_cast<QLineEdit *>(widget);
                if (!field || !field->isVisible() || field->objectName() != "sizeField")
                    continue;
                field->window()->activateWindow();
                field->setFocus(Qt::TabFocusReason);
                field->selectAll();
                field->insert(request["text"].toString());
                return {{"ok", field->hasFocus()}};
            }
            return {{"error", "no size to type"}};
        }
        if (what == "keys")
            return {{"focus", keys(request["keys"].toString())}};
        if (what == "texts")
            return {{"texts", texts()}};
        if (what == "shot")
            return {{"ok", shot(request["file"].toString())}};
        if (what == "pseudo") {
            if (request["on"].toBool())
                qApp->installTranslator(&m_pseudo);
            else
                qApp->removeTranslator(&m_pseudo);
            for (QQuickWidget *view : views())
                view->engine()->retranslate();
            return {{"ok", true}};
        }
        return {{"error", "unknown request"}};
    }

    /* Presses keys, by the names QKeySequence has for them, and says what a
     * screen reader would after each: "page: name / description". */
    static QJsonArray keys(const QString &names)
    {
        QJsonArray out;
        for (const QString &name : names.split(u' ', Qt::SkipEmptyParts)) {
            QWidget *at = QApplication::focusWidget();
            if (!at)
                return out;
            const QKeyCombination combo = QKeySequence(name)[0];
            QKeyEvent press(QEvent::KeyPress, combo.key(), combo.keyboardModifiers());
            QKeyEvent release(QEvent::KeyRelease, combo.key(), combo.keyboardModifiers());
            QApplication::sendEvent(at, &press);
            if (QApplication::focusWidget())
                QApplication::sendEvent(QApplication::focusWidget(), &release);
            QCoreApplication::processEvents();
            out.append(focused());
        }
        return out;
    }

    static QString focused()
    {
        QWidget *widget = QApplication::focusWidget();
        auto *view = qobject_cast<QQuickWidget *>(widget);
        QObject *target = widget;
        if (view)
            target = view->quickWindow()->activeFocusItem();
        if (!target)
            return QStringLiteral("nothing");
        QAccessibleInterface *seen = QAccessible::queryAccessibleInterface(target);
        const QString where = view ? view->source().fileName() : QStringLiteral("widgets");
        if (!seen)
            return where + QStringLiteral(": NO NAME ") + target->metaObject()->className();
        const QString more = seen->text(QAccessible::Description);
        return where + QStringLiteral(": ") + seen->text(QAccessible::Name)
            + (more.isEmpty() ? QString() : QStringLiteral(" / ") + more);
    }

    static QList<QQuickWidget *> views()
    {
        QList<QQuickWidget *> out;
        for (QWidget *widget : QApplication::allWidgets()) {
            if (auto *view = qobject_cast<QQuickWidget *>(widget); view && view->rootObject())
                out.append(view);
        }
        return out;
    }

    static QJsonObject eval(const QString &page, const QString &js)
    {
        for (QQuickWidget *view : views()) {
            QObject *root = view->rootObject();
            QQmlContext *context = qmlContext(root);
            if (!context || !context->baseUrl().path().endsWith(u'/' + page + QStringLiteral(".qml")))
                continue;
            QQmlExpression expression(context, root, js);
            const QVariant value = expression.evaluate();
            if (expression.hasError())
                return {{"error", expression.error().toString()}};
            return {{"value", QJsonValue::fromVariant(value.userType() == qMetaTypeId<QJSValue>()
                                                          ? value.value<QJSValue>().toVariant()
                                                          : value)}};
        }
        return {{"error", "no page " + page}};
    }

    static bool show(const QString &page)
    {
        for (QQuickWidget *view : views()) {
            if (view->source().fileName() != page + QStringLiteral(".qml"))
                continue;
            QWidget *child = view;
            for (QWidget *parent = view->parentWidget(); parent; child = parent, parent = parent->parentWidget()) {
                if (auto *stack = qobject_cast<QStackedWidget *>(parent))
                    stack->setCurrentWidget(child);
            }
            return true;
        }
        return false;
    }

    struct Seen { QString text; QRectF box; QRectF shown; QString where; QStringList wrong; };

    static void walk(QQuickItem *item, const QRectF &clip, const QRectF &window, const QString &where, QList<Seen> &out)
    {
        if (!item->isVisible() || item->opacity() < 0.05)
            return;
        QRectF visible = clip;
        const QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        // What can be scrolled to, and what shows right now.
        const QRectF shown = item->clip() || item->inherits("QQuickFlickable") ? window & box : window;
        if (item->inherits("QQuickFlickable"))
            visible = QRectF(box.x(), -1e6, box.width(), 2e6);
        else if (item->clip())
            visible = clip & box;
        if (item->inherits("QQuickText")) {
            Seen seen;
            seen.text = item->property("text").toString();
            const qreal contentW = item->property("contentWidth").toReal();
            const qreal contentH = item->property("contentHeight").toReal();
            seen.box = box;
            seen.shown = box & window;
            seen.where = where;
            if (!seen.text.isEmpty()) {
                if (item->property("truncated").toBool())
                    seen.wrong << "cut short";
                if (contentW > item->width() + 1.5)
                    seen.wrong << QString("%1 too wide").arg(qCeil(contentW - item->width()));
                if (contentH > item->height() + 1.5)
                    seen.wrong << QString("%1 too tall").arg(qCeil(contentH - item->height()));
                if (box.left() < visible.left() - 1.5 || box.right() > visible.right() + 1.5
                    || box.top() < visible.top() - 1.5 || box.bottom() > visible.bottom() + 1.5)
                    seen.wrong << "outside its page";
                out.append(seen);
            }
        }
        for (QQuickItem *child : item->childItems())
            walk(child, visible, shown, where, out);
    }

    static QJsonArray texts()
    {
        QJsonArray out;
        const auto add = [&out](const QList<Seen> &seen) {
            for (qsizetype i = 0; i < seen.size(); ++i) {
                QStringList wrong = seen[i].wrong;
                for (qsizetype j = 0; j < i; ++j) {
                    const QRectF both = seen[i].shown & seen[j].shown;
                    if (both.width() > 2 && both.height() > 2)
                        wrong << "over \"" + seen[j].text.left(30) + '"';
                }
                out.append(QJsonObject{{"text", seen[i].text}, {"where", seen[i].where},
                                       {"wrong", QJsonArray::fromStringList(wrong)}});
            }
        };
        for (QQuickWidget *view : views()) {
            if (!view->isVisible())
                continue;
            QList<Seen> seen;
            walk(view->rootObject(), QRectF(QPointF(), view->size()), QRectF(QPointF(), view->size()), view->source().fileName(), seen);
            add(seen);
        }
        for (QWindow *window : QGuiApplication::allWindows()) {
            auto *quick = qobject_cast<QQuickWindow *>(window);
            if (!quick || !quick->isVisible() || !quick->handle())
                continue;
            QList<Seen> seen;
            walk(quick->contentItem(), QRectF(QPointF(), quick->size()), QRectF(QPointF(), quick->size()), "window", seen);
            add(seen);
        }
        for (QWidget *widget : QApplication::allWidgets()) {
            if (!widget->isVisible())
                continue;
            QString text;
            QStringList wrong;
            if (auto *label = qobject_cast<QLabel *>(widget)) {
                text = label->text();
                const int needed = label->wordWrap() ? label->heightForWidth(label->width()) : label->sizeHint().height();
                if (!label->wordWrap() && label->sizeHint().width() > label->width() + 1)
                    wrong << QString("%1 too wide").arg(label->sizeHint().width() - label->width());
                if (needed > label->height() + 1)
                    wrong << QString("%1 too tall").arg(needed - label->height());
            } else if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
                text = button->text();
                if (button->sizeHint().width() > button->width() + 1)
                    wrong << QString("%1 too wide").arg(button->sizeHint().width() - button->width());
            }
            if (text.isEmpty())
                continue;
            if (widget->window()->width() < widget->mapTo(widget->window(), QPoint(widget->width(), 0)).x())
                wrong << "outside the window";
            out.append(QJsonObject{{"text", text}, {"where", QString(widget->metaObject()->className()) + '#' + widget->objectName()},
                                   {"wrong", QJsonArray::fromStringList(wrong)}});
        }
        return out;
    }

    static bool shot(const QString &file)
    {
        QImage image;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (widget->isVisible() && widget->width() > 300)
                image = widget->grab().toImage().convertToFormat(QImage::Format_RGB32);
        }
        for (QWindow *window : QGuiApplication::allWindows()) {
            auto *quick = qobject_cast<QQuickWindow *>(window);
            if (quick && quick->isVisible() && quick->handle() && quick->width() > 300 && !image.isNull()) {
                const QImage over = quick->grabWindow();
                QPainter painter(&image);
                painter.fillRect(image.rect(), QColor(0, 0, 0, 120));
                painter.drawImage((image.width() - over.width()) / 2, (image.height() - over.height()) / 2, over);
            }
        }
        return image.save(file);
    }

    QLocalServer m_server;
    Pseudo m_pseudo;
};

class ProbePlugin : public QGenericPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "probe.json")
public:
    QObject *create(const QString &, const QString &) override { return new Probe; }
};

#include "probe.moc"
