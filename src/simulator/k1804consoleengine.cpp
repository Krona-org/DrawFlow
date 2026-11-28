#include "k1804consoleengine.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringView>

namespace editor {
namespace {

QString normalizedCommand(QString text) {
  text = text.trimmed().toLower();
  text.replace(QChar(0x0451), QChar(0x0435)); // ё -> е
  return text;
}

bool parseNumber(const QString &text, quint16 *value) {
  QString token = text.trimmed();
  if (token.isEmpty()) {
    return false;
  }

  bool ok = false;
  const uint parsed = token.toUInt(&ok, 8);
  if (!ok || parsed > 0xffffu) {
    return false;
  }
  *value = static_cast<quint16>(parsed);
  return true;
}

QString valueOrDash(const std::optional<quint16> &value) {
  return value ? K1804Simulator::formatOct(*value, 1) : QStringLiteral("?");
}

} // namespace

K1804ConsoleEngine::K1804ConsoleEngine(K1804Simulator *simulator,
                                       QObject *parent)
    : QObject(parent), sim_(simulator) {
  emitPrompt();
}

void K1804ConsoleEngine::printBannerAndStatus() {
  emit outputAppended(QStringLiteral(), OutputKind::Header);

  if (sim_ && sim_->hasRom()) {
    emit outputAppended(
        QStringLiteral("Достигнут конец ПЗУ. Считано : %1 стр. ПЗУ (%2).\n")
            .arg(sim_->rom().size())
            .arg(sim_->sourceLabel()),
        OutputKind::Success);
  } else {
    emit outputAppended(QStringLiteral("ПЗУ не загружено.\n"),
                        OutputKind::Warning);
  }
  emitPrompt();
}

QString K1804ConsoleEngine::currentPrompt() const {
  switch (state_) {
  case InputState::CommandPrompt:
    return QStringLiteral("[%1] >").arg(
        QString::number(sim_ ? sim_->pc() : 0, 8));
  case InputState::SetRegName:
    return QStringLiteral("Регистр (R0-R15, PSW, ...): ");
  case InputState::SetRegValue:
    return QStringLiteral("Значение (восьмеричное): ");
  case InputState::ShowRegName:
    return QStringLiteral("Регистр: ");
  case InputState::BoundsStart:
    return QStringLiteral("Начальный адрес: ");
  case InputState::BoundsStop:
    return QStringLiteral("Конечный адрес: ");
  case InputState::BoundsSteps:
    return QStringLiteral("Число тактов: ");
  case InputState::GoTarget:
    return QStringLiteral("Адрес останова (пусто — без останова): ");
  case InputState::GoStart:
    return QStringLiteral("Начальный адрес: ");
  case InputState::GoStop:
    return QStringLiteral("Конечный адрес: ");
  case InputState::GoSteps:
    return QStringLiteral("Максимум тактов: ");
  case InputState::ConfirmExit:
    return QStringLiteral("Выйти из 1804.EXE? (Д/Н): ");
  }
  return QStringLiteral("1804> ");
}

void K1804ConsoleEngine::emitPrompt() {
  const QString prompt = currentPrompt();
  emit promptChanged(prompt);
}

void K1804ConsoleEngine::processInputLine(const QString &rawLine) {
  if (state_ == InputState::CommandPrompt) {
    handleCommand(rawLine);
    emitPrompt();
  } else {
    handleInteractiveInput(rawLine);
  }
}

void K1804ConsoleEngine::handleInteractiveInput(const QString &rawInput) {
  const QString input = rawInput.trimmed();
  quint16 value = 0;

  switch (state_) {
  case InputState::SetRegName:
    if (input.isEmpty()) {
      state_ = InputState::CommandPrompt;
    } else {
      pendingRegName_ = input;
      state_ = InputState::SetRegValue;
    }
    break;
  case InputState::SetRegValue:
    if (!parseNumber(input, &value) || !sim_ ||
        !sim_->setRegister(pendingRegName_, value)) {
      emit outputAppended(
          QStringLiteral("Недопустимое имя регистра или значение.\n"),
          OutputKind::Error);
    } else {
      emit outputAppended(
          QStringLiteral("%1 = %2\n")
              .arg(pendingRegName_, K1804Simulator::formatOct(value, 1)),
          OutputKind::Success);
      state_ = InputState::SetRegName;
      emit stateChanged();
    }
    break;
  case InputState::ShowRegName:
    if (!sim_ || input.isEmpty()) {
      emit outputAppended(QStringLiteral("Регистр не задан.\n"),
                          OutputKind::Error);
    } else {
      const auto reg = sim_->getRegister(input);
      emit outputAppended(
          QStringLiteral("%1 = %2\n").arg(input, valueOrDash(reg)),
          reg ? OutputKind::Normal : OutputKind::Error);
      state_ = InputState::CommandPrompt;
    }
    break;
  case InputState::BoundsStart:
    if (!parseNumber(input, &startAddr_)) {
      emit outputAppended(QStringLiteral("Неверный адрес.\n"),
                          OutputKind::Error);
      break;
    }
    state_ = InputState::BoundsStop;
    break;
  case InputState::BoundsStop:
    if (input.isEmpty()) {
      hasStopAddr_ = false;
    } else if (parseNumber(input, &stopAddr_)) {
      hasStopAddr_ = true;
    } else {
      emit outputAppended(QStringLiteral("Неверный адрес.\n"),
                          OutputKind::Error);
      break;
    }
    state_ = InputState::BoundsSteps;
    break;
  case InputState::BoundsSteps: {
    bool ok = false;
    const int steps = input.toInt(&ok, 10);
    if (!ok || steps < 0) {
      emit outputAppended(QStringLiteral("Неверное число тактов.\n"),
                          OutputKind::Error);
      break;
    }
    maxSteps_ = steps;
    state_ = InputState::CommandPrompt;
    executeRunAll(true, startAddr_);
    emitPrompt();
    return;
  }
  case InputState::GoTarget:
    if (!input.isEmpty() && !parseNumber(input, &stopAddr_)) {
      emit outputAppended(QStringLiteral("Неверный адрес останова.\n"),
                          OutputKind::Error);
      break;
    }
    hasStopAddr_ = !input.isEmpty();
    state_ = InputState::GoStart;
    break;
  case InputState::GoStart:
    if (!parseNumber(input, &startAddr_)) {
      emit outputAppended(QStringLiteral("Неверный адрес.\n"),
                          OutputKind::Error);
      break;
    }
    state_ = InputState::GoStop;
    break;
  case InputState::GoStop:
    if (!input.isEmpty() && !parseNumber(input, &stopAddr_)) {
      emit outputAppended(QStringLiteral("Неверный адрес.\n"),
                          OutputKind::Error);
      break;
    }
    hasStopAddr_ = !input.isEmpty();
    state_ = InputState::GoSteps;
    break;
  case InputState::GoSteps: {
    bool ok = false;
    const int steps = input.isEmpty() ? maxSteps_ : input.toInt(&ok, 10);
    if (!input.isEmpty() && (!ok || steps < 0)) {
      emit outputAppended(QStringLiteral("Неверное число тактов.\n"),
                          OutputKind::Error);
      break;
    }
    maxSteps_ = steps;
    state_ = InputState::CommandPrompt;
    executeRunAll(true, startAddr_);
    emitPrompt();
    return;
  }
  case InputState::ConfirmExit:
    if (input.isEmpty() ||
        input.compare(QStringLiteral("д"), Qt::CaseInsensitive) == 0 ||
        input.compare(QStringLiteral("y"), Qt::CaseInsensitive) == 0) {
      emit exitRequested();
    }
    state_ = InputState::CommandPrompt;
    break;
  case InputState::CommandPrompt:
    break;
  }
  emit stateChanged();
  emitPrompt();
}

void K1804ConsoleEngine::handleCommand(const QString &rawInput) {
  const QString input = rawInput.trimmed();
  if (input.isEmpty()) {
    emitPrompt();
    return;
  }

  const QString command = normalizedCommand(input);
  const QStringList parts = command.split(
      QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
  const QString op = parts.value(0);

  if (op == QStringLiteral("help") || op == QStringLiteral("h") ||
      op == QStringLiteral("?") || op == QStringLiteral("помощь")) {
    emit outputAppended(
        QStringLiteral("\n┌────────────────────────────────────────────────────"
                       "────────────────────┐\n"
                       "│                        СПРАВОЧНИК КОМАНД СИСТЕМЫ     "
                       "                  │\n"
                       "├──────────────────────────────────────────────────────"
                       "──────────────────┤\n"
                       "│ Оригинальные команды 1804.EXE (однобуквенные):       "
                       "                  │\n"
                       "│   i            - Вывести все 45 регистров "
                       "(оригинальный 8-строчный дамп)│\n"
                       "│   s            - Интерактивная пошаговая установка "
                       "регистров           │\n"
                       "│   d            - Вывести значение отдельного "
                       "регистра                  │\n"
                       "│   g            - Начать моделирование (Go)           "
                       "                  │\n"
                       "│   p / t        - Выполнить один такт моделирования "
                       "(Step)              │\n"
                       "│   b            - Задать адреса старта/окончания и "
                       "число тактов         │\n"
                       "│   l            - Листинг микропрограммы в ПЗУ        "
                       "                  │\n"
                       "│   r            - Сбросить регистры модели в 0        "
                       "                  │\n"
                       "│   e / exit     - Выход из программы (с "
                       "подтверждением Y/N)             │\n"
                       "│   h / ?        - Краткая справка                     "
                       "                  │\n"
                       "├──────────────────────────────────────────────────────"
                       "──────────────────┤\n"
                       "│ Расширенные (кастомные) команды:                     "
                       "                  │\n"
                       "│   help / помощь- Полная справка по всем командам     "
                       "                  │\n"
                       "│   all / все    - Выполнить ВСЕ шаги до останова "
                       "микропрограммы         │\n"
                       "│   set <R> <V>  - Установить регистр в одну строку "
                       "(напр.: set r0 15)   │\n"
                       "│   get <R>      - Посмотреть значение регистра "
                       "(напр.: get r0)          │\n"
                       "│   <R>=<V>      - Присвоить регистру значение (напр.: "
                       "r0=15, r1=6)      │\n"
                       "│   step [N]     - Выполнить N тактов подряд (напр.: "
                       "step 5, p 3, t 10)  │\n"
                       "│   decode [A]   - Подробная расшифровка полей текущей "
                       "микрокоманды      │\n"
                       "│   diff         - Показать измененные регистры на "
                       "последнем такте       │\n"
                       "│   flags        - Вывести флаги АЛУ (Z, F15, C16, "
                       "OVR, C0, TST)         │\n"
                       "│   stack        - Вывести содержимое стека БМУ "
                       "(ST0..ST3)               │\n"
                       "│   rom          - Статистика текущей прошивки ПЗУ     "
                       "                  │\n"
                       "│   load <файл>  - Загрузить другой файл .PZU без "
                       "перезапуска скрипта     │\n"
                       "│   cls / clear  - Очистить экран консоли              "
                       "                  │\n"
                       "└──────────────────────────────────────────────────────"
                       "──────────────────┘\n\n"),
        OutputKind::Header);
    emitPrompt();
    return;
  }

  if (op == QStringLiteral("cls") || op == QStringLiteral("clear") ||
      op == QStringLiteral("очистить")) {
    emit clearRequested();
    emitPrompt();
    return;
  }
  if (op == QStringLiteral("s") || op == QStringLiteral("set") ||
      op == QStringLiteral("ы")) {
    if (parts.size() >= 3) {
      const QString valStr =
          (parts.size() >= 4 && parts[2] == QStringLiteral("=")) ? parts[3]
                                                                 : parts[2];
      quint16 value = 0;
      if (sim_ && parseNumber(valStr, &value) &&
          sim_->setRegister(parts[1], value)) {
        emit outputAppended(
            QStringLiteral("[+] %1 = %2\n")
                .arg(parts[1].toUpper(), K1804Simulator::formatOct(value, 1)),
            OutputKind::Success);
        emit stateChanged();
      } else {
        emit outputAppended(
            QStringLiteral("Недопустимое имя регистра или значение.\n"),
            OutputKind::Error);
      }
    } else {
      state_ = InputState::SetRegName;
      emit stateChanged();
    }
    emitPrompt();
    return;
  }
  if (op == QStringLiteral("d") || op == QStringLiteral("get") ||
      op == QStringLiteral("в")) {
    if (parts.size() >= 2) {
      state_ = InputState::ShowRegName;
      processInputLine(parts[1]);
    } else {
      state_ = InputState::ShowRegName;
      emit stateChanged();
    }
    emitPrompt();
    return;
  }
  if (op == QStringLiteral("b") || op == QStringLiteral("bounds") ||
      op == QStringLiteral("и")) {
    state_ = InputState::BoundsStart;
    emit stateChanged();
    emitPrompt();
    return;
  }
  if (op == QStringLiteral("g") || op == QStringLiteral("go") ||
      op == QStringLiteral("п") ||
      (op == QStringLiteral("run") && parts.size() == 1)) {
    state_ = InputState::GoTarget;
    emit stateChanged();
    emitPrompt();
    return;
  }
  if (op == QStringLiteral("e") || op == QStringLiteral("exit") ||
      op == QStringLiteral("quit") || op == QStringLiteral("q") ||
      op == QStringLiteral("у") || op == QStringLiteral("й") ||
      op == QStringLiteral("выход")) {
    state_ = InputState::ConfirmExit;
    emit stateChanged();
    emitPrompt();
    return;
  }

  if (!sim_) {
    emit outputAppended(QStringLiteral("Симулятор недоступен.\n"),
                        OutputKind::Error);
    return;
  }
  if (op == QStringLiteral("i") || op == QStringLiteral("ш") ||
      op == QStringLiteral("info") || op == QStringLiteral("regs") ||
      op == QStringLiteral("reg") || op == QStringLiteral("state")) {
    emit outputAppended(sim_->formatStateDump() + QLatin1Char('\n'),
                        OutputKind::Normal);
  } else if (op == QStringLiteral("r") || op == QStringLiteral("к") ||
             op == QStringLiteral("reset") || op == QStringLiteral("сброс")) {
    sim_->reset();
    emit stateChanged();
    emit outputAppended(
        QStringLiteral("Сброс модели выполнен. Все 45 регистров обнулены.\n"),
        OutputKind::Success);
  } else if (op == QStringLiteral("l") || op == QStringLiteral("д") ||
             op == QStringLiteral("list") || op == QStringLiteral("listing")) {
    emit outputAppended(sim_->formatListingTable() + QLatin1Char('\n'),
                        OutputKind::Normal);
  } else if (op == QStringLiteral("p") || op == QStringLiteral("t") ||
             op == QStringLiteral("з") || op == QStringLiteral("е") ||
             op == QStringLiteral("step") || op == QStringLiteral("next") ||
             op == QStringLiteral("шаг")) {
    const QString arg = parts.value(1);
    if (arg == QStringLiteral("all") || arg == QStringLiteral("все")) {
      executeRunAll(false, 0);
    } else {
      bool ok = true;
      const int count = parts.size() > 1 ? arg.toInt(&ok, 10) : 1;
      if (!ok || count < 1) {
        emit outputAppended(QStringLiteral("Неверное число тактов.\n"),
                            OutputKind::Error);
      } else {
        executeSteps(count);
      }
    }
  } else if (op == QStringLiteral("all") || op == QStringLiteral("все") ||
             op == QStringLiteral("runall") || op == QStringLiteral("auto") ||
             op == QStringLiteral("exec") ||
             op == QStringLiteral("выполнить") ||
             (op == QStringLiteral("run") &&
              (parts.value(1) == QStringLiteral("all") ||
               parts.value(1) == QStringLiteral("все")))) {
    const int addrArgIdx = (op == QStringLiteral("run")) ? 2 : 1;
    bool hasStart = false;
    quint16 startOverride = 0;
    if (parts.size() > addrArgIdx) {
      if (!parseNumber(parts[addrArgIdx], &startOverride)) {
        emit outputAppended(QStringLiteral("Неверный стартовый адрес.\n"),
                            OutputKind::Error);
        return;
      }
      hasStart = true;
    }
    executeRunAll(hasStart, startOverride);
  } else if (op == QStringLiteral("flags") || op == QStringLiteral("flag") ||
             op == QStringLiteral("флаги")) {
    emit outputAppended(
        QStringLiteral("Z=%1 F15=%2 C16=%3 OVR=%4 C0=%5 TST=%6 PSW=%7\n")
            .arg(sim_->state().z)
            .arg(sim_->state().f15)
            .arg(sim_->state().c16)
            .arg(sim_->state().ovr)
            .arg(sim_->state().c0)
            .arg(sim_->state().tst)
            .arg(K1804Simulator::formatOct(sim_->state().psw, 1)),
        OutputKind::Normal);
  } else if (op == QStringLiteral("stack") || op == QStringLiteral("стек")) {
    QString text = QStringLiteral("Стек БМУ:");
    for (int i = 0; i < 4; ++i) {
      text += QStringLiteral(" ST%1=%2")
                  .arg(i)
                  .arg(K1804Simulator::formatOct(sim_->state().stack[i], 1));
    }
    emit outputAppended(text + QLatin1Char('\n'), OutputKind::Normal);
  } else if (op == QStringLiteral("rom") || op == QStringLiteral("пзу")) {
    emit outputAppended(
        QStringLiteral("ПЗУ: %1, микрокоманд: %2, максимум: %3, CMK: %4\n")
            .arg(sim_->sourceLabel())
            .arg(sim_->rom().size())
            .arg(K1804Simulator::formatOct(sim_->maxAddr(), 1))
            .arg(K1804Simulator::formatOct(sim_->pc(), 1)),
        OutputKind::Normal);
  } else if (op == QStringLiteral("diff") || op == QStringLiteral("дифф")) {
    if (!sim_->hasLastStep()) {
      emit outputAppended(
          QStringLiteral("На последнем такте изменений не зафиксировано.\n"),
          OutputKind::Normal);
    } else {
      const auto &step = sim_->lastStep();
      QString msg =
          step.diffs.isEmpty()
              ? QStringLiteral("Изменений регистров нет.\n")
              : step.diffs.join(QLatin1Char('\n')) + QLatin1Char('\n');
      if (!step.bmuAction.isEmpty())
        msg += QStringLiteral("БМУ: %1\n").arg(step.bmuAction);
      emit outputAppended(msg, OutputKind::Normal);
    }
  } else if (op == QStringLiteral("decode") || op == QStringLiteral("disasm") ||
             op == QStringLiteral("dec") || op == QStringLiteral("разбор")) {
    quint16 addr = sim_->pc();
    if (parts.size() > 1 && !parseNumber(parts[1], &addr)) {
      emit outputAppended(QStringLiteral("Неверный адрес.\n"),
                          OutputKind::Error);
    } else {
      const QString explained = sim_->explainMicroinstruction(addr);
      if (explained.isEmpty()) {
        emit outputAppended(QStringLiteral("Адрес %1 отсутствует в ПЗУ.\n")
                                .arg(K1804Simulator::formatOct(addr, 1)),
                            OutputKind::Warning);
      } else {
        emit outputAppended(explained + QLatin1Char('\n'), OutputKind::Normal);
      }
    }
  } else if (op == QStringLiteral("load")) {
    if (parts.size() < 2) {
      emit outputAppended(QStringLiteral("Укажите имя файла.\n"),
                          OutputKind::Error);
    } else {
      const QString path =
          input.mid(input.indexOf(QRegularExpression(QStringLiteral("\\s"))))
              .trimmed();
      const QStringList candidates = {
          path, path + QStringLiteral(".pzu"), path + QStringLiteral(".PZU"),
          path + QStringLiteral(".bin"), path + QStringLiteral(".BIN")};
      QFileInfo found;
      for (const QString &cand : candidates) {
        QFileInfo direct(cand);
        if (direct.exists() && direct.isFile()) {
          found = direct;
          break;
        }
        for (const QString &dir : searchDirs_) {
          QFileInfo inDir(QDir(dir).filePath(cand));
          if (inDir.exists() && inDir.isFile()) {
            found = inDir;
            break;
          }
        }
        if (found.exists())
          break;
      }
      QString error;
      const QString targetPath =
          found.exists() ? found.absoluteFilePath() : path;
      if (sim_->loadFromFile(targetPath, &error)) {
        syncBoundsFromRom();
        emit romLoaded();
        emit outputAppended(QStringLiteral("[+] Загружено: %1 (%2 стр.)\n")
                                .arg(sim_->sourceLabel())
                                .arg(sim_->rom().size()),
                            OutputKind::Success);
      } else {
        emit outputAppended(
            QStringLiteral("[-] Ошибка загрузки: %1\n").arg(error),
            OutputKind::Error);
      }
    }
  } else {
    const int equals = input.indexOf(QLatin1Char('='));
    if (equals > 0) {
      quint16 value = 0;
      const QString name = input.left(equals).trimmed();
      if (parseNumber(input.mid(equals + 1), &value) &&
          sim_->setRegister(name, value)) {
        emit outputAppended(QStringLiteral("%1 = %2\n")
                                .arg(name, K1804Simulator::formatOct(value, 1)),
                            OutputKind::Success);
        emit stateChanged();
      } else {
        emit outputAppended(QStringLiteral("Недопустимое присваивание.\n"),
                            OutputKind::Error);
      }
    } else {
      emit outputAppended(
          QStringLiteral("Неизвестная команда: %1\n").arg(rawInput),
          OutputKind::Error);
    }
  }
}

void K1804ConsoleEngine::executeUiCommand(const QString &command) {
  state_ = InputState::CommandPrompt;
  emit outputAppended(currentPrompt() + command + QLatin1Char('\n'),
                      OutputKind::CommandEcho);
  handleCommand(command);
  emitPrompt();
}

void K1804ConsoleEngine::executeSteps(int numSteps) {
  if (!sim_ || !sim_->hasRom()) {
    emit outputAppended(QStringLiteral("ПЗУ не загружено.\n"),
                        OutputKind::Error);
    return;
  }
  for (int i = 0; i < numSteps; ++i) {
    K1804StepInfo info;
    QString error;
    if (!sim_->step(&info, &error)) {
      emit outputAppended(QStringLiteral("Ошибка такта: %1\n").arg(error),
                          OutputKind::Error);
      break;
    }
    emit outputAppended(
        sim_->formatTactBlock(info.cmd, info.nextPc, info.tick) +
            QLatin1Char('\n'),
        OutputKind::Normal);
    emit stateChanged();
  }
}

void K1804ConsoleEngine::executeRunAll(bool hasStartOverride,
                                       quint16 startOverride) {
  if (!sim_ || !sim_->hasRom()) {
    emit outputAppended(QStringLiteral("ПЗУ не загружено.\n"),
                        OutputKind::Error);
    return;
  }
  if (hasStartOverride) {
    sim_->setPc(startOverride);
  } else {
    const auto &rom = sim_->rom();
    if (sim_->pc() == 0 && rom.contains(0) && rom.contains(1) &&
        rom[0].m4 == 0 && rom[0].m1 == 0) {
      emit outputAppended(QStringLiteral("Адрес 0 содержит JZ 0 (сброс). "
                                         "Выполнение начинается с адреса 1.\n"),
                          OutputKind::Warning);
      sim_->setPc(1);
    }
  }

  const int safetyLimit = qMax(maxSteps_, 1000);
  int ticksCount = 0;
  QString haltReason =
      QStringLiteral("Достигнут лимит тактов (%1)").arg(safetyLimit);

  while (ticksCount < safetyLimit) {
    K1804StepInfo info;
    QString error;
    if (!sim_->step(&info, &error)) {
      haltReason = error;
      emit outputAppended(QStringLiteral("Ошибка такта: %1\n").arg(error),
                          OutputKind::Error);
      break;
    }
    ++ticksCount;
    emit outputAppended(
        sim_->formatTactBlock(info.cmd, info.nextPc, info.tick) +
            QLatin1Char('\n'),
        OutputKind::Normal);
    emit stateChanged();

    if (info.cmd.m4 == 15 && info.cmd.m1 == info.currAddr) {
      haltReason =
          QStringLiteral("Останов по переходу на себя JP %1 (восьм. %2)")
              .arg(info.currAddr)
              .arg(K1804Simulator::formatOct(info.currAddr, 1));
      break;
    }
    if (info.cmd.m4 == 0 && info.currAddr == 0 && ticksCount > 1) {
      haltReason =
          QStringLiteral("Останов по возврату на нулевой адрес (JZ 0)");
      break;
    }
    if (hasStopAddr_ && info.currAddr == stopAddr_ && ticksCount > 1) {
      haltReason = QStringLiteral("Достигнут конечный адрес моделирования %1")
                       .arg(K1804Simulator::formatOct(stopAddr_, 1));
      break;
    }
  }
  emit outputAppended(QStringLiteral("Окончание моделирования\n"),
                      OutputKind::Header);
  emit outputAppended(
      QStringLiteral("[+] Программа завершена (%1). Выполнено тактов: %2\n")
          .arg(haltReason)
          .arg(ticksCount),
      OutputKind::Success);
  emit outputAppended(
      QStringLiteral(
          "Итоговое состояние регистров после выполнения программы:\n") +
          sim_->formatStateDump() + QLatin1Char('\n'),
      OutputKind::Normal);
}

void K1804ConsoleEngine::syncBoundsFromRom() {
  state_ = InputState::CommandPrompt;
  pendingRegName_.clear();
  if (!sim_ || !sim_->hasRom()) {
    startAddr_ = 1;
    stopAddr_ = 0;
    hasStopAddr_ = false;
    return;
  }
  startAddr_ = sim_->pc();
  stopAddr_ = sim_->maxAddr();
  hasStopAddr_ = false;
}

void K1804ConsoleEngine::setExternalFileSearchDirs(const QStringList &dirs) {
  searchDirs_.clear();
  for (const QString &dir : dirs) {
    const QString clean = QDir::cleanPath(dir.trimmed());
    if (!clean.isEmpty() && !searchDirs_.contains(clean)) {
      searchDirs_.append(clean);
    }
  }
}

} // namespace editor
