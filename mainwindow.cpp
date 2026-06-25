#include "mainwindow.h"

#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QLineEdit>
#include <QSpinBox>
#include <QLabel>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollBar>
#include <QSplitter>
#include <QFileDialog>
#include <QMessageBox>
#include <QDateTime>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#else
#include <QTextCodec>
#endif
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QStatusBar>
#include <QFrame>
#include <QTimer>
#include <QTextCursor>
#include <QTextStream>
#include <QFile>
#include <QFontMetrics>
#include <QDebug>

// ─── ClickableLineEdit ────────────────────────────────────────────────────────
ClickableLineEdit::ClickableLineEdit(QWidget *parent) : QLineEdit(parent) {}

void ClickableLineEdit::mouseDoubleClickEvent(QMouseEvent *event)
{
    emit doubleClicked();
    QLineEdit::mouseDoubleClickEvent(event);
}

// ─── RefreshComboBox ──────────────────────────────────────────────────────────
RefreshComboBox::RefreshComboBox(QWidget *parent) : QComboBox(parent) {}

void RefreshComboBox::showPopup()
{
    emit aboutToShowPopup();
    QComboBox::showPopup();
}

// ─── MainWindow ──────────────────────────────────────────────────────────────
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_serial(new QSerialPort(this))
    , m_autoSendTimer(new QTimer(this))
    , m_idleTimer(new QTimer(this))
    , m_displayTimer(new QTimer(this))
    , m_txCount(0)
    , m_rxCount(0)
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    , m_encoding(QStringConverter::Utf8)
#else
    , m_encoding(QTextCodec::codecForName("UTF-8"))
#endif
    , m_hasFirstData(false)
    , m_terminalWidth(80)
    , m_terminalHeight(24)
{
    setWindowTitle("串口调试助手 V2024");
    setMinimumSize(1100, 800);
    resize(1100, 800);

    setupUI();
    setupSerial();
    setupConnections();
    updatePortList();
    updateSendButtonState();

    // 初始化终端模式状态
    if (m_terminalMode)
        onTerminalModeToggled(m_terminalMode->isChecked());
}

MainWindow::~MainWindow() {}

// ─── UI Setup ────────────────────────────────────────────────────────────────
void MainWindow::setupUI()
{
    // ── Central widget & outer layout ──
    QWidget *central = new QWidget(this);
    setCentralWidget(central);
    QHBoxLayout *outerLayout = new QHBoxLayout(central);
    outerLayout->setContentsMargins(6, 6, 6, 6);
    outerLayout->setSpacing(6);

    // ══════════════════════════════════════
    // LEFT: splitter (receive top, send bottom)
    // ══════════════════════════════════════
    m_leftSplitter  = new QSplitter(Qt::Vertical);
    m_leftSplitter->setHandleWidth(5);
    m_leftSplitter->setStyleSheet(
        "QSplitter::handle { background:#30363d; }"
        "QSplitter::handle:hover { background:#58a6ff; }");

    // QPlainTextEdit: line-based storage, no rich-text layout → much faster on large data
    m_displayEdit = new QPlainTextEdit;
    m_displayEdit->setReadOnly(true);
    m_displayEdit->setFont(QFont("Consolas", 10));
    m_displayEdit->setStyleSheet(
        "QPlainTextEdit { background:#0d1117; color:#c9d1d9; "
        "border:1px solid #30363d; border-radius:4px; }");
    m_displayEdit->setMinimumHeight(60);
    m_displayEdit->setMaximumBlockCount(0);   // 0 = unlimited until user enables auto-clear
    m_displayEdit->setUndoRedoEnabled(false); // not needed, saves memory
    m_leftSplitter->addWidget(m_displayEdit);

    // ── Send area ──
    QGroupBox *sendGroup = new QGroupBox("发送");
    sendGroup->setMinimumHeight(110);
    sendGroup->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    QVBoxLayout *sendVLayout = new QVBoxLayout(sendGroup);
    sendVLayout->setContentsMargins(6, 8, 6, 6);
    sendVLayout->setSpacing(4);

    m_sendEdit = new QTextEdit;
    m_sendEdit->setMinimumHeight(36);
    m_sendEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_sendEdit->setFont(QFont("Consolas", 10));
    m_sendEdit->setPlaceholderText("输入发送内容…");
    sendVLayout->addWidget(m_sendEdit, 1);

    // send options row 1
    QHBoxLayout *sendOpt1 = new QHBoxLayout;
    m_hexSendChk = new QCheckBox("Hex发送");
    m_autoSendNewlineChk = new QCheckBox("自动发送换行符");
    m_autoSendNewlineChk->setEnabled(true);
    m_sendNewlineModeCombo = new QComboBox;
    m_sendNewlineModeCombo->addItems({"\\r\\n", "\\n", "\\r"});
    m_sendNewlineModeCombo->setFixedWidth(70);
    m_singleSend = new QCheckBox("单字符发送");
    m_singleSendCount = 0;

    m_escapeCharChk = new QCheckBox("转义控制符(\\r\\n\\t等)");
    m_escapeCharChk->setToolTip("将\\r\\n\\t等转义序列转换为实际控制符");

    m_autoSendNewlineChk->setChecked(false);
    sendOpt1->addWidget(m_hexSendChk);
    sendOpt1->addWidget(m_singleSend);
    sendOpt1->addSpacing(12);
    sendOpt1->addWidget(m_autoSendNewlineChk);
    sendOpt1->addWidget(m_sendNewlineModeCombo);
    sendOpt1->addStretch();
    sendOpt1->addWidget(m_escapeCharChk);
    sendVLayout->addLayout(sendOpt1);

    // send options row 2
    QHBoxLayout *sendOpt2 = new QHBoxLayout;
    m_autoSendChk = new QCheckBox("自动发送");
    m_autoSendIntervalCombo = new QComboBox;
    m_autoSendIntervalCombo->setEditable(true);
    m_autoSendIntervalCombo->addItems({"100","200","500","1000","2000","5000"});
    m_autoSendIntervalCombo->setCurrentText("1000");
    m_autoSendIntervalCombo->setFixedWidth(80);
    m_autoSendIntervalCombo->setCompleter(nullptr);

    QLabel *msLabel = new QLabel("mS");
    m_sendBtn = new QPushButton("发  送");
    m_sendBtn->setFixedWidth(80);
    m_sendBtn->setStyleSheet(
        "QPushButton { background:#238636; color:#fff; border-radius:4px; font-weight:bold; }"
        "QPushButton:hover { background:#2ea043; }"
        "QPushButton:disabled { background:#3a3a3a; color:#666; }");

    sendOpt2->addWidget(m_autoSendChk);
    sendOpt2->addWidget(m_autoSendIntervalCombo);
    sendOpt2->addWidget(msLabel);
    sendOpt2->addStretch();
    sendOpt2->addWidget(m_sendBtn);
    sendVLayout->addLayout(sendOpt2);

    m_leftSplitter->addWidget(sendGroup);

    // Initial size ratio: receive ~70%, send ~30%
    m_leftSplitter->setStretchFactor(0, 7);
    m_leftSplitter->setStretchFactor(1, 3);

    QWidget *leftWidget = new QWidget;
    QVBoxLayout *leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);
    leftLayout->addWidget(m_leftSplitter);

    // ══════════════════════════════════════
    // RIGHT: config panel
    // ══════════════════════════════════════
    QWidget *rightWidget = new QWidget;
    rightWidget->setFixedWidth(240);
    QVBoxLayout *rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);

    // ── Port config group ──
    QGroupBox *portGroup = new QGroupBox("串口配置");
    QGridLayout *portGrid = new QGridLayout(portGroup);
    portGrid->setColumnStretch(1, 1);

    // RefreshComboBox auto-refreshes port list on showPopup
    m_portCombo = new RefreshComboBox;
    m_portCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_portCombo->setToolTip("点击下拉自动刷新串口列表");

    // Baud combo: editable so user can type a custom value
    m_baudCombo = new QComboBox;
    m_baudCombo->setEditable(true);
    m_baudCombo->addItems({"1200","2400","4800","9600","19200","38400",
                           "57600","115200","230400","460800","921600"});
    m_baudCombo->setCurrentText("115200");
    m_baudCombo->setToolTip("可直接输入自定义波特率");
    m_baudCombo->lineEdit()->setPlaceholderText("自定义…");

    m_dataBitsCombo = new QComboBox;
    m_dataBitsCombo->addItems({"5","6","7","8"});
    m_dataBitsCombo->setCurrentText("8");

    m_parityCombo = new QComboBox;
    m_parityCombo->addItems({"无","奇校验","偶校验","标志","空格"});

    m_stopBitsCombo = new QComboBox;
    m_stopBitsCombo->addItems({"1","1.5","2"});

    m_openBtn = new QPushButton("打开串口");
    m_openBtn->setStyleSheet(
        "QPushButton { background:#1f6feb; color:#fff; border-radius:4px; font-weight:bold; padding:4px; }"
        "QPushButton:hover { background:#388bfd; }"
        "QPushButton[opened=true] { background:#da3633; }"
        "QPushButton[opened=true]:hover { background:#f85149; }");

    portGrid->addWidget(new QLabel("串口号"), 0, 0);
    portGrid->addWidget(m_portCombo,   0, 1);
    portGrid->addWidget(new QLabel("波特率"), 1, 0);
    portGrid->addWidget(m_baudCombo,   1, 1);
    portGrid->addWidget(new QLabel("数据位"), 2, 0);
    portGrid->addWidget(m_dataBitsCombo, 2, 1);
    portGrid->addWidget(new QLabel("校验位"), 3, 0);
    portGrid->addWidget(m_parityCombo, 3, 1);
    portGrid->addWidget(new QLabel("停止位"), 4, 0);
    portGrid->addWidget(m_stopBitsCombo, 4, 1);
    portGrid->addWidget(m_openBtn, 5, 0, 1, 2);
    rightLayout->addWidget(portGroup);

    // ── Receive options group ──
    QGroupBox *rxGroup = new QGroupBox("接收选项");
    QGridLayout *rxGrid = new QGridLayout(rxGroup);

    m_hexReceiveChk   = new QCheckBox("Hex接收");
    m_timestampChk    = new QCheckBox("时间戳");
    m_autoClearChk    = new QCheckBox("限制行数");
    m_autoClearChk->setToolTip("勾选后超出最大行数时自动删除最旧内容");
    m_autoNewlineChk  = new QCheckBox("空闲自动换行");

    m_maxLinesSpin = new QSpinBox;
    m_maxLinesSpin->setRange(100, 100000);
    m_maxLinesSpin->setValue(100);
    m_maxLinesSpin->setSingleStep(500);
    m_maxLinesSpin->setToolTip("最大保留行数（超出后自动删除最旧行）");
    m_maxLinesSpin->setEnabled(false);   // enabled only when autoClear is checked

    m_terminalMode = new QCheckBox("终端模式");
    m_terminalMode->setToolTip("勾选后, 支持CR和LF. CR回到行首, LF换行");

    m_idleTimeSpin = new QSpinBox;
    m_idleTimeSpin->setRange(10, 5000);
    m_idleTimeSpin->setValue(10);
    m_idleTimeSpin->setSuffix(" ms");
    m_idleTimeSpin->setToolTip("空闲超时时间");

    m_encodingCombo = new QComboBox;
    m_encodingCombo->addItems({"UTF-8","GBK","GB2312","ASCII","UTF-16","Latin-1"});
    m_encodingCombo->setToolTip("文字编码（非Hex模式有效）");

    rxGrid->addWidget(m_hexReceiveChk,  0, 0);
    rxGrid->addWidget(m_terminalMode,   0, 1);
    rxGrid->addWidget(m_autoClearChk,   1, 0);
    rxGrid->addWidget(m_maxLinesSpin,   1, 1);
    rxGrid->addWidget(m_timestampChk,   2, 0, 1, 2);
    rxGrid->addWidget(m_autoNewlineChk, 3, 0, 1, 2);
    rxGrid->addWidget(new QLabel("空闲:"), 4, 0);
    rxGrid->addWidget(m_idleTimeSpin,   4, 1);
    rxGrid->addWidget(new QLabel("编码:"), 5, 0);
    rxGrid->addWidget(m_encodingCombo,  5, 1);
    rightLayout->addWidget(rxGroup);

    // ── Stats ──
    QGroupBox *statsGroup = new QGroupBox("统计（双击清零）");
    QGridLayout *statsGrid = new QGridLayout(statsGroup);

    m_txCountEdit = new ClickableLineEdit;
    m_txCountEdit->setReadOnly(true);
    m_txCountEdit->setText("发送: 0 字节");
    m_txCountEdit->setToolTip("双击清零");
    m_txCountEdit->setAlignment(Qt::AlignCenter);

    m_rxCountEdit = new ClickableLineEdit;
    m_rxCountEdit->setReadOnly(true);
    m_rxCountEdit->setText("接收: 0 字节");
    m_rxCountEdit->setToolTip("双击清零");
    m_rxCountEdit->setAlignment(Qt::AlignCenter);

    statsGrid->addWidget(m_txCountEdit, 0, 0);
    statsGrid->addWidget(m_rxCountEdit, 1, 0);
    rightLayout->addWidget(statsGroup);

    // ── Action buttons ──
    m_clearDisplayBtn = new QPushButton("清空显示");
    m_saveBtn         = new QPushButton("保存数据");
    m_clearDisplayBtn->setStyleSheet(
        "QPushButton { background:#21262d; color:#c9d1d9; border:1px solid #30363d; border-radius:4px; padding:5px; }"
        "QPushButton:hover { background:#30363d; }");
    m_saveBtn->setStyleSheet(m_clearDisplayBtn->styleSheet());

    rightLayout->addWidget(m_clearDisplayBtn);
    rightLayout->addWidget(m_saveBtn);
    rightLayout->addStretch();

    // ── Assemble outer ──
    outerLayout->addWidget(leftWidget, 1);
    outerLayout->addWidget(rightWidget, 0);

    // ── Status bar ──
    statusBar()->showMessage("就绪  —  串口未打开");

    installEditableControlsEventFilter(centralWidget());

    // ── Global style ──
    qApp->setStyleSheet(R"(
        QMainWindow, QWidget { background:#161b22; color:#c9d1d9; }
        QGroupBox {
            border:1px solid #30363d; border-radius:6px;
            margin-top:8px; padding-top:4px;
            font-weight:bold; color:#8b949e;
        }
        QGroupBox::title { subcontrol-origin:margin; left:8px; padding:0 4px; }
        QComboBox, QSpinBox {
            background:#21262d; border:1px solid #30363d; border-radius:4px;
            color:#c9d1d9; padding:2px 4px;
        }
        QComboBox:hover, QSpinBox:hover { border-color:#58a6ff; }
        QComboBox QAbstractItemView { background:#21262d; color:#c9d1d9; selection-background-color:#1f6feb; }
        QCheckBox { color:#c9d1d9; }
        QCheckBox::indicator { width:14px; height:14px; border:1px solid #30363d; border-radius:3px; background:#21262d; }
        QCheckBox::indicator:checked { background:#1f6feb; border-color:#1f6feb; }
        QLabel { color:#8b949e; }
        QLineEdit {
            background:#21262d; border:1px solid #30363d; border-radius:4px;
            color:#58a6ff; padding:2px 4px;
        }
        QTextEdit {
            background:#21262d; color:#c9d1d9;
            border:1px solid #30363d; border-radius:4px;
        }
        QStatusBar { background:#161b22; color:#8b949e; border-top:1px solid #30363d; }
        QScrollBar:vertical { background:#161b22; width:8px; }
        QScrollBar::handle:vertical { background:#30363d; border-radius:4px; }
        QScrollBar::handle:vertical:hover { background:#58a6ff; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
    )");
}

void MainWindow::setupSerial()
{
    m_idleTimer->setSingleShot(true);

    // Refresh the display widget at most every 50 ms regardless of data rate.
    // This keeps the UI responsive even at very high baud rates.
    m_displayTimer->setInterval(50);
    m_displayTimer->start();
}

void MainWindow::setupConnections()
{
    connect(m_openBtn,          &QPushButton::clicked,       this, &MainWindow::onOpenClosePort);
    connect(m_sendBtn,          &QPushButton::clicked,       this, &MainWindow::onSend);
    connect(m_portCombo,        &RefreshComboBox::aboutToShowPopup, this, &MainWindow::updatePortList);
    connect(m_clearDisplayBtn,  &QPushButton::clicked,       this, &MainWindow::onClearDisplay);
    connect(m_saveBtn,          &QPushButton::clicked,       this, &MainWindow::onSaveData);
    connect(m_serial,           &QSerialPort::readyRead,     this, &MainWindow::onDataReceived);
    connect(m_autoSendChk,      &QCheckBox::toggled,         this, &MainWindow::onAutoSendToggled);
    connect(m_singleSend,       &QCheckBox::toggled,         this, &MainWindow::onSingleSendToggled);
    connect(m_autoSendTimer,    &QTimer::timeout,            this, &MainWindow::onAutoSendTimer);
    connect(m_hexSendChk,       &QCheckBox::toggled,         this, &MainWindow::onHexSendToggled);
    connect(m_hexReceiveChk,    &QCheckBox::toggled,         this, &MainWindow::onHexReceiveToggled);
    connect(m_encodingCombo,    &QComboBox::currentTextChanged, this, &MainWindow::onEncodingChanged);
    connect(m_timestampChk,     &QCheckBox::toggled,         this, &MainWindow::onTimestampToggled);
    connect(m_autoNewlineChk,   &QCheckBox::toggled,         this, &MainWindow::onAutoNewlineToggled);
    connect(m_autoSendNewlineChk,&QCheckBox::toggled,        this, &MainWindow::onAutoSendNewlineToggled);
    connect(m_txCountEdit,      &ClickableLineEdit::doubleClicked, this, &MainWindow::clearTxCount);
    connect(m_rxCountEdit,      &ClickableLineEdit::doubleClicked, this, &MainWindow::clearRxCount);
    connect(m_idleTimer,        &QTimer::timeout,            this, &MainWindow::flushIdleBuffer);
    connect(m_displayTimer,     &QTimer::timeout,            this, &MainWindow::flushDisplayBuffer);
    connect(m_idleTimeSpin,     QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::onIdleTimeChanged);
    connect(m_terminalMode,     &QCheckBox::toggled,         this, &MainWindow::onTerminalModeToggled);

    // auto-clear: enable spin and apply maxBlockCount when toggled
    connect(m_autoClearChk, &QCheckBox::toggled, this, [this](bool checked){
        m_maxLinesSpin->setEnabled(checked);
        m_displayEdit->setMaximumBlockCount(checked ? m_maxLinesSpin->value() : 0);
    });
    connect(m_maxLinesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val){
        if (m_autoClearChk->isChecked())
            m_displayEdit->setMaximumBlockCount(val);
    });
    // auto send newline combo enabled state
    connect(m_autoSendNewlineChk, &QCheckBox::toggled, m_sendNewlineModeCombo, &QComboBox::setEnabled);
    if (m_leftSplitter) {
        connect(m_leftSplitter, &QSplitter::splitterMoved,
                this, &MainWindow::onSplitterMoved);
    }
}

// ─── Port helpers ─────────────────────────────────────────────────────────────
void MainWindow::updatePortList()
{
    // Remember the currently selected port name
    QString current = m_portCombo->currentData().toString();
    if (current.isEmpty())
        current = m_portCombo->currentText().split(' ').first();

    m_portCombo->blockSignals(true);
    m_portCombo->clear();
    int restoreIdx = 0;
    int i = 0;
    for (auto &info : QSerialPortInfo::availablePorts()) {
        QString display = info.portName();
        if (!info.description().isEmpty())
            display += "  " + info.description();
        m_portCombo->addItem(display, info.portName());
        if (info.portName() == current)
            restoreIdx = i;
        ++i;
    }
    if (m_portCombo->count() == 0)
        m_portCombo->addItem("(无可用串口)");
    else
        m_portCombo->setCurrentIndex(restoreIdx);
    m_portCombo->blockSignals(false);
}

void MainWindow::onRefreshPorts()
{
    updatePortList();
}

void MainWindow::onOpenClosePort()
{
    if (m_serial->isOpen()) {
        m_serial->close();
        m_openBtn->setText("打开串口");
        m_openBtn->setProperty("opened", false);
        m_openBtn->style()->unpolish(m_openBtn);
        m_openBtn->style()->polish(m_openBtn);
        statusBar()->showMessage("串口已关闭");
        updateSendButtonState();
        return;
    }

    QString portName = m_portCombo->currentData().toString();
    if (portName.isEmpty()) portName = m_portCombo->currentText().split(" ").first();

    m_serial->setPortName(portName);

    static const QList<qint32> bauds = {1200,2400,4800,9600,19200,38400,57600,115200,230400,460800,921600};
    bool baudOk = false;
    qint32 baud = m_baudCombo->currentText().toInt(&baudOk);
    if (!baudOk || baud <= 0) baud = 115200;
    m_serial->setBaudRate(baud);

    static const QSerialPort::DataBits db[] = {
        QSerialPort::Data5, QSerialPort::Data6, QSerialPort::Data7, QSerialPort::Data8};
    m_serial->setDataBits(db[qMin(m_dataBitsCombo->currentIndex(), 3)]);

    static const QSerialPort::Parity par[] = {
        QSerialPort::NoParity, QSerialPort::OddParity, QSerialPort::EvenParity,
        QSerialPort::MarkParity, QSerialPort::SpaceParity};
    m_serial->setParity(par[qMin(m_parityCombo->currentIndex(), 4)]);

    static const QSerialPort::StopBits sb[] = {
        QSerialPort::OneStop, QSerialPort::OneAndHalfStop, QSerialPort::TwoStop};
    m_serial->setStopBits(sb[qMin(m_stopBitsCombo->currentIndex(), 2)]);

    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite)) {
        QMessageBox::warning(this, "错误", "无法打开串口: " + m_serial->errorString());
        return;
    }

    m_hasFirstData = false;

    m_openBtn->setText("关闭串口");
    m_openBtn->setProperty("opened", true);
    m_openBtn->style()->unpolish(m_openBtn);
    m_openBtn->style()->polish(m_openBtn);
    statusBar()->showMessage(QString("已打开: %1  %2bps  %3位  %4  停止位%5")
        .arg(portName)
        .arg(m_serial->baudRate())
        .arg(m_serial->dataBits())
        .arg(m_parityCombo->currentText())
        .arg(m_stopBitsCombo->currentText()));
    updateSendButtonState();
}

// ─── Send ─────────────────────────────────────────────────────────────────────
void MainWindow::onSend()
{
    if (!m_serial->isOpen()) return;

    QByteArray data;
    QString text = m_sendEdit->toPlainText();

    if (m_hexSendChk->isChecked()) {
        data = parseHexInput(text);
        if (data.isEmpty() && !text.trimmed().isEmpty()) {
            statusBar()->showMessage("Hex格式错误！");
            return;
        }
    } else {
        if (m_escapeCharChk && m_escapeCharChk->isChecked()) {
            text = escapeControlCharacters(text);
        }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QStringEncoder encoder(m_encoding);
        data = encoder(text);
#else
        if (m_encoding) {
            data = m_encoding->fromUnicode(text);
        } else {
            data = text.toUtf8();
        }
#endif
        // append newline if option checked
        if (m_autoSendNewlineChk->isChecked()) {
            if (m_sendNewlineModeCombo->currentIndex() == 0)
                data.append("\r\n");
            else if (m_sendNewlineModeCombo->currentIndex() == 1)
                data.append("\n");
            else
                data.append("\r");
        }
    }
    qint64 written;
    if(m_singleSend->isChecked()){
        if(m_singleSendCount >= data.size())
            m_singleSendCount = 0;
        QByteArray ch;
        ch.append(data.at(m_singleSendCount));
        m_singleSendCount++;
        written = m_serial->write(ch);
    }
    else{
        written = m_serial->write(data);
   }
    if (written > 0) {
        m_txCount += written;
        m_txCountEdit->setText(QString("发送: %1 字节").arg(m_txCount));
    }
}

void MainWindow::onAutoSendToggled(bool checked)
{
    if (checked && m_serial->isOpen()) {
        bool ok;
        int ms = m_autoSendIntervalCombo->currentText().toInt(&ok);
        if (!ok || ms <= 0) ms = 1000;
        m_autoSendTimer->start(ms);
    } else {
        m_autoSendTimer->stop();
    }
}

void MainWindow::onSingleSendToggled(bool checked)
{
    if(checked){
         m_autoSendNewlineChk->setChecked(false);
         m_singleSendCount = 0;
    }
    m_autoSendNewlineChk->setEnabled(!checked);
}

void MainWindow::onAutoSendTimer()
{
    // restart with possibly updated interval
    bool ok;
    int ms = m_autoSendIntervalCombo->currentText().toInt(&ok);
    if (ok && ms > 0 && m_autoSendTimer->interval() != ms)
        m_autoSendTimer->setInterval(ms);
    onSend();
}

// ─── Receive ──────────────────────────────────────────────────────────────────
void MainWindow::onDataReceived()
{
    QString line;
    QByteArray data = m_serial->readAll();
    if (data.isEmpty()) return;

    m_rxCount += data.size();
    // stats label update is cheap, keep it immediate
    m_rxCountEdit->setText(QString("接收: %1 字节").arg(m_rxCount));

    line = data2string(data);

    if (m_autoNewlineChk->isChecked()) {
        // idle timeout mode — accumulate, flush on idle
        m_rxBuffer.append(line);
        m_idleTimer->start(m_idleTimeSpin->value());
    } else {
        appendToDisplay(line);           // → m_displayPending
    }
}

void MainWindow::flushIdleBuffer()
{
    if (!m_rxBuffer.isEmpty()) {
        appendToDisplay(m_rxBuffer);
        appendToDisplay("\n");
        m_rxBuffer.clear();
    }
}

// appendToDisplay: format data and push into the pending queue.
// The widget is NOT touched here — flushDisplayBuffer() does that on a timer.
QString MainWindow::data2string(const QByteArray &data)
{
    QString text;
    if (m_hexReceiveChk->isChecked()) {
        text = toHexString(data);
    } else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QStringDecoder decoder(m_encoding);
        text = decoder(data);
#else
        if (m_encoding) {
            text = m_encoding->toUnicode(data);
        } else {
            text = QString::fromUtf8(data);
        }
#endif
    }

    // 终端模式下不添加时间戳
    if (m_timestampChk->isChecked() && !m_terminalMode->isChecked()) {
        if (!m_hasFirstData) {
            m_firstDataTimer.start();
            m_hasFirstData = true;
        }
        qint64 elapsedMs = m_firstDataTimer.elapsed();
        qint64 seconds = elapsedMs / 1000;
        int milliseconds = elapsedMs % 1000;

        // 格式: [秒数.毫秒]
        if (!text.isEmpty() && !text.endsWith('\n')) {
             text += "\n";
        }
        QString ts = QString("[%1.%2] ").arg(seconds).arg(milliseconds, 3, 10, QChar('0'));
        text = ts + text;
        // 判断最后一个字符是否换行，如果不是则添加换行符
        if (!text.endsWith('\n')) {
           // text += "\n";
        }
    }

    if(m_terminalMode->isChecked())
        text = processCarriageReturnSimple(text);
    return text;
}

void MainWindow::appendToDisplay(QString line){
    m_displayPending.append(line);
}

QString MainWindow::processCarriageReturnSimple(const QString &text)
{
    QString result;
    QStringList lines;

    // 手动分割字符串，保留空部分
    int start = 0;
    int end = text.indexOf('\n');
    while (end != -1) {
        lines.append(text.mid(start, end - start));
        start = end + 1;
        end = text.indexOf('\n', start);
    }
    lines.append(text.mid(start));  // 最后一部分

    for (const QString &line : lines) {
        // 找到最后一个 \r 的位置
        int lastCrPos = line.lastIndexOf('\r');

        if (lastCrPos >= 0) {
            // 取最后一个 \r 之后的内容（覆盖之前的内容）
            QString newLine = line.mid(lastCrPos + 1);
            result += newLine;
        } else {
            result += line;
        }
        result += "\n";
    }

    // 移除最后多余的换行符
    if (result.endsWith('\n'))
        result.chop(1);

    return result;
}

// flushDisplayBuffer: called every 50 ms by m_displayTimer.
// Joins all pending lines and writes them to the widget in ONE cursor operation.
void MainWindow::flushDisplayBuffer()
{
    if (m_displayPending.isEmpty()) return;

    QString batch = m_displayPending.join("");
    m_displayPending.clear();

    QScrollBar *sb = m_displayEdit->verticalScrollBar();
    bool atBottom = (sb->value() >= sb->maximum() - 4);

    // Use a document-end cursor for a single insert — no internal cursor jumps,
    // no per-block layout passes, no setUpdatesEnabled hacks needed.
    QTextCursor cur(m_displayEdit->document());
    cur.movePosition(QTextCursor::End);
   // if (!m_displayEdit->document()->isEmpty())
   //     cur.insertText(QString('\n'));
    cur.insertText(batch);

    if (atBottom)
        sb->setValue(sb->maximum());
}

// resizeEvent: pause the display timer while the window is being resized to
// prevent the widget from trying to repaint/relayout mid-resize, then resume
// once the resize settles (100 ms single-shot gives the compositor time to finish).
void MainWindow::resizeEvent(QResizeEvent *event)
{
    m_displayTimer->stop();

    // 如果终端模式启用，更新分辨率
    if (m_terminalMode && m_terminalMode->isChecked()) {
        // 延迟更新，避免频繁计算
        QTimer::singleShot(200, this, [this]() {
            updateTerminalResolution();
        });
    }

    // Re-arm: fire once after resize quiets, then the regular interval takes over
    QTimer::singleShot(100, this, [this](){
        flushDisplayBuffer();        // paint whatever accumulated during resize
        m_displayEdit->verticalScrollBar()->setValue(
            m_displayEdit->verticalScrollBar()->maximum()
        );
        m_displayTimer->start(50);
    });
    QMainWindow::resizeEvent(event);
}

// ─── Options slots ────────────────────────────────────────────────────────────
void MainWindow::onHexSendToggled(bool checked)
{
    // When hex send is on, disable newline options and escape char
    m_autoSendNewlineChk->setEnabled(!checked);
    m_sendNewlineModeCombo->setEnabled(!checked && m_autoSendNewlineChk->isChecked());

    // Hex发送时禁用转义控制符
    if (m_escapeCharChk)
        m_escapeCharChk->setEnabled(!checked);

    // Hex发送时，如果已启用，自动清除转义控制符的选中状态
    if (checked && m_escapeCharChk && m_escapeCharChk->isChecked()) {
        m_escapeCharChk->setChecked(false);
    }

    // 可选：Hex发送时禁用自动发送换行符的选中状态
    if (checked && m_autoSendNewlineChk && m_autoSendNewlineChk->isChecked()) {
        m_autoSendNewlineChk->setChecked(false);
    }
}

void MainWindow::onHexReceiveToggled(bool /*checked*/)
{
    // encoding only matters in text mode
    m_encodingCombo->setEnabled(!m_hexReceiveChk->isChecked());
}

void MainWindow::onEncodingChanged(const QString &encoding)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (encoding == "UTF-8") {
        m_encoding = QStringConverter::Utf8;
    } else if (encoding == "GBK" || encoding == "GB2312") {
        m_encoding = QStringConverter::System;  // GBK uses system encoding on Windows
    } else if (encoding == "ASCII" || encoding == "Latin-1") {
        m_encoding = QStringConverter::Latin1;
    } else if (encoding == "UTF-16") {
        m_encoding = QStringConverter::Utf16;
    } else {
        m_encoding = QStringConverter::Utf8;  // default fallback
    }
#else
    if (encoding == "UTF-8") {
        m_encoding = QTextCodec::codecForName("UTF-8");
    } else if (encoding == "GBK") {
        m_encoding = QTextCodec::codecForName("GBK");
    } else if (encoding == "GB2312") {
        m_encoding = QTextCodec::codecForName("GB2312");
    } else if (encoding == "ASCII" || encoding == "Latin-1") {
        m_encoding = QTextCodec::codecForName("ISO-8859-1");
    } else if (encoding == "UTF-16") {
        m_encoding = QTextCodec::codecForName("UTF-16");
    } else {
        m_encoding = QTextCodec::codecForName("UTF-8");  // default fallback
    }
#endif
}

void MainWindow::onTimestampToggled(bool checked) {
    m_hasFirstData = false;
    if(checked){
        m_autoNewlineChk->setChecked(false);
    }
    m_autoNewlineChk->setEnabled(!checked);
}

void MainWindow::onAutoNewlineToggled(bool checked)
{
    m_idleTimeSpin->setEnabled(checked);
}

void MainWindow::onAutoSendNewlineToggled(bool checked)
{
    m_sendNewlineModeCombo->setEnabled(checked);
}

void MainWindow::onIdleTimeChanged(int /*ms*/) {}

// ─── Terminal Mode ────────────────────────────────────────────────────────────
void MainWindow::updateTerminalResolution()
{
    if (!m_displayEdit) return;

    // 获取字体度量信息
    QFontMetrics fm(m_displayEdit->font());

    // 计算每个字符的平均宽度和高度
    int charWidth = fm.horizontalAdvance('W');  // 使用宽字符作为基准
    int charHeight = fm.lineSpacing();

    if (charWidth <= 0 || charHeight <= 0) {
        m_terminalWidth = 80;
        m_terminalHeight = 24;
        return;
    }

    // 获取显示区域的内容矩形（去除边框和内边距）
    // 使用 contentsRect() 而不是 viewport()->rect()，它能返回实际的可用区域
    QRect rect = m_displayEdit->contentsRect();

    // 如果 contentsRect 太小，尝试使用 viewport
    if (rect.width() <= 0 || rect.height() <= 0) {
        rect = m_displayEdit->viewport()->rect();
    }

    // 减去一些内边距（QPlainTextEdit 默认有少量内边距）
    int padding = 4;  // 左右内边距
    int usableWidth = rect.width() - padding * 2;
    int usableHeight = rect.height() - 4;  // 上下内边距

    // 计算可容纳的字符数
    m_terminalWidth = usableWidth / charWidth;
    m_terminalHeight = usableHeight / charHeight;

    // 确保最小尺寸
    if (m_terminalWidth < 40) m_terminalWidth = 40;
    if (m_terminalHeight < 10) m_terminalHeight = 10;

    // 调试输出，查看实际计算值
    qDebug() << "Terminal Resolution Update:";
    qDebug() << "  charWidth:" << charWidth << "charHeight:" << charHeight;
    qDebug() << "  rect:" << rect;
    qDebug() << "  usableWidth:" << usableWidth << "usableHeight:" << usableHeight;
    qDebug() << "  terminal:" << m_terminalWidth << "x" << m_terminalHeight;

    statusBar()->showMessage(QString("终端分辨率: %1 x %2 (字符)")
        .arg(m_terminalWidth).arg(m_terminalHeight), 3000);
}

void MainWindow::onTerminalModeToggled(bool checked)
{
    if (checked) {
        // 启用终端模式

        // 1. 获取终端分辨率
        updateTerminalResolution();

        // 2. 关闭冲突选项
        m_hexReceiveChk->setEnabled(false);
        m_hexReceiveChk->setChecked(false);

        m_timestampChk->setEnabled(false);
        m_timestampChk->setChecked(false);

        m_autoNewlineChk->setEnabled(false);
        m_autoNewlineChk->setChecked(false);

        m_encodingCombo->setEnabled(false);

        // 3. 设置显示字体为等宽字体
        m_displayEdit->setFont(QFont("Consolas", 10));

        // 4. 清空显示
        onClearDisplay();

        // 5. 初始化终端状态
        m_hasFirstData = false;

        statusBar()->showMessage(QString("终端模式已启用 - 分辨率: %1 x %2")
            .arg(m_terminalWidth).arg(m_terminalHeight), 3000);
    } else {
        // 禁用终端模式，恢复其他选项

        // 恢复冲突选项
        m_hexReceiveChk->setEnabled(true);
        m_timestampChk->setEnabled(true);
        m_autoNewlineChk->setEnabled(true);
        m_encodingCombo->setEnabled(true);

        statusBar()->showMessage("终端模式已禁用", 2000);
    }
}

// ─── Clear / Save ─────────────────────────────────────────────────────────────
void MainWindow::onClearDisplay()
{
    m_displayPending.clear();
    m_displayEdit->clear();
    m_rxBuffer.clear();
}

void MainWindow::clearTxCount()
{
    m_txCount = 0;
    m_txCountEdit->setText("发送: 0 字节");
}

void MainWindow::clearRxCount()
{
    m_rxCount = 0;
    m_rxCountEdit->setText("接收: 0 字节");
}

void MainWindow::onSaveData()
{
    QString fileName = QFileDialog::getSaveFileName(this, "保存数据", "",
        "文本文件 (*.txt);;所有文件 (*.*)");
    if (fileName.isEmpty()) return;

    QFile file(fileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream stream(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        stream.setEncoding(QStringConverter::Utf8);
#else
        stream.setCodec("UTF-8");
#endif
        stream << m_displayEdit->toPlainText();
        file.close();
        statusBar()->showMessage("数据已保存: " + fileName, 3000);
    } else {
        QMessageBox::warning(this, "错误", "无法保存文件: " + file.errorString());
    }
}

// ─── Helpers ──────────────────────────────────────────────────────────────────
void MainWindow::updateSendButtonState()
{
    bool open = m_serial->isOpen();
    m_sendBtn->setEnabled(open);
    m_autoSendChk->setEnabled(open);
    if (!open && m_autoSendTimer->isActive()) {
        m_autoSendTimer->stop();
        m_autoSendChk->setChecked(false);
    }
}

QByteArray MainWindow::parseHexInput(const QString &hexStr)
{
    QByteArray result;
    QString cleaned = hexStr.simplified().remove(' ');
    if (cleaned.length() % 2 != 0) cleaned.prepend('0');
    bool ok;
    for (int i = 0; i < cleaned.length(); i += 2) {
        uchar byte = cleaned.mid(i, 2).toUShort(&ok, 16);
        if (!ok) return QByteArray();
        result.append(static_cast<char>(byte));
    }
    return result;
}

QString MainWindow::toHexString(const QByteArray &data)
{
    QString hex;
    for (uchar b : data)
        hex += QString("%1 ").arg(b, 2, 16, QChar('0')).toUpper();
    return hex.trimmed();
}

// 递归遍历所有子控件，安装事件过滤器
void MainWindow::installEditableControlsEventFilter(QWidget *widget)
{
    if (!widget) return;

    // 检查当前控件是否需要安装过滤器
    if (qobject_cast<QLineEdit*>(widget) ||
        (qobject_cast<QComboBox*>(widget) && qobject_cast<QComboBox*>(widget)->isEditable()) ||
        qobject_cast<QSpinBox*>(widget) ||
        qobject_cast<QDoubleSpinBox*>(widget)) {
        widget->installEventFilter(this);
    }

    // 递归处理所有子控件
    for (QObject *child : widget->children()) {
        if (QWidget *childWidget = qobject_cast<QWidget*>(child)) {
            installEditableControlsEventFilter(childWidget);
        }
    }
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::FocusOut) {
        if (QWidget *widget = qobject_cast<QWidget*>(obj)) {
            confirmControlValue(widget);
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::confirmControlValue(QWidget *widget)
{
    if (QLineEdit *lineEdit = qobject_cast<QLineEdit*>(widget)) {
        // 对于 QLineEdit，失焦时确认输入
        // 可以触发 editingFinished 信号的效果
        emit lineEdit->editingFinished();

    } else if (QComboBox *combo = qobject_cast<QComboBox*>(widget)) {
        if (combo->isEditable() && combo->lineEdit()) {
            QString text = combo->lineEdit()->text();
            if (!text.isEmpty()) {
                combo->setCurrentText(text);

                // 特殊处理自动发送间隔控件
                if (combo == m_autoSendIntervalCombo && m_autoSendTimer->isActive()) {
                    bool ok;
                    int ms = text.toInt(&ok);
                    if (ok && ms > 0) {
                        m_autoSendTimer->setInterval(ms);
                    }
                }
            }
        }

    } else if (QSpinBox *spinBox = qobject_cast<QSpinBox*>(widget)) {
        // QSpinBox 会自动处理，但可以触发 valueChanged
        emit spinBox->editingFinished();

    } else if (QDoubleSpinBox *doubleSpinBox = qobject_cast<QDoubleSpinBox*>(widget)) {
        emit doubleSpinBox->editingFinished();
    }
}

// 将转义序列转换为实际控制符
QString MainWindow::escapeControlCharacters(const QString &text)
{
    QString result;
    for (int i = 0; i < text.length(); ++i) {
        if (text[i] == '\\' && i + 1 < text.length()) {
            // 处理转义序列
            QChar next = text[i + 1];
            if (next == 'r') {
                result.append('\r');  // 回车
                i++;
            } else if (next == 'n') {
                result.append('\n');  // 换行
                i++;
            } else if (next == 't') {
                result.append('\t');  // 制表符
                i++;
            } else if (next == '\\') {
                result.append('\\');  // 反斜杠本身
                i++;
            } else if (next == '\"') {
                result.append('\"');  // 双引号
                i++;
            } else if (next == '\'') {
                result.append('\'');  // 单引号
                i++;
            } else {
                result.append(text[i]);  // 普通字符
            }
        } else {
            result.append(text[i]);
        }
    }
    return result;
}

void MainWindow::onSplitterMoved(int pos, int index)
{
    Q_UNUSED(pos);
    Q_UNUSED(index);

    // 如果终端模式启用，更新分辨率（使用防抖）
    if (m_terminalMode && m_terminalMode->isChecked()) {
        static QTimer *debounceTimer = nullptr;
        if (!debounceTimer) {
            debounceTimer = new QTimer(this);
            debounceTimer->setSingleShot(true);
            connect(debounceTimer, &QTimer::timeout, this, [this]() {
                updateTerminalResolution();
            });
        }
        debounceTimer->start(100);
    }
}
