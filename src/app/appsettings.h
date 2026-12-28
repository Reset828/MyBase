#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QSettings>
#include <QStringList>
#include <QUrl>

// 集中管理本机设置的读写：AI 相关键名只在本类出现。
class AppSettings final
{
public:
    AppSettings();
    // Call once after setting application identity and before creating any services.
    static bool configureStorage(const QString& clientDirectory, QString& error);

    // 会话/窗口状态等 UI 自有状态的通用入口。
    QSettings& qSettings()
    {
        return settings_;
    }

    QUrl aiEndpoint() const;
    void setAiEndpoint(const QUrl& endpoint);
    QString aiModel() const;
    void setAiModel(const QString& model);
    QStringList aiModels() const;
    void setAiModels(const QStringList& models);
    bool aiStreamingEnabled() const;
    void setAiStreamingEnabled(bool enabled);
    int aiMaxContextChars() const;
    void setAiMaxContextChars(int characters);
    void clearAiModelSelection();

    // 窗口布局与分割器状态的读写。
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);
    QByteArray windowLayoutState() const;
    void setWindowLayoutState(const QByteArray& state);
    QByteArray splitterState() const;
    void setSplitterState(const QByteArray& state);

private:
    mutable QSettings settings_;
};

#endif
