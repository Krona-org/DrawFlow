#include "k1804simulator.h"

#include "src/elements/masterBlockElement/k1804microcode.h"
#include "src/elements/masterBlockElement/masterblockelement.h"
#include "src/canvas/canvasscene.h"

#include <QFile>

namespace editor {

K1804Instruction K1804Instruction::fromBinaryWords(const std::array<quint16, 5> &words) {
    K1804Instruction cmd;
    cmd.addr = words[0];
    cmd.m1 = words[1];
    cmd.m2 = words[2] & 3;
    cmd.m3 = (words[2] >> 2) & 15;
    cmd.m5 = (words[2] >> 6) & 31;
    cmd.m6 = (words[2] >> 11) & 31;
    cmd.m4 = words[3] & 15;
    cmd.m7 = (words[3] >> 4) & 3;
    cmd.m8 = (words[3] >> 6) & 3;
    cmd.m9 = (words[3] >> 8) & 7;
    cmd.m10 = (words[3] >> 11) & 7;
    cmd.m13 = (words[3] >> 14) & 3;
    cmd.m11 = words[4] & 7;
    cmd.m12 = (words[4] >> 3) & 7;
    cmd.m14 = (words[4] >> 6) & 3;
    cmd.m15 = (words[4] >> 8) & 255;
    return cmd;
}

K1804Instruction K1804Instruction::fromMFields(quint16 addr, const std::array<quint16, 16> &fields) {
    return fromBinaryWords(K1804Microcode::packBinaryWords(addr, fields));
}

bool K1804Instruction::isAllZero() const {
    return addr == 0 && m1 == 0 && m2 == 0 && m3 == 0 && m4 == 0 && m5 == 0 &&
           m6 == 0 && m7 == 0 && m8 == 0 && m9 == 0 && m10 == 0 && m11 == 0 &&
           m12 == 0 && m13 == 0 && m14 == 0 && m15 == 0;
}

QString K1804Simulator::formatOct(quint16 value, int width) {
    return K1804Microcode::toOctal(value, width);
}

void K1804Simulator::reset() {
    state_ = K1804CpuState{};
    if (!rom_.isEmpty())
        state_.pc = rom_.contains(0) ? 0 : (rom_.contains(1) ? 1 : rom_.firstKey());
    changedRegs_.clear();
    lastStep_ = K1804StepInfo{};
    hasLastStep_ = false;
}

bool K1804Simulator::loadFromScene(CanvasScene *scene, const QString &pageName, QString *errorOut) {
    if (errorOut) errorOut->clear();
    if (!scene) {
        if (errorOut) *errorOut = QStringLiteral("Страница недоступна");
        return false;
    }
    QMap<quint16, K1804Instruction> loaded;
    for (const auto *element : scene->allElements()) {
        const auto *block = dynamic_cast<const MasterBlockElement *>(element);
        if (!block) continue;
        const quint16 addr = block->address();
        if (loaded.contains(addr)) {
            if (errorOut) *errorOut = QStringLiteral("Дублирование адреса микрокоманды %1 на странице «%2»")
                                             .arg(formatOct(addr), pageName);
            return false;
        }
        loaded.insert(addr, K1804Instruction::fromMFields(addr, block->allMFields()));
    }
    if (loaded.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("На странице нет микрокоманд");
        return false;
    }
    rom_ = loaded;
    sourceLabel_ = pageName;
    maxAddr_ = rom_.lastKey();
    reset();
    return true;
}

bool K1804Simulator::loadFromBinaryData(const QByteArray &data, const QString &sourceName, QString *errorOut) {
    if (errorOut) errorOut->clear();
    if (data.isEmpty() || data.size() % 10 != 0) {
        if (errorOut) *errorOut = QStringLiteral("Размер файла должен быть кратен 10 байтам и отличаться от нуля");
        return false;
    }
    QMap<quint16, K1804Instruction> loaded;
    bool sawPadding = false;
    for (int offset = 0; offset < data.size(); offset += 10) {
        std::array<quint16, 5> words{};
        for (int i = 0; i < 5; ++i) {
            const auto lo = static_cast<quint8>(data.at(offset + 2 * i));
            const auto hi = static_cast<quint8>(data.at(offset + 2 * i + 1));
            words[i] = static_cast<quint16>(lo | (quint16(hi) << 8));
        }
        const auto cmd = K1804Instruction::fromBinaryWords(words);
        if (cmd.isAllZero()) {
            if (offset == 0) sawPadding = true;
            continue;
        }
        if (loaded.contains(cmd.addr)) {
            if (errorOut) *errorOut = QStringLiteral("Повторный адрес %1").arg(formatOct(cmd.addr));
            return false;
        }
        loaded.insert(cmd.addr, cmd);
    }
    if (loaded.isEmpty() && sawPadding)
        loaded.insert(0, K1804Instruction{});
    if (loaded.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Файл ПЗУ не содержит микрокоманд");
        return false;
    }
    rom_ = loaded;
    sourceLabel_ = sourceName;
    maxAddr_ = rom_.lastKey();
    reset();
    return true;
}

bool K1804Simulator::loadFromFile(const QString &filePath, QString *errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return loadFromBinaryData(data, filePath, errorOut);
}

QString K1804Simulator::explainMicroinstruction(quint16 addr) const {
    const auto it = rom_.constFind(addr);
    if (it == rom_.constEnd()) return QString();
    const auto &c = it.value();
    std::array<quint16, 16> fields{};
    fields[1] = c.m1; fields[2] = c.m2; fields[3] = c.m3; fields[4] = c.m4;
    fields[5] = c.m5; fields[6] = c.m6; fields[7] = c.m7; fields[8] = c.m8;
    fields[9] = c.m9; fields[10] = c.m10; fields[11] = c.m11; fields[12] = c.m12;
    fields[13] = c.m13; fields[14] = c.m14; fields[15] = c.m15;
    const auto lines = K1804Microcode::generateBlockLines(fields);
    QStringList result;
    result << QStringLiteral("M5 (A): %1; M6 (B): %2")
                  .arg(formatOct(c.m5), formatOct(c.m6));
    result << QStringLiteral("M2: %1; M3: %2; M15 (маска): %3")
                  .arg(formatOct(c.m2), formatOct(c.m3), formatOct(c.m15));
    result << lines[0] << lines[2] << lines[3] << lines[4] << lines[5];
    const auto destination = K1804Microcode::m11Options().at(c.m11);
    result << QStringLiteral("АЛУ: %1; %2; %3; Y=%4")
                  .arg(K1804Microcode::m9Options().at(c.m9).shortText,
                       K1804Microcode::m10Options().at(c.m10).shortText,
                       destination.writeRon + QStringLiteral("; ") + destination.writeRq,
                       destination.outputY);
    return result.join(QLatin1Char('\n'));
}

namespace {
// The order and names match the 45 cells in the original state dump.
QVector<QPair<QString, quint16 *>> registerPointers(K1804CpuState &s) {
    QVector<QPair<QString, quint16 *>> result;
    for (int i = 0; i < 16; ++i)
        result.append({QStringLiteral("R") + QString::number(i, 8), &s.regs[i]});
    result += QVector<QPair<QString, quint16 *>>{
        {QStringLiteral("RQ"), &s.rq}, {QStringLiteral("RK"), &s.rk},
        {QStringLiteral("RDI"), &s.rdi}, {QStringLiteral("RDO"), &s.rdo},
        {QStringLiteral("MAR"), &s.mar}, {QStringLiteral("BI"), &s.bi},
        {QStringLiteral("ZI"), &s.zi}, {QStringLiteral("DBC"), &s.dbc},
        {QStringLiteral("YBC"), &s.ybc}, {QStringLiteral("CT"), &s.ct},
        {QStringLiteral("DBU"), &s.dbu}, {QStringLiteral("CMK"), &s.pc},
        {QStringLiteral("RA"), &s.ra}, {QStringLiteral("ST0"), &s.stack[0]},
        {QStringLiteral("ST1"), &s.stack[1]}, {QStringLiteral("ST2"), &s.stack[2]},
        {QStringLiteral("ST3"), &s.stack[3]}, {QStringLiteral("PSW"), &s.psw},
        {QStringLiteral("FLG"), &s.flg}, {QStringLiteral("C0"), &s.c0},
        {QStringLiteral("C16"), &s.c16}, {QStringLiteral("OVR"), &s.ovr},
        {QStringLiteral("Z"), &s.z}, {QStringLiteral("F15"), &s.f15},
        {QStringLiteral("TST"), &s.tst}, {QStringLiteral("PR15"), &s.pr15},
        {QStringLiteral("PR0"), &s.pr0}, {QStringLiteral("PQ15"), &s.pq15},
        {QStringLiteral("PQ0"), &s.pq0}};
    return result;
}

QString octPython(quint16 value) { return QStringLiteral("0o") + QString::number(value, 8); }

QString instructionRow(const K1804Instruction &c) {
    return QStringLiteral("  %1     %2 %3 %4 %5 %6 %7 %8 %9 %10 %11 %12 %13 %14 %15 %16")
        .arg(c.addr, 2).arg(QString::number(c.m1, 8), 2)
        .arg(c.m2, 3).arg(c.m3, 3).arg(QString::number(c.m4, 8), 3)
        .arg(QString::number(c.m5, 8), 3).arg(QString::number(c.m6, 8), 3)
        .arg(c.m7, 3).arg(c.m8, 3).arg(c.m9, 3).arg(c.m10, 3)
        .arg(c.m11, 3).arg(c.m12, 3).arg(c.m13, 3).arg(c.m14, 3).arg(c.m15, 3);
}
const QString instructionHeader = QStringLiteral("Addr     M1  M2  M3  M4  M5  M6  M7  M8  M9 M10 M11 M12 M13 M14 M15");
}

bool K1804Simulator::testCondition(quint8 m2, quint8 m3) {
    int cond = 0;
    switch (m3) {
    case 0: cond = (state_.psw >> 3) & 1; break;
    case 1: cond = (state_.psw >> 1) & 1; break;
    case 2: cond = (state_.psw >> 2) & 1; break;
    case 3: case 5: cond = (state_.psw >> 5) & 1; break;
    case 4: cond = (state_.psw >> 4) & 1; break;
    case 6: cond = state_.ct == 0; break;
    case 7: break;
    case 8: cond = ((state_.rk >> 12) & 7) != 0; break;
    case 9: cond = (state_.rk >> 11) & 1; break;
    case 10: cond = ((state_.rk >> 12) & 7) == 0 && ((state_.rk >> 11) & 1) == 0 && ((state_.rk >> 8) & 7) != 0; break;
    case 11: {
        const int high = (state_.rk >> 8) & 0377;
        cond = (state_.rk & 0177400) == 0102000 || high == 001 || high == 002 || high == 003 ||
               high == 0100 || high == 0101 || high == 0102 || high == 0103;
        break;
    }
    case 12: cond = (state_.rk & 0177700) == 0000240 || (state_.rk & 0177700) == 0000260; break;
    case 13: cond = (state_.rk & 0177770) == 0; break;
    case 14: cond = (state_.rk >> 9) & 7; break;
    case 15: cond = (state_.rk >> 3) & 7; break;
    }
    const bool result = (m2 == 1 || m2 == 3) ? cond == 0 : cond != 0;
    state_.tst = result ? 1 : 0;
    return result;
}

bool K1804Simulator::step(K1804StepInfo *outInfo, QString *errorOut) {
    if (errorOut) errorOut->clear();
    const quint16 addr = state_.pc;
    const auto it = rom_.constFind(addr);
    if (it == rom_.constEnd()) {
        if (errorOut) *errorOut = QStringLiteral("Адрес %1 отсутствует в прошивке ПЗУ (пустая ячейка)!").arg(addr);
        return false;
    }
    ++state_.tick;
    const K1804Instruction c = it.value();
    const auto before = allRegisters();
    auto &s = state_;
    K1804StepInfo info;
    info.tick = s.tick; info.currAddr = addr; info.cmd = c;

    switch (c.m12) {
    case 0: case 4: case 7: s.dBus = s.rdi; break;
    case 1: case 5: s.dBus = s.zi; break;
    case 2: case 6: s.dBus = c.m1; break;
    case 3: s.dBus = s.psw; break;
    }
    if (c.m12 == 7) s.rk = s.bi;
    s.dbc = s.dbu = s.dBus;
    const auto regIndex = [&s](int field) {
        return field >= 24 ? (s.rk >> 6) & 7 : field >= 16 ? s.rk & 7 : field & 15;
    };
    const int a = regIndex(c.m5), b = regIndex(c.m6);
    const int regA = s.regs[a], regB = s.regs[b];
    int r = 0, v = 0;
    switch (c.m9) {
    case 0: r = regA; v = s.rq; break;
    case 1: r = regA; v = regB; break;
    case 2: v = s.rq; break;
    case 3: v = regB; break;
    case 4: v = regA; break;
    case 5: r = s.dBus; v = regA; break;
    case 6: r = s.dBus; v = s.rq; break;
    case 7: r = s.dBus; break;
    }
    switch (c.m8) {
    case 0: s.c0 = 0; break;
    case 1: s.c0 = 1; break;
    case 2: s.c0 = s.c16; break;
    case 3: s.c0 = s.c16 == 0; break;
    }
    int f = 0;
    switch (c.m10) {
    case 0: f = r + v + s.c0; break;
    case 1: f = v - r - 1 + s.c0; break;
    case 2: f = r - v - 1 + s.c0; break;
    case 3: f = r | v; break;
    case 4: f = r & v; break;
    case 5: f = ~r & v; break;
    case 6: f = r ^ v; break;
    case 7: f = ~(r ^ v); break;
    }
    const quint16 result = static_cast<quint16>(f);
    if (c.m13 == 1) {
        s.z = result == 0; s.f15 = (result >> 15) & 1;
        if (c.m10 == 0) {
            s.c16 = f > 0xffff; s.ovr = ((r ^ result) & (v ^ result) & 0x8000) != 0;
        } else if (c.m10 == 1) {
            s.c16 = f < 0; s.ovr = ((v ^ r) & (v ^ result) & 0x8000) != 0;
        } else if (c.m10 == 2) {
            s.c16 = f < 0; s.ovr = ((r ^ v) & (r ^ result) & 0x8000) != 0;
        } else { s.c16 = 0; s.ovr = 0; }
        s.psw = (s.psw & ~0x3f) | (s.c16 << 3) | (s.z << 2) | (s.f15 << 5) | (s.ovr << 1);
    }
    s.yBus = s.ybc = result;
    s.pr0 = result & 1; s.pr15 = (result >> 15) & 1;
    s.pq0 = s.rq & 1; s.pq15 = (s.rq >> 15) & 1;
    switch (c.m11) {
    case 0: s.rq = result; break;
    case 2: s.regs[b] = result; s.yBus = s.ybc = regA; break;
    case 3: s.regs[b] = result; break;
    case 4: case 5:
        s.pr0 = regB & 1; s.regs[b] = (result >> 1) & 0x7fff;
        if (c.m11 == 4) { s.pq0 = s.rq & 1; s.rq = (s.rq >> 1) & 0x7fff; }
        break;
    case 6: case 7:
        s.pr15 = (regB >> 15) & 1; s.regs[b] = static_cast<quint16>(result << 1);
        if (c.m11 == 6) { s.pq15 = (s.rq >> 15) & 1; s.rq = static_cast<quint16>(s.rq << 1); }
        break;
    }
    if (c.m14 == 2) s.mar = s.yBus;
    else if (c.m14 == 1) s.rdo = s.yBus;

    const bool cond = testCondition(c.m2, c.m3);
    quint16 next = static_cast<quint16>(addr + 1);
    const auto push = [&s, addr]() { s.stack = {static_cast<quint16>(addr + 1), s.stack[0], s.stack[1], s.stack[2]}; };
    const auto pop = [&s]() { s.stack = {s.stack[1], s.stack[2], s.stack[3], 0}; };
    switch (c.m4) {
    case 0: next = 0; info.bmuAction = QStringLiteral("JZ: переход на нулевой адрес (0)"); break;
    case 1:
        if (cond) { push(); next = c.m1; info.bmuAction = QStringLiteral("CJS: условие ИСТИНА -> вызов подпрограммы по адресу %1 (возврат %2 в стек)").arg(octPython(c.m1)).arg(int(addr) + 1); }
        else info.bmuAction = QStringLiteral("CJS: условие ЛОЖЬ -> продолжение (PC + 1)");
        break;
    case 2: case 6:
        if (c.m4 == 2 || cond) { next = c.m1 ? c.m1 : s.rk & 0xff; info.bmuAction = QStringLiteral("%1: переход по адресу %2").arg(c.m4 == 2 ? QStringLiteral("JMAP") : QStringLiteral("CJV"), octPython(next)); }
        else info.bmuAction = QStringLiteral("CJV: условие ЛОЖЬ -> продолжение (PC + 1)");
        break;
    case 3:
        if (cond) { next = c.m1; info.bmuAction = QStringLiteral("CJP: переход на адрес %1").arg(octPython(next)); }
        else info.bmuAction = QStringLiteral("CJP: продолжение");
        break;
    case 4: push(); info.bmuAction = QStringLiteral("PUSH: загрузка адреса %1 в стек ST0 -> продолжение").arg(octPython(next)); break;
    case 10: next = s.stack[0]; pop(); info.bmuAction = QStringLiteral("CRTN: возврат из подпрограммы на адрес %1").arg(octPython(next)); break;
    case 11:
        if (cond) { next = c.m1; pop(); info.bmuAction = QStringLiteral("CJPP: условие ИСТИНА -> переход на %1 и выталкивание из стека").arg(octPython(next)); }
        else info.bmuAction = QStringLiteral("CJPP: продолжение");
        break;
    case 13:
        if (cond) { pop(); info.bmuAction = QStringLiteral("LOOP: условие окончания цикла ИСТИНА -> выход из цикла (PC+1=%1) и выталкивание из стека").arg(next); }
        else { next = s.stack[0]; info.bmuAction = QStringLiteral("LOOP: условие окончания ЛОЖЬ -> возврат на вершину цикла ST0=%1").arg(octPython(next)); }
        break;
    case 14: info.bmuAction = QStringLiteral("CONT: последовательная выборка -> переход на адрес %1").arg(next); break;
    case 15: next = c.m1; info.bmuAction = QStringLiteral("JP: безусловный переход на адрес %1").arg(octPython(next)); break;
    default: info.bmuAction = QStringLiteral("%1: переход на %2").arg(K1804Microcode::m4ShortMnemonic(c.m4)).arg(next); break;
    }
    s.pc = next;
    info.nextPc = next;
    changedRegs_.clear();
    const auto after = allRegisters();
    for (int i = 0; i < after.size(); ++i) {
        if (before[i].value == after[i].value) continue;
        changedRegs_.insert(after[i].key);
        info.diffs.append(QStringLiteral("%1: %2 -> %3").arg(after[i].name, octPython(before[i].value), octPython(after[i].value)));
    }
    info.changedRegs = changedRegs_;
    lastStep_ = info; hasLastStep_ = true;
    if (outInfo) *outInfo = info;
    return true;
}

bool K1804Simulator::setRegister(const QString &name, quint16 value) {
    QString key = name.trimmed().toUpper();
    if (key == QStringLiteral("PC")) key = QStringLiteral("CMK");
    for (const auto &reg : registerPointers(state_)) {
        if (reg.first == key) { *reg.second = value; return true; }
    }
    return false;
}

std::optional<quint16> K1804Simulator::getRegister(const QString &name) const {
    QString key = name.trimmed().toUpper();
    if (key == QStringLiteral("PC")) key = QStringLiteral("CMK");
    for (const auto &reg : allRegisters()) if (reg.key == key) return reg.value;
    return std::nullopt;
}

QVector<K1804RegisterInfo> K1804Simulator::allRegisters() const {
    K1804CpuState copy = state_;
    QVector<K1804RegisterInfo> result;
    for (const auto &reg : registerPointers(copy))
        result.append({reg.first, reg.first, *reg.second, changedRegs_.contains(reg.first)});
    return result;
}

QString K1804Simulator::formatStateDump() const {
    const auto regs = allRegisters();
    QStringList lines;
    for (int i = 0; i < regs.size(); i += 6) {
        QStringList cells;
        for (int j = i; j < i + 6 && j < regs.size(); ++j)
            cells << QStringLiteral("%1=%2").arg(regs[j].name, -4).arg(QString::number(regs[j].value, 8), 6);
        lines << QStringLiteral("  ") + cells.join(QStringLiteral("  "));
    }
    return lines.join(QLatin1Char('\n'));
}

QString K1804Simulator::formatTactBlock(const K1804Instruction &cmd, quint16 nextAddr, int tactNum) const {
    return instructionHeader + QLatin1Char('\n') + instructionRow(cmd) + QLatin1Char('\n') +
        QStringLiteral("Адрес следующей микрокоманды :%1  TAKT=     %2\n").arg(QString::number(nextAddr, 8)).arg(tactNum) + formatStateDump();
}

QString K1804Simulator::formatListingTable() const {
    QStringList lines{instructionHeader};
    for (auto it = rom_.cbegin(); it != rom_.cend(); ++it) lines << instructionRow(it.value());
    return lines.join(QLatin1Char('\n'));
}

} // namespace editor
