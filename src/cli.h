#pragma once

#include <QStringList>

namespace Cli {
bool shouldRunHeadless(int argc, char *argv[]);
int run(int argc, char *argv[]);
}
