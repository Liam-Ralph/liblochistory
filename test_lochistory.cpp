#include "lochistory.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char *argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: test_lochistory <repo-path> <cache-path>\n";
        return 2;
    }

    const auto start = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    try {
        const auto commits = create_loc_history(
            argv[1], {}, false, "", argv[2], false, false, nullptr, nullptr, start
        );

        if (commits.empty()) {
            throw std::runtime_error("No commits were returned");
        }

        size_t cpp_lines = 0;
        for (const auto &commit : commits) {
            const auto cpp_entry = commit.language_map.find(cpp);
            if (cpp_entry != commit.language_map.end()) {
                cpp_lines += cpp_entry->second;
            }
        }

        if (cpp_lines == 0) {
            throw std::runtime_error("No C++ lines were counted");
        }

        std::cout << "Processed " << commits.size() << " commits and "
                  << cpp_lines << " C++ lines.\n";
    } catch (const std::exception &error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
