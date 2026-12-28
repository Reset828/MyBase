#include "markdownoutlinemodel.h"
#include "navigationpane.h"
#include "notetabmanager.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPointer>
#include <QStandardPaths>
#include <QTest>
#include <QWebEngineProfile>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEnginePage>

#include <algorithm>
#include <cstdio>
#include <memory>

namespace
{
constexpr int sectionLength = 500;
constexpr int sectionCount = 200;

QString title(int section)
{
    return QStringLiteral("Section %1").arg(section, 3, 10, QLatin1Char('0'));
}

QString documentText(int sections)
{
    QString text;
    text.reserve(sectionLength * sections);
    for (int i = 0; i < sections; ++i)
    {
        QString block = QStringLiteral("# ") + title(i) + QLatin1Char('\n');
        block += QStringLiteral("Regular paragraph with **bold text** and an inline code example.\n").repeated(6);
        block += QStringLiteral("~~~text\n# Not an actual heading\n~~~\n");
        text += block.leftJustified(sectionLength - 1, QLatin1Char('a')) + QLatin1Char('\n');
    }
    return text;
}

int fail(const char* message)
{
    std::fprintf(stderr, "Editor probe failed: %s\n", message);
    return 1;
}

int measureTabs(int count)
{
    NoteTabManager tabs;
    tabs.resize(960, 720);
    tabs.show();
    const auto text = documentText(20);
    for (int i = 1; i <= count; ++i)
    {
        tabs.openNote(i, title(i), text);
        QApplication::processEvents();
    }
    QTest::qWait(2000);
    if (tabs.tabCount() != count || text.size() != 10000)
        return fail("incorrect tab or character count");
    for (int i = 0; i < count; ++i)
    {
        auto* editor = tabs.editorAt(i);
        if (!editor || editor->mode() != NoteEditor::EditorMode::Edit || editor->content() != text)
            return fail("tab contents or mode");
    }
    std::printf("READY tabs=%d chars_per_tab=10000 web_views=%lld pid=%lld\n", count,
                static_cast<long long>(tabs.findChildren<QWebEngineView*>().size()),
                static_cast<long long>(QCoreApplication::applicationPid()));
    std::fflush(stdout);
    QTest::qWait(12000); // External sampler measures the process and its descendants.
    return 0;
}

int checkPreview()
{
    // Isolate the HTML check from external syntax-highlighting assets.
    class OfflinePreview final : public QWebEngineUrlRequestInterceptor
    {
    public:
        using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;
        void interceptRequest(QWebEngineUrlRequestInfo& request) override
        {
            if (request.requestUrl().scheme().startsWith(QStringLiteral("http"))
                && request.requestUrl().host() != QStringLiteral("mybase.invalid"))
                request.block(true);
        }
    };
    auto* profile = QWebEngineProfile::defaultProfile();
    profile->setUrlRequestInterceptor(new OfflinePreview(profile));
    NoteTabManager tabs;
    tabs.resize(960, 720);
    tabs.show();
    tabs.openNote(1, title(1), QStringLiteral("# Preview\n\nOriginalSample"));
    auto* editor = tabs.currentEditor();
    const auto initialViews = tabs.findChildren<QWebEngineView*>().size();
    editor->setMode(NoteEditor::EditorMode::Split);
    const QPointer<QWebEngineView> view = editor->findChild<QWebEngineView*>();
    if (!view || !view->isVisible())
        return fail("missing split web preview");

    const auto rendered = std::make_shared<QString>();
    QObject::connect(view.data(), &QWebEngineView::renderProcessTerminated, view.data(),
                     [](QWebEnginePage::RenderProcessTerminationStatus status, int code)
                     { qWarning() << "WebEngine renderer terminated" << status << code; });
    QObject::connect(view.data(), &QWebEngineView::loadFinished, view.data(), [view, rendered](bool ok)
                     {
                         if (!ok)
                             qWarning() << "WebEngine load failed";
                         if (ok && view)
                             view->page()->toPlainText([rendered](const QString& text) { *rendered = text; });
                     });
    if (!QTest::qWaitFor([&] { return rendered->contains(QStringLiteral("OriginalSample")); }, 10000))
        return fail("initial rendered content");
    editor->setMode(NoteEditor::EditorMode::Edit);
    if (!view || view->isVisible())
        return fail("switch back to edit mode");
    editor->setContent(QStringLiteral("# Updated\n\nReplacementSample"));
    editor->setMode(NoteEditor::EditorMode::Split);
    if (!QTest::qWaitFor([&] { return rendered->contains(QStringLiteral("ReplacementSample")); }, 10000)
        || rendered->contains(QStringLiteral("OriginalSample")) || !view || !view->isVisible()
        || tabs.findChildren<QWebEngineView*>().size() != 1)
        return fail("split preview refresh or reuse");
    std::printf("PASS original_and_updated_preview initial_web_views=%lld final_web_views=1\n",
                static_cast<long long>(initialViews));
    return 0;
}

bool verifyOutline(const MarkdownOutlineModel& outline, const QString& text)
{
    if (outline.rowCount() != sectionCount)
        return false;
    qsizetype next = 0;
    for (int i = 0; i < sectionCount; ++i)
    {
        const auto index = outline.index(i, 0);
        const auto heading = title(i);
        const auto offset = text.indexOf(QStringLiteral("# ") + heading, next);
        if (offset < 0 || index.data().toString() != heading ||
            index.data(MarkdownOutlineModel::PositionRole).toInt() != offset)
            return false;
        next = offset + 1;
    }
    return true;
}

int measureEditing()
{
    QWidget window;
    auto* layout = new QHBoxLayout(&window);
    auto* navigation = new NavigationPane(nullptr);
    auto* tabs = new NoteTabManager();
    layout->addWidget(navigation, 1);
    layout->addWidget(tabs, 4);
    window.resize(1200, 720);
    QString expected = documentText(sectionCount);
    if (expected.size() != 100000)
        return fail("document size");
    tabs->openNote(1, title(1), expected);
    auto* input = tabs->currentEditor()->findChild<MarkdownTextEdit*>();
    auto* outline = navigation->findChild<MarkdownOutlineModel*>();
    if (!input || !outline)
        return fail("missing input or outline model");

    int changes = 0;
    QObject::connect(tabs, &NoteTabManager::tabContentChanged, navigation,
                     [&](qint64, const QString& text)
                     {
                         ++changes;
                         navigation->setMarkdown(text);
                     });
    navigation->setMarkdown(expected);
    window.show();
    input->setFocus();
    QTest::qWait(500);
    if (!QTest::qWaitFor([&] { return verifyOutline(*outline, expected); }, 3000))
        return fail("initial outline");

    QVector<qint64> samples;
    QJsonArray ordered;
    for (int round = 0; round <= 5; ++round)
    {
        const int section = round == 0 ? 0 : (round * 40 - 20);
        int position = static_cast<int>(expected.indexOf(QStringLiteral("# ") + title(section))) + 28;
        auto cursor = input->textCursor();
        cursor.setPosition(position);
        input->setTextCursor(cursor);
        input->ensureCursorVisible();
        QTest::qWait(20);
        const int keys = round == 0 ? 10 : 40;
        for (int key = 0; key < keys; ++key)
        {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, QStringLiteral("x"));
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_X, Qt::NoModifier, QStringLiteral("x"));
            // Time the GUI thread's synchronous key dispatch, excluding repaint and deferred work.
            QElapsedTimer clock;
            clock.start();
            QApplication::sendEvent(input, &press);
            const auto elapsed = clock.nsecsElapsed();
            QApplication::sendEvent(input, &release);
            if (round != 0)
            {
                samples.append(elapsed);
                ordered.append(elapsed);
            }
            expected.insert(position++, QLatin1Char('x'));
            QTest::qWait(5);
        }
        if (input->toPlainText() != expected ||
            !QTest::qWaitFor([&] { return verifyOutline(*outline, expected); }, 3000))
            return fail("text or outline after input");
    }
    if (changes < 210)
        return fail("missing content notifications");
    std::sort(samples.begin(), samples.end());
    const QJsonObject result{
        {"initial_chars", 100000}, {"headings", sectionCount}, {"warmup_keys", 10},
        {"rounds", 5}, {"keys_per_round", 40}, {"content_changes", changes},
        {"key_press_p50_ms", samples.at(99) / 1e6}, {"key_press_p95_ms", samples.at(189) / 1e6},
        {"key_press_ns", ordered}};
    std::puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    return 0;
}
} // namespace

int main(int argc, char* argv[])
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("MyBaseBenchmarks"));
    app.setApplicationName(QStringLiteral("EditorProbe"));
    const auto args = app.arguments();
    if (args.size() == 1)
        return measureEditing();
    if (args.size() == 2 && args.at(1) == QStringLiteral("--preview"))
        return checkPreview();
    if (args.size() == 3 && args.at(1) == QStringLiteral("--tabs"))
    {
        const int count = args.at(2).toInt();
        if (count >= 1 && count <= 50)
            return measureTabs(count);
    }
    return fail("usage: editor_probe [--tabs 1..50 | --preview]");
}
