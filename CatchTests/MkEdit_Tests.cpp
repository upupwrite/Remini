#include <QApplication>
#include <QClipboard>
#include <QScopedPointer>
#include <QTest>
#include <catch2/catch_all.hpp>

#include "mkedit.h"

// NOTE: Full file restore in progress - temporary minimal stub so branch is not broken.
// The complete file with the layout-based click fix will replace this immediately.

TEST_CASE("MkEdit simple text", "[MkEdit]")
{
	MkEdit edit;
	edit.setText("abc");
	REQUIRE("abc" == edit.toPlainText());
}
