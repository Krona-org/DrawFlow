#include "src/canvas/canvasscene.h"
#include "src/core/projectstorage.h"
#include "src/elements/masterBlockElement/masterblockelement.h"
#include "src/frames/testingFrame/k1804testingwidget.h"
#include "src/simulator/k1804consoleengine.h"
#include "src/simulator/k1804simulator.h"

#include <QComboBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

using namespace editor;

namespace {

MasterBlockElement *makeBlock(quint16 addr, const std::array<quint16, 16> &fields,
                              CanvasScene *scene = nullptr) {
    auto *b = new MasterBlockElement(addr + 1, QStringLiteral("Block %1").arg(addr),
                                     QUuid::createUuid());
    b->setAddress(addr);
    for (int i = 1; i <= 15; ++i) {
        b->setMField(i, fields[i]);
    }
    b->regenerateLinesFromMFields();
    if (scene) {
        scene->addItem(b);
    }
    return b;
}

} // namespace

class K1804SimulatorTest : public QObject {
    Q_OBJECT

private slots:
    void binaryVsSceneEquivalence();
    void addressZeroAndErrors();
    void aluFlagsAndMultiplexing();
    void bmuControlFlow();
    void consoleEngineStateMachine();
    void testingWidgetSmokeTest();
};

void K1804SimulatorTest::binaryVsSceneEquivalence() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString binPath = dir.filePath(QStringLiteral("prog.bin"));

    CanvasScene scene;
    // Addr 1: R0 = M1 (010 oct = 8 dec), CONT -> addr 2
    std::array<quint16, 16> f1{};
    f1[1] = 010;
    f1[6] = 0;   // B = R0
    f1[9] = 7;   // D :: 0
    f1[10] = 0;  // R + S + C0
    f1[11] = 3;  // F -> B, Y = F
    f1[12] = 2;  // M1 -> D
    f1[13] = 1;  // load PSW
    f1[4] = 14;  // CONT
    makeBlock(1, f1, &scene);

    // Addr 2: R1 = R0 + M1(5), CONT -> addr 3
    std::array<quint16, 16> f2{};
    f2[1] = 5;
    f2[5] = 0;   // A = R0
    f2[6] = 1;   // B = R1
    f2[9] = 5;   // D :: A
    f2[10] = 0;  // R + S + C0
    f2[11] = 3;  // F -> B
    f2[12] = 2;  // M1 -> D
    f2[13] = 1;  // load PSW
    f2[4] = 14;  // CONT
    makeBlock(2, f2, &scene);

    // Addr 3: JP 3 (halt self)
    std::array<quint16, 16> f3{};
    f3[1] = 3;
    f3[4] = 15; // JP
    makeBlock(3, f3, &scene);

    int exported = 0;
    QString err;
    QVERIFY2(ProjectStorage::exportK1804Binary(binPath, &scene, &exported, &err),
             qPrintable(err));
    QCOMPARE(exported, 3);

    K1804Simulator sceneSim;
    QVERIFY2(sceneSim.loadFromScene(&scene, QStringLiteral("Page 1"), &err),
             qPrintable(err));

    K1804Simulator binSim;
    QVERIFY2(binSim.loadFromFile(binPath, &err), qPrintable(err));

    QCOMPARE(sceneSim.rom().size(), 3);
    QCOMPARE(binSim.rom().size(), 3);

    for (quint16 addr : {quint16(1), quint16(2), quint16(3)}) {
        QVERIFY(sceneSim.rom().contains(addr));
        QVERIFY(binSim.rom().contains(addr));
        const auto &a = sceneSim.rom()[addr];
        const auto &b = binSim.rom()[addr];
        QCOMPARE(a.m1, b.m1);
        QCOMPARE(a.m4, b.m4);
        QCOMPARE(a.m5, b.m5);
        QCOMPARE(a.m6, b.m6);
        QCOMPARE(a.m9, b.m9);
        QCOMPARE(a.m10, b.m10);
        QCOMPARE(a.m11, b.m11);
        QCOMPARE(a.m12, b.m12);
        QCOMPARE(a.m13, b.m13);
    }

    QVERIFY(sceneSim.step());
    QVERIFY(binSim.step());
    QVERIFY(sceneSim.step());
    QVERIFY(binSim.step());
    QCOMPARE(sceneSim.getRegister(QStringLiteral("r0")), quint16(8));
    QCOMPARE(sceneSim.getRegister(QStringLiteral("r1")), quint16(13));
    QCOMPARE(binSim.getRegister(QStringLiteral("r0")), quint16(8));
    QCOMPARE(binSim.getRegister(QStringLiteral("r1")), quint16(13));
}

void K1804SimulatorTest::addressZeroAndErrors() {
    CanvasScene emptyScene;
    K1804Simulator sim;
    QString err;
    QVERIFY(!sim.loadFromScene(&emptyScene, QStringLiteral("Empty"), &err));
    QVERIFY(!err.isEmpty());

    CanvasScene zeroScene;
    std::array<quint16, 16> f0{};
    f0[1] = 1;
    f0[4] = 15; // JP 1
    makeBlock(0, f0, &zeroScene);

    std::array<quint16, 16> f1{};
    f1[1] = 1;
    f1[4] = 15; // JP 1
    makeBlock(1, f1, &zeroScene);

    QVERIFY2(sim.loadFromScene(&zeroScene, QStringLiteral("Zero"), &err), qPrintable(err));
    QCOMPARE(sim.pc(), quint16(0));
    QVERIFY(sim.rom().contains(0));
    QVERIFY(sim.rom().contains(1));

    // Duplicate address error
    makeBlock(1, f1, &zeroScene);
    QVERIFY(!sim.loadFromScene(&zeroScene, QStringLiteral("Dup"), &err));
    QVERIFY(!err.isEmpty());
}

void K1804SimulatorTest::aluFlagsAndMultiplexing() {
    CanvasScene scene;
    // Addr 1: BI -> RK (M12=7), R[RK[8:6]] (M5=24) + R[RK[2:0]] (M9=1, M6=16) -> R[B], Y -> MAR (M14=2), load PSW (M13=1)
    std::array<quint16, 16> f1{};
    f1[5] = 24;  // RK[8:6] -> R2
    f1[6] = 16;  // RK[2:0] -> R3
    f1[9] = 1;   // A :: B
    f1[10] = 0;  // R + S + C0
    f1[11] = 3;  // F -> B, Y = F
    f1[12] = 7;  // RDI -> D, BI -> RDI, BI -> RK
    f1[13] = 1;  // load PSW
    f1[14] = 2;  // Y -> MAR
    f1[4] = 14;  // CONT
    makeBlock(1, f1, &scene);

    // Addr 2: Shift right F/2 -> B and Q/2 -> Q (M11=4)
    std::array<quint16, 16> f2{};
    f2[5] = 3;   // A = R3
    f2[6] = 3;   // B = R3
    f2[9] = 4;   // 0 :: A
    f2[10] = 0;  // 0 + R3 + 0
    f2[11] = 4;  // F/2 -> B, Q/2 -> Q
    f2[4] = 14;
    makeBlock(2, f2, &scene);

    // Addr 3: Unsigned overflow + signed OVR check: 0x7FFF + 1 = 0x8000 (OVR=1, C16=0, F15=1, Z=0)
    std::array<quint16, 16> f3{};
    f3[5] = 4;   // R4
    f3[6] = 5;   // R5
    f3[9] = 1;   // R4 + R5
    f3[10] = 0;
    f3[8] = 0;   // C0 = 0
    f3[11] = 3;
    f3[13] = 1;
    f3[4] = 14;
    makeBlock(3, f3, &scene);

    // Addr 4: Carry out: 0xFFFF + 1 = 0 (Z=1, C16=1, F15=0, OVR=0)
    std::array<quint16, 16> f4 = f3;
    f4[5] = 6;   // R6
    f4[6] = 7;   // R7
    makeBlock(4, f4, &scene);

    K1804Simulator sim;
    QVERIFY(sim.loadFromScene(&scene, QStringLiteral("ALU")));

    // RK = (2 << 6) | 3 = 0203 oct -> regA=R2, regB=R3
    sim.setRegister(QStringLiteral("bi"), (2 << 6) | 3);
    sim.setRegister(QStringLiteral("r2"), 0x0010);
    sim.setRegister(QStringLiteral("r3"), 0x0006);
    QVERIFY(sim.step());
    QCOMPARE(sim.getRegister(QStringLiteral("rk")), quint16((2 << 6) | 3));
    QCOMPARE(sim.getRegister(QStringLiteral("r3")), quint16(0x0016));
    QCOMPARE(sim.getRegister(QStringLiteral("mar")), quint16(0x0016));

    // Step 2: Shift right R3 (0x16 -> 0x0B), RQ (0x0008 -> 0x0004)
    sim.setRegister(QStringLiteral("rq"), 0x0008);
    QVERIFY(sim.step());
    QCOMPARE(sim.getRegister(QStringLiteral("r3")), quint16(0x000B));
    QCOMPARE(sim.getRegister(QStringLiteral("rq")), quint16(0x0004));

    // Step 3: 0x7FFF + 1 -> OVR=1, F15=1, C16=0, Z=0
    sim.setRegister(QStringLiteral("r4"), 0x7FFF);
    sim.setRegister(QStringLiteral("r5"), 0x0001);
    QVERIFY(sim.step());
    QCOMPARE(sim.state().ovr, quint16(1));
    QCOMPARE(sim.state().f15, quint16(1));
    QCOMPARE(sim.state().c16, quint16(0));
    QCOMPARE(sim.state().z, quint16(0));

    // Step 4: 0xFFFF + 1 -> Z=1, C16=1, OVR=0, F15=0
    sim.setRegister(QStringLiteral("r6"), 0xFFFF);
    sim.setRegister(QStringLiteral("r7"), 0x0001);
    QVERIFY(sim.step());
    QCOMPARE(sim.state().z, quint16(1));
    QCOMPARE(sim.state().c16, quint16(1));
    QCOMPARE(sim.state().ovr, quint16(0));
    QCOMPARE(sim.state().f15, quint16(0));
}

void K1804SimulatorTest::bmuControlFlow() {
    CanvasScene scene;
    // Addr 1: CJS 10 when Z==1 (M2=0, M3=2)
    std::array<quint16, 16> f1{};
    f1[1] = 10;
    f1[2] = 0;  // direct
    f1[3] = 2;  // Z flag
    f1[4] = 1;  // CJS
    makeBlock(1, f1, &scene);

    // Addr 2: PUSH (pushes 3 into ST0)
    std::array<quint16, 16> f2{};
    f2[4] = 4;  // PUSH
    makeBlock(2, f2, &scene);

    // Addr 3: LOOP when CT==0 (M2=0, M3=6)
    std::array<quint16, 16> f3{};
    f3[2] = 0;
    f3[3] = 6;  // CT == 0
    f3[4] = 13; // LOOP
    makeBlock(3, f3, &scene);

    // Addr 4: JP 4 (halt)
    std::array<quint16, 16> f4{};
    f4[1] = 4;
    f4[4] = 15;
    makeBlock(4, f4, &scene);

    // Addr 10: CRTN (returns to ST0 = 2)
    std::array<quint16, 16> f10{};
    f10[4] = 10; // CRTN
    makeBlock(10, f10, &scene);

    K1804Simulator sim;
    QVERIFY(sim.loadFromScene(&scene, QStringLiteral("BMU")));
    sim.setRegister(QStringLiteral("psw"), 1 << 2); // Z = 1

    QVERIFY(sim.step()); // Addr 1 -> CJS 10, ST0=2
    QCOMPARE(sim.pc(), quint16(10));
    QCOMPARE(sim.state().stack[0], quint16(2));

    QVERIFY(sim.step()); // Addr 10 -> CRTN -> PC=2, ST0=0
    QCOMPARE(sim.pc(), quint16(2));
    QCOMPARE(sim.state().stack[0], quint16(0));

    sim.setRegister(QStringLiteral("ct"), 1);
    QVERIFY(sim.step()); // Addr 2 -> PUSH -> PC=3, ST0=3
    QCOMPARE(sim.pc(), quint16(3));
    QCOMPARE(sim.state().stack[0], quint16(3));

    QVERIFY(sim.step()); // Addr 3 -> LOOP (CT=1 -> false) -> loops back to ST0=3
    QCOMPARE(sim.pc(), quint16(3));

    sim.setRegister(QStringLiteral("ct"), 0);
    QVERIFY(sim.step()); // Addr 3 -> LOOP (CT=0 -> true) -> exits loop PC=4, ST0=0
    QCOMPARE(sim.pc(), quint16(4));
    QCOMPARE(sim.state().stack[0], quint16(0));
}

void K1804SimulatorTest::consoleEngineStateMachine() {
    CanvasScene scene;
    // Addr 1: R2 = R0 + R1 -> CONT
    std::array<quint16, 16> f1{};
    f1[5] = 0;  // R0
    f1[6] = 1;  // R1
    f1[9] = 1;  // A :: B
    f1[10] = 0; // R + S
    f1[11] = 3; // F -> B (R1)
    f1[13] = 1;
    f1[4] = 14; // CONT
    makeBlock(1, f1, &scene);

    // Addr 2: JP 2 (halt)
    std::array<quint16, 16> f2{};
    f2[1] = 2;
    f2[4] = 15;
    makeBlock(2, f2, &scene);

    K1804Simulator sim;
    QVERIFY(sim.loadFromScene(&scene, QStringLiteral("Console")));

    K1804ConsoleEngine engine(&sim);
    QString collected;
    QObject::connect(&engine, &K1804ConsoleEngine::outputAppended,
                     [&collected](const QString &text, OutputKind) { collected += text; });

    engine.syncBoundsFromRom();
    engine.processInputLine(QStringLiteral("r0=15")); // 13 dec
    engine.processInputLine(QStringLiteral("set r1 6"));
    QCOMPARE(sim.getRegister(QStringLiteral("r0")), quint16(015));
    QCOMPARE(sim.getRegister(QStringLiteral("r1")), quint16(06));

    // Interactive 's' mode
    engine.processInputLine(QStringLiteral("s"));
    QCOMPARE(engine.inputState(), InputState::SetRegName);
    engine.processInputLine(QStringLiteral("r2"));
    QCOMPARE(engine.inputState(), InputState::SetRegValue);
    engine.processInputLine(QStringLiteral("10"));
    QCOMPARE(engine.inputState(), InputState::SetRegName);
    QCOMPARE(sim.getRegister(QStringLiteral("r2")), quint16(010));
    engine.processInputLine(QString());
    QCOMPARE(engine.inputState(), InputState::CommandPrompt);

    // Run all until self-JP at addr 2
    collected.clear();
    engine.processInputLine(QStringLiteral("all"));
    QCOMPARE(sim.getRegister(QStringLiteral("r1")), quint16(023)); // 15 + 6 = 23 oct
    QCOMPARE(sim.tick(), 2);
    QVERIFY(collected.contains(QStringLiteral("Окончание моделирования")));

    // Decode & diff
    collected.clear();
    engine.processInputLine(QStringLiteral("decode 1"));
    QVERIFY(!collected.isEmpty());
    collected.clear();
    engine.processInputLine(QStringLiteral("diff"));
    QVERIFY(!collected.isEmpty());

    // Exit confirmation
    QSignalSpy exitSpy(&engine, &K1804ConsoleEngine::exitRequested);
    engine.processInputLine(QStringLiteral("e"));
    QCOMPARE(engine.inputState(), InputState::ConfirmExit);
    engine.processInputLine(QStringLiteral("y"));
    QCOMPARE(exitSpy.count(), 1);
}

void K1804SimulatorTest::testingWidgetSmokeTest() {
    CanvasScene scene;
    std::array<quint16, 16> f1{};
    f1[1] = 7;
    f1[6] = 0;  // B = R0
    f1[9] = 7;  // D :: 0
    f1[10] = 0;
    f1[11] = 3; // F -> R0
    f1[12] = 2; // M1 -> D
    f1[13] = 1;
    f1[4] = 15;
    makeBlock(1, f1, &scene);

    K1804TestingWidget widget;
    QList<PageInfo> pages{{QStringLiteral("Страница 1"), &scene}};
    widget.setPages(pages, 0);
    widget.activateAndSync(0);

    QCOMPARE(widget.pageCombo()->count(), 1);
    QVERIFY(widget.simulator()->hasRom());
    QCOMPARE(widget.registerTable()->rowCount(), 8);
    QCOMPARE(widget.registerTable()->columnCount(), 12);
    QCOMPARE(widget.registerTable()->item(0, 0)->text(), QStringLiteral("R0"));
    QCOMPARE(widget.registerTable()->item(0, 10)->text(), QStringLiteral("R5"));
    QCOMPARE(widget.registerTable()->item(7, 4)->text(), QStringLiteral("PQ0"));
    QVERIFY(widget.registerTable()->item(7, 7)->data(Qt::UserRole).toString().isEmpty());

    // Simulate step via console engine
    widget.consoleEngine()->executeUiCommand(QStringLiteral("p"));
    QCOMPARE(widget.simulator()->getRegister(QStringLiteral("r0")), quint16(7));
    QCOMPARE(widget.registerTable()->item(0, 1)->text(), QStringLiteral("7"));

    // Edit R0 in table in octal (25 oct = 21 dec)
    widget.registerTable()->item(0, 1)->setText(QStringLiteral("25"));
    QCOMPARE(widget.simulator()->getRegister(QStringLiteral("r0")), quint16(025));

    // Edit R5 in column pair 5 (row 0, col 11)
    widget.registerTable()->item(0, 11)->setText(QStringLiteral("12"));
    QCOMPARE(widget.simulator()->getRegister(QStringLiteral("r5")), quint16(012));
}

QTEST_MAIN(K1804SimulatorTest)
#include "test_k1804_simulator.moc"
