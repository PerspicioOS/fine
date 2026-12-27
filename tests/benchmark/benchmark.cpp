// Runs unchanged against teste2 and teste3; no private model API.
#include "filemodel.h"
#include "fileoperations.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QThread>
#include <QFile>
#include <cstdio>

namespace {
double ms(const QElapsedTimer &timer) { return timer.nsecsElapsed() / 1e6; }
bool drainUntil(const std::function<bool()> &finished) {
    QElapsedTimer timeout; timeout.start();
    while (!finished() && timeout.elapsed() < 60000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        if (!finished()) QThread::usleep(250);
    }
    return finished();
}
void settle(int duration) {
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < duration) {
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        QThread::msleep(10);
    }
}
QJsonObject mem() {
    QFile f("/proc/self/smaps_rollup");
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonObject result;
    const auto lines = f.readAll().split('\n');
    for (const auto &line : lines) {
        if (line.startsWith("Rss:") || line.startsWith("Pss:")) {
            const auto parts = line.simplified().split(' ');
            result.insert(parts[0] == "Rss:" ? "rss_kib" : "pss_kib", parts[1].toInt());
        }
    }
    return result;
}
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 5) return 2;
    const QString directory = args[1], moveSource = args[2], moveDest = args[3];
    const int expected = args[4].toInt();

    FileModel model;
    auto ready = [&] { return !model.property("loading").toBool(); };
    if (!drainUntil(ready)) return 3;
    QElapsedTimer timer;
    double first = -1;
    QObject::connect(&model, &FileModel::countChanged, &model, [&] {
        if (timer.isValid() && first < 0 && model.rowCount() > 0) first = ms(timer);
    });
    timer.start();
    model.setPath(directory);
    const auto request = ms(timer);
    if (!drainUntil(ready)) return 4;
    const auto total = ms(timer);
    if (model.rowCount() != expected || first < 0) return 5;

    const QStringList queries = {"f", "fi", "fil", "file", "file_", "file_0", "file_00",
                                 "file_000", "file_0001", "file_00010", "", "7", ""};
    double search = 0;
    QJsonArray searches;
    for (const auto &query : queries) {
        int matched = 0;
        for (int i = 0; i < expected; ++i)
            if (QStringLiteral("file_%1.txt").arg(i, 5, 10, QLatin1Char('0')).contains(query, Qt::CaseInsensitive)) ++matched;
        timer.restart();
        model.setFilter(query);
        if (!drainUntil(ready)) return 6;
        const double t = ms(timer);
        if (model.rowCount() != matched) return 7;
        searches.append(t);
        search += t;
    }

    settle(2000); // allow the worker pool to expire and queued events to settle.
    const auto memory = mem();

    FileOperations ops;
    bool finished = false;
    QString error;
    QObject::connect(&ops, &FileOperations::finished, &app, [&](const QStringList &) { finished = true; });
    QObject::connect(&ops, &FileOperations::errorOccurred, &app, [&](const QString &e) { error += e; });
    timer.restart();
    ops.moveTo({moveSource}, moveDest);
    if (!drainUntil([&]{ return finished; })) return 8;
    const double move = ms(timer);
    const QString newPath = QDir(moveDest).filePath(QFileInfo(moveSource).fileName());
    if (!error.isEmpty() || QFileInfo::exists(moveSource) || !QFileInfo(newPath).isDir()) {
        qCritical() << error;
        return 9;
    }
    if (!QDir().rename(newPath, moveSource)) return 10;
    QJsonObject result{{"n", expected}, {"qt", qVersion()}, {"request_ms", request},
        {"first_ms", first}, {"complete_ms", total}, {"search_ms", search}, {"search_each_ms", searches},
        {"move_ms", move}, {"model_rss_kib", memory.value("rss_kib")}, {"model_pss_kib", memory.value("pss_kib")}};
    const auto json = QJsonDocument(result).toJson(QJsonDocument::Compact);
    std::puts(json.constData());
}
