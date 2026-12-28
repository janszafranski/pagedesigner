#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUndoStack>

namespace Doc {

class Publication;

/** Undo for the whole publication.
 *
 *  Every change is recorded as a before/after snapshot of `Publication::toJson()`
 *  rather than as a hand-written inverse operation. That is deliberate: a DTP
 *  publication is a few hundred kilobytes of JSON, and the alternative — one
 *  QUndoCommand subclass per operation — is where undo coverage goes wrong.
 *  Snapshotting means **every** operation is undoable the moment it goes through
 *  `begin()`/`commit()`, including ones nobody thought about.
 *
 *  Coalescing is by `mergeKey`: successive commits carrying the same non-empty
 *  key collapse into one entry, so dragging an object across the page is a
 *  single undo and typing a word is not twenty-six of them. A commit with an
 *  empty key never merges, and `breakMerge()` ends a run explicitly — the
 *  mouse-release at the end of a drag calls it.
 *
 *  Usage:
 *      undo->begin();                        // take the "before" snapshot
 *      ... mutate the publication ...
 *      undo->commit("Move Object", "move:" + id);
 */
class UndoStack : public QObject
{
    Q_OBJECT

public:
    UndoStack(Publication *publication, QObject *parent = nullptr);

    /** Snapshot the publication as the state undo returns to. Nested calls are
     *  counted, so a composite operation built out of smaller ones is one entry. */
    void begin();

    /** Push the change made since `begin()`. @a text is what Edit ▸ Undo says.
     *  @a mergeKey, when not empty, coalesces with the previous entry if that
     *  entry carried the same key. Does nothing when nothing changed. */
    void commit(const QString &text, const QString &mergeKey = {});

    /** Throw away the pending `begin()` without pushing anything. */
    void abandon();

    /** End a coalescing run: the next commit starts a fresh undo entry even if
     *  it carries the same key. */
    void breakMerge();

    QUndoStack *stack() { return &m_stack; }
    const QUndoStack *stack() const { return &m_stack; }

    bool canUndo() const { return m_stack.canUndo(); }
    bool canRedo() const { return m_stack.canRedo(); }
    QString undoText() const { return m_stack.undoText(); }
    QString redoText() const { return m_stack.redoText(); }
    int count() const { return m_stack.count(); }

    void undo();
    void redo();
    /** Forget every entry from @a index up, when together they came to
     *  nothing: the publication is now exactly what it was before entry
     *  @a index, so neither Undo nor Redo has anything to go back to. Returns
     *  whether it did; it does nothing if there is Redo above the top entry
     *  or if the entries left anything changed. For an artistic text drawn
     *  and then ended with nothing in it (JAN-1071). */
    bool collapseFrom(int index);
    /** True while undo or redo is reloading the publication. */
    bool isApplying() const { return m_applying; }
    /** Forget everything — called after Open and after Save As. */
    void clear();

Q_SIGNALS:
    void stateChanged();

    /** Emitted either side of undo/redo reloading the publication from a
     *  snapshot. A view whose state names objects by id — the canvas selection
     *  — stashes it on the first and puts it back on the second: the reload
     *  goes through `Publication::loadJson()`, which announces a publication
     *  that may be a different document entirely, and a view cannot tell that
     *  from an undo on its own. */
    void aboutToApplySnapshot();
    void snapshotApplied();

private:
    friend class SnapshotCommand;

    void applySnapshot(const QJsonObject &snapshot);

    Publication *m_publication;
    QUndoStack m_stack;
    QJsonObject m_before;
    int m_depth = 0;
    /** The key the last pushed command carried, or empty after breakMerge(). */
    QString m_openKey;
    /** True while applySnapshot() is running, so a change signal provoked by
     *  undo is not mistaken for a new edit. */
    bool m_applying = false;
};

} // namespace Doc
