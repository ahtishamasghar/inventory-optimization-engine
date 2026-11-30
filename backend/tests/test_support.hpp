#ifndef STOCKROOM_TESTS_TEST_SUPPORT_HPP
#define STOCKROOM_TESTS_TEST_SUPPORT_HPP

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>

class TestWorkspace {
public:
    explicit TestWorkspace(const std::string& name) {
        const auto stamp = std::chrono::high_resolution_clock::now()
            .time_since_epoch().count();
        directory_ = std::filesystem::temp_directory_path() /
            ("stockroom-" + name + "-" + std::to_string(stamp));
        std::filesystem::create_directories(directory_);
    }

    TestWorkspace(const TestWorkspace&) = delete;
    TestWorkspace& operator=(const TestWorkspace&) = delete;

    ~TestWorkspace() {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
    }

    const std::filesystem::path& directory() const {
        return directory_;
    }

    std::filesystem::path path(const std::string& filename) const {
        return directory_ / filename;
    }

private:
    std::filesystem::path directory_;
};

inline void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

#endif
