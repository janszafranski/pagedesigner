#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class QLabel;
class QScreen;
class QTextBrowser;
class QTimer;
class QWidget;
class SlideView;

namespace Doc {
class Publication;
}

/** View ▸ Present (JAN-1089, UI-SPEC §14.46).
 *
 *  The publication's pages one at a time, full screen. With a second screen,
 *  the audience's screen shows only the page and the screen the main window
 *  is on gets the presenter window: this page, the next one, this page's
 *  speaker notes, the time since the presentation started and the clock. With
 *  one screen the page fills it and N lays the notes over the foot of it.
 *
 *  Right, Down, Page Down, Space, Return and a click go forward; Left, Up,
 *  Page Up, Backspace and a right-click go back; Home and End go to the first
 *  and last page; Esc ends it. Nothing here changes the publication. */
class Presenter : public QObject
{
    Q_OBJECT

public:
    /** Whether there is a presenter window. `Auto` is "when there is a screen
     *  other than the owner's"; the other two are for a test, which has one
     *  screen and wants to see both. */
    enum class Layout { Auto, OneScreen, TwoScreens };

    Presenter(Doc::Publication *publication, int startPage, QWidget *owner);
    ~Presenter() override;

    /** Put the windows up. @a audience is the screen the page goes on, and
     *  null means "not the owner's screen if there is another". */
    void start(QScreen *audience = nullptr, Layout layout = Layout::Auto);

    int page() const { return m_page; }
    /** The audience's window: the page and nothing else. */
    QWidget *slideWindow() const;
    /** The speaker's window, or null when there is one screen. */
    QWidget *presenterWindow() const;
    /** One screen only: whether the notes are laid over the page. */
    bool notesShown() const;
    /** What the elapsed-time readout says, e.g. "00:04:12". */
    QString elapsedText() const;

    void next();
    void previous();
    void go(int page);
    void toggleNotes();
    /** Close both windows and say where it ended. */
    void end();

Q_SIGNALS:
    void pageChanged(int page);
    /** @a lastPage is the page on screen when it ended. */
    void finished(int lastPage);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void tick();

    QPointer<Doc::Publication> m_publication;
    QPointer<QWidget> m_owner;
    int m_page = 0;
    bool m_ended = false;

    SlideView *m_slide = nullptr;
    QWidget *m_presenter = nullptr;
    SlideView *m_current = nullptr;
    SlideView *m_next = nullptr;
    QLabel *m_nextLabel = nullptr;
    QTextBrowser *m_notes = nullptr;
    QLabel *m_position = nullptr;
    QLabel *m_elapsed = nullptr;
    QLabel *m_clock = nullptr;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_started;
};
