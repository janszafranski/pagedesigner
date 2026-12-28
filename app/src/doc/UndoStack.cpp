#include "UndoStack.h"

#include "Publication.h"

namespace Doc {

/** One undo entry: the publication before the change and after it.
 *
 *  `redo()` is a no-op the first time, because QUndoStack::push() calls it and
 *  by then the caller has already made the change. Every later redo applies
 *  `m_after` for real. */
class SnapshotCommand : public QUndoCommand
{
public:
    SnapshotCommand(UndoStack *owner, const QString &text, const QString &key,
                    QJsonObject before, QJsonObject after)
        : QUndoCommand(text)
        , m_owner(owner)
        , m_key(key)
        , m_before(std::move(before))
        , m_after(std::move(after))
    {
    }

    void undo() override { m_owner->applySnapshot(m_before); }

    void redo() override
    {
        if (m_firstRedo) {
            m_firstRedo = false;
            return;
        }
        m_owner->applySnapshot(m_after);
    }

    /** A keyless change never merges. Everything with a key offers to, and
     *  mergeWith() then decides on the key itself. */
    int id() const override { return m_key.isEmpty() ? -1 : 1; }

    bool mergeWith(const QUndoCommand *other) override
    {
        const auto *o = dynamic_cast<const SnapshotCommand *>(other);
        if (!o || !m_mergeable || o->m_key != m_key)
            return false;
        // Keep this entry's "before" — that is where undo has to land — and
        // take the newer "after".
        m_after = o->m_after;
        setText(o->text());
        return true;
    }

    /** Stop this entry absorbing any more changes. */
    void seal() { m_mergeable = false; }
    QString key() const { return m_key; }
    const QJsonObject &before() const { return m_before; }

private:
    UndoStack *m_owner;
    QString m_key;
    QJsonObject m_before;
    QJsonObject m_after;
    bool m_firstRedo = true;
    bool m_mergeable = true;
};

UndoStack::UndoStack(Publication *publication, QObject *parent)
    : QObject(parent)
    , m_publication(publication)
{
    connect(&m_stack, &QUndoStack::indexChanged, this, &UndoStack::stateChanged);
    connect(&m_stack, &QUndoStack::cleanChanged, this, &UndoStack::stateChanged);
}

void UndoStack::begin()
{
    if (m_applying)
        return;
    if (m_depth++ > 0)
        return;
    m_before = m_publication->toJson();
}

void UndoStack::commit(const QString &text, const QString &mergeKey)
{
    if (m_applying)
        return;
    if (m_depth == 0) {
        qWarning("UndoStack::commit without begin — \"%s\" is not undoable",
                 qPrintable(text));
        return;
    }
    if (--m_depth > 0)
        return;

    QJsonObject after = m_publication->toJson();
    if (after == m_before)
        return; // nothing actually changed; an empty undo entry is a bug

    // The run is broken when the key changes, so a move followed by a resize
    // is two entries even though both carry a key.
    if (mergeKey != m_openKey)
        breakMerge();
    m_openKey = mergeKey;

    m_stack.push(new SnapshotCommand(this, text, mergeKey, m_before, std::move(after)));
    if (mergeKey.isEmpty())
        m_openKey.clear();
}

void UndoStack::abandon()
{
    if (m_depth > 0)
        --m_depth;
    if (m_depth == 0)
        m_before = QJsonObject();
}

void UndoStack::breakMerge()
{
    m_openKey.clear();
    const int top = m_stack.index() - 1;
    if (top < 0 || top >= m_stack.count())
        return;
    // const_cast: QUndoStack hands out const commands because it owns them, but
    // sealing is this class's own bookkeeping about its own command type.
    if (auto *cmd = const_cast<SnapshotCommand *>(
            dynamic_cast<const SnapshotCommand *>(m_stack.command(top))))
        cmd->seal();
}

void UndoStack::undo()
{
    breakMerge();
    m_stack.undo();
}

void UndoStack::redo()
{
    breakMerge();
    m_stack.redo();
}

bool UndoStack::collapseFrom(int index)
{
    if (m_applying || m_depth > 0 || index < 0 || index >= m_stack.index()
        || m_stack.index() != m_stack.count())
        return false;
    const auto *first = dynamic_cast<const SnapshotCommand *>(m_stack.command(index));
    if (!first || first->before() != m_publication->toJson())
        return false;
    m_openKey.clear();
    // The publication is already where undoing all of them would put it, so
    // nothing is reloaded: each command is marked obsolete, which makes
    // QUndoStack delete it rather than undo it.
    while (m_stack.count() > index) {
        const_cast<QUndoCommand *>(m_stack.command(m_stack.count() - 1))->setObsolete(true);
        m_stack.undo();
    }
    return true;
}

void UndoStack::clear()
{
    m_openKey.clear();
    m_depth = 0;
    m_before = QJsonObject();
    m_stack.clear();
    Q_EMIT stateChanged();
}

void UndoStack::applySnapshot(const QJsonObject &snapshot)
{
    m_applying = true;
    Q_EMIT aboutToApplySnapshot();
    QString error;
    m_publication->loadJson(snapshot, &error);
    m_publication->setModified(true);
    m_applying = false;
    Q_EMIT snapshotApplied();
    Q_EMIT stateChanged();
}

} // namespace Doc
