// topic_bus.hpp
// A small, in-process publish-subscribe bus INSPIRED BY DDS.
// It is NOT real DDS (no network discovery, no RTPS wire protocol); it
// reproduces the core ideas so they can be studied in ~150 lines:
//
//  * Topic<T>      - a named, TYPED channel ("nav/position" carries Position).
//  * Publisher<T>  - writes samples to a topic. It does not know who listens.
//  * Subscriber<T> - receives samples, either by callback or by take().
//  * QoS history depth - each subscriber keeps only the last N samples
//    (like DDS "KEEP_LAST N"). Old data is dropped, so a slow reader never
//    blocks a fast writer.
//  * Late joiners - a new subscriber gets the topic's last N samples at once
//    (similar in spirit to DDS TRANSIENT_LOCAL durability).
#pragma once

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <vector>

namespace rtlab {

struct QoS {
    std::size_t history_depth = 1;   // KEEP_LAST N
};

template <typename T>
class Subscriber {
public:
    using Callback = std::function<void(const T&)>;

    Subscriber(QoS qos, Callback cb) : qos_(qos), cb_(std::move(cb)) {}

    // Called by the topic when new data arrives.
    void deliver(const T& sample) {
        Callback cb;
        {
            std::lock_guard<std::mutex> lock(mu_);
            history_.push_back(sample);
            while (history_.size() > qos_.history_depth) history_.pop_front();   // drop oldest
            cb = cb_;
        }
        if (cb) cb(sample);   // call outside the lock so the callback can't deadlock us
    }

    // Remove and return the oldest unread sample (polling style).
    std::optional<T> take() {
        std::lock_guard<std::mutex> lock(mu_);
        if (history_.empty()) return std::nullopt;
        T s = history_.front();
        history_.pop_front();
        return s;
    }

    std::size_t pending() const {
        std::lock_guard<std::mutex> lock(mu_);
        return history_.size();
    }

private:
    QoS qos_;
    Callback cb_;
    mutable std::mutex mu_;
    std::deque<T> history_;
};

template <typename T>
class Topic {
public:
    Topic(std::string name, QoS qos) : name_(std::move(name)), qos_(qos) {}

    const std::string& name() const { return name_; }

    void publish(const T& sample) {
        std::vector<std::shared_ptr<Subscriber<T>>> targets;
        {
            std::lock_guard<std::mutex> lock(mu_);
            last_.push_back(sample);
            while (last_.size() > qos_.history_depth) last_.pop_front();
            targets = subs_;   // copy the list, then deliver without holding the lock
        }
        for (auto& s : targets) s->deliver(sample);
    }

    std::shared_ptr<Subscriber<T>> subscribe(QoS qos, typename Subscriber<T>::Callback cb) {
        auto sub = std::make_shared<Subscriber<T>>(qos, std::move(cb));
        std::deque<T> backlog;
        {
            std::lock_guard<std::mutex> lock(mu_);
            subs_.push_back(sub);
            backlog = last_;
        }
        for (auto& s : backlog) sub->deliver(s);   // late joiner catches up
        return sub;
    }

    std::size_t subscriber_count() const {
        std::lock_guard<std::mutex> lock(mu_);
        return subs_.size();
    }

private:
    std::string name_;
    QoS qos_;
    mutable std::mutex mu_;
    std::deque<T> last_;
    std::vector<std::shared_ptr<Subscriber<T>>> subs_;
};

template <typename T>
class Publisher {
public:
    explicit Publisher(std::shared_ptr<Topic<T>> topic) : topic_(std::move(topic)) {}
    void write(const T& sample) { topic_->publish(sample); }

private:
    std::shared_ptr<Topic<T>> topic_;
};

// The bus owns all topics and checks that a topic name is always used with
// the same data type (DDS also binds each topic to one type).
class TopicBus {
public:
    template <typename T>
    std::shared_ptr<Topic<T>> topic(const std::string& name, QoS qos = {}) {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = topics_.find(name);
        if (it == topics_.end()) {
            auto t = std::make_shared<Topic<T>>(name, qos);
            topics_.emplace(name, Entry{std::type_index(typeid(T)), t});
            return t;
        }
        if (it->second.type != std::type_index(typeid(T)))
            throw std::logic_error("topic '" + name + "' already exists with a different type");
        return std::static_pointer_cast<Topic<T>>(it->second.ptr);
    }

    template <typename T>
    Publisher<T> create_publisher(const std::string& name, QoS qos = {}) {
        return Publisher<T>(topic<T>(name, qos));
    }

    template <typename T>
    std::shared_ptr<Subscriber<T>> create_subscriber(const std::string& name, QoS qos = {},
                                                     typename Subscriber<T>::Callback cb = nullptr) {
        return topic<T>(name, qos)->subscribe(qos, std::move(cb));
    }

private:
    struct Entry {
        std::type_index type;
        std::shared_ptr<void> ptr;   // type-erased; safe because we check `type` first
    };
    std::mutex mu_;
    std::map<std::string, Entry> topics_;
};

}  // namespace rtlab
