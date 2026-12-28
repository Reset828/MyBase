#ifndef PREVIEWPROFILE_H
#define PREVIEWPROFILE_H

#include <QCoreApplication>
#include <QPointer>
#include <QWebEngineProfile>

// The unnamed profile keeps its HTTP cache, cookies and local storage in memory.
// All preview pages share it for this process, independent of other clients.
inline QWebEngineProfile* previewProfile()
{
    static QPointer<QWebEngineProfile> profile;
    if (!profile)
        profile = new QWebEngineProfile(QCoreApplication::instance());
    return profile;
}

#endif
