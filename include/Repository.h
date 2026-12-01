#ifndef REPOSITORY_H
#define REPOSITORY_H

#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>

// 一个提交中保存的全部信息。
struct CommitRecord {
    std::string id;
    std::time_t timestamp{0};
    std::string message;
    std::vector<std::string> parents;
    std::map<std::string, std::string> files;
};

class Repository {
public:
    // main.cpp 的 checkCWD 依赖这个方法，必须保留。
    static std::string getGitliteDir();

    // Subtask 1
    void init();
    void add(const std::string& filename);
    void commit(const std::string& message);
    void rm(const std::string& filename);

private:
    struct IndexState {
        // 文件名 -> 暂存的文件内容 SHA-1
        std::map<std::string, std::string> additions;
        // 已暂存删除的文件名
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

    static std::string writeBlob(const std::vector<unsigned char>& content);
    static std::vector<unsigned char> readBlob(const std::string& id);
    static std::string hashFile(const std::string& filename);

    static IndexState loadIndex();
    static void saveIndex(const IndexState& index);
    static void clearIndex();

    static bool isIgnored(const std::string& filename);
    static bool pathExists(const std::string& path);
    static bool pathIsFile(const std::string& path);
    static void removeWorkingFile(const std::string& filename);
};

#endif // REPOSITORY_H