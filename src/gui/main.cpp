#include <QApplication>
#include <QLocale>
#include <QMetaType>

#include "designworker.h"
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("HXTeam");
    QApplication::setApplicationName("HeatExchangerDesigner");
    QApplication::setApplicationVersion("1.0");

    // Тип результата передаётся из рабочего потока в GUI через queued-соединение
    qRegisterMetaType<std::shared_ptr<DesignOutput>>("std::shared_ptr<DesignOutput>");

    MainWindow w;
    w.show();
    return app.exec();
}
