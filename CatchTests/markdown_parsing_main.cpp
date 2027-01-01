#include <QByteArray>
#include <QGuiApplication>

#include <catch2/catch_session.hpp>

int main(int argc, char** argv)
{
    // Font metrics used by MarkdownTableLayout require a GUI application.
    // The test suite is headless, so select Qt's offscreen platform plugin.
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QGuiApplication application(argc, argv);
    return Catch::Session().run(argc, argv);
}
