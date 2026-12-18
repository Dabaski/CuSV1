#pragma once

// P4-8: the CLI entry point, callable from tests (the executable main() is a
// one-line wrapper in main.cpp). Returns the process exit code: 0 ok, 2 usage,
// 3 input parse, 4 encode, 5 write.
namespace cli {
int cliMain(int argc, char** argv);
}
