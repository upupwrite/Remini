#include <catch2/catch_session.hpp>

int main(int argc, char** argv)
{
	// The Markdown parsing tests exercise text-level parsing only, so they do
	// not need a QApplication or a display server.
	return Catch::Session().run(argc, argv);
}
