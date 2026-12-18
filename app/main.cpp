#include <QApplication>
#include <QDebug>           // 用于输出调试信息
#include <QMetaType>        // Qt 元类型注册

#include "main_window.h"
#include "pump_sample.h"    // 引入自定义采集样本

int main(int argc, char* argv[])
{
    // 创建 Qt 应用程序对象
    QApplication app(argc, argv);

    // 注册自定义元类型，并保存返回的类型编号
    int typeId = qRegisterMetaType<PumpSample>();

    // 打印类型编号，验证注册结果
    qInfo() << "PumpSample type ID:" << typeId;

    // 创建并显示主窗口
    MainWindow window;
    window.show();

    // 进入 Qt 事件循环
    return app.exec();
}