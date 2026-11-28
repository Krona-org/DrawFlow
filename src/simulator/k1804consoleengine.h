#pragma once

#include "src/simulator/k1804simulator.h"

#include <QObject>
#include <QString>
#include <QStringList>

namespace editor {

enum class OutputKind {
    Normal,
    Header,
    Success,
    Error,
    Warning,
    CommandEcho
};

enum class InputState {
    CommandPrompt,
    SetRegName,
    SetRegValue,
    ShowRegName,
    BoundsStart,
    BoundsStop,
    BoundsSteps,
    GoTarget,
    GoStart,
    GoStop,
    GoSteps,
    ConfirmExit
};

/**
 * @brief Парсер команд и машина состояний интерактивной консоли 1804.EXE.
 */
class K1804ConsoleEngine : public QObject {
    Q_OBJECT

public:
    explicit K1804ConsoleEngine(K1804Simulator *simulator, QObject *parent = nullptr);

    void printBannerAndStatus();
    QString currentPrompt() const;
    InputState inputState() const { return state_; }

    void processInputLine(const QString &rawLine);
    void executeUiCommand(const QString &command);
    void syncBoundsFromRom();
    void setExternalFileSearchDirs(const QStringList &dirs);

signals:
    void outputAppended(const QString &text, OutputKind kind);
    void clearRequested();
    void stateChanged();
    void romLoaded();
    void exitRequested();
    void promptChanged(const QString &prompt);

private:
    void handleCommand(const QString &rawInput);
    void handleInteractiveInput(const QString &rawInput);
    void executeSteps(int numSteps);
    void executeRunAll(bool hasStartOverride, quint16 startOverride);
    void emitPrompt();

    K1804Simulator *sim_ = nullptr;
    InputState state_ = InputState::CommandPrompt;
    QString pendingRegName_;
    QStringList searchDirs_;

    quint16 startAddr_ = 1;
    quint16 stopAddr_ = 0;
    bool hasStopAddr_ = false;
    int maxSteps_ = 256;
};

} // namespace editor
