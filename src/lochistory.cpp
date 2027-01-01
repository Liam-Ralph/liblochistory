// Includes

#include "lochistory.hpp"

#include <git2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <unordered_map>
#include <ranges>
#include <stdexcept>
#include <string>
#include <sstream>
#include <vector>
using namespace std;


// Definitions

#define OBJECTS_PCT 0.10
#define DELTAS_PCT 0.05
#define COMMITS_PCT 0.85

#define SETUP_STR "Setup..."
#define OBJECTS_STR "Cloning: Receiving Objects..."
#define DELTAS_STR "Cloning: Resolving Deltas..."
#define COMMITS_STR "Processing Commits..."
#define CACHE_STR "Caching results..."

#define RESULTS_FORMAT_VERSION 2
// Incremented when a breaking change is made to the format used in results caching

#define UPDATE_DELAY 100 // Delay to update progress in milliseconds


// Language Variables

const Language python = Language("Python", {"py"}, "#0000aa", "#", {"\"\"\"", "\"\"\""});
const Language java = Language("Java", {"java"}, "#aa0000");
const Language html = Language("HTML", {"html"}, "#dd4000", "", {"<!--", "-->"});
const Language css = Language("CSS", {"css"}, "#600090", {"/*", "*/"});
const Language javascript = Language("JavaScript", {"js"}, "#ddaa00");
const Language typescript = Language("TypeScript", {"ts"}, "#4040ff");
const Language c = Language("C", {"c"}, "#4060bb");
const Language cpp = Language("C++", {"cpp", "hpp"}, "#20305d");
const Language c_sharp = Language("C#", {"cs"}, "#300060");
const Language go = Language("Go", {"go"}, "#8080ff");
const Language rust = Language("Rust", {"rs"}, "#ff8000");
const Language shell = Language("Shell", {"sh", "bash"}, "#808080", "#", {"", ""});
const array<reference_wrapper<const Language>, 12> languages = {
    python, java, html, css, javascript, typescript, c, cpp, c_sharp, go, rust, shell
};


// Language Operators

size_t hash<Language>::operator()(const Language &language) const noexcept {
    return hash<string>{}(language.name);
}

size_t hash<reference_wrapper<const Language>>::operator()(const Language &language) const noexcept {
    return hash<string>{}(language.name);
}

bool operator==(const Language &a, const Language &b) {
    return a.name.compare(b.name) == 0;
}
bool operator<(const Language &a, const Language &b) {
    return a.name < b.name;
}


// Functions

/**
 * Get the number of milliseconds since epoch.
 * 
 * @return Milliseconds since epoch.
 */
long get_time_ms() {
    return chrono::duration_cast<chrono::milliseconds>(
            chrono::system_clock::now().time_since_epoch()
        ).count();
}

/**
 * Handle errors from a libgit2 function.
 * 
 * If `error` is not 0, throws a runtime error, which should be handled by the
 * calling application.
 * 
 * @param error The error number returned by the function.
 * @param description A description of the function that was called.
 * @param lock_path Path of the lock file, which is deleted before throwing.
 */
void handle_git_error(int error, const string &description, const filesystem::path &lock_path) {
    if (error != 0) {
        if (filesystem::exists(lock_path))
            filesystem::remove(lock_path);
        const git_error *e = git_error_last();
        throw runtime_error(
            description + " error " +
            to_string(error) + "/" + to_string(e->klass) + ": " + e->message
        );
    }
}

/**
 * Count the lines of code across a given git repository's history.
 * 
 * Clones/open the given repository, then checks out each commit and reads the
 * files present. Constructs an std::vector of Commits to return. Broken down
 * into sections, and runs a given function on section change, or on progress.
 * Can also read and write cache results.
 * 
 * @param git_repo_path The path to the git repo. Can be a URL or filesystem
 * path.
 * @param excluded_paths Paths to be excluded from lines of code calculations.
 * There are two types of paths; absolute paths (e.g. "/foo") are relative
 * to the repository's base, and non-abolute paths (e.g. "foo") are matched
 * to entire paths (i.e. "foo" will match "/foo" and "/bar/foo").
 * @param cloning Whether the path is a URL that requires cloning. Used for
 * to prevent redundancy, since this is usually checked by the caller anyway.
 * @param branch The branch to checkout.
 * @param cache_path The path to the cache directory.
 * @param cache_results Whether to cache the produced results. Does not impact
 * the functions attempting to read existing cache files during history
 * creation.
 * @param cache_repo Whether to cache the cloned repository.
 * @param on_progress A function to call when progress is made. This function
 * must accept an int, the current progress 0-100.
 * @param on_section_change A function to call when the current section changes.
 * Must accept a string representing the new section.
 * @return An std::vector of Commits, in reverse chronological order.
 */
LoCHistory create_loc_history(
    const string &git_repo_path, vector<filesystem::path> &excluded_paths,
    const bool cloning, string branch,
    const filesystem::path &cache_path, const bool cache_results, const bool cache_repo,
    const function<void(int)> on_progress, const function<void(string)> on_section_change
) {

    long last_update = 0; // Milliseconds since progress last updated
    // 0 will be wrong, but this will only affect the first update

    if (on_section_change != nullptr) on_section_change(SETUP_STR);

    vector<Commit> commits = {};

    // Repository Setup

    git_libgit2_init();
    git_repository *repo = nullptr;
    filesystem::path repo_path;
    string repo_name = git_repo_path.substr(git_repo_path.rfind('/') + 1);
    filesystem::path lock_path = "";

    string remote_branch = "refs/remotes/origin/" + branch;

    // Get Repository Name

    if (cloning) {

        // URL

        // Get Target Directory

        if (repo_name.rfind(".git") == repo_name.length() - 4)
            repo_name = repo_name.substr(0, repo_name.length() - 4);

        if (cache_repo) {

            string cache_file = git_repo_path.substr(git_repo_path.find('/') + 2);
            replace(cache_file.begin(), cache_file.end(), '/', '_');
            const filesystem::path cached_repos_dir = cache_path / "cloned-repositories";
            if (!filesystem::exists(cached_repos_dir))
                filesystem::create_directories(cached_repos_dir);
            repo_path = cached_repos_dir / filesystem::path(cache_file);
            lock_path = cached_repos_dir / filesystem::path(cache_file + ".lock");

            if (filesystem::exists(lock_path))
                throw runtime_error("Repository " + repo_name + " already open.");
            ofstream lock_file(lock_path);
            lock_file.close();

        } else {

            repo_path =
                "/tmp/lochistory/" / filesystem::path(repo_name + to_string(get_time_ms()));
            filesystem::remove_all(repo_path);

        }

        // Open Repository

        if (filesystem::exists(repo_path)) {

            // Open Cached Repository

            handle_git_error(
                git_repository_open(&repo, repo_path.c_str()),
                "git_repository_open cached repository", lock_path
            );

            // Checkout Correct Remote Branch

            // Fetch

            git_remote *remote = nullptr;
            handle_git_error(
                git_remote_lookup(&remote, repo, "origin"), "git_remote_lookup", lock_path
            );

            string refspec = "refs/heads/" + branch + ":" + remote_branch;
            git_strarray refspecs{};
            refspecs.count = 1;
            char *refspecs_data[] = { refspec.data() };
            refspecs.strings = refspecs_data;
            handle_git_error(
                git_remote_fetch(remote, &refspecs, nullptr, nullptr), "git_remote_fetch", lock_path
            );

            // Reset

            git_object *target = nullptr;
            handle_git_error(
                git_revparse_single(&target, repo, remote_branch.c_str()),
                "git_revparse_single open repo", lock_path
            );

            handle_git_error(
                git_reset(repo, target, GIT_RESET_HARD, nullptr), "git_reset", lock_path
            );

            git_object_free(target);
            git_remote_free(remote);

        } else {

            // Clone Repository
            // Can be cloning into /tmp or into cached repo location

            if (on_progress != nullptr) {

                // Create Class for Function Captures

                class Captures {
                    public:
                        Captures(
                            const function<void(int)> &on_progress,
                            const function<void(string)> &on_section_change,
                            long &last_update_ptr
                        ) : on_progress(on_progress), on_section_change(on_section_change),
                            last_update_ptr(last_update_ptr) {}

                        const function<void(int)> &on_progress;
                        const function<void(string)> &on_section_change;
                        long &last_update_ptr;
                };
                Captures captures = Captures(on_progress, on_section_change, last_update);

                // Progress Callback Function

                auto progress_callback =
                    [](const git_transfer_progress *stats, void *payload) -> int {

                    // Unpack Payload

                    static Captures &captures = *static_cast<Captures *>(payload);
                    static const function<void(int)> &on_progress = captures.on_progress;
                    static const function<void(string)> &on_section_change =
                        captures.on_section_change;
                    static long &last_update_ptr = captures.last_update_ptr;

                    // Section Change Notification Tracking

                    static bool notified_objects = false;
                    static bool notified_deltas = false;

                    // Run Progress Function

                    bool run_progress = false;
                    const long time_now = get_time_ms();
                    if (time_now - last_update_ptr > UPDATE_DELAY) {
                        run_progress = true;
                        last_update_ptr = time_now;
                    }

                    if (stats->total_objects > 0) {
                        if (run_progress)
                            on_progress(int(round(
                                OBJECTS_PCT * stats->received_objects / stats->total_objects * 100
                            )));
                        if (!notified_objects) {
                            notified_objects = true;
                            on_section_change(OBJECTS_STR);
                        }
                    } else {
                        if (run_progress)
                            on_progress(int(round(
                                (
                                    OBJECTS_PCT +
                                    DELTAS_PCT * stats->indexed_deltas / stats->total_deltas
                                ) * 100
                            )));
                        if (!notified_deltas) {
                            notified_deltas = true;
                            on_section_change(DELTAS_STR);
                        }
                    }

                    return 0;

                };

                // Create Clone Options

                git_clone_options opts = GIT_CLONE_OPTIONS_INIT;
                opts.fetch_opts.callbacks.transfer_progress =
                    static_cast<git_transfer_progress_cb>(progress_callback);
                opts.fetch_opts.callbacks.payload = &captures;

                // Clone Repository

                handle_git_error(
                    git_clone(&repo, git_repo_path.c_str(), repo_path.c_str(), &opts),
                    "git clone", lock_path
                );

            } else {

                handle_git_error(
                    git_clone(&repo, git_repo_path.c_str(), repo_path.c_str(), nullptr),
                    "git clone", lock_path
                );

            }

        }

    } else {
        // git_repo_path is a filesystem path

        repo_path = git_repo_path;

        handle_git_error(
            git_repository_open(&repo, repo_path.c_str()), "git_repository_open", lock_path
        );

    }

    // Modify Relative Excluded Paths

    for (
        vector<filesystem::path>::iterator it = excluded_paths.begin(); it != excluded_paths.end();
    ) {
        const string &exc_path_str = it->string();
        if (exc_path_str.size() == 0) {
            it = excluded_paths.erase(it);
            continue;
        }
        if (exc_path_str[0] == '/')
            *it = repo_path / it->relative_path();
        it++;
    }

    // Search Results Cache

    /*
    Results cache file format:
    (int) Results format version
    (int) Number of excluded paths
    for range Number of excluded paths
        (string) Excluded path
    for range Number of commits (this number isn't given, since file ends after commits)
        (string) Commit oid
        (time_t) Commit date in seconds since epoch
        (size_t) Commit lines of code
        (int) Number of languages in commit language map
        for range Number of languages in commit language map
            (int) Language, represented by an index in languages
            (size_t) Lines of code
    */

    vector<Commit> cache_commits = {};
    const filesystem::path results_cache_dir = cache_path / filesystem::path("cached-results");
    const string results_cache_path = results_cache_dir / filesystem::path(repo_name);

    if (filesystem::exists(results_cache_path)) {
        try {

            ifstream cache_file(results_cache_path);
            if (!cache_file.is_open()) goto exited_caching;

            // Results Format Version

            string format_version_str;
            getline(cache_file, format_version_str);
            if (stoi(format_version_str) != RESULTS_FORMAT_VERSION) goto exited_caching;

            // Excluded Paths

            vector<string> cache_excluded_paths = {};
            string num_excluded_paths_str;
            getline(cache_file, num_excluded_paths_str);
            for (size_t i = 0; i < strtoul(num_excluded_paths_str.c_str(), nullptr, 10); i++) {
                string path;
                getline(cache_file, path);
                cache_excluded_paths.push_back(path);
            }
            if (cache_excluded_paths.size() != excluded_paths.size()) goto exited_caching;
            for (const string &path : excluded_paths)
                if (
                    find(cache_excluded_paths.begin(), cache_excluded_paths.end(), path) ==
                    cache_excluded_paths.end()
                ) goto exited_caching;

            // Commits

            string oid;
            while (getline(cache_file, oid)) {

                if (oid.size() == 0) continue; // Blank line (likely end of file)

                // Commit

                string date_str;
                getline(cache_file, date_str);
                string lines_str;
                getline(cache_file, lines_str);
                Commit commit = Commit(oid, time_t(strtoul(date_str.c_str(), nullptr, 10)));
                commit.lines = strtoul(lines_str.c_str(), nullptr, 10);

                // Language Map

                string num_langs_str;
                getline(cache_file, num_langs_str);
                for (size_t i = 0; i < strtoul(num_langs_str.c_str(), nullptr, 10); i++) {
                    string language_index_str;
                    getline(cache_file, language_index_str);
                    string lines_str;
                    getline(cache_file, lines_str);
                    commit.lines_map.emplace(
                        languages[stoi(language_index_str)], strtoul(lines_str.c_str(), nullptr, 10)
                    );
                }

                cache_commits.push_back(commit);

                // Close Cache File

                cache_file.close();

            }

        } catch (runtime_error) {
            // Invalid format causing error in getline(), file reading error, etc.
            cache_commits = {};
        }
    }
    exited_caching:

    // Get Commit History

    if (branch.size() > 0) {
        handle_git_error(
            git_repository_set_head(repo, ("refs/remotes/origin/" + branch).c_str()),
            "git_repository_set_head", lock_path
        );
    }
    handle_git_error(git_checkout_head(repo, nullptr), "git_checkout_head", lock_path);

    git_revwalk *repo_walker = nullptr;
    git_oid oid;
    git_commit *git_commit = nullptr;
    git_revwalk_new(&repo_walker, repo);
    git_revwalk_push_head(repo_walker);

    // Save Branch Name
    // branch is now refs/heads/branch

    if (branch.empty()) {
        git_reference* head = nullptr;
        handle_git_error(git_repository_head(&head, repo), "git_repository_head", lock_path);
        branch = git_reference_name(head);
        git_reference_free(head);
    } else {
        branch = "refs/heads/" + branch;
    }

    // Count Commits

    int total_commits = 0;
    int commits_processed = 0;
    if (on_progress != nullptr) {
        while (git_revwalk_next(&oid, repo_walker) == 0)
            if (git_commit_lookup(&git_commit, repo, &oid) == 0)
                total_commits++;
        git_revwalk_push_head(repo_walker);
        on_section_change(COMMITS_STR);
    }

    vector<File> files = {}; // Used in file caching
    vector<File> prev_files = {}; // Used in file caching

    // Helper Function

    auto stripped_starts_with = [](string s, const string &target) {
        size_t to_erase = 0;
        while (s[to_erase] == ' ' || s[to_erase] == '\t') to_erase++;
        s.erase(0, to_erase);
        return s.starts_with(target);
    };

    // File Processing Function

    function<void(const filesystem::path&, Commit&)> process_files_recursive =
    [
        &process_files_recursive, &excluded_paths, &files, &prev_files,
        &stripped_starts_with
    ]
    (const filesystem::path &base_path, Commit &commit) {

        for (const filesystem::directory_entry &entry : filesystem::directory_iterator(base_path)) {

            filesystem::path path = entry.path();

            // Check if Path in Excluded Paths

            bool excluded = false;
            for (const filesystem::path &exc_path : excluded_paths) {
                if (path.string().find(exc_path.string()) != string::npos) {
                    excluded = true;
                    break;
                }
            }
            if (excluded) continue;

            // Check if Path is File or Directory

            if (filesystem::is_regular_file(path)) {

                // Parse File

                string ext = path.extension().string();
                if (ext.length() > 0 && ext[0] == '.') ext = ext.substr(1);

                // Get File Language

                const Language *lang_ptr = nullptr;
                string contents_saved = "";
                if (ext.compare("h") == 0) {

                    // Read File Contents

                    ifstream f(filesystem::absolute(path));
                    if (!f.is_open()) break;
                    contents_saved = string(
                        (istreambuf_iterator<char>(f)), istreambuf_iterator<char>()
                    );

                    // Check Includes

                    istringstream stream(contents_saved);
                    string line;
                    while (getline(stream, line)) {
                        if (stripped_starts_with(line, "#include <") && !line.ends_with(".h>")) {
                            lang_ptr = &cpp;
                            break;
                        }
                    }
                    if (lang_ptr == nullptr)
                        lang_ptr = &c;

                } else {
                    for (const Language &lang : languages) {
                        if (find(lang.exts.begin(), lang.exts.end(), ext) != lang.exts.end()) {
                            lang_ptr = &lang;
                            break;
                        }
                    }
                }

                // Process File Contents

                if (lang_ptr != nullptr) {

                    const Language &lang = *lang_ptr;

                    // Create File

                    File file = File(path);

                    // Read File Contents

                    string contents;
                    if (contents_saved.empty()) {
                        ifstream f(filesystem::absolute(path));
                        if (!f.is_open()) break;
                        contents = string(
                            (istreambuf_iterator<char>(f)), istreambuf_iterator<char>()
                        );
                    } else {
                        contents = contents_saved;
                    }

                    file.contents = contents;

                    // Search for File in Previous Commit

                    if (prev_files.size() != 0) {
                        bool found = false;
                        for (const File &prev_file : prev_files) {
                            if (
                                prev_file.contents.size() > 0 && // 0 means prev_file from cache
                                prev_file.path.compare(file.path) == 0 &&
                                prev_file.contents.compare(file.contents) == 0
                            ) {
                                file.lines = prev_file.lines;
                                commit.lines += file.lines;
                                commit.lines_map[lang] += file.lines;
                                files.push_back(file);
                                found = true;
                                break;
                            }
                        }
                        if (found) continue;
                    }

                    // Remove CRLF Line Endings

                    size_t pos;
                    while ((pos = contents.find('\r')) != string::npos)
                        contents.erase(pos, 1);

                    // Remove Multi-Line Comments

                    if (!lang.long_comment[0].empty()) {
                        size_t pos_start = contents.find(lang.long_comment[0]);
                        size_t pos_end = contents.find(
                            lang.long_comment[1], pos_start + lang.long_comment[0].length()
                        );
                        while (pos_start != string::npos && pos_end != string::npos) {
                            contents = contents.substr(0, pos_start) +
                                contents.substr(pos_end + lang.long_comment[1].length());
                            pos_start = contents.find(lang.long_comment[0]);
                            pos_end = contents.find(
                                lang.long_comment[1], pos_start + lang.long_comment[0].length()
                            );
                        }
                    }

                    // Remove Single-Line Comments and Empty Lines

                    string new_contents = "";
                    istringstream stream(contents);
                    string line;
                    while (getline(stream, line)) {
                        if (
                            !lang.short_comment.empty() &&
                            stripped_starts_with(line, lang.short_comment)
                        )
                            continue;
                        for (const char &c : line) {
                            if (c != ' ' && c != '\t' && c != '\n') {
                                new_contents += line + "\n";
                                break;
                            }
                        }
                    }
                    contents = new_contents;

                    // Finish Cleaning File

                    if (contents.length() > 0) {
                        size_t i = 0;
                        while (i < contents.length() && contents[i] == '\n') i++;
                        contents.erase(0, i);
                    }
                    if (contents.length() > 0) {
                        size_t i = contents.length() - 1;
                        while (i >= 0 && contents[i] == '\n') i--;
                        contents.erase(i);
                    }

                    // Calculate File Lines

                    size_t lines = 1;
                    for (const char &c : contents)
                        if (c == '\n') lines++;
                    file.lines = lines;
                    commit.lines += lines;
                    commit.lines_map[lang] += lines;

                    // Add File to Commit

                    files.push_back(file);

                }

            } else if (filesystem::is_directory(path) && path.extension().string() != ".git") {
                process_files_recursive(path, commit);
            }

        }

    };

    while (git_revwalk_next(&oid, repo_walker) == 0) {

        if (git_commit_lookup(&git_commit, repo, &oid) == 0) {

            char oid_str[GIT_OID_SHA1_HEXSIZE + 1];
            git_oid_tostr(oid_str, sizeof(oid_str), &oid);

            Commit commit = Commit(oid_str, git_commit_time(git_commit));
            git_tree *commit_tree = nullptr;

            // Check for Commit in Cache

            bool found_commit = false;
            for (const Commit &cache_commit : cache_commits) {
                if (commit.oid.compare(cache_commit.oid) == 0 && commit.date == cache_commit.date) {
                    commit.lines = cache_commit.lines;
                    commit.lines_map = cache_commit.lines_map;
                    found_commit = true;
                    break;
                }
            }

            if (!found_commit) {

                if (git_commit_tree(&commit_tree, git_commit) == 0 && commit_tree != nullptr) {

                    // Checkout Commit

                    git_checkout_options opts = GIT_CHECKOUT_OPTIONS_INIT;
                    opts.checkout_strategy = GIT_CHECKOUT_FORCE;
                    handle_git_error(
                        git_checkout_tree(repo, (const git_object *)commit_tree, &opts),
                        "git_checkout_tree", lock_path
                    );

                    // Process Files

                    process_files_recursive(repo_path, commit);

                    git_tree_free(commit_tree);

                }

            }

            // Add Commit to Commits

            commits.push_back(commit);
            git_commit_free(git_commit);
            prev_files = files;
            files = {};

            // Update Progress

            const long time_now = get_time_ms();
            if (on_progress != nullptr && time_now - last_update > UPDATE_DELAY) {
                double progress_dbl = double(++commits_processed) / total_commits;
                if (cloning) progress_dbl = OBJECTS_PCT + DELTAS_PCT + COMMITS_PCT * progress_dbl;
                int progress = int(round(progress_dbl * 100));
                last_update = time_now;
                on_progress(progress);
            }

        }

    }

    // Checkout Branch to Fix Detached Head

    git_object* target = nullptr;
    handle_git_error(
        git_revparse_single(&target, repo, remote_branch.c_str()),
        "git_revparse_single fix detached head", lock_path
    );

    handle_git_error(
        git_reset(repo, target, GIT_RESET_HARD, nullptr), "git_reset", lock_path
    );

    git_object_free(target);

    git_checkout_options opts = GIT_CHECKOUT_OPTIONS_INIT;
    opts.checkout_strategy = GIT_CHECKOUT_SAFE;

    handle_git_error(
        git_checkout_tree(repo, target, &opts), "git_checkout_tree checkout branch", lock_path
    );

    handle_git_error(
        git_repository_set_head(repo, branch.c_str()), "git_repository_set_head", lock_path
    );

    git_object_free(target);

    // Close git2

    git_revwalk_free(repo_walker);
    git_repository_free(repo);
    git_libgit2_shutdown();

    // Finish Commits

    unordered_set<reference_wrapper<const Language>> project_languages_set = {};
    project_languages_set.reserve(languages.size());

    for (Commit &commit : commits) {
        for (const Language &language : languages) {
            if (commit.lines_map.contains(language)) {
                project_languages_set.insert(language);
                commit.lines_list.push_back({language, commit.lines_map.at(language)});
            }
        }
    }

    reverse(commits.begin(), commits.end());

    // Create Project Languages

    vector<reference_wrapper<const Language>> project_languages = {};
    for (const Language &language : languages)
        if (project_languages_set.contains(language))
            project_languages.push_back(language);

    // Cache Results

    if (cache_results) {

        if (on_section_change != nullptr) on_section_change(CACHE_STR);

        // Add New Commits to Cached Commits

        for (const Commit &commit : commits) {
            bool found_commit = false;
            for (const Commit &cache_commit : cache_commits)
                if (commit.oid.compare(cache_commit.oid) == 0)
                    found_commit = true;
            if (!found_commit) cache_commits.push_back(commit);
        }

        // Results Format and Excluded Paths
        // see "Results cache file format" for more info

        string cache_str =
            to_string(RESULTS_FORMAT_VERSION) + "\n" + to_string(excluded_paths.size()) + "\n";
        for (const filesystem::path &path : excluded_paths) {
            string path_str = path.string();
            replace(path_str.begin(), path_str.end(), '\n', 'n');
            cache_str += path_str + "\n";
        }

        // Commits

        for (size_t i = 0; i < cache_commits.size(); i++) {

            const Commit &commit = cache_commits[i];

            // Commit Info

            cache_str +=
                commit.oid + "\n" + to_string(commit.date) + "\n" + to_string(commit.lines) + "\n" +
                to_string(commit.lines_list.size()) + "\n";

            // Languages
            
            for (const auto &[language, lines] : commit.lines_list)
                cache_str +=
                    to_string(
                        find(languages.begin(), languages.end(), language) - languages.begin()
                    ) + "\n" + to_string(lines) + "\n";

        }

        // Write to Cache File

        if (!filesystem::exists(results_cache_dir))
            filesystem::create_directory(results_cache_dir);
        ofstream file(results_cache_path);
        if (!file.is_open()) {
            cerr << "Error opening file " << results_cache_path << "." << endl;
            if (filesystem::exists(lock_path))
                filesystem::remove(lock_path);
            return LoCHistory(commits, project_languages);
        }
        file << cache_str;

    }

    // Remove Lock File

    if (filesystem::exists(lock_path))
        filesystem::remove(lock_path);

    return LoCHistory(commits, project_languages);

}
