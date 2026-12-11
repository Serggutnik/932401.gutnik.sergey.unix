#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <openssl/sha.h>

using namespace std;
namespace fs = std::filesystem;

string fileHash(const fs::path &path)
{
    ifstream file(path, ios::binary);
    string data((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());

    unsigned char hash[SHA_DIGEST_LENGTH];
    SHA1((unsigned char *)data.data(), data.size(), hash);

    return string((char *)hash, SHA_DIGEST_LENGTH);
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        cerr << "Использование: " << argv[0] << " <каталог>" << endl;
        return 1;
    }

    map<string, fs::path> files;

    for (const auto &entry : fs::recursive_directory_iterator(argv[1])) {
        if (entry.is_symlink() || !entry.is_regular_file())
            continue;

        fs::path path = entry.path();
        string hash = fileHash(path);

        if (files.count(hash) == 0) {
            files[hash] = path;
            continue;
        }

        if (fs::equivalent(files[hash], path))
            continue;

        fs::remove(path);
        fs::create_hard_link(files[hash], path);
        cout << path << " -> " << files[hash] << endl;
    }

    return 0;
}