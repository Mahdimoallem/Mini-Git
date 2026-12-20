// MiniGit: a tiny version control system (C++17)
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
namespace fs = std::filesystem;
using Index = map<string, string>;  // path -> hash

const fs::path REPO = ".minigit";
const fs::path OBJECTS = REPO / "objects";
const fs::path INDEX = REPO / "index";
const fs::path HEAD = REPO / "HEAD";

string readFile(const fs::path& p) {
    ifstream in(p, ios::binary);
    if (!in) throw runtime_error("cannot read " + p.string());
    ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(const fs::path& p, const string& data) {
    ofstream out(p, ios::binary | ios::trunc);
    out << data;
    out.flush();
    if (!out) throw runtime_error("cannot write " + p.string());
}

// FNV-1a 64-bit (simple, not cryptographic like real Git)
string hashOf(const string& data) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : data) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    ostringstream ss;
    ss << hex << h;
    return ss.str();
}

string store(const string& data) {
    string h = hashOf(data);
    if (!fs::exists(OBJECTS / h)) writeFile(OBJECTS / h, data);
    return h;
}

Index parseEntries(istream& in) {
    Index idx;
    string line;
    while (getline(in, line)) {
        auto sp = line.find(' ');
        if (sp != string::npos) idx[line.substr(sp + 1)] = line.substr(0, sp);
    }
    return idx;
}

string serialize(const Index& idx) {
    string out;
    for (const auto& [path, hash] : idx) out += hash + " " + path + "\n";
    return out;
}

Index loadIndex() {
    istringstream in(readFile(INDEX));
    return parseEntries(in);
}

struct Commit {
    string parent, date, message;
    Index files;
};

Commit loadCommit(const string& hash) {
    istringstream in(readFile(OBJECTS / hash));
    Commit c;
    string line;
    while (getline(in, line) && !line.empty()) {
        auto sp = line.find(' ');
        string key = line.substr(0, sp), value = line.substr(sp + 1);
        if (key == "parent") c.parent = value;
        else if (key == "date") c.date = value;
        else if (key == "message") c.message = value;
    }
    c.files = parseEntries(in);
    return c;
}

// Path relative to the repo root; empty if outside it or inside .minigit
string normalize(const fs::path& p) {
    fs::path rel = fs::absolute(p).lexically_normal()
                       .lexically_relative(fs::current_path());
    if (rel.empty()) return "";
    string first = rel.begin()->string();
    if (first == ".." || first == REPO.string()) return "";
    return rel.generic_string();
}

void init() {
    if (fs::exists(REPO)) throw runtime_error("repository already exists");
    fs::create_directories(OBJECTS);
    writeFile(INDEX, "");
    writeFile(HEAD, "");
    cout << "Initialized empty MiniGit repository\n";
}

void addFile(Index& idx, const fs::path& p) {
    string name = normalize(p);
    if (!name.empty()) idx[name] = store(readFile(p));
}

void add(const vector<string>& paths) {
    Index idx = loadIndex();
    for (const auto& arg : paths) {
        if (fs::is_directory(arg)) {
            for (auto it = fs::recursive_directory_iterator(arg);
                 it != fs::recursive_directory_iterator(); ++it) {
                string dir = it->path().filename().string();
                if (dir == ".minigit" || dir == ".git") it.disable_recursion_pending();
                else if (it->is_regular_file()) addFile(idx, it->path());
            }
        } else if (fs::is_regular_file(arg)) {
            if (normalize(arg).empty()) throw runtime_error("cannot add " + arg);
            addFile(idx, arg);
        } else if (!idx.erase(normalize(arg))) {  // deleted tracked file
            throw runtime_error("no such file: " + arg);
        }
    }
    writeFile(INDEX, serialize(idx));
}

void commit(string message) {
    Index idx = loadIndex();
    string parent = readFile(HEAD);
    Index previous = parent.empty() ? Index{} : loadCommit(parent).files;
    if (idx == previous) {
        cout << "Nothing to commit\n";
        return;
    }
    replace(message.begin(), message.end(), '\n', ' ');

    time_t now = time(nullptr);
    char date[32];
    strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", localtime(&now));

    string data = "parent " + parent + "\ndate " + date +
                       "\nmessage " + message + "\n\n" + serialize(idx);
    string h = store(data);
    writeFile(HEAD, h);
    cout << "[" << h << "] " << message << "\n";
}

void log() {
    string h = readFile(HEAD);
    if (h.empty()) cout << "No commits yet\n";
    while (!h.empty()) {
        Commit c = loadCommit(h);
        cout << "commit " << h << "\nDate: " << c.date
                  << "\n\n    " << c.message << "\n\n";
        h = c.parent;
    }
}

void status() {
    Index idx = loadIndex();
    string head = readFile(HEAD);
    Index last = head.empty() ? Index{} : loadCommit(head).files;

    cout << "Staged:\n";
    for (const auto& [path, hash] : idx)
        if (!last.count(path) || last[path] != hash) cout << "  " << path << "\n";
    for (const auto& entry : last)
        if (!idx.count(entry.first)) cout << "  deleted: " << entry.first << "\n";

    cout << "Not staged:\n";
    for (const auto& [path, hash] : idx) {
        if (!fs::exists(path)) cout << "  deleted: " << path << "\n";
        else if (hashOf(readFile(path)) != hash) cout << "  modified: " << path << "\n";
    }
}

void checkout(const string& hash) {
    // 1. is it a real commit?
    if (hash.empty() || hash.find_first_not_of("0123456789abcdef") != string::npos ||
        !fs::exists(OBJECTS / hash) || readFile(OBJECTS / hash).rfind("parent ", 0) != 0)
        throw runtime_error("unknown commit: " + hash);

    Index idx = loadIndex();
    string head = readFile(HEAD);
    Index current = head.empty() ? Index{} : loadCommit(head).files;
    Index target = loadCommit(hash).files;

    // 2. refuse if there are uncommitted changes
    if (idx != current) throw runtime_error("commit your staged changes first");
    for (const auto& [path, h] : current)
        if (!fs::is_regular_file(path) || hashOf(readFile(path)) != h)
            throw runtime_error("uncommitted change: " + path);

    // 3. never overwrite untracked files
    for (const auto& [path, h] : target) {
        if (current.count(path)) continue;
        if (fs::exists(path))
            throw runtime_error("untracked file in the way: " + path);
        for (fs::path p = fs::path(path).parent_path(); !p.empty(); p = p.parent_path())
            if (fs::is_regular_file(p) && !current.count(p.generic_string()))
                throw runtime_error("untracked file in the way: " + p.generic_string());
    }

    // 4. restore the files
    for (const auto& [path, h] : current)
        if (!target.count(path)) fs::remove(path);
    for (const auto& [path, h] : target) {
        fs::path parent = fs::path(path).parent_path();
        if (!parent.empty()) fs::create_directories(parent);
        writeFile(path, readFile(OBJECTS / h));
    }

    writeFile(INDEX, serialize(target));
    writeFile(HEAD, hash);
    cout << "HEAD is now " << hash << " (was " << head << ")\n";
}

int main(int argc, char* argv[]) {
    vector<string> args(argv + 1, argv + argc);
    const string usage =
        "usage: minigit init | add <path>... | commit -m <msg> | status | log | checkout <hash>\n";
    try {
        if (args.empty()) { cout << usage; return 1; }
        const string cmd = args[0];
        if (cmd == "init") { init(); return 0; }
        if (!fs::exists(REPO)) throw runtime_error("not a repository (run init)");

        if (cmd == "add" && args.size() > 1) add({args.begin() + 1, args.end()});
        else if (cmd == "commit" && args.size() == 3 && args[1] == "-m") commit(args[2]);
        else if (cmd == "status") status();
        else if (cmd == "log") log();
        else if (cmd == "checkout" && args.size() == 2) checkout(args[1]);
        else { cout << usage; return 1; }
    } catch (const exception& e) {
        cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
