#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTimer>
#include <QDateTime>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#else
#include <QTextCodec>
#endif
#include <QLineEdit>
#include <QElapsedTimer>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QSplitter>

class QCheckBox;
class QPushButton;
class QTextEdit;
class QSpinBox;
class QLabel;
class QGroupBox;

// ── RefreshComboBox: refreshes serial port list when the popup opens ──────────
class RefreshComboBox : public QComboBox
{
    Q_OBJECT
public:
    explicit RefreshComboBox(QWidget *parent = nullptr);
    void showPopup() override;
signals:
    void aboutToShowPopup();
};

// ── ClickableLineEdit: double-click emits signal ──────────────────────────────
class ClickableLineEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit ClickableLineEdit(QWidget *parent = nullptr);
signals:
    void doubleClicked();
protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onOpenClosePort();
    void onSend();
    void onDataReceived();
    void onAutoSendToggled(bool checked);
    void onSingleSendToggled(bool checked);
    void onAutoSendTimer();
    void onHexSendToggled(bool checked);
    void onHexReceiveToggled(bool checked);
    void onClearDisplay();
    void onSaveData();
    void onRefreshPorts();
    void onEncodingChanged(const QString &encoding);
    void onTimestampToggled(bool checked);
    void onAutoNewlineToggled(bool checked);
    void onAutoSendNewlineToggled(bool checked);
    void clearTxCount();
    void clearRxCount();
    void onIdleTimeChanged(int ms);
    void flushDisplayBuffer();   // called by m_displayTimer to batch-update the widget
    void onTerminalModeToggled(bool checked);
     void onSplitterMoved(int pos, int index);

private:
    void setupUI();
    void setupSerial();
    void setupConnections();
    QString data2string(const QByteArray &data);
    void appendToDisplay(QString line);
    void updatePortList();
    QByteArray parseHexInput(const QString &hexStr);
    QString toHexString(const QByteArray &data);
    void updateSendButtonState();
    void flushIdleBuffer();
    void updateTerminalResolution();

    // Serial port
    QSerialPort *m_serial;

    // Top panel - port config
    RefreshComboBox *m_portCombo;
    QComboBox   *m_baudCombo;
    QComboBox   *m_dataBitsCombo;
    QComboBox   *m_parityCombo;
    QComboBox   *m_stopBitsCombo;
    QPushButton *m_openBtn;

    // Receive display area  (QPlainTextEdit: much faster than QTextEdit for large data)
    QPlainTextEdit *m_displayEdit;

    // Receive options
    QCheckBox   *m_hexReceiveChk;
    QCheckBox   *m_timestampChk;
    QCheckBox   *m_autoNewlineChk;
    QComboBox   *m_newlineModeCombo;   // \r\n / \n
    QSpinBox    *m_idleTimeSpin;       // idle ms
    QComboBox   *m_encodingCombo;
    QCheckBox   *m_autoClearChk;       // limit max lines
    QCheckBox   *m_terminalMode;       // terminal mode
    QSpinBox    *m_maxLinesSpin;       // max line count

    // Stats
    ClickableLineEdit *m_txCountEdit;
    ClickableLineEdit *m_rxCountEdit;

    // Send area
    QTextEdit   *m_sendEdit;
    QCheckBox   *m_hexSendChk;
    QCheckBox   *m_autoSendNewlineChk;
    QComboBox   *m_sendNewlineModeCombo;  // \r\n / \n \r

    QCheckBox   *m_escapeCharChk;

    QCheckBox   *m_autoSendChk;
    QComboBox   *m_autoSendIntervalCombo;
    QCheckBox   *m_singleSend;
    qint64      m_singleSendCount;
    QPushButton *m_sendBtn;
    QPushButton *m_clearDisplayBtn;
    QPushButton *m_saveBtn;

    QSplitter *m_leftSplitter;  // 保存 splitter 指针

    // Auto send timer
    QTimer      *m_autoSendTimer;
    // Idle detection timer for auto newline
    QTimer      *m_idleTimer;
    // Batched display refresh timer — decouples serial RX from UI painting
    QTimer      *m_displayTimer;

    // Counters
    qint64       m_txCount;
    qint64       m_rxCount;

    // Receive buffer for idle-based newline
    QString   m_rxBuffer;
    // Pending display lines waiting for the next display timer tick
    QStringList  m_displayPending;

    // Current text encoding
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QStringConverter::Encoding m_encoding;
#else
    QTextCodec *m_encoding;
#endif

    QElapsedTimer m_firstDataTimer;  // 记录第一条数据的时间
    bool m_hasFirstData;              // 是否已收到第一条数据

    // Terminal mode
    int m_terminalWidth;   // 终端宽度（字符数）
    int m_terminalHeight;  // 终端高度（字符数）

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void confirmControlValue(QWidget *widget);
    void installEditableControlsEventFilter(QWidget *widget);
    void processTextWithCarriageReturn(const QString &text);
    QString processCarriageReturnSimple(const QString &text);
    QString escapeControlCharacters(const QString &text);
};

#endif // MAINWINDOW_H
