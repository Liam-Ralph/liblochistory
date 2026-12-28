#include <lochistory.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>
using namespace std;

int main() {
    vector <filesystem::path> excluded_paths = {};
    function<void(int)> f1 = nullptr;
    function<void(string)> f2 = nullptr;
    long start = chrono::duration_cast<chrono::milliseconds>(
            chrono::system_clock::now().time_since_epoch()
        ).count();
    vector<Commit> commits = create_loc_history(
        "https://github.com/liam-ralph/git-loc-history", excluded_paths,
        true, "", "cache", false, true, f1, f2
    ).commits;
    long end = chrono::duration_cast<chrono::milliseconds>(
            chrono::system_clock::now().time_since_epoch()
        ).count();
    ofstream file("temp.txt");
    file << end - start << "\n";
    for (const Commit &commit : commits) {
        file << "-----------------\n";
        for (auto &[lang, lines] : commit.language_map) {
            file << lang.get().name << ": " << lines << "\n";
        }
        file << commit.oid << "\n";
    }
    file.close();
    return 0;
}
