#ifndef REPOSITORY_H
#define REPOSITORY_H

#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>

struct CommitRecord {
    std::string id;
    std::time_t timestamp{0};
    std::string message;
    std::vector<std::string> parents;
    std::map<std::string, std::string> files;
};

class Repository {
public:
    static std::string getGitliteDir();

    void init();
    void add(const std::string& filename);
    void commit(const std::string& message);
    void rm(const std::string& filename);

    void log();
    void globalLog();
    void listTags();
    void tag(const std::string& name);
    void tag(const std::string& name,
             const std::string& revision);

    void status();
    void branch(const std::string& name);
    void rmBranch(const std::string& name);

    void checkoutBranch(const std::string& name);
    void checkoutFile(const std::string& filename);
    void checkoutFileInCommit(const std::string& revision,
                              const std::string& filename);
    void reset(const std::string& revision);
    void merge(const std::string& name);
    void addRemote(const std::string& name,
                   const std::string& path);
    void rmRemote(const std::string& name);
    void push(const std::string& remote,
              const std::string& branch);
    void fetch(const std::string& remote,
               const std::string& branch);
    void pull(const std::string& remote,
              const std::string& branch);

private:
    struct IndexState {
        std::map<std::string, std::string> additions;
        std::set<std::string> deletions;
    };

    static std::string readTextFile(const std::string& path);
    static void writeTextFile(const std::string& path,
                              const std::string& content);

    static std::string currentBranch();
    static std::string branchCommitId(const std::string& branch);
    static CommitRecord loadCurrentCommit();
    static CommitRecord readCommit(const std::string& id);
    static std::string writeCommit(CommitRecord commit);

    static std::string writeBlob(
        const std::vector<unsigned char>& content);
    static std::vector<unsigned char> readBlob(
        const std::string& id);
    static std::string hashFile(const std::string& filename);

    static IndexState loadIndex();
    static void saveIndex(const IndexState& index);
    static void clearIndex();

    static bool isIgnored(const std::string& filename);
    static bool pathExists(const std::string& path);
    static bool pathIsFile(const std::string& path);
    static void removeWorkingFile(const std::string& filename);

    static std::string resolveRevision(
        const std::string& revision);
    static std::string formatCommit(
        const CommitRecord& commit);

    static bool hasUntrackedObstacle(
        const CommitRecord& current,
        const CommitRecord& target);
    static void checkoutCompleteSnapshot(
        const CommitRecord& current,
        const CommitRecord& target);
        static std::string remoteDirectory(
        const std::string& remote);
    static void copyObjectFiles(
        const std::string& sourceGitlite,
        const std::string& targetGitlite);
};

#endif // REPOSITORY_H