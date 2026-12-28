#ifndef THEMESTYLESHEET_H
#define THEMESTYLESHEET_H

#include <QString>

inline QString getThemeStyleSheet()
{
    return QStringLiteral(R"(
        QWidget {
            font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
            font-size: 13px;
        }

        QMainWindow, QWidget#navigationPane {
            background: #F5F8F7;
        }

        QDialog, QMenuBar, QStatusBar {
            background: #FFFFFF;
            color: #192F2C;
        }

        QLabel, QCheckBox, QRadioButton, QGroupBox {
            color: #192F2C;
        }

        QMenuBar {
            padding: 3px 8px;
            border-bottom: 1px solid #DDE7E4;
        }

        QMenuBar::item {
            background: transparent;
            padding: 5px 11px;
            border-radius: 5px;
        }

        QMenu {
            color: #192F2C;
            background: #FFFFFF;
            border: 1px solid #DDE7E4;
            padding: 5px;
        }

        QMenu::item {
            border-radius: 5px;
            padding: 7px 28px;
        }

        QMenuBar::item:selected, QMenu::item:selected {
            color: #126B5B;
            background: #DDF1EA;
        }

        QMenu::item:disabled {
            color: #859893;
        }

        QMenu::separator {
            height: 1px;
            background: #DDE7E4;
            margin: 4px 8px;
        }

        QStatusBar {
            border-top: 1px solid #DDE7E4;
            padding: 3px 10px;
        }

        QStatusBar, QStatusBar QLabel, QLabel#navigationHint {
            color: #586F6B;
            font-size: 12px;
        }

        QStatusBar::item {
            border: none;
        }

        QSplitter::handle {
            background: #DDE7E4;
        }

        QSplitter::handle:horizontal { width: 1px; }
        QSplitter::handle:vertical { height: 1px; }
        QSplitter::handle:hover { background: #126B5B; }

        QTabWidget::pane {
            border: none;
            background: #FFFFFF;
        }

        QTabBar {
            background: #F5F8F7;
        }

        QTabBar::tab {
            background: transparent;
            color: #586F6B;
            padding: 10px 14px;
            border-bottom: 2px solid transparent;
        }

        QTabBar::tab:hover:!selected {
            color: #192F2C;
            background: #EBF3F0;
        }

        QTabBar::tab:selected {
            background: #FFFFFF;
            color: #126B5B;
            border-bottom-color: #126B5B;
            font-weight: bold;
        }

        QTabWidget#navigationTabs::tab-bar {
            alignment: center;
        }

        QTabWidget#navigationTabs::pane {
            background: #F5F8F7;
            border-top: 1px solid #DDE7E4;
        }

        QTabWidget#navigationTabs QTabBar::tab:selected {
            background: #F5F8F7;
        }

        QLabel#navigationHint {
            padding: 8px 12px;
        }

        QLineEdit, QComboBox, QTextEdit, QPlainTextEdit, QListView, QTreeView, QTableView {
            background: #FFFFFF;
            color: #192F2C;
            selection-background-color: #DDF1EA;
            selection-color: #192F2C;
            border: 1px solid #DDE7E4;
            border-radius: 6px;
        }

        QLineEdit, QComboBox, QTextEdit, QPlainTextEdit {
            padding: 7px 10px;
        }

        QComboBox {
            padding: 6px 8px;
        }

        QWidget#navigationPane QComboBox {
            font-size: 12px;
            color: #586F6B;
        }

        QLineEdit:focus, QComboBox:focus, QComboBox:hover,
        QDialog QTextEdit:focus, QPlainTextEdit:focus {
            border-color: #126B5B;
        }

        QListView::item, QTreeView::item {
            padding: 6px;
            border-radius: 5px;
        }

        QListView::item:hover, QTreeView::item:hover {
            background: #EBF3F0;
        }

        QListView::item:selected, QTreeView::item:selected {
            background: #DDF1EA;
            color: #126B5B;
        }

        QWidget#navigationPane QTreeView {
            background: #F5F8F7;
            border: none;
            padding: 6px;
        }

        QToolBar#editorToolBar {
            background: #FFFFFF;
            border: none;
            border-bottom: 1px solid #DDE7E4;
            padding: 6px 10px;
            spacing: 2px;
        }

        QToolBar#editorToolBar::separator {
            width: 1px;
            background: #DDE7E4;
            margin: 5px 6px;
        }

        QToolBar#editorToolBar QToolButton {
            background: transparent;
            color: #586F6B;
            padding: 5px 7px;
            border: 1px solid transparent;
            border-radius: 5px;
        }

        QToolBar#editorToolBar QToolButton:hover {
            color: #192F2C;
            background: #EBF3F0;
        }

        QToolBar#editorToolBar QToolButton:checked, QToolBar#editorToolBar QToolButton:pressed {
            color: #126B5B;
            background: #DDF1EA;
        }

        NoteEditor MarkdownTextEdit, NoteEditor QTextBrowser {
            border: none;
            border-radius: 0;
            padding: 18px 24px;
            font-size: 15px;
        }

        QLabel#dialogTitle {
            font-size: 16px;
            font-weight: bold;
        }

        QPushButton {
            color: #192F2C;
            background: #FFFFFF;
            border: 1px solid #DDE7E4;
            border-radius: 6px;
            padding: 7px 14px;
        }

        QPushButton#addTagButton {
            color: #126B5B;
        }

        QPushButton:hover {
            background: #EBF3F0;
        }

        QPushButton:pressed {
            background: #DDF1EA;
        }

        QPushButton#primaryButton:enabled {
            background: #126B5B;
            color: #FFFFFF;
            border-color: #126B5B;
        }

        QPushButton#primaryButton:enabled:hover { background: #0E5B4D; }
        QPushButton#primaryButton:enabled:pressed { background: #10493F; }

        QPushButton#destructiveButton:enabled {
            color: #B13B3F;
            border-color: #EBCACB;
        }

        QPushButton#destructiveButton:enabled:hover { background: #FFF1F0; }
        QPushButton#destructiveButton:enabled:pressed { background: #FDE1E0; }

        QPushButton:focus, QToolBar#editorToolBar QToolButton:focus {
            border-color: #126B5B;
        }

        QPushButton:disabled, QLineEdit:disabled, QComboBox:disabled {
            color: #859893;
            background: #F5F8F7;
        }

        QTableView {
            gridline-color: #DDE7E4;
            alternate-background-color: #F5F8F7;
        }

        QTableView::item {
            padding: 2px 8px;
        }

        QHeaderView::section, QTableCornerButton::section {
            background: #F5F8F7;
            color: #586F6B;
            padding: 9px;
            border: none;
            border-bottom: 1px solid #DDE7E4;
            font-size: 12px;
        }

        QScrollBar {
            background: transparent;
            margin: 0;
        }

        QScrollBar:vertical { width: 9px; }
        QScrollBar:horizontal { height: 9px; }

        QScrollBar::handle {
            background: #C1D1CC;
            border-radius: 4px;
        }

        QScrollBar::handle:vertical { min-height: 30px; }
        QScrollBar::handle:horizontal { min-width: 30px; }
        QScrollBar::handle:hover { background: #849F97; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
    )");
}

#endif // THEMESTYLESHEET_H
