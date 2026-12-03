#include <iostream>
#include <string>

#include "buffer/buffer_pool_manager.h"
#include "catalog/catalog.h"
#include "sql/sql_engine.h"

using namespace leichtdb;

static auto Trim(const std::string &s) -> std::string {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

int main() {
    DiskManager disk_manager("leichtdb.db");

    BufferPoolManager bpm(128, &disk_manager);
    Catalog catalog(&bpm);
    SqlEngine engine(&catalog);

    std::cout << "leichtdb - type SQL ending with ';'   (quit to exit)\n";

    std::string buffer;
    std::string line;
    while (true) {
        std::cout << (buffer.empty() ? "leichtdb> " : "     ...> ") << std::flush;
        if (!std::getline(std::cin, line)) {
            break;
        }

        if (buffer.empty()) {
            std::string t = Trim(line);
            if (t.empty()) {
                continue;
            }
            if (t == "quit" || t == "exit" || t == ".quit") {
                break;
            }
        }

        buffer += line + "\n";

        std::string trimmed = Trim(buffer);
        if (!trimmed.empty() && trimmed.back() == ';') {
            try {
                engine.Execute(buffer, std::cout);
            } catch (const std::exception &e) {
                std::cout << "error: " << e.what() << "\n";
            }
            buffer.clear();
        }
    }

    bpm.FlushAllPages();
    return 0;
}