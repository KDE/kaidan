// SPDX-FileCopyrightText: 2021 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <chrono>
#include <coroutine>
#include <memory>
// Qt
#include <QFuture>
#include <QFutureWatcher>
#include <QThread>
#include <QTimer>
// QXmpp
#include <QXmppPromise.h>
#include <QXmppTask.h>
// Kaidan
#include "Algorithms.h"

/**
 * Awaiter for co_await'ing a QFuture in a coroutine.
 *
 * The coroutine is resumed on the thread that awaits the future, so that thread needs an event
 * loop.
 * If the future is canceled (which includes futures that failed with an exception) or the
 * context object is destroyed before the future finishes, the coroutine is destroyed instead of
 * resumed, like an awaited QXmppTask that is canceled.
 */
template<typename T>
class QFutureAwaiter
{
public:
    explicit QFutureAwaiter(QFuture<T> future, const QObject *context = nullptr)
        : m_future(std::move(future))
        , m_context(context)
    {
    }
    QFutureAwaiter(const QFutureAwaiter &) = delete;
    QFutureAwaiter &operator=(const QFutureAwaiter &) = delete;

    ~QFutureAwaiter()
    {
        if (m_watcher) {
            m_watcher->disconnect();
            QObject::disconnect(m_contextConnection);
            m_watcher->deleteLater();
        }
    }

    bool await_ready() const
    {
        return m_future.isFinished() && !m_future.isCanceled();
    }

    void await_suspend(std::coroutine_handle<> handle)
    {
        if (m_future.isCanceled()) {
            handle.destroy();
            return;
        }

        Q_ASSERT(!m_context || m_context->thread() == QThread::currentThread());

        // Destroying the handle also destroys this awaiter, which cleans up the watcher.
        m_watcher = new QFutureWatcher<T>;
        QObject::connect(m_watcher, &QFutureWatcherBase::finished, m_watcher, [watcher = m_watcher, handle]() {
            if (watcher->isCanceled()) {
                handle.destroy();
            } else {
                handle.resume();
            }
        });

        if (m_context) {
            m_contextConnection = QObject::connect(m_context, &QObject::destroyed, m_watcher, [handle]() {
                handle.destroy();
            });
        }

        m_watcher->setFuture(m_future);
    }

    T await_resume()
    {
        if constexpr (std::is_void_v<T>) {
            return;
        } else if constexpr (std::is_copy_constructible_v<T>) {
            return m_future.result();
        } else {
            return m_future.takeResult();
        }
    }

private:
    QFuture<T> m_future;
    const QObject *m_context;
    QFutureWatcher<T> *m_watcher = nullptr;
    QMetaObject::Connection m_contextConnection;
};

template<typename T>
QFutureAwaiter<T> operator co_await(QFuture<T> future)
{
    return QFutureAwaiter<T>(std::move(future));
}

/**
 * Returns an awaiter for a future that only resumes the coroutine if context is still alive.
 *
 * Use it in member functions to make sure that "this" still exists after co_await:
 * \code
 * auto result = co_await withContext(future, this);
 * \endcode
 */
template<typename T>
QFutureAwaiter<T> withContext(QFuture<T> future, const QObject *context)
{
    return QFutureAwaiter<T>(std::move(future), context);
}

template<typename T>
struct QFutureCoroutinePromiseBase {
    QPromise<T> promise;

    QFutureCoroutinePromiseBase()
    {
        promise.start();
    }

    QFuture<T> get_return_object()
    {
        return promise.future();
    }
    std::suspend_never initial_suspend() noexcept
    {
        return {};
    }
    std::suspend_never final_suspend() noexcept
    {
        return {};
    }

    void unhandled_exception()
    {
        promise.setException(std::current_exception());
        promise.finish();
    }
};

template<typename T>
struct QFutureCoroutinePromise : QFutureCoroutinePromiseBase<T> {
    void return_value(T value)
    {
        this->promise.addResult(std::move(value));
        this->promise.finish();
    }
};

template<>
struct QFutureCoroutinePromise<void> : QFutureCoroutinePromiseBase<void> {
    void return_void()
    {
        promise.finish();
    }
};

/**
 * Allows functions returning a QFuture to be coroutines using co_return.
 *
 * The future is canceled if the coroutine is destroyed before co_return, e.g., because an awaited
 * future was canceled.
 */
template<typename T, typename... Args>
struct std::coroutine_traits<QFuture<T>, Args...> {
    using promise_type = QFutureCoroutinePromise<T>;
};

// Returns a future that is finished after duration, or canceled if context is destroyed before.
inline QFuture<void> later(std::chrono::milliseconds duration, const QObject *context)
{
    QPromise<void> promise;
    promise.start();
    auto future = promise.future();
    QTimer::singleShot(duration, context, [promise = std::move(promise)]() mutable {
        promise.finish();
    });
    return future;
}

template<typename T>
void reportFinishedResult(QPromise<T> &promise, const T &result)
{
    promise.addResult(result);
    promise.finish();
}

template<typename T>
QXmppTask<T> makeReadyTask(T value)
{
    co_return value;
}

// Runs a function on targetObject's thread and reports the result via QFuture.
template<typename Function>
auto runAsync(QObject *targetObject, Function function)
{
    using ValueType = std::invoke_result_t<Function>;

    auto promise = std::make_shared<QPromise<ValueType>>();

    QMetaObject::invokeMethod(targetObject, [promise, function = std::move(function)]() mutable {
        promise->start();

        if constexpr (std::is_same_v<ValueType, void>) {
            function();
        } else {
            promise->addResult(function());
        }

        promise->finish();
    });

    return promise->future();
}

// Runs a function on targetObject's thread and reports the result via QXmppTask on callerObject's thread.
// That is required because QXmppTask is not thread-safe.
template<typename Function>
auto runAsyncTask(QObject *callerObject, QObject *targetObject, Function function)
{
    using ValueType = std::invoke_result_t<Function>;

    // The promise and the task refer to each other while they are moved. Thus, the promise is not
    // moved to targetObject's thread but only the pointer to it.
    auto promise = std::make_shared<QXmppPromise<ValueType>>();
    auto task = promise->task();

    QMetaObject::invokeMethod(targetObject, [callerObject, promise = std::move(promise), function = std::move(function)]() mutable {
        if constexpr (std::is_same_v<ValueType, void>) {
            function();
            QMetaObject::invokeMethod(callerObject, [promise = std::move(promise)]() mutable {
                promise->finish();
            });
        } else {
            auto value = function();
            QMetaObject::invokeMethod(callerObject, [promise = std::move(promise), value = std::move(value)]() mutable {
                promise->finish(std::move(value));
            });
        }
    });

    return task;
}

/**
 * Returns a task finished with the result of a future, e.g., for awaiting it in a coroutine.
 */
template<typename T>
QXmppTask<T> toXmppTask(QFuture<T> future, QObject *context)
{
    QXmppPromise<T> promise;
    auto task = promise.task();
    future.then(context, [promise = std::move(promise)](T result) mutable {
        promise.finish(std::move(result));
    });
    return task;
}

// Creates a future with the results from all given futures (preserving order).
template<typename T>
QFuture<QList<T>> join(QList<QFuture<T>> &&futures)
{
    Q_ASSERT(!futures.isEmpty());

    return QtFuture::whenAll(futures.begin(), futures.end()).then([](const QList<QFuture<T>> &futures) {
        return transform(futures, [](const QFuture<T> &future) {
            return future.result();
        });
    });
}

// Creates a future for multiple futures without a return value.
template<typename T>
QFuture<void> joinVoidFutures(QList<QFuture<T>> &&futures)
{
    return QtFuture::whenAll(futures.begin(), futures.end()).then([](const QList<QFuture<T>> &futures) {
        Q_UNUSED(futures)
        return;
    });
}
