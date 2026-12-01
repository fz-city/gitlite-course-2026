#include "../include/SomeObj.h"

SomeObj::SomeObj() {}

// ---------------- Subtask 1：init / add / commit / rm ----------------

void SomeObj::init() {
    repository_.init();
}

void SomeObj::add(const std::string& filename) {
    repository_.add(filename);
}

void SomeObj::commit(const std::string& message) {
    repository_.commit(message);
}

void SomeObj::rm(const std::string& filename) {
    repository_.rm(filename);
}

// ---------------- Subtask 2：log / global-log / tag ----------------

void SomeObj::log() {
    repository_.log();
}

void SomeObj::globalLog() {
    repository_.globalLog();
}

void SomeObj::listTags() {
    repository_.listTags();
}

void SomeObj::tag(const std::string& name) {
    repository_.tag(name);
}

void SomeObj::tag(const std::string& name,
                  const std::string& revision) {
    repository_.tag(name, revision);
}

// ---------------- Subtask 3：status / branch / rm-branch ----------------

void SomeObj::status() {
    repository_.status();
}

void SomeObj::branch(const std::string& name) {
    repository_.branch(name);
}

void SomeObj::rmBranch(const std::string& name) {
    repository_.rmBranch(name);
}

// ---------------- Subtask 4：checkout / reset ----------------

void SomeObj::checkoutBranch(const std::string& name) {
    repository_.checkoutBranch(name);
}

void SomeObj::checkoutFile(const std::string& filename) {
    repository_.checkoutFile(filename);
}

void SomeObj::checkoutFileInCommit(
    const std::string& revision,
    const std::string& filename) {
    repository_.checkoutFileInCommit(revision, filename);
}

void SomeObj::reset(const std::string& revision) {
    repository_.reset(revision);
}

// ---------------- Subtask 5：merge ----------------

void SomeObj::merge(const std::string& name) {
    repository_.merge(name);
}


// ---------------- Bonus-1：add-remote / rm-remote / push / fetch / pull ----------------

void SomeObj::addRemote(
    const std::string& name,
    const std::string& path) {
    repository_.addRemote(name, path);
}

void SomeObj::rmRemote(const std::string& name) {
    repository_.rmRemote(name);
}

void SomeObj::push(
    const std::string& remote,
    const std::string& branch) {
    repository_.push(remote, branch);
}

void SomeObj::fetch(
    const std::string& remote,
    const std::string& branch) {
    repository_.fetch(remote, branch);
}

void SomeObj::pull(
    const std::string& remote,
    const std::string& branch) {
    repository_.pull(remote, branch);
}

// ---------------- Bonus-2：diff / show ----------------

void SomeObj::diff() {
    // TODO: 比较当前提交与工作目录并输出差异，无差异时不输出
}

void SomeObj::diffWithCommit(const std::string&) {
    // TODO: 解析 revision，比较指定提交与工作目录，无差异时不输出
}

void SomeObj::diffBetween(const std::string&, const std::string&) {
    // TODO: 解析两个 revision 并比较对应提交，无差异时不输出
}

void SomeObj::show() {
    // TODO: 显示当前提交及其相对第一父提交的差异
}

void SomeObj::show(const std::string&) {
    // TODO: 显示指定提交或标签及其相对第一父提交的差异
}
