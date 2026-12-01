#include "../include/Repository.h"
#include "../include/Utils.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace {

std::string stripLineEnding(std::string text) {
    while (!text.empty() &&
           (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
}

std::string gitlitePath(const std::string& relative) {
    return Utils::join(Repository::getGitliteDir(), relative);
}

bool wildcardMatch(const std::string& pattern,
                   std::size_t pi,
                   const std::string& text,
                   std::size_t ti) {
    while (pi < pattern.size()) {
        if (pattern[pi] == '\\' && pi + 1 < pattern.size()) {
            ++pi;
            if (ti >= text.size() || text[ti] != pattern[pi]) {
                return false;
            }
            ++pi;
            ++ti;
        } else if (pattern[pi] == '*') {
            while (pi < pattern.size() && pattern[pi] == '*') {
                ++pi;
            }
            for (std::size_t next = ti; next <= text.size(); ++next) {
                if (wildcardMatch(pattern, pi, text, next)) {
                    return true;
                }
            }
            return false;
        } else if (pattern[pi] == '?') {
            if (ti >= text.size()) {
                return false;
            }
            ++pi;
            ++ti;
        } else {
            if (ti >= text.size() || text[ti] != pattern[pi]) {
                return false;
            }
            ++pi;
            ++ti;
        }
    }

    return ti == text.size();
}

std::string serializeCommit(const CommitRecord& commit) {
    std::ostringstream out;
    out << "GITLITE_COMMIT 1\n";
    out << "message " << commit.message.size() << "\n";
    out << commit.message << "\n";
    out << "timestamp " << commit.timestamp << "\n";

    for (const std::string& parent : commit.parents) {
        out << "parent " << parent << "\n";
    }

    for (const auto& entry : commit.files) {
        out << "file " << entry.second << ' ' << entry.first << "\n";
    }

    return out.str();
}

CommitRecord deserializeCommit(const std::string& id,
                               const std::string& content) {
    CommitRecord commit;
    commit.id = id;

    std::istringstream input(content);
    std::string line;

    if (!std::getline(input, line) || line != "GITLITE_COMMIT 1") {
        throw std::runtime_error("bad commit object");
    }

    if (!std::getline(input, line) ||
        line.rfind("message ", 0) != 0) {
        throw std::runtime_error("bad commit message");
    }

    const std::size_t messageLength =
        static_cast<std::size_t>(std::stoull(line.substr(8)));
    std::string message(messageLength, '\0');

    if (messageLength != 0) {
        input.read(&message[0],
                   static_cast<std::streamsize>(messageLength));
    }

    if (!input.get()) {
        throw std::runtime_error("bad commit message ending");
    }

    commit.message = message;

    if (!std::getline(input, line) ||
        line.rfind("timestamp ", 0) != 0) {
        throw std::runtime_error("bad commit timestamp");
    }

    commit.timestamp =
        static_cast<std::time_t>(std::stoll(line.substr(10)));

    while (std::getline(input, line)) {
        if (line.rfind("parent ", 0) == 0) {
            commit.parents.push_back(line.substr(7));
        } else if (line.rfind("file ", 0) == 0) {
            const std::size_t hashEnd = line.find(' ', 5);
            if (hashEnd == std::string::npos) {
                throw std::runtime_error("bad commit file entry");
            }

            const std::string hash = line.substr(5, hashEnd - 5);
            const std::string filename = line.substr(hashEnd + 1);
            commit.files[filename] = hash;
        }
    }

    return commit;
}

} // namespace

std::string Repository::getGitliteDir() {
    return ".gitlite";
}

std::string Repository::readTextFile(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return "";
    }

    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

void Repository::writeTextFile(const std::string& path,
                               const std::string& content) {
    Utils::writeContents(path, content);
}

std::string Repository::currentBranch() {
    return stripLineEnding(readTextFile(gitlitePath("HEAD")));
}

std::string Repository::branchCommitId(const std::string& branch) {
    return stripLineEnding(
        readTextFile(gitlitePath("refs/heads/" + branch)));
}

CommitRecord Repository::readCommit(const std::string& id) {
    const std::string content =
        readTextFile(gitlitePath("commits/" + id));

    if (content.empty()) {
        throw std::runtime_error("missing commit object");
    }

    return deserializeCommit(id, content);
}

std::string Repository::writeCommit(CommitRecord commit) {
    commit.id = Utils::sha1(serializeCommit(commit));
    writeTextFile(gitlitePath("commits/" + commit.id),
                  serializeCommit(commit));
    return commit.id;
}

CommitRecord Repository::loadCurrentCommit() {
    const std::string branch = currentBranch();
    const std::string id = branchCommitId(branch);

    if (id.empty()) {
        throw std::runtime_error("missing current branch");
    }

    return readCommit(id);
}

std::string Repository::writeBlob(
    const std::vector<unsigned char>& content) {
    const std::string id = Utils::sha1(content);
    const std::string path = gitlitePath("objects/" + id);

    if (!pathExists(path)) {
        Utils::writeContents(path, content);
    }

    return id;
}

std::vector<unsigned char> Repository::readBlob(const std::string& id) {
    return Utils::readContents(gitlitePath("objects/" + id));
}

std::string Repository::hashFile(const std::string& filename) {
    return Utils::sha1(Utils::readContents(filename));
}

Repository::IndexState Repository::loadIndex() {
    IndexState index;
    std::istringstream input(
        readTextFile(gitlitePath("index")));
    std::string line;

    while (std::getline(input, line)) {
        line = stripLineEnding(line);

        if (line.rfind("A ", 0) == 0) {
            const std::size_t hashEnd = line.find(' ', 2);
            if (hashEnd == std::string::npos) {
                continue;
            }

            const std::string hash = line.substr(2, hashEnd - 2);
            const std::string filename = line.substr(hashEnd + 1);
            index.additions[filename] = hash;
        } else if (line.rfind("D ", 0) == 0) {
            index.deletions.insert(line.substr(2));
        }
    }

    return index;
}

void Repository::saveIndex(const IndexState& index) {
    std::ostringstream out;

    for (const auto& entry : index.additions) {
        out << "A " << entry.second << ' ' << entry.first << "\n";
    }

    for (const std::string& filename : index.deletions) {
        out << "D " << filename << "\n";
    }

    writeTextFile(gitlitePath("index"), out.str());
}

void Repository::clearIndex() {
    writeTextFile(gitlitePath("index"), "");
}

bool Repository::pathExists(const std::string& path) {
    return Utils::exists(path);
}

bool Repository::pathIsFile(const std::string& path) {
    return Utils::isFile(path);
}

bool Repository::isIgnored(const std::string& filename) {
    std::istringstream input(
        readTextFile(".gitliteignore"));
    std::string line;
    bool ignored = false;

    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.empty() || line[0] == '#') {
            continue;
        }

        bool negative = false;
        if (line[0] == '!') {
            negative = true;
            line.erase(0, 1);
        }

        if (!line.empty() && line[0] == '/') {
            line.erase(0, 1);
        }

        if (wildcardMatch(line, 0, filename, 0)) {
            ignored = !negative;
        }
    }

    return ignored;
}

void Repository::removeWorkingFile(const std::string& filename) {
    if (Utils::isFile(filename)) {
        Utils::restrictedDelete(filename);
    }
}

void Repository::init() {
    if (pathExists(getGitliteDir())) {
        Utils::exitWithMessage(
            "A Gitlite version-control system already exists "
            "in the current directory.");
    }

    Utils::createDirectories(gitlitePath("objects"));
    Utils::createDirectories(gitlitePath("commits"));
    Utils::createDirectories(gitlitePath("refs/heads"));
    Utils::createDirectories(gitlitePath("refs/tags"));
    Utils::createDirectories(gitlitePath("refs/remotes"));
    Utils::createDirectories(gitlitePath("remotes"));

    CommitRecord initial;
    initial.timestamp = 0;
    initial.message = "initial commit";

    const std::string id = writeCommit(initial);
    writeTextFile(gitlitePath("refs/heads/master"), id + "\n");
    writeTextFile(gitlitePath("HEAD"), "master\n");
    clearIndex();
}

void Repository::add(const std::string& filename) {
    if (!pathIsFile(filename)) {
        Utils::exitWithMessage("File does not exist.");
    }

    CommitRecord current = loadCurrentCommit();
    IndexState index = loadIndex();

    const bool tracked =
        current.files.find(filename) != current.files.end();
    const bool stagedAdd =
        index.additions.find(filename) != index.additions.end();

    if (!tracked && !stagedAdd && isIgnored(filename)) {
        return;
    }

    const std::string hash = hashFile(filename);

    if (tracked && current.files.at(filename) == hash) {
        index.additions.erase(filename);
        index.deletions.erase(filename);
    } else {
        index.additions[filename] = hash;
        index.deletions.erase(filename);
    }

    saveIndex(index);
}

void Repository::commit(const std::string& message) {
    if (message.empty()) {
        Utils::exitWithMessage("Please enter a commit message.");
    }

    IndexState index = loadIndex();
    if (index.additions.empty() && index.deletions.empty()) {
        Utils::exitWithMessage(
            "No changes added to the commit.");
    }

    CommitRecord current = loadCurrentCommit();
    CommitRecord next;
    next.timestamp = std::time(nullptr);
    next.message = message;
    next.parents.push_back(current.id);
    next.files = current.files;

    for (const auto& entry : index.additions) {
        next.files[entry.first] = entry.second;
    }

    for (const std::string& filename : index.deletions) {
        next.files.erase(filename);
    }

    const std::string id = writeCommit(next);
    const std::string branch = currentBranch();
    writeTextFile(gitlitePath("refs/heads/" + branch), id + "\n");
    clearIndex();
}

void Repository::rm(const std::string& filename) {
    CommitRecord current = loadCurrentCommit();
    IndexState index = loadIndex();
    const bool tracked =
        current.files.find(filename) != current.files.end();

    if (!tracked) {
        if (index.additions.erase(filename) != 0) {
            saveIndex(index);
            return;
        }

        Utils::exitWithMessage(
            "No reason to remove the file.");
    }

    index.additions.erase(filename);
    index.deletions.insert(filename);
    removeWorkingFile(filename);
    saveIndex(index);
}