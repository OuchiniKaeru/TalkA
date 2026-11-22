#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <utility>

// Jobs one after another, so a dictation's work never blocks the thread that watches the key.
class Worker {
public:
    Worker() : thread_([this] { run(); }) {
    }

    ~Worker() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        arrived_.notify_one();
        thread_.join();
    }

    Worker(const Worker &) = delete;
    Worker & operator=(const Worker &) = delete;

    /** Queues a job; it runs once the jobs before it have. */
    void post(std::function<void()> job) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            jobs_.push(std::move(job));
        }
        arrived_.notify_one();
    }

private:
    void run() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!stop_) {
            arrived_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (stop_) break;
            std::function<void()> job;
            job.swap(jobs_.front());
            jobs_.pop();
            lock.unlock();
            job();
            lock.lock();
        }
    }

    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable arrived_;
    std::queue<std::function<void()>> jobs_;
    bool stop_ = false;
};
