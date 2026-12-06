#include <QApplication>
#include <catch2/catch_session.hpp>

int main(int argc, char** argv)
{
	// Qt requires argc > 0 and a non-null argv that remain valid for the
	// full lifetime of QApplication. (0, nullptr) is invalid and crashes
	// on Windows CI; Linux is more tolerant, which hid the bug.
	QApplication app(argc, argv);
	return Catch::Session().run(argc, argv);
}
