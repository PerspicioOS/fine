#pragma once

#include <QString>
#include <exception>
#include <sys/stat.h>

namespace SafetyErrors {
// Translate a stable SafeFiles error key, any errno and any recovery path.
QString specialType(mode_t mode);
QString message(const std::exception &error);
}
