#pragma once

#include <QByteArray>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <array>
#include <optional>

namespace editor {

class CanvasScene;

/**
 * @brief Декодированная 16-битная микрокоманда ПЗУ К1804 (5 слов / 10 байт).
 */
struct K1804Instruction {
    quint16 addr = 0;
    quint16 m1 = 0;
    quint8 m2 = 0;
    quint8 m3 = 0;
    quint8 m4 = 0;
    quint8 m5 = 0;
    quint8 m6 = 0;
    quint8 m7 = 0;
    quint8 m8 = 0;
    quint8 m9 = 0;
    quint8 m10 = 0;
    quint8 m11 = 0;
    quint8 m12 = 0;
    quint8 m13 = 0;
    quint8 m14 = 0;
    quint8 m15 = 0;

    static K1804Instruction fromBinaryWords(const std::array<quint16, 5> &words);
    static K1804Instruction fromMFields(quint16 addr, const std::array<quint16, 16> &mFields);
    bool isAllZero() const;
};

/**
 * @brief Описание одного регистра/флага для инспектора состояния.
 */
struct K1804RegisterInfo {
    QString name;
    QString key;
    quint16 value = 0;
    bool changed = false;
};

/**
 * @brief Сводка выполненного такта микропрограммы.
 */
struct K1804StepInfo {
    int tick = 0;
    quint16 currAddr = 0;
    K1804Instruction cmd;
    quint16 nextPc = 0;
    QString bmuAction;
    QStringList diffs;
    QSet<QString> changedRegs;
};

/**
 * @brief Полное внутреннее состояние 45 регистров модели К1804.
 */
struct K1804CpuState {
    std::array<quint16, 16> regs{};
    quint16 rq = 0;
    quint16 rk = 0;
    quint16 rdi = 0;
    quint16 rdo = 0;
    quint16 mar = 0;
    quint16 bi = 0;
    quint16 zi = 0;
    quint16 dBus = 0;
    quint16 yBus = 0;
    quint16 dbc = 0;
    quint16 ybc = 0;
    quint16 ct = 0;
    quint16 dbu = 0;
    quint16 ra = 0;
    std::array<quint16, 4> stack{};
    quint16 psw = 0;
    quint16 flg = 0;
    quint16 c0 = 0;
    quint16 c16 = 0;
    quint16 ovr = 0;
    quint16 z = 0;
    quint16 f15 = 0;
    quint16 tst = 0;
    quint16 pr15 = 0;
    quint16 pr0 = 0;
    quint16 pq15 = 0;
    quint16 pq0 = 0;
    quint16 pc = 1;
    int tick = 0;
};

/**
 * @brief Нативный эмулятор микропроцессорного комплекта К1804 (аналог 1804.EXE).
 */
class K1804Simulator {
public:
    K1804Simulator() = default;

    void reset();
    void clearRom() { rom_.clear(); sourceLabel_.clear(); maxAddr_ = 0; reset(); }
    bool loadFromScene(CanvasScene *scene, const QString &pageName, QString *errorOut = nullptr);
    bool loadFromBinaryData(const QByteArray &data, const QString &sourceName, QString *errorOut = nullptr);
    bool loadFromFile(const QString &filePath, QString *errorOut = nullptr);

    bool hasRom() const { return !rom_.isEmpty(); }
    const QMap<quint16, K1804Instruction> &rom() const { return rom_; }
    QString sourceLabel() const { return sourceLabel_; }
    quint16 maxAddr() const { return maxAddr_; }

    const K1804CpuState &state() const { return state_; }
    quint16 pc() const { return state_.pc; }
    void setPc(quint16 pc) { state_.pc = pc; }
    int tick() const { return state_.tick; }

    bool testCondition(quint8 m2, quint8 m3);
    bool step(K1804StepInfo *outInfo = nullptr, QString *errorOut = nullptr);

    bool setRegister(const QString &name, quint16 value);
    std::optional<quint16> getRegister(const QString &name) const;
    QVector<K1804RegisterInfo> allRegisters() const;

    const QSet<QString> &changedRegisters() const { return changedRegs_; }
    void clearChangedRegisters() { changedRegs_.clear(); }

    bool hasLastStep() const { return hasLastStep_; }
    const K1804StepInfo &lastStep() const { return lastStep_; }

    static QString formatOct(quint16 val, int width = 0);
    QString formatStateDump() const;
    QString formatTactBlock(const K1804Instruction &cmd, quint16 nextAddr, int tactNum) const;
    QString formatListingTable() const;
    QString explainMicroinstruction(quint16 addr) const;

private:
    K1804CpuState state_;
    QMap<quint16, K1804Instruction> rom_;
    QString sourceLabel_;
    quint16 maxAddr_ = 0;
    bool hasLastStep_ = false;
    K1804StepInfo lastStep_;
    QSet<QString> changedRegs_;
};

} // namespace editor
