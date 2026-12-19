/****************************************************************************
** Meta object code from reading C++ file 'fileoperations.h'
**
** Created by: The Qt Meta Object Compiler version 68 (Qt 6.8.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../src/fileoperations.h"
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'fileoperations.h' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 68
#error "This file was generated using the moc from 6.8.2. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {
struct qt_meta_tag_ZN14FileOperationsE_t {};
} // unnamed namespace


#ifdef QT_MOC_HAS_STRINGDATA
static constexpr auto qt_meta_stringdata_ZN14FileOperationsE = QtMocHelpers::stringData(
    "FileOperations",
    "QML.Element",
    "auto",
    "busyChanged",
    "",
    "progressChanged",
    "statusTextChanged",
    "clipboardChanged",
    "errorOccurred",
    "message",
    "notice",
    "finished",
    "createdPaths",
    "conflict",
    "name",
    "destDir",
    "isDir",
    "isExtract",
    "canApplyAll",
    "copy",
    "paths",
    "cut",
    "paste",
    "trash",
    "restore",
    "deletePermanently",
    "emptyTrash",
    "isArchive",
    "path",
    "extract",
    "archive",
    "compress",
    "canExtract",
    "createFile",
    "dir",
    "kind",
    "isInTrash",
    "moveTo",
    "copyTo",
    "sameDevice",
    "pathsFromUrls",
    "QVariantList",
    "urls",
    "cancel",
    "resolveConflict",
    "action",
    "applyToAll",
    "listFolders",
    "rename",
    "newName",
    "createFolder",
    "suggestFolderName",
    "busy",
    "progress",
    "statusText",
    "canPaste"
);
#else  // !QT_MOC_HAS_STRINGDATA
#error "qtmochelpers.h not found or too old."
#endif // !QT_MOC_HAS_STRINGDATA

Q_CONSTINIT static const uint qt_meta_data_ZN14FileOperationsE[] = {

 // content:
      12,       // revision
       0,       // classname
       1,   14, // classinfo
      31,   16, // methods
       4,  305, // properties
       0,    0, // enums/sets
       0,    0, // constructors
       0,       // flags
       8,       // signalCount

 // classinfo: key, value
       1,    2,

 // signals: name, argc, parameters, tag, flags, initial metatype offsets
       3,    0,  202,    4, 0x06,    5 /* Public */,
       5,    0,  203,    4, 0x06,    6 /* Public */,
       6,    0,  204,    4, 0x06,    7 /* Public */,
       7,    0,  205,    4, 0x06,    8 /* Public */,
       8,    1,  206,    4, 0x06,    9 /* Public */,
      10,    1,  209,    4, 0x06,   11 /* Public */,
      11,    1,  212,    4, 0x06,   13 /* Public */,
      13,    5,  215,    4, 0x06,   15 /* Public */,

 // methods: name, argc, parameters, tag, flags, initial metatype offsets
      19,    1,  226,    4, 0x02,   21 /* Public */,
      21,    1,  229,    4, 0x02,   23 /* Public */,
      22,    1,  232,    4, 0x02,   25 /* Public */,
      23,    1,  235,    4, 0x02,   27 /* Public */,
      24,    1,  238,    4, 0x02,   29 /* Public */,
      25,    1,  241,    4, 0x02,   31 /* Public */,
      26,    0,  244,    4, 0x02,   33 /* Public */,
      27,    1,  245,    4, 0x102,   34 /* Public | MethodIsConst  */,
      29,    2,  248,    4, 0x02,   36 /* Public */,
      31,    1,  253,    4, 0x02,   39 /* Public */,
      32,    0,  256,    4, 0x102,   41 /* Public | MethodIsConst  */,
      33,    2,  257,    4, 0x02,   42 /* Public */,
      36,    1,  262,    4, 0x102,   45 /* Public | MethodIsConst  */,
      37,    2,  265,    4, 0x02,   47 /* Public */,
      38,    2,  270,    4, 0x02,   50 /* Public */,
      39,    2,  275,    4, 0x102,   53 /* Public | MethodIsConst  */,
      40,    1,  280,    4, 0x102,   56 /* Public | MethodIsConst  */,
      43,    0,  283,    4, 0x02,   58 /* Public */,
      44,    2,  284,    4, 0x02,   59 /* Public */,
      47,    1,  289,    4, 0x102,   62 /* Public | MethodIsConst  */,
      48,    2,  292,    4, 0x02,   64 /* Public */,
      50,    2,  297,    4, 0x02,   67 /* Public */,
      51,    1,  302,    4, 0x102,   70 /* Public | MethodIsConst  */,

 // signals: parameters
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void, QMetaType::QString,    9,
    QMetaType::Void, QMetaType::QString,    9,
    QMetaType::Void, QMetaType::QStringList,   12,
    QMetaType::Void, QMetaType::QString, QMetaType::QString, QMetaType::Bool, QMetaType::Bool, QMetaType::Bool,   14,   15,   16,   17,   18,

 // methods: parameters
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Void, QMetaType::QString,   15,
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Void,
    QMetaType::Bool, QMetaType::QString,   28,
    QMetaType::Void, QMetaType::QString, QMetaType::QString,   30,   15,
    QMetaType::Void, QMetaType::QStringList,   20,
    QMetaType::Bool,
    QMetaType::QString, QMetaType::QString, QMetaType::QString,   34,   35,
    QMetaType::Bool, QMetaType::QString,   28,
    QMetaType::Void, QMetaType::QStringList, QMetaType::QString,   20,   15,
    QMetaType::Void, QMetaType::QStringList, QMetaType::QString,   20,   15,
    QMetaType::Bool, QMetaType::QStringList, QMetaType::QString,   20,   15,
    QMetaType::QStringList, 0x80000000 | 41,   42,
    QMetaType::Void,
    QMetaType::Void, QMetaType::QString, QMetaType::Bool,   45,   46,
    0x80000000 | 41, QMetaType::QString,   28,
    QMetaType::Bool, QMetaType::QString, QMetaType::QString,   28,   49,
    QMetaType::QString, QMetaType::QString, QMetaType::QString,   34,   14,
    QMetaType::QString, QMetaType::QString,   34,

 // properties: name, type, flags, notifyId, revision
      52, QMetaType::Bool, 0x00015001, uint(0), 0,
      53, QMetaType::Double, 0x00015001, uint(1), 0,
      54, QMetaType::QString, 0x00015001, uint(2), 0,
      55, QMetaType::Bool, 0x00015001, uint(3), 0,

       0        // eod
};

Q_CONSTINIT const QMetaObject FileOperations::staticMetaObject = { {
    QMetaObject::SuperData::link<QObject::staticMetaObject>(),
    qt_meta_stringdata_ZN14FileOperationsE.offsetsAndSizes,
    qt_meta_data_ZN14FileOperationsE,
    qt_static_metacall,
    nullptr,
    qt_metaTypeArray<
        // property 'busy'
        bool,
        // property 'progress'
        double,
        // property 'statusText'
        QString,
        // property 'canPaste'
        bool,
        // Q_OBJECT / Q_GADGET
        FileOperations,
        // method 'busyChanged'
        void,
        // method 'progressChanged'
        void,
        // method 'statusTextChanged'
        void,
        // method 'clipboardChanged'
        void,
        // method 'errorOccurred'
        void,
        const QString &,
        // method 'notice'
        void,
        const QString &,
        // method 'finished'
        void,
        const QStringList &,
        // method 'conflict'
        void,
        const QString &,
        const QString &,
        bool,
        bool,
        bool,
        // method 'copy'
        void,
        const QStringList &,
        // method 'cut'
        void,
        const QStringList &,
        // method 'paste'
        void,
        const QString &,
        // method 'trash'
        void,
        const QStringList &,
        // method 'restore'
        void,
        const QStringList &,
        // method 'deletePermanently'
        void,
        const QStringList &,
        // method 'emptyTrash'
        void,
        // method 'isArchive'
        bool,
        const QString &,
        // method 'extract'
        void,
        const QString &,
        const QString &,
        // method 'compress'
        void,
        const QStringList &,
        // method 'canExtract'
        bool,
        // method 'createFile'
        QString,
        const QString &,
        const QString &,
        // method 'isInTrash'
        bool,
        const QString &,
        // method 'moveTo'
        void,
        const QStringList &,
        const QString &,
        // method 'copyTo'
        void,
        const QStringList &,
        const QString &,
        // method 'sameDevice'
        bool,
        const QStringList &,
        const QString &,
        // method 'pathsFromUrls'
        QStringList,
        const QVariantList &,
        // method 'cancel'
        void,
        // method 'resolveConflict'
        void,
        const QString &,
        bool,
        // method 'listFolders'
        QVariantList,
        const QString &,
        // method 'rename'
        bool,
        const QString &,
        const QString &,
        // method 'createFolder'
        QString,
        const QString &,
        const QString &,
        // method 'suggestFolderName'
        QString,
        const QString &
    >,
    nullptr
} };

void FileOperations::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<FileOperations *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->busyChanged(); break;
        case 1: _t->progressChanged(); break;
        case 2: _t->statusTextChanged(); break;
        case 3: _t->clipboardChanged(); break;
        case 4: _t->errorOccurred((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 5: _t->notice((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 6: _t->finished((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 7: _t->conflict((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2])),(*reinterpret_cast< std::add_pointer_t<bool>>(_a[3])),(*reinterpret_cast< std::add_pointer_t<bool>>(_a[4])),(*reinterpret_cast< std::add_pointer_t<bool>>(_a[5]))); break;
        case 8: _t->copy((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 9: _t->cut((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 10: _t->paste((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 11: _t->trash((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 12: _t->restore((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 13: _t->deletePermanently((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 14: _t->emptyTrash(); break;
        case 15: { bool _r = _t->isArchive((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])));
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 16: _t->extract((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2]))); break;
        case 17: _t->compress((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1]))); break;
        case 18: { bool _r = _t->canExtract();
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 19: { QString _r = _t->createFile((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2])));
            if (_a[0]) *reinterpret_cast< QString*>(_a[0]) = std::move(_r); }  break;
        case 20: { bool _r = _t->isInTrash((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])));
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 21: _t->moveTo((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2]))); break;
        case 22: _t->copyTo((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2]))); break;
        case 23: { bool _r = _t->sameDevice((*reinterpret_cast< std::add_pointer_t<QStringList>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2])));
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 24: { QStringList _r = _t->pathsFromUrls((*reinterpret_cast< std::add_pointer_t<QVariantList>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QStringList*>(_a[0]) = std::move(_r); }  break;
        case 25: _t->cancel(); break;
        case 26: _t->resolveConflict((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<bool>>(_a[2]))); break;
        case 27: { QVariantList _r = _t->listFolders((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QVariantList*>(_a[0]) = std::move(_r); }  break;
        case 28: { bool _r = _t->rename((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2])));
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 29: { QString _r = _t->createFolder((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<QString>>(_a[2])));
            if (_a[0]) *reinterpret_cast< QString*>(_a[0]) = std::move(_r); }  break;
        case 30: { QString _r = _t->suggestFolderName((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QString*>(_a[0]) = std::move(_r); }  break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        int *result = reinterpret_cast<int *>(_a[0]);
        {
            using _q_method_type = void (FileOperations::*)();
            if (_q_method_type _q_method = &FileOperations::busyChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 0;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)();
            if (_q_method_type _q_method = &FileOperations::progressChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 1;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)();
            if (_q_method_type _q_method = &FileOperations::statusTextChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 2;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)();
            if (_q_method_type _q_method = &FileOperations::clipboardChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 3;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)(const QString & );
            if (_q_method_type _q_method = &FileOperations::errorOccurred; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 4;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)(const QString & );
            if (_q_method_type _q_method = &FileOperations::notice; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 5;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)(const QStringList & );
            if (_q_method_type _q_method = &FileOperations::finished; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 6;
                return;
            }
        }
        {
            using _q_method_type = void (FileOperations::*)(const QString & , const QString & , bool , bool , bool );
            if (_q_method_type _q_method = &FileOperations::conflict; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 7;
                return;
            }
        }
    }
    if (_c == QMetaObject::ReadProperty) {
        void *_v = _a[0];
        switch (_id) {
        case 0: *reinterpret_cast< bool*>(_v) = _t->busy(); break;
        case 1: *reinterpret_cast< double*>(_v) = _t->progress(); break;
        case 2: *reinterpret_cast< QString*>(_v) = _t->statusText(); break;
        case 3: *reinterpret_cast< bool*>(_v) = _t->canPaste(); break;
        default: break;
        }
    }
}

const QMetaObject *FileOperations::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *FileOperations::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_ZN14FileOperationsE.stringdata0))
        return static_cast<void*>(this);
    return QObject::qt_metacast(_clname);
}

int FileOperations::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 31)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 31;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 31)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 31;
    }
    if (_c == QMetaObject::ReadProperty || _c == QMetaObject::WriteProperty
            || _c == QMetaObject::ResetProperty || _c == QMetaObject::BindableProperty
            || _c == QMetaObject::RegisterPropertyMetaType) {
        qt_static_metacall(this, _c, _id, _a);
        _id -= 4;
    }
    return _id;
}

// SIGNAL 0
void FileOperations::busyChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 0, nullptr);
}

// SIGNAL 1
void FileOperations::progressChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 1, nullptr);
}

// SIGNAL 2
void FileOperations::statusTextChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 2, nullptr);
}

// SIGNAL 3
void FileOperations::clipboardChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 3, nullptr);
}

// SIGNAL 4
void FileOperations::errorOccurred(const QString & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 4, _a);
}

// SIGNAL 5
void FileOperations::notice(const QString & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 5, _a);
}

// SIGNAL 6
void FileOperations::finished(const QStringList & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 6, _a);
}

// SIGNAL 7
void FileOperations::conflict(const QString & _t1, const QString & _t2, bool _t3, bool _t4, bool _t5)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))), const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t2))), const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t3))), const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t4))), const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t5))) };
    QMetaObject::activate(this, &staticMetaObject, 7, _a);
}
QT_WARNING_POP
