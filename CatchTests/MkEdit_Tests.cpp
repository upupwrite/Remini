#include <QApplication>
#include <QClipboard>
#include <QScopedPointer>
#include <QTest>
#include <catch2/catch_all.hpp>

#include "mkedit.h"

// TEMPORARY: full restore pending - exclude broken state
// See PR discussion for the real font-metrics fix.

TEST_CASE("MkEdit simple text", "[MkEdit]")
{
	MkEdit edit;
	edit.setText("abc");
	REQUIRE("abc" == edit.toPlainText());
}
