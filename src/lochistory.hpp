/*
Copyright (C) 2026 Liam Ralph
https://github.com/liam-ralph

This program, including this file, is licensed under the
MIT/Expat License. See LICENSE or this project's source
for more information.
Project Source: https://github.com/liam-ralph/liblochistory

liblochistory - A library for calculating a repository's lines of code using
libgit2.
*/

#pragma once
#ifndef LOC_HISTORY_HPP
#define LOC_HISTORY_HPP


// Includes

#include <array>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>


// Classes

// Language

class Language {

    public:

        Language(
            std::string name, std::vector<std::string> exts, std::string color,
            std::string short_comment = "//", std::array<std::string, 2> long_comment = {"/*", "*/"}
        ) :
            name(name), exts(exts), color(color),
            short_comment(short_comment), long_comment(long_comment) {}

        Language(const Language &other) : 
            name(other.name), exts(other.exts), color(other.color),
            short_comment(other.short_comment), long_comment(other.long_comment) {};
            // Needed to make an unordered_map

        std::string name; // e.g. "Python"
        std::vector<std::string> exts; // e.g. {"py"}
        std::string color;
        std::string short_comment; // e.g. "//"
        std::array<std::string, 2> long_comment; // e.g. {"/*", "*/"}

};

template<>
struct std::hash<Language> {
    std::size_t operator()(const Language &language) const noexcept;
};

template<>
struct std::hash<std::reference_wrapper<const Language>> {
    std::size_t operator()(const Language &language) const noexcept;
};

bool operator==(const Language &a, const Language &b);
bool operator<(const Language &a, const Language &b); // Needed to make a map

extern const Language python;
extern const Language java;
extern const Language html;
extern const Language css;
extern const Language javascript;
extern const Language typescript;
extern const Language c;
extern const Language cpp;
extern const Language c_sharp;
extern const Language go;
extern const Language rust;
extern const Language shell;
extern const std::array<std::reference_wrapper<const Language>, 12> languages;

// File

class File {

    public:

        File(std::filesystem::path path) : path(path), lines(0), contents("") {}

        std::filesystem::path path; // Absolute path to file
        std::size_t lines;
        std::string contents; // Empty when file retrieved from cache

};

// Commit

class Commit {

    public:

        Commit(std::string oid, std::time_t date) :
            oid(oid), date(date), lines(0) {}

        std::string oid; // SHA1 sum, 40 characters
        std::time_t date;
        std::size_t lines;

        // Lines of code for each language
        // Map used in processing, vector created at the end
        std::unordered_map<std::reference_wrapper<const Language>, size_t> lines_map;
        std::vector<std::pair<std::reference_wrapper<const Language>, size_t>> lines_list;

};

// LoCHistory

class LoCHistory {

    public:

        // Constructor

        LoCHistory(
            std::vector<Commit> commits,
            std::vector<std::reference_wrapper<const Language>> project_languages
        ) : commits(commits), project_languages(project_languages) {}

        // Variables

        std::vector<Commit> commits;
        std::vector<std::reference_wrapper<const Language>> project_languages;

};


// Functions

void handle_git_error(
    int error, const std::string &description, const std::filesystem::path &lock_path
);

LoCHistory create_loc_history(
    const std::string &git_repo_path, std::vector<std::filesystem::path> &excluded_paths,
    const bool cloning, std::string branch,
    const std::filesystem::path &cache_path, const bool cache_results, const bool cache_repo,
    const std::function<void(int)> on_progress,
    const std::function<void(std::string)> on_section_change
);


#endif
