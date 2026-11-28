#include "k1804terminalwidget.h"

#include <QColor>
#include <QFont>
#include <QKeyEvent>
#include <QMimeData>
#include <QPalette>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>

namespace editor {

K1804TerminalWidget::K1804TerminalWidget(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setObjectName(QStringLiteral("k1804Terminal"));
    QFont font(QStringLiteral("Consolas"));
    font.setPixelSize(14);
    font.setStyleHint(QFont::Monospace);
    font.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Courier New")});
    setFont(font);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setUndoRedoEnabled(false);
    setAcceptDrops(false);
    setContextMenuPolicy(Qt::NoContextMenu);

    QPalette colors = palette();
    colors.setColor(QPalette::Base, QColor(QStringLiteral("#11161d")));
    colors.setColor(QPalette::Text, QColor(QStringLiteral("#d8dee9")));
    setPalette(colors);
}

void K1804TerminalWidget::insertColoredText(const QString &text, const QColor &color, bool bold)
{
    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::End);
    QTextCharFormat format;
    format.setForeground(color);
    format.setFontWeight(bold ? QFont::Bold : QFont::Normal);
    cursor.insertText(text, format);
    setTextCursor(cursor);
    ensureCursorVisible();
}

void K1804TerminalWidget::removeActivePrompt()
{
    if (!promptVisible_)
        return;
    QTextCursor cursor(document());
    cursor.setPosition(promptStartPos_);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    setTextCursor(cursor);
    promptVisible_ = false;
    inputStartPos_ = promptStartPos_;
}

void K1804TerminalWidget::renderActivePrompt()
{
    promptStartPos_ = document()->characterCount() - 1;
    insertColoredText(currentPrompt_, QColor(QStringLiteral("#58a6ff")), true);
    inputStartPos_ = document()->characterCount() - 1;
    promptVisible_ = true;
}

QString K1804TerminalWidget::currentUserInput() const
{
    if (!promptVisible_)
        return QString();
    QTextCursor cursor(document());
    cursor.setPosition(inputStartPos_);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    return cursor.selectedText();
}

void K1804TerminalWidget::replaceUserInput(const QString &text)
{
    if (!promptVisible_)
        return;
    QTextCursor cursor(document());
    cursor.setPosition(inputStartPos_);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setForeground(palette().color(QPalette::Text));
    cursor.insertText(text, format);
    setTextCursor(cursor);
    ensureCursorVisible();
}

void K1804TerminalWidget::appendOutput(const QString &text, OutputKind kind)
{
    const bool restorePrompt = promptVisible_;
    const QString input = currentUserInput();
    const int cursorOffset = qMax(0, textCursor().position() - inputStartPos_);
    removeActivePrompt();

    QColor color(QStringLiteral("#d8dee9"));
    bool bold = false;
    switch (kind) {
    case OutputKind::Normal: break;
    case OutputKind::Header: color = QColor(QStringLiteral("#79c0ff")); bold = true; break;
    case OutputKind::Success: color = QColor(QStringLiteral("#7ee787")); break;
    case OutputKind::Error: color = QColor(QStringLiteral("#ff7b72")); break;
    case OutputKind::Warning: color = QColor(QStringLiteral("#e3b341")); break;
    case OutputKind::CommandEcho: color = QColor(QStringLiteral("#a5d6ff")); break;
    }
    insertColoredText(text, color, bold);
    if (restorePrompt) {
        renderActivePrompt();
        replaceUserInput(input);
        QTextCursor cursor = textCursor();
        cursor.setPosition(inputStartPos_ + qMin(cursorOffset, static_cast<int>(input.size())));
        setTextCursor(cursor);
    }
}

void K1804TerminalWidget::appendCommandEcho(const QString &prompt, const QString &command)
{
    const bool restorePrompt = promptVisible_;
    const QString input = currentUserInput();
    removeActivePrompt();
    insertColoredText(prompt, QColor(QStringLiteral("#58a6ff")), true);
    insertColoredText(command + QLatin1Char('\n'), QColor(QStringLiteral("#a5d6ff")));
    if (restorePrompt) {
        renderActivePrompt();
        replaceUserInput(input);
    }
}

void K1804TerminalWidget::setPrompt(const QString &prompt)
{
    const QString input = currentUserInput();
    removeActivePrompt();
    currentPrompt_ = prompt;
    renderActivePrompt();
    replaceUserInput(input);
}

void K1804TerminalWidget::clearTerminal()
{
    const bool restorePrompt = promptVisible_;
    const QString input = currentUserInput();
    clear();
    promptStartPos_ = 0;
    inputStartPos_ = 0;
    promptVisible_ = false;
    if (restorePrompt) {
        renderActivePrompt();
        replaceUserInput(input);
    }
}

void K1804TerminalWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Copy)) {
        copy();
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        selectAll();
        return;
    }
    if (!promptVisible_)
        return;

    QTextCursor cursor = textCursor();
    if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
        if (!history_.isEmpty()) {
            if (event->key() == Qt::Key_Up)
                historyIdx_ = historyIdx_ < 0 ? history_.size() - 1 : qMax(0, historyIdx_ - 1);
            else if (historyIdx_ >= 0)
                historyIdx_ = historyIdx_ + 1 < history_.size() ? historyIdx_ + 1 : -1;
            replaceUserInput(historyIdx_ < 0 ? QString() : history_.at(historyIdx_));
        }
        return;
    }
    if (event->key() == Qt::Key_Home) {
        cursor.setPosition(inputStartPos_, event->modifiers().testFlag(Qt::ShiftModifier)
                                               ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        setTextCursor(cursor);
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        const QString line = currentUserInput();
        if (!line.trimmed().isEmpty())
            history_.append(line);
        historyIdx_ = -1;
        cursor.movePosition(QTextCursor::End);
        setTextCursor(cursor);
        insertColoredText(QStringLiteral("\n"), palette().color(QPalette::Text));
        promptVisible_ = false;
        promptStartPos_ = inputStartPos_ = document()->characterCount() - 1;
        emit commandSubmitted(line);
        return;
    }

    const bool modifies = event->matches(QKeySequence::Paste) || event->matches(QKeySequence::Cut)
        || event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete
        || (!event->text().isEmpty() && !event->text().at(0).isNull()
            && event->text().at(0).isPrint());
    if (modifies) {
        if (cursor.hasSelection() && cursor.selectionStart() < inputStartPos_) {
            if (cursor.selectionEnd() <= inputStartPos_) {
                cursor.movePosition(QTextCursor::End);
            } else {
                const int end = cursor.selectionEnd();
                cursor.setPosition(inputStartPos_);
                cursor.setPosition(end, QTextCursor::KeepAnchor);
            }
            setTextCursor(cursor);
        } else if (!cursor.hasSelection() && cursor.position() < inputStartPos_) {
            cursor.movePosition(QTextCursor::End);
            setTextCursor(cursor);
        }
        if (event->key() == Qt::Key_Backspace && !cursor.hasSelection()
            && cursor.position() <= inputStartPos_)
            return;
        if ((event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete)
            && event->modifiers().testFlag(Qt::ControlModifier)) {
            QTextCursor boundary = cursor;
            if (!boundary.hasSelection()) {
                boundary.movePosition(event->key() == Qt::Key_Backspace ? QTextCursor::PreviousWord
                                                                        : QTextCursor::NextWord,
                                      QTextCursor::KeepAnchor);
                if (boundary.selectionStart() < inputStartPos_) {
                    boundary.setPosition(inputStartPos_, QTextCursor::KeepAnchor);
                    setTextCursor(boundary);
                }
            }
        }
    }
    QPlainTextEdit::keyPressEvent(event);
}

void K1804TerminalWidget::insertFromMimeData(const QMimeData *source)
{
    if (!promptVisible_ || !source || !source->hasText())
        return;
    QTextCursor cursor = textCursor();
    if (cursor.selectionStart() < inputStartPos_) {
        if (cursor.selectionEnd() <= inputStartPos_) {
            cursor.movePosition(QTextCursor::End);
        } else {
            const int end = cursor.selectionEnd();
            cursor.setPosition(inputStartPos_);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
        }
    }
    QString text = source->text();
    text.replace(QLatin1Char('\r'), QLatin1Char(' '));
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    QTextCharFormat format;
    format.setForeground(palette().color(QPalette::Text));
    cursor.insertText(text, format);
    setTextCursor(cursor);
}

} // namespace editor
