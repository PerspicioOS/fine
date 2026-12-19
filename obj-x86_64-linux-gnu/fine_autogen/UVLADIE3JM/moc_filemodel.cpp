/****************************************************************************
** Meta object code from reading C++ file 'filemodel.h'
**
** Created by: The Qt Meta Object Compiler version 68 (Qt 6.8.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../src/filemodel.h"
#include <QtCore/qmetatype.h>

#include <QtCore/qtmochelpers.h>

#include <memory>


#include <QtCore/qxptype_traits.h>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'filemodel.h' doesn't include <QObject>."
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
struct qt_meta_tag_ZN9FileModelE_t {};
} // unnamed namespace


#ifdef QT_MOC_HAS_STRINGDATA
static constexpr auto qt_meta_stringdata_ZN9FileModelE = QtMocHelpers::stringData(
    "FileModel",
    "QML.Element",
    "auto",
    "pathChanged",
    "",
    "filterChanged",
    "showHiddenChanged",
    "historyChanged",
    "countChanged",
    "open",
    "row",
    "goBack",
    "goForward",
    "goUp",
    "refresh",
    "pathsAt",
    "QVariantList",
    "rows",
    "nameAt",
    "isDirAt",
    "indexOfPath",
    "path",
    "urlsAt",
    "folderName",
    "filter",
    "showHidden",
    "canGoBack",
    "canGoForward",
    "canGoUp",
    "count"
);
#else  // !QT_MOC_HAS_STRINGDATA
#error "qtmochelpers.h not found or too old."
#endif // !QT_MOC_HAS_STRINGDATA

Q_CONSTINIT static const uint qt_meta_data_ZN9FileModelE[] = {

 // content:
      12,       // revision
       0,       // classname
       1,   14, // classinfo
      15,   16, // methods
       8,  133, // properties
       0,    0, // enums/sets
       0,    0, // constructors
       0,       // flags
       5,       // signalCount

 // classinfo: key, value
       1,    2,

 // signals: name, argc, parameters, tag, flags, initial metatype offsets
       3,    0,  106,    4, 0x06,    9 /* Public */,
       5,    0,  107,    4, 0x06,   10 /* Public */,
       6,    0,  108,    4, 0x06,   11 /* Public */,
       7,    0,  109,    4, 0x06,   12 /* Public */,
       8,    0,  110,    4, 0x06,   13 /* Public */,

 // methods: name, argc, parameters, tag, flags, initial metatype offsets
       9,    1,  111,    4, 0x02,   14 /* Public */,
      11,    0,  114,    4, 0x02,   16 /* Public */,
      12,    0,  115,    4, 0x02,   17 /* Public */,
      13,    0,  116,    4, 0x02,   18 /* Public */,
      14,    0,  117,    4, 0x02,   19 /* Public */,
      15,    1,  118,    4, 0x102,   20 /* Public | MethodIsConst  */,
      18,    1,  121,    4, 0x102,   22 /* Public | MethodIsConst  */,
      19,    1,  124,    4, 0x102,   24 /* Public | MethodIsConst  */,
      20,    1,  127,    4, 0x102,   26 /* Public | MethodIsConst  */,
      22,    1,  130,    4, 0x102,   28 /* Public | MethodIsConst  */,

 // signals: parameters
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,

 // methods: parameters
    QMetaType::Void, QMetaType::Int,   10,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::QStringList, 0x80000000 | 16,   17,
    QMetaType::QString, QMetaType::Int,   10,
    QMetaType::Bool, QMetaType::Int,   10,
    QMetaType::Int, QMetaType::QString,   21,
    QMetaType::QStringList, 0x80000000 | 16,   17,

 // properties: name, type, flags, notifyId, revision
      21, QMetaType::QString, 0x00015103, uint(0), 0,
      23, QMetaType::QString, 0x00015001, uint(0), 0,
      24, QMetaType::QString, 0x00015103, uint(1), 0,
      25, QMetaType::Bool, 0x00015103, uint(2), 0,
      26, QMetaType::Bool, 0x00015001, uint(3), 0,
      27, QMetaType::Bool, 0x00015001, uint(3), 0,
      28, QMetaType::Bool, 0x00015001, uint(0), 0,
      29, QMetaType::Int, 0x00015001, uint(4), 0,

       0        // eod
};

Q_CONSTINIT const QMetaObject FileModel::staticMetaObject = { {
    QMetaObject::SuperData::link<QAbstractListModel::staticMetaObject>(),
    qt_meta_stringdata_ZN9FileModelE.offsetsAndSizes,
    qt_meta_data_ZN9FileModelE,
    qt_static_metacall,
    nullptr,
    qt_metaTypeArray<
        // property 'path'
        QString,
        // property 'folderName'
        QString,
        // property 'filter'
        QString,
        // property 'showHidden'
        bool,
        // property 'canGoBack'
        bool,
        // property 'canGoForward'
        bool,
        // property 'canGoUp'
        bool,
        // property 'count'
        int,
        // Q_OBJECT / Q_GADGET
        FileModel,
        // method 'pathChanged'
        void,
        // method 'filterChanged'
        void,
        // method 'showHiddenChanged'
        void,
        // method 'historyChanged'
        void,
        // method 'countChanged'
        void,
        // method 'open'
        void,
        int,
        // method 'goBack'
        void,
        // method 'goForward'
        void,
        // method 'goUp'
        void,
        // method 'refresh'
        void,
        // method 'pathsAt'
        QStringList,
        const QVariantList &,
        // method 'nameAt'
        QString,
        int,
        // method 'isDirAt'
        bool,
        int,
        // method 'indexOfPath'
        int,
        const QString &,
        // method 'urlsAt'
        QStringList,
        const QVariantList &
    >,
    nullptr
} };

void FileModel::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    auto *_t = static_cast<FileModel *>(_o);
    if (_c == QMetaObject::InvokeMetaMethod) {
        switch (_id) {
        case 0: _t->pathChanged(); break;
        case 1: _t->filterChanged(); break;
        case 2: _t->showHiddenChanged(); break;
        case 3: _t->historyChanged(); break;
        case 4: _t->countChanged(); break;
        case 5: _t->open((*reinterpret_cast< std::add_pointer_t<int>>(_a[1]))); break;
        case 6: _t->goBack(); break;
        case 7: _t->goForward(); break;
        case 8: _t->goUp(); break;
        case 9: _t->refresh(); break;
        case 10: { QStringList _r = _t->pathsAt((*reinterpret_cast< std::add_pointer_t<QVariantList>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QStringList*>(_a[0]) = std::move(_r); }  break;
        case 11: { QString _r = _t->nameAt((*reinterpret_cast< std::add_pointer_t<int>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QString*>(_a[0]) = std::move(_r); }  break;
        case 12: { bool _r = _t->isDirAt((*reinterpret_cast< std::add_pointer_t<int>>(_a[1])));
            if (_a[0]) *reinterpret_cast< bool*>(_a[0]) = std::move(_r); }  break;
        case 13: { int _r = _t->indexOfPath((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1])));
            if (_a[0]) *reinterpret_cast< int*>(_a[0]) = std::move(_r); }  break;
        case 14: { QStringList _r = _t->urlsAt((*reinterpret_cast< std::add_pointer_t<QVariantList>>(_a[1])));
            if (_a[0]) *reinterpret_cast< QStringList*>(_a[0]) = std::move(_r); }  break;
        default: ;
        }
    }
    if (_c == QMetaObject::IndexOfMethod) {
        int *result = reinterpret_cast<int *>(_a[0]);
        {
            using _q_method_type = void (FileModel::*)();
            if (_q_method_type _q_method = &FileModel::pathChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 0;
                return;
            }
        }
        {
            using _q_method_type = void (FileModel::*)();
            if (_q_method_type _q_method = &FileModel::filterChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 1;
                return;
            }
        }
        {
            using _q_method_type = void (FileModel::*)();
            if (_q_method_type _q_method = &FileModel::showHiddenChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 2;
                return;
            }
        }
        {
            using _q_method_type = void (FileModel::*)();
            if (_q_method_type _q_method = &FileModel::historyChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 3;
                return;
            }
        }
        {
            using _q_method_type = void (FileModel::*)();
            if (_q_method_type _q_method = &FileModel::countChanged; *reinterpret_cast<_q_method_type *>(_a[1]) == _q_method) {
                *result = 4;
                return;
            }
        }
    }
    if (_c == QMetaObject::ReadProperty) {
        void *_v = _a[0];
        switch (_id) {
        case 0: *reinterpret_cast< QString*>(_v) = _t->path(); break;
        case 1: *reinterpret_cast< QString*>(_v) = _t->folderName(); break;
        case 2: *reinterpret_cast< QString*>(_v) = _t->filter(); break;
        case 3: *reinterpret_cast< bool*>(_v) = _t->showHidden(); break;
        case 4: *reinterpret_cast< bool*>(_v) = _t->canGoBack(); break;
        case 5: *reinterpret_cast< bool*>(_v) = _t->canGoForward(); break;
        case 6: *reinterpret_cast< bool*>(_v) = _t->canGoUp(); break;
        case 7: *reinterpret_cast< int*>(_v) = _t->rowCount(); break;
        default: break;
        }
    }
    if (_c == QMetaObject::WriteProperty) {
        void *_v = _a[0];
        switch (_id) {
        case 0: _t->setPath(*reinterpret_cast< QString*>(_v)); break;
        case 2: _t->setFilter(*reinterpret_cast< QString*>(_v)); break;
        case 3: _t->setShowHidden(*reinterpret_cast< bool*>(_v)); break;
        default: break;
        }
    }
}

const QMetaObject *FileModel::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *FileModel::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_ZN9FileModelE.stringdata0))
        return static_cast<void*>(this);
    return QAbstractListModel::qt_metacast(_clname);
}

int FileModel::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QAbstractListModel::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 15)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 15;
    }
    if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 15)
            *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType();
        _id -= 15;
    }
    if (_c == QMetaObject::ReadProperty || _c == QMetaObject::WriteProperty
            || _c == QMetaObject::ResetProperty || _c == QMetaObject::BindableProperty
            || _c == QMetaObject::RegisterPropertyMetaType) {
        qt_static_metacall(this, _c, _id, _a);
        _id -= 8;
    }
    return _id;
}

// SIGNAL 0
void FileModel::pathChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 0, nullptr);
}

// SIGNAL 1
void FileModel::filterChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 1, nullptr);
}

// SIGNAL 2
void FileModel::showHiddenChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 2, nullptr);
}

// SIGNAL 3
void FileModel::historyChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 3, nullptr);
}

// SIGNAL 4
void FileModel::countChanged()
{
    QMetaObject::activate(this, &staticMetaObject, 4, nullptr);
}
QT_WARNING_POP
