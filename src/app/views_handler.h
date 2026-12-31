#ifndef VIEWS_HANDLER_H
#define VIEWS_HANDLER_H
#include <mkedit.h>
#include <mktextdocument.h>
#include <navigationmodel.h>
#include <navigationview.h>
#include <qcoreevent.h>
#include <qobject.h>
#include <startuptext.h>
#include <theme.h>

#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFont>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QModelIndex>
#include <QMutex>
#include <QSettings>
#include <QSharedPointer>
#include <QStandardItemModel>
#include <QTextCursor>
#include <QThread>
#include <QToolButton>
#include <QTreeWidgetItem>
#include <QWidget>

#include "recentfilesdialog.h"
#include "settings/settingsdialog.h"
#include "textsearchworker.h"
#include "togglebutton.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
class MainWindow;
}
QT_END_NAMESPACE

#define NAVIGATION_RATIO 100
#define EDITOR_RATIO 200

class ViewsHandler : public QObject
{
	Q_OBJECT
public:
	ViewsHandler(QWidget* parent, ViewsHandler& other) = delete;
	void operator=(const ViewsHandler&) = delete;

	enum DOCUMENT_STATUS
	{
		NEW_DOCUMENT,
		OLD_DOCUMENT,
		NOT_DOCUMENT,
	};

	static QSharedPointer<ViewsHandler> getInstance(QWidget* parent,
	                                                Ui::MainWindow& ui)
	{
		static QSharedPointer<ViewsHandler> handle{
		    new ViewsHandler(parent, ui)};
		return handle;
	}
	~ViewsHandler() {}

public slots:
	// Forward the active theme's rendered-Markdown colours to the editor.
	void applyMarkdownPalette(const MarkdownPalette& palette);
	void openRecentFilesDialogHandle(bool show);
	void startTextSearchInAllFilesHandle();
	void startFileSearchHandle();
	void sendFocusToNavigationViewHandler();
	void editLockHandle();

	// Menu-bar entry points. These forward to functionality that was
	// previously only reachable from the tree context menu or the
	// toolbar, so the menu bar does not have to know about the internals.
	void newNoteHandler();
	void newFolderHandler();
	void fileSaveRawHandle();
	void showSettingsBtn();
	QString setVaultPathHandler();

private:
	ViewsHandler(QWidget* parent, Ui::MainWindow& ui);

	QWidget* parent;
	QThread searchThread;
	RecentFilesDialog* recentFilesView;
	QListWidget* recentFilesList;
	QFrame* viewLeftFrame;
	QFrame* viewRightFrame;
	TextSearchWorker textSearchWorker;
	QFileSystemModel modelTree;
	NavigationProxyModel proxyModel;
	MkEdit* viewText;
	QLabel* viewTitle;
	QToolButton* viewSettingBtn;
	SettingsDialog* settingsDialog;
	// File-name search input (ui.uiSearch).
	QLineEdit* viewFileNameSearch;
	NavigationView* viewTree;
	QFileInfo fileInfo;
	QDialog fileDeleteConfirm;
	QFrame* frameSearchTextTree;
	QFrame* frameSearchFileTree;
	// Full-text search input (ui.uiSearchText).
	QLineEdit* viewFullTextSearchInput;
	// Full-text search result tree (ui.uiSearchTree).
	NavigationView* viewFullTextSearchTree;
	// Full-text search match count (ui.uiTextSearchCount).
	QLabel* viewFullTextSearchCount;
	ToggleButton* viewToggleBtnEdit;

	QFont fontBase;
	QString getVaultPath();
	void setVaultPath(const QString& path);

	void initViews(Ui::MainWindow& ui);
	bool initTreeView(QString path = NULL);
	void initFontDefault();
	void initConnection();
	void connectDocument();
	void disconnectDocument();

	QString getFileContent(QFile& file);
	DOCUMENT_STATUS setCurrentDocument(const QFileInfo& fileInfo);
	MkTextDocument mkGuiDocument;
	Highlighter highlighter;
	QString searchedFilename;
	QMutex fileSearchMutex;
	bool firstDirectoryLoad;

	QMap<QString, QPair<int, int>> recentFileCursorMap;
	QSharedPointer<MkTextDocument> currentDocument;
	QMap<QString, QSharedPointer<MkTextDocument>> recentFileDocumentMap;
	QString currentFilePath;
	QString vaultPath;
	bool markdown;
	bool lineWrap;
signals:
	void load_text(QString text);
	void clear_text();
	void fileDelete(QModelIndex& index);
	void fileDeletePath(const QString& path);
	void updateRecentFile(const QString& relativePath);

	// Relays SettingsDialog::themeChanged to whoever owns the top-level
	// window (currently MainWindow). ViewsHandler itself does not know
	// about MainWindow and does not touch the application style, so the
	// signal stays a pure pass-through.
	void themeChanged(const QString& themeName);

private slots:
	void fileDisplay(const QModelIndex& index);
	void updateUiSettingsHandler(const QFont& font);
	void fileDeleteDialogue(QModelIndex& index);
	void searchFileHandle(const QString& filename);
	void navigationAllPathLoaded(QString path);
	void navigationViewExpandedFilenameFilter();
	void doSearchWork(const QString& text);
	void displayTextSearchedFilePosition(QString& filePath,
	                                     int searchTextLength, int blockNumber,
	                                     int positionInBlock);
	void fileRenamedHandler(const QString& newName, const QString& oldName,
	                        const QModelIndex& index);
	void checkIfCursorInBlockHandler(bool& isBlock, QTextCursor& cursor);
	void textSearchChangedHandler(const QString& text);
	void updateTextSearchViewHandler(QStandardItemModel* model, int matchCount);
	void textSearchResultPositionSelected(const QModelIndex& index);
	void sendFocusToSearchHandler(QWidget* view);
	void textSearchReturnPressedHandler();
	void fileSearchReturnPressedHandler();
	void emptySearchHandler();
	void exitTextSearchInAllFilesHandle();

protected:
	bool eventFilter(QObject* watche, QEvent* event) override;
};

#endif  // VIEWS_HANDLER_H
