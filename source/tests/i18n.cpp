#include "i18n.hpp"
#include <iostream>
#include <stdexcept>
using namespace ngi::ui;

int main() {
    try {
        auto check = [](bool condition, const char *description) {
            if (!condition)
                throw std::runtime_error(description);
        };
        check(record_status("damaged").get(Language::English) == "Damaged", "English damaged status");
        check(record_status("damaged").get(Language::Polish) == "Uszkodzony", "Polish damaged status");
        check(record_status("candidate-damaged").en != record_status("candidate").en,
              "damaged candidates stay distinguishable");
        check(phase("Restore").get(Language::Polish) == "Odzyskiwanie", "Polish recovery phase");
        auto key = std::string("FILE fixup mismatch; Unverified filename metadata; display only");
        auto issue = diagnostic(key);
        check(issue.en == key && issue.pl != key,
              "localized compound diagnosis without altering raw English");
        auto blocked = diagnostic("BLOCKED: destination shares a physical disk with source");
        check(blocked.pl != blocked.en, "localized physical-disk safeguard");
        const std::string path = R"(C:\Test\FILE fixup mismatch.txt)";
        auto path_error = diagnostic("Cannot inspect path: " + path);
        check(path_error.en == "Cannot inspect path: " + path &&
                  path_error.pl.find(path) != std::string::npos,
              "filename preserved in translated diagnostic");
        auto unknown = diagnostic("Unexpected error from operating system (code 123)");
        check(unknown.en == unknown.pl, "unknown diagnostic stays intact");
        auto text = tx("Źródło: ", "Source: ") + path + tx("; tylko odczyt", "; read only");
        check(text.pl.find(path) != std::string::npos && text.en.find(path) != std::string::npos,
              "interpolation preserves file path in both languages");
        std::cout << "GUI localization text tests passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
