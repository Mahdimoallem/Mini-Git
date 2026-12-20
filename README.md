# MiniGit

A tiny Git-like version control system written in **C++17** in a single source file. It is a learning project that shows the core ideas behind Git: a staging area, content-addressed object storage, linked commits and restoring old snapshots.

## Features

- `init`: create an empty repository in `.minigit/`
- `add <path>...`: stage files or whole directories (recursive); staging a deleted tracked file records its deletion
- `commit -m <msg>`: save a snapshot of the staged files
- `status`: show staged changes and changes not yet staged
- `log`: print the commit history from newest to oldest
- `checkout <hash>`: restore the working directory to an earlier commit

## Build

Requires a compiler with C++17 support (GCC 9+, Clang 10+, MSVC 2019+).

```bash
g++ -std=c++17 -O2 -o minigit main.cpp
```

## Usage

Run all commands from the root folder of your project.

```bash
./minigit init
./minigit add src/ README.md
./minigit commit -m "first commit"
./minigit status
./minigit log
./minigit checkout <commit-hash>
```

Example:

```text
$ ./minigit init
Initialized empty MiniGit repository
$ ./minigit add main.cpp
$ ./minigit commit -m "first commit"
[9ae3f1c27b0d4e58] first commit
$ ./minigit log
commit 9ae3f1c27b0d4e58
Date: 2026-12-20 20:15:03

    first commit
```

## How it works

Everything lives inside the `.minigit/` folder:

```text
.minigit/
├── objects/   # file contents and commits, named by their hash
├── index      # the staging area: "<hash> <path>" per line
└── HEAD       # hash of the current commit
```

- **Content-addressed storage:** each file is stored once under the hash of its content, so identical files are never duplicated.
- **Commits are objects too:** a commit stores its parent hash, date, message and the full list of `<hash> <path>` entries. Following the `parent` links gives the history shown by `log`.
- **Hashing:** FNV-1a (64-bit). It is simple and fast, but not cryptographic like the SHA-1/SHA-256 used by real Git.
- **Safe checkout:** `checkout` refuses to run if you have staged or uncommitted changes, or if an untracked file would be overwritten.
- `.minigit` and `.git` folders are skipped when adding directories.

## Limitations

This project is intentionally small. It does **not** have:

- branches, merging or tags
- `diff` or an ignore file (like `.gitignore`)
- compression or a cryptographic hash (a collision is unlikely but possible)
- a way to list commits that are newer than the one you checked out, so keep the hash of the commit you want to come back to

## What I learned

- Using `std::filesystem` to walk directories and normalize paths
- Designing a simple on-disk file format and parsing it
- How Git models history: objects, an index and a `HEAD` pointer

## License

Released under the MIT License. Feel free to use it for learning.
