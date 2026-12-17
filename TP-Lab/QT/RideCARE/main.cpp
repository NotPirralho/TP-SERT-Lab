#include <QApplication>
#include "aparelho.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Aparelho aparelho;
    aparelho.show();
    return app.exec();
}
