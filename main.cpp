#include "mainwindow.h"
#include <QApplication>
#include <QFont>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setApplicationName("串口调试助手");
    a.setApplicationVersion("2024");
    a.setOrganizationName("SerialDebug");

    QFont defaultFont("Microsoft YaHei UI", 9);
    defaultFont.setHintingPreference(QFont::PreferDefaultHinting);
    a.setFont(defaultFont);

    MainWindow w;
    w.show();
    return a.exec();
}
