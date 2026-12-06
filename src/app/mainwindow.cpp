#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QSplitter>
#include <QSplitterHandle>
#include <QString>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>

#include "settingskeys.h"
#include "theme.h"
#include "ui_mainwindow.h"

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::MainWindow)
{
	ui->setupUi(this);

	// Make the file-navigation sidebar resizable with the mouse. The splitter
	// already separates the sidebar and editor; a wider handle makes it easy
	// to find and drag, including on high-DPI displays.
	ui->splitter->setHandleWidth(6);
	ui->splitter->setChildrenCollapsible(false);
	ui->uiLeftPane->setMinimumWidth(150);
	ui->uiRightPane->setMinimumWidth(250);
	if (QSplitterHandle* handle = ui->splitter->handle(1))
		handle->setCursor(Qt::SplitHCursor);

	setup_views(this, *ui);
	setup_menu_bar();

	// ------------------------------------------------------------------
	// NOTE: We no longer cache QStyle instances.
	//
	// QApplication::setStyle(QStyle *) takes ownership of the passed
	// pointer and, when called again, deletes the previously installed
	// style before adopting the new one. Caching a pointer and re-passing
	// it therefore results in a use-after-free inside
	// QObjectPrivate::setParent_helper.
	//
	// Instead, applyThemeByName() creates a fresh QStyle on every call.
	// ------------------------------------------------------------------
	QSettings settings(QStringLiteral("Remini"), QStringLiteral("Remini"));
	const QString savedTheme =
	    settings
	        .value(QString::fromLatin1(SettingsKeys::Theme),
			       themes::dark().name)
	        .toString();
	applyThemeByName(savedTheme);

	rightShiftTimer = new QTimer(this);
	leftShiftTimer = new QTimer(this);

	QObject::connect(rightShiftTimer, &QTimer::timeout, this,
	                 &MainWindow::shiftTimerHandle);
	QObject::connect(leftShiftTimer, &QTimer::timeout, this,
	                 &MainWindow::shiftTimerHandle);

	QObject::connect(this, &MainWindow::openRecentFilesDialog,
	                 view_handler.get(),
	                 &ViewsHandler::openRecentFilesDialogHandle);
	QObject::connect(this, &MainWindow::startSearchAll, view_handler.get(),
	                 &ViewsHandler::startTextSearchInAllFilesHandle);
	QObject::connect(this, &MainWindow::startFileSearch, view_handler.get(),
	                 &ViewsHandler::startFileSearchHandle);
	QObject::connect(this, &MainWindow::sendFocusToNavigationView,
	                 view_handler.get(),
	                 &ViewsHandler::sendFocusToNavigationViewHandler);
	QObject::connect(this, &MainWindow::editLock, view_handler.get(),
	                 &ViewsHandler::editLockHandle);

	// ------------------------------------------------------------------
	// Live theme switching: when the user accepts the settings dialog with
	// a new theme, apply it immediately instead of requiring a restart.
	// The relay goes through ViewsHandler so that MainWindow never needs
	// to know about SettingsDialog directly.
	// ------------------------------------------------------------------
	QObject::connect(view_handler.get(), &ViewsHandler::themeChanged, this,
	                 &MainWindow::applyThemeByName);

#ifdef Q_OS_WIN
	win = &WindowApi::instance();
	QObject::connect(win, &WindowApi::showApp, this, &MainWindow::showHideApp);
#endif
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------
MainWindow::~MainWindow()
{
	delete rightShiftTimer;
	delete leftShiftTimer;
	// No style pointers to clean up: QApplication owns the currently
	// installed style and will delete it on exit.
	delete ui;
}

// ---------------------------------------------------------------------------
// Apply a theme by name.
//
// Called from:
//   * the constructor (initial theme),
//   * the F12 handler (light/dark toggle),
//   * ViewsHandler::themeChanged when the user accepts the settings dialog.
//
// A fresh QStyle is created on every call. This is mandatory: setStyle()
// adopts the pointer, and re-passing the same pointer (which would then
// already be owned by QApplication) causes it to be deleted before the
// parent is reassigned, producing a use-after-free.
// ---------------------------------------------------------------------------
void MainWindow::applyThemeByName(const QString& name)
{
	const Theme* theme = themeAchieve::findByName(name);
	if (!theme)
		theme = &themes::dark();  // defensive fallback

	themeContents = theme->qss;
	themeState = theme->state;

	// ------------------------------------------------------------------
	// QStyle first: changing the QStyle clears widget style sheets, so
	// the order matters here.
	//
	// QStyleFactory::create() returns a brand-new heap object each time,
	// which is exactly what setStyle() expects.
	// ------------------------------------------------------------------
	QString styleName = QStringLiteral("fusion");
	if (themeState == lightThemeState)
	{
		// Prefer the native-looking style on platforms that have it.
		if (QStyleFactory::keys().contains(QStringLiteral("windowsvista"),
		                                   Qt::CaseInsensitive))
		{
			styleName = QStringLiteral("windowsvista");
		}
	}

	QStyle* style = QStyleFactory::create(styleName);
	if (style)
		QApplication::setStyle(style);

	// Then the QSS. MkEdit widgets inside the window react to the new
	// qproperty-* color rules automatically; each setter emits
	// syntaxColorUpdate, which the Highlighter uses to re-run.
	this->setStyleSheet(themeContents);

	// Rendered Markdown colours (headings, quotes, tables, code cards) are not
	// expressible in QSS because they are baked into QTextCharFormat objects,
	// so the palette is pushed to the editor explicitly.
	if (view_handler)
		view_handler->applyMarkdownPalette(theme->palette);
}

// ---------------------------------------------------------------------------
// Key release handling
// ---------------------------------------------------------------------------
void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
	// --- Double-Shift detection -------------------------------------------
	const int scan = event->nativeScanCode();

#ifdef Q_OS_LINUX
	const bool isX11 = QGuiApplication::platformName().contains(
	    QStringLiteral("xcb"), Qt::CaseInsensitive);
	const int leftShiftCode = isX11 ? LEFT_SHIFT_KEY_X11 : LEFT_SHIFT_KEY;
	const int rightShiftCode = isX11 ? RIGHT_SHIFT_KEY_X11 : RIGHT_SHIFT_KEY;
#else
	const int leftShiftCode = LEFT_SHIFT_KEY;
	const int rightShiftCode = RIGHT_SHIFT_KEY;
#endif

	if (scan == rightShiftCode)
	{
		if (rightShiftTimer->isActive())
			emit startSearchAll();
		rightShiftTimer->start(DOUBLE_SHIFT_TIMER_MS);
		leftShiftTimer->stop();
	}
	else if (scan == leftShiftCode)
	{
		if (leftShiftTimer->isActive())
			emit startFileSearch();
		leftShiftTimer->start(DOUBLE_SHIFT_TIMER_MS);
		rightShiftTimer->stop();
	}
	else
	{
		rightShiftTimer->stop();
		leftShiftTimer->stop();
	}

	// --- Other shortcuts --------------------------------------------------
	switch (event->key())
	{
	case Qt::Key_Escape:
		emit sendFocusToNavigationView();
		break;

	// F12 (theme toggle) and Alt+L (read-only toggle) are handled by
	// QAction shortcuts on the menu bar. Handling them here as well would
	// toggle twice per key press, so they intentionally live only there.
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Recent-files dialog relay
// ---------------------------------------------------------------------------
void MainWindow::recentFilesHandler(bool show)
{
	emit openRecentFilesDialog(show);
}

// ---------------------------------------------------------------------------
// Show / hide the main window (Windows-only global hotkey callback)
// ---------------------------------------------------------------------------
void MainWindow::showHideApp()
{
#ifdef Q_OS_WIN
	if (this->isMinimized())
	{
		this->showNormal();
	}
	else
	{
		if (QWidget::winId() == win->GetForegroundWindowInvoke())
		{
			this->showMinimized();
		}
		else
		{
			this->showMinimized();
			this->showNormal();
		}
	}
#endif
}

// ---------------------------------------------------------------------------
// Double-Shift timeout
// ---------------------------------------------------------------------------
void MainWindow::shiftTimerHandle()
{
	rightShiftTimer->stop();
	leftShiftTimer->stop();
}

// ---------------------------------------------------------------------------
// Views setup
// ---------------------------------------------------------------------------
void MainWindow::setup_views(QWidget* parent, Ui::MainWindow& ui)
{
	view_handler = ViewsHandler::getInstance(parent, ui);
}

// ---------------------------------------------------------------------------
// Menu bar
//
// The menu bar mirrors the app's existing features. It is built in code
// rather than in the .ui file so that every action can be connected to an
// already-public handler in ViewsHandler without duplicating logic.
// ---------------------------------------------------------------------------
void MainWindow::setup_menu_bar()
{
	QMenuBar* bar = menuBar();

	// --- File ----------------------------------------------------------
	QMenu* fileMenu = bar->addMenu(tr("&File"));

	QAction* newNote = fileMenu->addAction(tr("&New Note"));
	newNote->setShortcut(QKeySequence::New);
	connect(newNote, &QAction::triggered, view_handler.get(),
	        &ViewsHandler::newNoteHandler);

	QAction* newFolder = fileMenu->addAction(tr("New &Folder"));
	newFolder->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+N")));
	connect(newFolder, &QAction::triggered, view_handler.get(),
	        &ViewsHandler::newFolderHandler);

	fileMenu->addSeparator();

	QAction* save = fileMenu->addAction(tr("&Save"));
	save->setShortcut(QKeySequence::Save);
	connect(save, &QAction::triggered, view_handler.get(),
	        &ViewsHandler::fileSaveRawHandle);

	// NOTE: no shortcut here. Ctrl+Tab is a press-and-hold popup handled by
	// AppEventFilter; binding it to a normal QAction would change that
	// behaviour (the action fires once on press, the filter needs release).
	QAction* recent = fileMenu->addAction(tr("&Recent Files"));
	connect(recent, &QAction::triggered, this,
	        [this]() { emit openRecentFilesDialog(true); });

	fileMenu->addSeparator();

	QAction* vault = fileMenu->addAction(tr("Change &Workspace Folder..."));
	connect(vault, &QAction::triggered, view_handler.get(),
	        &ViewsHandler::setVaultPathHandler);

	QAction* settings = fileMenu->addAction(tr("&Settings..."));
	settings->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
	connect(settings, &QAction::triggered, view_handler.get(),
	        &ViewsHandler::showSettingsBtn);

	fileMenu->addSeparator();

	QAction* quit = fileMenu->addAction(tr("&Quit"));
	quit->setShortcut(QKeySequence::Quit);
	connect(quit, &QAction::triggered, this, &QWidget::close);

	// --- Edit ----------------------------------------------------------
	QMenu* editMenu = bar->addMenu(tr("&Edit"));

	QAction* undo = editMenu->addAction(tr("&Undo"));
	undo->setShortcut(QKeySequence::Undo);
	connect(undo, &QAction::triggered, ui->uiTextView, &QTextEdit::undo);

	QAction* redo = editMenu->addAction(tr("&Redo"));
	redo->setShortcut(QKeySequence::Redo);
	connect(redo, &QAction::triggered, ui->uiTextView, &QTextEdit::redo);

	editMenu->addSeparator();

	QAction* cut = editMenu->addAction(tr("Cu&t"));
	cut->setShortcut(QKeySequence::Cut);
	connect(cut, &QAction::triggered, ui->uiTextView, &QTextEdit::cut);

	QAction* copy = editMenu->addAction(tr("&Copy"));
	copy->setShortcut(QKeySequence::Copy);
	connect(copy, &QAction::triggered, ui->uiTextView, &QTextEdit::copy);

	QAction* paste = editMenu->addAction(tr("&Paste"));
	paste->setShortcut(QKeySequence::Paste);
	connect(paste, &QAction::triggered, ui->uiTextView, &QTextEdit::paste);

	QAction* selectAll = editMenu->addAction(tr("Select &All"));
	selectAll->setShortcut(QKeySequence::SelectAll);
	connect(selectAll, &QAction::triggered, ui->uiTextView,
	        &QTextEdit::selectAll);

	editMenu->addSeparator();

	QAction* readOnly = editMenu->addAction(tr("Toggle &Read-Only Mode"));
	readOnly->setShortcut(QKeySequence(QStringLiteral("Alt+L")));
	connect(readOnly, &QAction::triggered, this, [this]() { emit editLock(); });

	// --- View ----------------------------------------------------------
	QMenu* viewMenu = bar->addMenu(tr("&View"));

	QAction* theme = viewMenu->addAction(tr("Toggle &Light / Dark Theme"));
	theme->setShortcut(QKeySequence(QStringLiteral("F12")));
	connect(theme, &QAction::triggered, this, &MainWindow::toggleThemeHandler);

	// --- Search --------------------------------------------------------
	QMenu* searchMenu = bar->addMenu(tr("&Search"));

	QAction* searchText = searchMenu->addAction(tr("Search in All &Notes"));
	searchText->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
	connect(searchText, &QAction::triggered, this,
	        [this]() { emit startSearchAll(); });

	QAction* searchFile = searchMenu->addAction(tr("&Find File"));
	searchFile->setShortcut(QKeySequence(QStringLiteral("Ctrl+P")));
	connect(searchFile, &QAction::triggered, this,
	        [this]() { emit startFileSearch(); });

	searchMenu->addSeparator();

	// Escape is already handled in keyReleaseEvent(); do not add a shortcut
	// here or the handler would run twice per key press.
	QAction* focusNav = searchMenu->addAction(tr("&Focus Navigator"));
	connect(focusNav, &QAction::triggered, this,
	        [this]() { emit sendFocusToNavigationView(); });

	// --- Help ----------------------------------------------------------
	QMenu* helpMenu = bar->addMenu(tr("&Help"));

	QAction* shortcuts = helpMenu->addAction(tr("&Keyboard Shortcuts"));
	shortcuts->setShortcut(QKeySequence(QStringLiteral("F1")));
	connect(shortcuts, &QAction::triggered, this,
	        &MainWindow::showShortcutsHandler);

	QAction* about = helpMenu->addAction(tr("&About Remini"));
	connect(about, &QAction::triggered, this, &MainWindow::showAboutHandler);
}

// ---------------------------------------------------------------------------
// Menu handlers
// ---------------------------------------------------------------------------
void MainWindow::toggleThemeHandler()
{
	if (themeState == darkThemeState)
		applyThemeByName(themes::light().name);
	else
		applyThemeByName(themes::dark().name);
}

void MainWindow::showAboutHandler()
{
	QMessageBox::about(this, tr("About Remini"),
	                   tr("<h3>Remini</h3>"
	                      "<p>A distraction-free Markdown notes editor.</p>"
	                      "<p>Version %1</p>")
	                       .arg(QCoreApplication::applicationVersion().isEmpty()
	                                ? QStringLiteral("1.0")
									: QCoreApplication::applicationVersion()));
}

void MainWindow::showShortcutsHandler()
{
	QMessageBox::information(
	    this, tr("Keyboard Shortcuts"),
	    tr("<table cellpadding='4'>"
		   "<tr><td><b>Ctrl+N</b></td><td>New note</td></tr>"
		   "<tr><td><b>Ctrl+Shift+N</b></td><td>New folder</td></tr>"
		   "<tr><td><b>Ctrl+S</b></td><td>Save</td></tr>"
		   "<tr><td><b>Ctrl+Tab</b></td><td>Recent files</td></tr>"
		   "<tr><td><b>Ctrl+,</b></td><td>Settings</td></tr>"
		   "<tr><td><b>Alt+L</b></td><td>Toggle read-only mode</td></tr>"
		   "<tr><td><b>F12</b></td><td>Toggle light / dark theme</td></tr>"
		   "<tr><td><b>Ctrl+Shift+F</b></td><td>Search in all notes</td></tr>"
		   "<tr><td><b>Ctrl+P</b></td><td>Find file</td></tr>"
		   "<tr><td><b>Esc</b></td><td>Focus navigator</td></tr>"
		   "<tr><td><b>Shift+Shift</b></td><td>Search text (double "
		   "Shift)</td></tr>"
		   "<tr><td><b>Shift+Shift (left)</b></td><td>Search files (double "
		   "Shift)</td></tr>"
		   "</table>"));
}