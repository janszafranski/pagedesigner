#include "WindowTest.h"

void WindowTest::initTestCase()
{
    // The window is built out of the specification, so a test that could not
    // load it would be testing nothing.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    QVERIFY2(Hints::load(&error), qPrintable(error));

    // The window's own behaviour rather than this suite's convenience: the
    // guard is one filter on the application, put there before any widget
    // exists, and `main.cpp` installs it in the same place. Without it the
    // tests below would be driving a window that differs from the shipped one
    // in exactly the way JAN-501 was about.
    WheelGuard::install();

    // Keep the recent-file list and the last directory out of Jan's real
    // configuration — QSettings would otherwise write to
    // ~/.config-ii/justapagecreator/PAGEdesigner.conf.
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-test"));
}

void WindowTest::init()
{
    QSettings().clear();
    // Two tests must not share a decoded picture: one of them replaces the
    // file under the other's feet on purpose.
    Pic::Store::instance().clear();
}

QString WindowTest::testPicture(const QString &name, int width, int height) const
{
    const QString path = m_dir.filePath(name);
    if (QFileInfo::exists(path))
        return path;
    QImage image(width, height, QImage::Format_ARGB32);
    QPainter p(&image);
    p.fillRect(0, 0, width / 2, height / 2, QColor(255, 0, 0));
    p.fillRect(width / 2, 0, width - width / 2, height / 2, QColor(0, 255, 0));
    p.fillRect(0, height / 2, width / 2, height - height / 2, QColor(0, 0, 255));
    p.fillRect(width / 2, height / 2, width - width / 2, height - height / 2,
               QColor(255, 255, 0));
    p.end();
    return image.save(path) ? path : QString();
}

QToolButton *WindowTest::railButton(MainWindow *w, const QString &id) const
{
    return w->findChild<QToolButton *>(QStringLiteral("tool:%1").arg(id));
}

void WindowTest::chooseTool(MainWindow *w, const QString &id) const
{
    if (QToolButton *b = railButton(w, id)) {
        if (!b->menu()) {
            b->click();
            QCOMPARE(w->activeTool(), id);
            return;
        }
        // A flyout slot opens its flyout on a click (JAN-976), and before Qt
        // 6.12 that click runs the menu's own event loop until it closes — so
        // a test that clicks one stops there. The slot's own tool is its key.
        const UiSpec::ToolSlot *slot = UiSpec::toolSlot(id);
        QVERIFY2(slot && !slot->key.isEmpty(), qPrintable(id));
        for (QAction *a : w->actions()) {
            if (a->shortcut() != QKeySequence(slot->key))
                continue;
            a->trigger();
            QCOMPARE(w->activeTool(), id);
            return;
        }
        QFAIL(qPrintable(QStringLiteral("no key picks %1").arg(id)));
    }
    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(id);
    QVERIFY2(slot, qPrintable(id));
    QToolButton *b = railButton(w, slot->id);
    QVERIFY2(b && b->menu(), qPrintable(slot->id));
    QString label;
    for (const UiSpec::ToolMember &m : slot->members) {
        if (m.id == id)
            label = m.label;
    }
    QVERIFY2(!label.isEmpty(), qPrintable(id));
    for (QAction *a : b->menu()->actions()) {
        if (a->text() != label)
            continue;
        QVERIFY2(a->isEnabled(), qPrintable(id));
        a->trigger();
        QCOMPARE(w->activeTool(), id);
        return;
    }
    QFAIL(qPrintable(QStringLiteral("no flyout entry for %1").arg(id)));
}

void WindowTest::dragOnCanvas(CanvasView *canvas, const QPointF &fromPage,
                              const QPointF &toPage, Qt::KeyboardModifiers modifiers) const
{
    const QPoint from = canvas->toViewport(fromPage).toPoint();
    const QPoint to = canvas->toViewport(toPage).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, modifiers, from);
    // More than one move, because a drag is a stream of them and coalescing is
    // only interesting when there is something to coalesce.
    for (int step = 1; step <= 4; ++step) {
        const QPoint at = from + (to - from) * step / 4;
        if (modifiers == Qt::NoModifier) {
            QTest::mouseMove(canvas->viewport(), at);
        } else {
            // QTest::mouseMove sends no modifiers, and a Shift-drag is held
            // down *during* the moves — so the move is posted the way the
            // window system posts one.
            QMouseEvent move(QEvent::MouseMove, QPointF(at),
                             canvas->viewport()->mapToGlobal(QPointF(at)), Qt::NoButton,
                             Qt::LeftButton, modifiers);
            QApplication::sendEvent(canvas->viewport(), &move);
        }
        QApplication::processEvents();
    }
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, modifiers, to);
    QApplication::processEvents();
}

void WindowTest::wheelOver(QWidget *widget, int notches) const
{
    const QPointF at(widget->width() / 2.0, widget->height() / 2.0);
    // One event per notch rather than one of n × 120, because that is what a
    // flick of a wheel is and because QAbstractSpinBox accumulates a remainder
    // across events — a guard that worked only on a single large delta would
    // not be a guard.
    for (int i = 0; i < qAbs(notches); ++i) {
        QWheelEvent wheel(at, widget->mapToGlobal(at), QPoint(),
                          QPoint(0, notches > 0 ? 120 : -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(widget, &wheel);
        QApplication::processEvents();
    }
}
