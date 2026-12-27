#include <lochistory.hpp>

#include <filesystem>
#include <functional>
#include <iostream>
#include <vector>
using namespace std;

int main() {
    vector <filesystem::path> excluded_paths = {};
    function<void(int)> f1 = nullptr;
    function<void(string)> f2 = nullptr;
    cout << create_loc_history(
            "https://github.com/liam-ralph/pwrstat-gui", excluded_paths, true, "", "cache", false, true, f1, f2
        ).commits[0].lines << endl;
    return 0;
}
