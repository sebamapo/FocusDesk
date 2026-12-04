// An isolated blank window for the opt-in Windows minimization integration test.
#include <QApplication>
#include <QWidget>
#include <QTimer>
int main(int argc,char** argv){
    QApplication app(argc,argv);QWidget window;window.setWindowTitle("FocusDesk blocking self-test");window.resize(320,120);window.show();window.raise();window.activateWindow();
    QTimer::singleShot(10000,&app,&QCoreApplication::quit);return app.exec();
}
