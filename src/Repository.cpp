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
    std::string id = stripLineEnding(
        readTextFile(gitlitePath("refs/heads/" + branch)));

    if (id.empty()) {
        const std::size_t slash = branch.find('/');
        if (slash != std::string::npos) {
            const std::string remote = branch.substr(0, slash);
            const std::string remoteBranch =
                branch.substr(slash + 1);
            id = stripLineEnding(readTextFile(gitlitePath(
                "refs/remotes/" + remote + "/" + remoteBranch)));
        }
    }

    return id;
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

    const std::vector<unsigned char> content =
    Utils::readContents(filename);
    const std::string hash = writeBlob(content);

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
std::string Repository::resolveRevision(
    const std::string& revision) {
    const std::string tagPath =
        gitlitePath("refs/tags/" + revision);
    const std::string tagCommit =
        stripLineEnding(readTextFile(tagPath));

    if (!tagCommit.empty()) {
        return tagCommit;
    }

    const std::vector<std::string> commits =
        Utils::plainFilenamesIn(gitlitePath("commits"));

    for (const std::string& id : commits) {
        if (id.rfind(revision, 0) == 0) {
            return id;
        }
    }

    Utils::exitWithMessage("No commit with that id exists.");
    return "";
}

std::string Repository::formatCommit(
    const CommitRecord& commit) {
    std::ostringstream out;
    out << "===\n";
    out << "commit " << commit.id << "\n";

    if (commit.parents.size() == 2) {
        out << "Merge: "
            << commit.parents[0].substr(0, 7) << ' '
            << commit.parents[1].substr(0, 7) << "\n";
    }

    std::tm* localTime = std::localtime(&commit.timestamp);
    char dateBuffer[64] = {};
    std::strftime(dateBuffer, sizeof(dateBuffer),
                  "%a %b %d %H:%M:%S %Y %z", localTime);

    out << "Date: " << dateBuffer << "\n";
    out << commit.message << "\n\n";
    return out.str();
}

void Repository::log() {
    std::string id = loadCurrentCommit().id;

    while (!id.empty()) {
        CommitRecord commit = readCommit(id);
        std::cout << formatCommit(commit);

        if (commit.parents.empty()) {
            break;
        }

        id = commit.parents[0];
    }
}

void Repository::globalLog() {
    std::vector<std::string> startingIds;

    const std::vector<std::string> branches =
        Utils::plainFilenamesIn(gitlitePath("refs/heads"));
    for (const std::string& branch : branches) {
        const std::string id = stripLineEnding(
            readTextFile(gitlitePath("refs/heads/" + branch)));
        if (!id.empty()) {
            startingIds.push_back(id);
        }
    }

    const std::vector<std::string> tags =
        Utils::plainFilenamesIn(gitlitePath("refs/tags"));
    for (const std::string& tag : tags) {
        const std::string id = stripLineEnding(
            readTextFile(gitlitePath("refs/tags/" + tag)));
        if (!id.empty()) {
            startingIds.push_back(id);
        }
    }

    const std::vector<std::string> remotes =
        Utils::plainFilenamesIn(gitlitePath("remotes"));
    for (const std::string& remote : remotes) {
        const std::vector<std::string> remoteBranches =
            Utils::plainFilenamesIn(
                gitlitePath("refs/remotes/" + remote));

        for (const std::string& branch : remoteBranches) {
            const std::string id = stripLineEnding(
                readTextFile(gitlitePath(
                    "refs/remotes/" + remote + "/" + branch)));
            if (!id.empty()) {
                startingIds.push_back(id);
            }
        }
    }

    std::set<std::string> visited;
    std::vector<std::string> pending = startingIds;

    while (!pending.empty()) {
        const std::string id = pending.back();
        pending.pop_back();

        if (!visited.insert(id).second) {
            continue;
        }

        const CommitRecord commit = readCommit(id);
        for (const std::string& parent : commit.parents) {
            if (visited.find(parent) == visited.end()) {
                pending.push_back(parent);
            }
        }
    }

    std::vector<CommitRecord> commits;
    for (const std::string& id : visited) {
        commits.push_back(readCommit(id));
    }

    std::sort(commits.begin(), commits.end(),
              [](const CommitRecord& left,
                 const CommitRecord& right) {
                  if (left.timestamp != right.timestamp) {
                      return left.timestamp > right.timestamp;
                  }
                  return left.id < right.id;
              });

    for (const CommitRecord& commit : commits) {
        std::cout << formatCommit(commit);
    }
}

void Repository::listTags() {
    const std::vector<std::string> tags =
        Utils::plainFilenamesIn(gitlitePath("refs/tags"));

    for (const std::string& tag : tags) {
        const std::string id = stripLineEnding(
            readTextFile(gitlitePath("refs/tags/" + tag)));
        std::cout << tag << ' ' << id << "\n";
    }
}

void Repository::tag(const std::string& name) {
    const std::string path = gitlitePath("refs/tags/" + name);

    if (pathIsFile(path)) {
        Utils::exitWithMessage(
            "A tag with that name already exists.");
    }

    const std::string id = loadCurrentCommit().id;
    writeTextFile(path, id + "\n");
}

void Repository::tag(const std::string& name,
                     const std::string& revision) {
    const std::string path = gitlitePath("refs/tags/" + name);

    if (pathIsFile(path)) {
        Utils::exitWithMessage(
            "A tag with that name already exists.");
    }

    const std::string id = resolveRevision(revision);
    writeTextFile(path, id + "\n");
}

void Repository::status() {
    const CommitRecord current = loadCurrentCommit();
    const IndexState index = loadIndex();
    const std::string activeBranch = currentBranch();

        std::vector<std::string> branches =
        Utils::plainFilenamesIn(gitlitePath("refs/heads"));

    const std::vector<std::string> remoteNames =
        Utils::plainFilenamesIn(gitlitePath("remotes"));

    for (const std::string& remote : remoteNames) {
        const std::vector<std::string> remoteBranches =
            Utils::plainFilenamesIn(
                gitlitePath("refs/remotes/" + remote));

        for (const std::string& remoteBranch : remoteBranches) {
            branches.push_back(remote + "/" + remoteBranch);
        }
    }

    std::sort(branches.begin(), branches.end());

    std::cout << "=== Branches ===\n";
    for (const std::string& branchName : branches) {
        if (branchName == activeBranch) {
            std::cout << '*';
        }
        std::cout << branchName << "\n";
    }

    std::cout << "\n=== Staged Files ===\n";
    for (const auto& entry : index.additions) {
        const auto old = current.files.find(entry.first);
        if (old == current.files.end() ||
            old->second != entry.second) {
            std::cout << entry.first << "\n";
        }
    }

    std::cout << "\n=== Removed Files ===\n";
    for (const std::string& filename : index.deletions) {
        if (current.files.find(filename) != current.files.end()) {
            std::cout << filename << "\n";
        }
    }

    std::cout << "\n=== Modifications Not Staged For Commit ===\n";

    std::set<std::string> candidates;
    for (const auto& entry : current.files) {
        candidates.insert(entry.first);
    }
    for (const auto& entry : index.additions) {
        candidates.insert(entry.first);
    }

    for (const std::string& filename : candidates) {
        if (index.deletions.find(filename) !=
            index.deletions.end()) {
            continue;
        }

        std::string referenceHash;
        const auto added = index.additions.find(filename);
        const auto tracked = current.files.find(filename);

        if (added != index.additions.end()) {
            referenceHash = added->second;
        } else if (tracked != current.files.end()) {
            referenceHash = tracked->second;
        } else {
            continue;
        }

        if (!pathIsFile(filename)) {
            std::cout << filename << " (deleted)\n";
        } else if (hashFile(filename) != referenceHash) {
            std::cout << filename << " (modified)\n";
        }
    }

    std::cout << "\n=== Untracked Files ===\n";
    const std::vector<std::string> workFiles =
        Utils::plainFilenamesIn(".");

    for (const std::string& filename : workFiles) {
        const bool tracked =
            current.files.find(filename) != current.files.end();
        const bool stagedAdd =
            index.additions.find(filename) != index.additions.end();
        const bool stagedDelete =
            index.deletions.find(filename) != index.deletions.end();

        if (stagedDelete && tracked) {
            std::cout << filename << "\n";
        } else if (!tracked && !stagedAdd && !isIgnored(filename)) {
            std::cout << filename << "\n";
        }
    }
}

void Repository::branch(const std::string& name) {
    const std::string branchPath =
        gitlitePath("refs/heads/" + name);
    const std::string remotePath =
        gitlitePath("remotes/" + name);

    if (pathExists(branchPath) || pathExists(remotePath)) {
        Utils::exitWithMessage(
            "A branch with that name already exists.");
    }

    const std::string id = loadCurrentCommit().id;
    writeTextFile(branchPath, id + "\n");
}

void Repository::rmBranch(const std::string& name) {
    const std::string branchPath =
        gitlitePath("refs/heads/" + name);

    if (!pathExists(branchPath)) {
        Utils::exitWithMessage(
            "A branch with that name does not exist.");
    }

    if (name == currentBranch()) {
        Utils::exitWithMessage("Cannot remove the current branch.");
    }

    std::remove(branchPath.c_str());
}

bool Repository::hasUntrackedObstacle(
    const CommitRecord& current,
    const CommitRecord& target) {
    const IndexState index = loadIndex();

    for (const auto& entry : target.files) {
        const std::string& filename = entry.first;

        if (!pathIsFile(filename)) {
            continue;
        }

        const bool currentTracks =
            current.files.find(filename) != current.files.end();
        const bool stagedAdd =
            index.additions.find(filename) != index.additions.end();

        if (!currentTracks && !stagedAdd && !isIgnored(filename)) {
            return true;
        }
    }

    return false;
}

void Repository::checkoutCompleteSnapshot(
    const CommitRecord& current,
    const CommitRecord& target) {
    for (const auto& entry : target.files) {
        Utils::writeContents(
            entry.first, readBlob(entry.second));
    }

    for (const auto& entry : current.files) {
        if (target.files.find(entry.first) ==
            target.files.end()) {
            removeWorkingFile(entry.first);
        }
    }
}

void Repository::checkoutBranch(const std::string& name) {
    const std::string id = branchCommitId(name);

    if (id.empty()) {
        Utils::exitWithMessage("No such branch exists.");
    }

    if (name == currentBranch()) {
        Utils::exitWithMessage(
            "No need to checkout the current branch.");
    }

    const CommitRecord current = loadCurrentCommit();
    const CommitRecord target = readCommit(branchCommitId(name));

    if (hasUntrackedObstacle(current, target)) {
        Utils::exitWithMessage(
            "There is an untracked file in the way; "
            "delete it, or add and commit it first.");
    }

    checkoutCompleteSnapshot(current, target);
    clearIndex();
    writeTextFile(gitlitePath("HEAD"), name + "\n");
}

void Repository::checkoutFile(const std::string& filename) {
    const CommitRecord current = loadCurrentCommit();
    const auto found = current.files.find(filename);

    if (found == current.files.end()) {
        Utils::exitWithMessage(
            "File does not exist in that commit.");
    }

    Utils::writeContents(filename, readBlob(found->second));
}

void Repository::checkoutFileInCommit(
    const std::string& revision,
    const std::string& filename) {
    const std::string id = resolveRevision(revision);
    const CommitRecord target = readCommit(id);
    const auto found = target.files.find(filename);

    if (found == target.files.end()) {
        Utils::exitWithMessage(
            "File does not exist in that commit.");
    }

    Utils::writeContents(filename, readBlob(found->second));
}

void Repository::reset(const std::string& revision) {
    const std::string id = resolveRevision(revision);
    const CommitRecord target = readCommit(id);
    const CommitRecord current = loadCurrentCommit();

    if (hasUntrackedObstacle(current, target)) {
        Utils::exitWithMessage(
            "There is an untracked file in the way; "
            "delete it, or add and commit it first.");
    }

    checkoutCompleteSnapshot(current, target);
    writeTextFile(
        gitlitePath("refs/heads/" + currentBranch()),
        target.id + "\n");
    clearIndex();
}

namespace {

std::string snapshotHash(
    const std::map<std::string, std::string>& files,
    const std::string& filename) {
    const auto found = files.find(filename);
    return found == files.end() ? "" : found->second;
}

bool hasFinalNewline(const std::string& text) {
    return !text.empty() && text.back() == '\n';
}

} // namespace

void Repository::merge(const std::string& name) {
    const IndexState index = loadIndex();

    if (!index.additions.empty() || !index.deletions.empty()) {
        Utils::exitWithMessage("You have uncommitted changes.");
    }

    auto branchId = [&](const std::string& branchName) {
        std::string id = branchCommitId(branchName);

        if (id.empty()) {
            const std::size_t slash = branchName.find('/');
            if (slash != std::string::npos) {
                const std::string remote =
                    branchName.substr(0, slash);
                const std::string remoteBranch =
                    branchName.substr(slash + 1);
                id = stripLineEnding(readTextFile(gitlitePath(
                    "refs/remotes/" + remote + "/" + remoteBranch)));
            }
        }

        return id;
    };

    const std::string givenId = branchId(name);
    if (givenId.empty()) {
        Utils::exitWithMessage(
            "A branch with that name does not exist.");
    }

    const std::string currentName = currentBranch();
    if (name == currentName) {
        Utils::exitWithMessage(
            "Cannot merge a branch with itself.");
    }

    const CommitRecord current = loadCurrentCommit();
    const CommitRecord given = readCommit(givenId);

    std::set<std::string> currentAncestors;
    std::vector<std::string> ancestorsToVisit{current.id};

    while (!ancestorsToVisit.empty()) {
        const std::string id = ancestorsToVisit.back();
        ancestorsToVisit.pop_back();

        if (!currentAncestors.insert(id).second) {
            continue;
        }

        const CommitRecord commit = readCommit(id);
        for (const std::string& parent : commit.parents) {
            ancestorsToVisit.push_back(parent);
        }
    }

    std::string baseId;
    std::vector<std::string> search{given.id};
    std::size_t searchPosition = 0;
    std::set<std::string> seen;

    while (searchPosition < search.size()) {
        const std::string id = search[searchPosition++];

        if (!seen.insert(id).second) {
            continue;
        }

        if (currentAncestors.find(id) != currentAncestors.end()) {
            baseId = id;
            break;
        }

        const CommitRecord commit = readCommit(id);
        for (const std::string& parent : commit.parents) {
            search.push_back(parent);
        }
    }

    if (baseId.empty()) {
        throw std::runtime_error("no common ancestor");
    }

    const CommitRecord base = readCommit(baseId);

    if (base.id == given.id) {
        Utils::exitWithMessage(
            "Given branch is an ancestor of the current branch.");
    }

    if (base.id == current.id) {
        if (hasUntrackedObstacle(current, given)) {
            Utils::exitWithMessage(
                "There is an untracked file in the way; "
                "delete it, or add and commit it first.");
        }

        checkoutCompleteSnapshot(current, given);
        writeTextFile(
            gitlitePath("refs/heads/" + currentName),
            given.id + "\n");
        clearIndex();
        std::cout << "Current branch fast-forwarded.\n";
        return;
    }

    std::set<std::string> paths;
    for (const auto& entry : base.files) {
        paths.insert(entry.first);
    }
    for (const auto& entry : current.files) {
        paths.insert(entry.first);
    }
    for (const auto& entry : given.files) {
        paths.insert(entry.first);
    }

    std::set<std::string> changedPaths;
    std::set<std::string> conflicts;
    std::map<std::string, std::string> results;

    for (const std::string& filename : paths) {
        const std::string baseHash =
            snapshotHash(base.files, filename);
        const std::string currentHash =
            snapshotHash(current.files, filename);
        const std::string givenHash =
            snapshotHash(given.files, filename);

        if (currentHash == givenHash) {
            results[filename] = currentHash;
        } else if (currentHash == baseHash) {
            results[filename] = givenHash;
        } else if (givenHash == baseHash) {
            results[filename] = currentHash;
        } else {
            conflicts.insert(filename);
        }

        if (conflicts.find(filename) != conflicts.end() ||
            results[filename] != currentHash) {
            changedPaths.insert(filename);
        }
    }

    for (const std::string& filename : changedPaths) {
        if (!pathIsFile(filename)) {
            continue;
        }

        const bool currentTracks =
            current.files.find(filename) != current.files.end();
        const bool stagedAdd =
            index.additions.find(filename) != index.additions.end();

        if (!currentTracks && !stagedAdd && !isIgnored(filename)) {
            Utils::exitWithMessage(
                "There is an untracked file in the way; "
                "delete it, or add and commit it first.");
        }
    }

    bool encounteredConflict = false;

    for (const std::string& filename : changedPaths) {
        if (conflicts.find(filename) != conflicts.end()) {
            const std::string currentHash =
                snapshotHash(current.files, filename);
            const std::string givenHash =
                snapshotHash(given.files, filename);

            std::string currentText;
            if (!currentHash.empty()) {
                const std::vector<unsigned char> bytes =
                    readBlob(currentHash);
                currentText.assign(bytes.begin(), bytes.end());
            }

            std::string givenText;
            if (!givenHash.empty()) {
                const std::vector<unsigned char> bytes =
                    readBlob(givenHash);
                givenText.assign(bytes.begin(), bytes.end());
            }

            if (!currentText.empty() && !hasFinalNewline(currentText)) {
                currentText.push_back('\n');
            }
            if (!givenText.empty() && !hasFinalNewline(givenText)) {
                givenText.push_back('\n');
            }

            const std::string conflictText =
                "<<<<<<< HEAD\n" + currentText +
                "=======\n" + givenText +
                ">>>>>>>\n";

            const std::string hash =
                writeBlob(Utils::serialize(conflictText));
            Utils::writeContents(filename, conflictText);
            results[filename] = hash;
            encounteredConflict = true;
        } else {
            const std::string resultHash = results[filename];

            if (resultHash.empty()) {
                removeWorkingFile(filename);
            } else {
                Utils::writeContents(filename, readBlob(resultHash));
            }
        }
    }

    CommitRecord merged;
    merged.timestamp = std::time(nullptr);
    merged.message =
        "Merged " + name + " into " + currentName + ".";
    merged.parents.push_back(current.id);
    merged.parents.push_back(given.id);
    merged.files = current.files;

    for (const std::string& filename : changedPaths) {
        const std::string resultHash = results[filename];
        if (resultHash.empty()) {
            merged.files.erase(filename);
        } else {
            merged.files[filename] = resultHash;
        }
    }

    const std::string mergedId = writeCommit(merged);
    writeTextFile(
        gitlitePath("refs/heads/" + currentName),
        mergedId + "\n");
    clearIndex();

    if (encounteredConflict) {
        std::cout << "Encountered a merge conflict.\n";
    }
}

std::string Repository::remoteDirectory(
    const std::string& remote) {
    const std::string configPath =
        gitlitePath("remotes/" + remote);

    if (!pathIsFile(configPath)) {
        Utils::exitWithMessage("Remote directory not found.");
    }

    const std::string directory =
        stripLineEnding(readTextFile(configPath));

    if (!Utils::isDirectory(directory)) {
        Utils::exitWithMessage("Remote directory not found.");
    }

    return directory;
}

void Repository::copyObjectFiles(
    const std::string& sourceGitlite,
    const std::string& targetGitlite) {
    for (const std::string& folder : {"objects", "commits"}) {
        const std::string source =
            Utils::join(sourceGitlite, folder);
        const std::string target =
            Utils::join(targetGitlite, folder);
        const std::vector<std::string> files =
            Utils::plainFilenamesIn(source);

        for (const std::string& file : files) {
            const std::string targetFile =
                Utils::join(target, file);

            if (!pathExists(targetFile)) {
                Utils::writeContents(
                    targetFile,
                    Utils::readContents(Utils::join(source, file)));
            }
        }
    }
}

void Repository::addRemote(const std::string& name,
                           const std::string& path) {
    const std::string configPath =
        gitlitePath("remotes/" + name);
    const std::string branchPath =
        gitlitePath("refs/heads/" + name);

    if (pathExists(configPath) || pathExists(branchPath)) {
        Utils::exitWithMessage(
            "A remote with that name already exists.");
    }

    writeTextFile(configPath, path + "\n");
}

void Repository::rmRemote(const std::string& name) {
    const std::string configPath =
        gitlitePath("remotes/" + name);

    if (!pathIsFile(configPath)) {
        Utils::exitWithMessage(
            "A remote with that name does not exist.");
    }

    std::remove(configPath.c_str());

    const std::vector<std::string> trackingBranches =
        Utils::plainFilenamesIn(
            gitlitePath("refs/remotes/" + name));

    for (const std::string& branch : trackingBranches) {
        std::remove(gitlitePath(
            "refs/remotes/" + name + "/" + branch).c_str());
    }
}

void Repository::push(const std::string& remote,
                      const std::string& branch) {
    const std::string remoteDir = remoteDirectory(remote);
    const std::string localId = loadCurrentCommit().id;
    const std::string remoteBranchPath = Utils::join(
        remoteDir, "refs/heads/" + branch);
    const std::string remoteId = stripLineEnding(
        readTextFile(remoteBranchPath));

    if (!remoteId.empty()) {
        std::set<std::string> visited;
        std::vector<std::string> pending{localId};

        while (!pending.empty()) {
            const std::string id = pending.back();
            pending.pop_back();

            if (!visited.insert(id).second) {
                continue;
            }

            const CommitRecord commit = readCommit(id);
            for (const std::string& parent : commit.parents) {
                pending.push_back(parent);
            }
        }

        if (visited.find(remoteId) == visited.end()) {
            Utils::exitWithMessage(
                "Please pull down remote changes before pushing.");
        }
    }

    copyObjectFiles(getGitliteDir(), remoteDir);
    writeTextFile(remoteBranchPath, localId + "\n");
}

void Repository::fetch(const std::string& remote,
                       const std::string& branch) {
    const std::string remoteDir = remoteDirectory(remote);
    const std::string remoteBranchPath = Utils::join(
        remoteDir, "refs/heads/" + branch);

    if (!pathIsFile(remoteBranchPath)) {
        Utils::exitWithMessage(
            "That remote does not have that branch.");
    }

    const std::string remoteId =
        stripLineEnding(readTextFile(remoteBranchPath));

    copyObjectFiles(remoteDir, getGitliteDir());

    writeTextFile(
        gitlitePath("refs/remotes/" + remote + "/" + branch),
        remoteId + "\n");
}

void Repository::pull(const std::string& remote,
                      const std::string& branch) {
    fetch(remote, branch);
    merge(remote + "/" + branch);
}