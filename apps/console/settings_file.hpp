// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The player's keys and mouse sensitivity, kept on the console. Only these: anything else in the file is not used.
// The disk may be slow, and the controller needs a report every 8 ms. So a thread of its own writes, and nothing here
// waits except load(), before there is a controller, and finish(), after it.
#include "kbm/config.hpp"
#include <cerrno>
#include <condition_variable>
#include <csignal>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <system_error>
#include <utility>

namespace kbm::diag {

// Takes the keys and the two sensitivities of `from`, and nothing else of the settings.
inline void take_players_settings(Config& into, const Config& from) {
    into.mouse.sensitivity = from.mouse.sensitivity;
    into.mouse.ads_sensitivity = from.mouse.ads_sensitivity;
    into.layout = from.layout;
    into.bindings = from.bindings;
    into.own = from.own;
}

class SettingsFile {
public:
    static constexpr Time gathers = std::chrono::milliseconds(500);  // a slider sends many values
    static constexpr Time patience = std::chrono::seconds(2);        // for the disk, at the end
    static constexpr Time begins = std::chrono::seconds(1);          // for the thread to be ready, at the start
    // A Config alone is 76 KB, and saving has several at once. The PS5 gives a thread 64 KB (measured
    // 2026-12-27), and with that much saving crashes on the PC.
    static constexpr std::size_t stack = 1024 * 1024;
    // The folder is made when it is missing, but not the one it is in.
    explicit SettingsFile(std::string folder, Time gather = gathers) : work_(std::make_shared<Work>()) {
        work_->folder = std::move(folder);
        work_->path = work_->folder + "/settings.cfg";
        work_->gather = gather;
    }
    ~SettingsFile() { finish(); }
    SettingsFile(const SettingsFile&) = delete;
    SettingsFile& operator=(const SettingsFile&) = delete;

    // Once, before the controller and the timer that watches it are made: it reads the disk and starts the thread.
    // "console": `config` has the player's settings now. "none": nothing is kept yet. "invalid": what is there cannot be
    // used. It stays until the next save has worked, and then as settings.cfg.invalid.
    const char* load(Config& config) {
        const char* found = read(config);
        work_->invalid = std::string_view(found) == "invalid";
        start();
        return found;
    }
    // After load(): the thread began and never answered. It may still take the signals of the main thread, so then there
    // must be no controller.
    bool lost() const { return lost_; }
    // Returns at once, as result() does. Of several in a row only the last one is written.
    void save(const Config& config) {
        auto kept = std::make_unique<Config>();
        take_players_settings(*kept, config);
        next_ = std::move(kept);
        hand_over(std::unique_lock(work_->mutex, std::try_to_lock));
    }
    // Once after each write: empty when it is on the disk, else why not. Call often: it also hands over what save()
    // could not while the thread was busy.
    std::optional<std::string> result() {
        if (failed_) return next_ ? (next_.reset(), std::optional<std::string>("no thread for writing")) : std::nullopt;
        std::unique_lock lock(work_->mutex, std::try_to_lock);
        if (!lock) return std::nullopt;
        auto result = std::exchange(work_->result, std::nullopt);
        hand_over(std::move(lock));
        return result;
    }
    // Writes what is left, once the controller is gone. A disk that does not answer is left alone after a while.
    std::optional<std::string> finish() {
        if (!thread_) return result();
        std::unique_lock lock(work_->mutex);
        if (next_) work_->next = std::move(next_);
        work_->ending = true;
        work_->wake.notify_all();
        if (work_->wake.wait_for(lock, patience, [&] { return work_->ended; })) {
            lock.unlock();
            pthread_join(*std::exchange(thread_, std::nullopt), nullptr);
            lock.lock();
            return std::exchange(work_->result, std::nullopt);
        }
        pthread_detach(*std::exchange(thread_, std::nullopt));  // it has its own hold on everything it uses
        return "the disk did not answer";
    }
private:
    // Shared with the thread, which may outlive this object.
    struct Work {
        std::string folder, path;
        Time gather{};
        bool invalid = false;  // set before the thread begins, then only used by it
        std::mutex mutex;      // of the rest. Held for moments only, never while writing
        std::condition_variable wake;
        std::unique_ptr<Config> next;
        std::optional<std::string> result;
        bool ready = false, ending = false, ended = false;
    };
    const char* read(Config& config) const {
        const auto& path = work_->path;
        if (!config_file_exists(path)) return "none";
        struct stat s{};
        if (::stat(path.c_str(), &s) != 0 || !S_ISREG(s.st_mode)) return "invalid";  // reading a pipe would wait
        const auto file = load_config_file(path);
        auto with = config;
        take_players_settings(with, file.config);
        if (!file.ok() || has_errors(validate(with))) return "invalid";
        config = std::move(with);
        return "console";
    }
    void start() {
        auto own = std::make_unique<std::shared_ptr<Work>>(work_);
        pthread_attr_t with;
        pthread_t thread;
        if (pthread_attr_init(&with) == 0) {
            if (pthread_attr_setstacksize(&with, stack) == 0 && pthread_create(&thread, &with, enter, own.get()) == 0) {
                own.release();  // enter() has it now
                thread_ = thread;
            }
            pthread_attr_destroy(&with);
        }
        failed_ = !thread_;
        if (failed_) return;
        // Until it has blocked the signals: the timer that watches the controller is made after this.
        std::unique_lock lock(work_->mutex);
        work_->wake.wait_for(lock, begins, [&] { return work_->ready || work_->ended; });
        if (work_->ready) return;
        failed_ = true;
        work_->ending = true;
        work_->wake.notify_all();
        lost_ = !work_->ended;
        lock.unlock();
        thread_.reset();
        if (lost_) pthread_detach(thread);
        else lost_ = pthread_join(thread, nullptr) != 0;
    }
    void hand_over(std::unique_lock<std::mutex> lock) {
        if (!lock || !next_ || failed_) return;
        if (work_->ended) {
            next_.reset();
            work_->result = "writing has stopped";
            return;
        }
        std::swap(work_->next, next_);
        work_->wake.notify_all();
        lock.unlock();
        next_.reset();  // one that was never written
    }
    static void* enter(void* own) {
        // The signals that stop the program and watch the controller belong to the main thread. Blocked here and not
        // there, so that its timer goes on whatever the start of this thread does.
        sigset_t ours;
        sigemptyset(&ours);
        for (const int s : {SIGALRM, SIGINT, SIGTERM, SIGHUP, SIGQUIT}) sigaddset(&ours, s);
        const bool blocked = pthread_sigmask(SIG_BLOCK, &ours, nullptr) == 0;
        const std::unique_ptr<std::shared_ptr<Work>> work(static_cast<std::shared_ptr<Work>*>(own));
        {
            const std::lock_guard lock((*work)->mutex);
            (*work)->ready = blocked;
            (*work)->ended = !blocked;
            (*work)->wake.notify_all();
        }
        if (blocked) run(**work);
        return nullptr;
    }
    static void run(Work& work) {
        try {
            loop(work);
        } catch (...) {  // the mod goes on without it
            const std::lock_guard lock(work.mutex);
            work.result = std::string("writing failed");  // short enough to need no memory
        }
        const std::lock_guard lock(work.mutex);
        work.ended = true;
        work.wake.notify_all();
    }
    static void loop(Work& work) {
        std::unique_lock lock(work.mutex);
        for (;;) {
            work.wake.wait(lock, [&] { return work.next || work.ending; });
            if (!work.next) return;
            work.wake.wait_for(lock, work.gather, [&] { return work.ending; });
            const auto config = std::move(work.next);
            lock.unlock();
            std::string why;
            try {
                why = write(work, *config);
            } catch (const std::exception& e) {
                why = e.what();
            }
            lock.lock();
            work.result = std::move(why);
        }
    }
    static std::string write(Work& work, const Config& config) {
        if (::mkdir(work.folder.c_str(), 0755) != 0 && errno != EEXIST) return "cannot make " + work.folder + ": " + std::generic_category().message(errno);
        if (work.invalid) {  // a copy, so that the old one stays in place until the new one is complete
            std::error_code error;
            std::filesystem::copy_file(work.path, work.path + ".invalid", std::filesystem::copy_options::overwrite_existing, error);
            if (error && error != std::errc::no_such_file_or_directory) return "cannot keep the old file: " + error.message();
        }
        for (const auto& i : save_config_file(config, work.path)) if (i.severity == Severity::Error) return i.message;
        work.invalid = false;
        return {};
    }
    std::shared_ptr<Work> work_;
    std::unique_ptr<Config> next_;  // not handed over yet
    bool failed_ = false;           // there is no thread
    bool lost_ = false;
    std::optional<pthread_t> thread_;
};
}  // namespace kbm::diag
