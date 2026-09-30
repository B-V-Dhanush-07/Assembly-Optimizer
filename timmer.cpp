#include <iostream>
#include <chrono>
#include <cstdlib>
#include <string>
#include <sys/wait.h>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: ./timmer <executable>\n";
        return 1;
    }

    auto start = std::chrono::steady_clock::now();

    std::string command = "\"" + std::string(argv[1]) + "\"";
    int system_status = system(command.c_str());

    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;

    std::cout << "Runtime: " << elapsed.count() << " seconds\n";

    if (system_status == -1) {
        std::cerr << "Error: Could not start the shell used to run the executable\n";
        return 1;
    }

    if (WIFEXITED(system_status)) {
        int exit_code = WEXITSTATUS(system_status);
        if (exit_code != 0) {
            std::cerr << "Error: Executable exited with status " << exit_code << "\n";
            return exit_code;
        }
        return 0;
    }

    if (WIFSIGNALED(system_status)) {
        std::cerr << "Error: Executable was terminated by signal "
                  << WTERMSIG(system_status) << "\n";
    } else {
        std::cerr << "Error: Executable ended unexpectedly\n";
    }

    return 1;
}
