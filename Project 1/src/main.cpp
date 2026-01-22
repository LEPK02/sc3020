#include "cli.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: heapdb <task1|task2|task3> [args...]\n";
        return 1;
    }

    std::string mode = argv[1];

    try {
        if (mode == "task1") {
            if (argc < 4) {
                std::cerr << "Usage: heapdb task1 <games.txt> <heapfile.bin>\n";
                return 1;
            }
            CLI::RunTask1_LoadAndReport(argv[2], argv[3]);

        } else if (mode == "task2") {
            if (argc < 4) {
                std::cerr << "Usage: heapdb task2 <heapfile.bin> <indexfile.idx> [verbose:true|false]\n";
                return 1;
            }
            bool verbose = false;
            if (argc >= 5) {
                std::string v = argv[4];
                verbose = (v == "true" || v == "1" || v == "yes");
            }
            CLI::RunTask2_BuildIndexSequential(argv[2], argv[3], verbose);

        } else if (mode == "task3") {
            if (argc < 4) {
                std::cerr << "Usage: heapdb task3 <heapfile.bin> <indexfile.idx>\n";
                return 1;
            }
            CLI::RunTask3_DeleteViaIndex(argv[2], argv[3], 0.9f);

        } else {
            std::cerr << "Unknown mode: " << mode << "\n";
            return 1;
        }

    } catch (const std::exception& e) {
        std::cerr << mode << " failed: " << e.what() << "\n";
        return 1;
    }

    return 0;
}