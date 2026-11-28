#pragma once

#include "src/simulator/k1804consoleengine.h"

#include <QPlainTextEdit>
#include <QString>
#include <QStringList>

namespace editor {

/**
 * @brief Интерактивный терминал в стиле IDE для консоли симулятора К1804.
 */
class K1804TerminalWidget : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit K1804TerminalWidget(QWidget *parent = nullptr);

    void appendOutput(const QString &text, OutputKind kind);
    void appendCommandEcho(const QString &prompt, const QString &command);
    void setPrompt(const QString &prompt);
    void clearTerminal();

signals:
    void commandSubmitted(const QString &line);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void insertFromMimeData(const QMimeData *source) override;

private:
    void insertColoredText(const QString &text, const QColor &color, bool bold = false);
    void removeActivePrompt();
    void renderActivePrompt();
    void replaceUserInput(const QString &text);
    QString currentUserInput() const;

    int promptStartPos_ = 0;
    int inputStartPos_ = 0;
    QString currentPrompt_;
    bool promptVisible_ = false;
    QStringList history_;
    int historyIdx_ = -1;
};

} // namespace editor
