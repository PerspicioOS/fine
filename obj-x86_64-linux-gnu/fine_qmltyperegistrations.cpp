/****************************************************************************
** Generated QML type registration code
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include <QtQml/qqml.h>
#include <QtQml/qqmlmoduleregistration.h>

#if __has_include(<apps.h>)
#  include <apps.h>
#endif
#if __has_include(<devices.h>)
#  include <devices.h>
#endif
#if __has_include(<draghelper.h>)
#  include <draghelper.h>
#endif
#if __has_include(<filemodel.h>)
#  include <filemodel.h>
#endif
#if __has_include(<fileoperations.h>)
#  include <fileoperations.h>
#endif
#if __has_include(<places.h>)
#  include <places.h>
#endif
#if __has_include(<preferences.h>)
#  include <preferences.h>
#endif
#if __has_include(<terminallauncher.h>)
#  include <terminallauncher.h>
#endif


#if !defined(QT_STATIC)
#define Q_QMLTYPE_EXPORT Q_DECL_EXPORT
#else
#define Q_QMLTYPE_EXPORT
#endif
Q_QMLTYPE_EXPORT void qml_register_types_Fine()
{
    QT_WARNING_PUSH QT_WARNING_DISABLE_DEPRECATED
    qmlRegisterTypesAndRevisions<Apps>("Fine", 1);
    qmlRegisterTypesAndRevisions<Devices>("Fine", 1);
    qmlRegisterTypesAndRevisions<DragHelper>("Fine", 1);
    qmlRegisterTypesAndRevisions<FileModel>("Fine", 1);
    qmlRegisterAnonymousType<QAbstractItemModel, 254>("Fine", 1);
    qmlRegisterTypesAndRevisions<FileOperations>("Fine", 1);
    qmlRegisterTypesAndRevisions<Places>("Fine", 1);
    qmlRegisterTypesAndRevisions<Preferences>("Fine", 1);
    qmlRegisterTypesAndRevisions<TerminalLauncher>("Fine", 1);
    QT_WARNING_POP
    qmlRegisterModule("Fine", 1, 0);
}

static const QQmlModuleRegistration fineRegistration("Fine", qml_register_types_Fine);
