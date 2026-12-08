#pragma once

// Build identity of the loaded binary, generated on every build by
// cmake/WriteBuildInfo.cmake (git branch, short commit, local changes, time).
namespace wdf::build {
const char* gitBranch() noexcept;
const char* gitCommit() noexcept;
bool gitDirty() noexcept;   // tracked files differed from the commit at build time
const char* buildTime() noexcept;  // local time when this source state was first built
}
