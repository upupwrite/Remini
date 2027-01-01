#include <catch2/catch_all.hpp>

#include "mktextdocument.h"
#include "tabledata.h"

#ifdef REMINI_HAS_MD4C

TEST_CASE("Validated table cell source ranges are attached to each row",
          "[TableData][TableSourceMapper]")
{
	const QString source = QStringLiteral(
	    "| Name | Value |\n"
	    "| :--- | ---: |\n"
	    "| tea | 42 |");

	MkTextDocument document;
	document.setPlainText(source);

	const QStringList expectedRows = {
	    QStringLiteral("| Name | Value |"),
	    QStringLiteral("| :--- | ---: |"),
	    QStringLiteral("| tea | 42 |"),
	};

	for (int rowIndex = 0; rowIndex < expectedRows.size(); ++rowIndex)
	{
		const QTextBlock block = document.findBlockByNumber(rowIndex);
		REQUIRE(block.isValid());

		const auto* table = dynamic_cast<const TableData*>(block.userData());
		REQUIRE(table);
		const auto& ranges = table->getSourceCellRanges();
		REQUIRE(ranges.size() == 2);

		const QString& rowSource = expectedRows.at(rowIndex);
		for (int column = 0; column < ranges.size(); ++column)
		{
			const auto range = ranges.at(column);
			REQUIRE(range.first >= 0);
			REQUIRE(range.second >= range.first);
			REQUIRE(range.second <= rowSource.size());
		}

		if (rowIndex == 0)
		{
			REQUIRE(rowSource.mid(ranges.at(0).first,
			                      ranges.at(0).second - ranges.at(0).first) ==
			        QStringLiteral("Name"));
			REQUIRE(rowSource.mid(ranges.at(1).first,
			                      ranges.at(1).second - ranges.at(1).first) ==
			        QStringLiteral("Value"));
		}
		else if (rowIndex == 2)
		{
			REQUIRE(rowSource.mid(ranges.at(0).first,
			                      ranges.at(0).second - ranges.at(0).first) ==
			        QStringLiteral("tea"));
			REQUIRE(rowSource.mid(ranges.at(1).first,
			                      ranges.at(1).second - ranges.at(1).first) ==
			        QStringLiteral("42"));
		}

		std::unique_ptr<TableData> cloned(table->cloneLayout());
		REQUIRE(cloned);
		REQUIRE(cloned->getSourceCellRanges() == ranges);
	}
}


TEST_CASE("Table row edits refresh row-local cell source ranges",
          "[TableData][TableSourceMapper]")
{
	MkTextDocument document;
	document.setPlainText(QStringLiteral(
	    "| Name | Value |\n"
	    "| --- | --- |\n"
	    "| tea | 42 |"));

	document.setUndoRedoText(2, QStringLiteral("| coffee | 99 |"));
	document.applyMkSingleBlockHandle(2);

	const QTextBlock editedBlock = document.findBlockByNumber(2);
	REQUIRE(editedBlock.isValid());
	const auto* table = dynamic_cast<const TableData*>(editedBlock.userData());
	REQUIRE(table);

	const auto& ranges = table->getSourceCellRanges();
	REQUIRE(ranges.size() == 2);
	const QString rowSource = editedBlock.text();
	REQUIRE(rowSource.mid(ranges.at(0).first,
	                      ranges.at(0).second - ranges.at(0).first) ==
	        QStringLiteral("coffee"));
	REQUIRE(rowSource.mid(ranges.at(1).first,
	                      ranges.at(1).second - ranges.at(1).first) ==
	        QStringLiteral("99"));
}

#endif  // REMINI_HAS_MD4C
