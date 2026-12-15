// SPDX-FileCopyrightText: 2024 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Qt
#include <QTest>
#include <QThread>
// Kaidan
#include "FutureUtils.h"
#include "Test.h"

using namespace Qt::StringLiterals;

class FutureUtilsTest : public Test
{
    Q_OBJECT

private:
    Q_SLOT void testJoin();
    Q_SLOT void testAwaitFinished();
    Q_SLOT void testAwaitFromOtherThread();
    Q_SLOT void testAwaitVoid();
    Q_SLOT void testAwaitCanceled();
    Q_SLOT void testAwaitContextDestroyed();
    Q_SLOT void testReturnFuture();
    Q_SLOT void testReturnVoidFuture();
    Q_SLOT void testReturnFutureCanceled();
    Q_SLOT void testReturnFutureException();
    Q_SLOT void testLater();
    Q_SLOT void testLaterContextDestroyed();
};

namespace
{
struct DestructionGuard {
    bool &destroyed;
    ~DestructionGuard()
    {
        destroyed = true;
    }
};

template<typename T>
void waitFor(const QXmppTask<T> &task)
{
    QTRY_VERIFY(task.isFinished());
}
}

void FutureUtilsTest::testJoin()
{
    QPromise<int> i1;
    QPromise<int> i2;
    QPromise<int> i3;

    QList futures = {i1.future(), i2.future(), i3.future()};
    auto joinedFuture = join(std::move(futures));

    i2.addResult(10);
    i2.finish();
    i3.addResult(11);
    i3.finish();
    i1.addResult(9);
    i1.finish();

    while (!joinedFuture.isFinished()) {
        QCoreApplication::processEvents();
    }

    QVERIFY(joinedFuture.isFinished());
    QCOMPARE(joinedFuture.result(), (QList<int>{9, 10, 11}));
}

void FutureUtilsTest::testAwaitFinished()
{
    auto coroutine = []() -> QXmppTask<int> {
        co_return co_await QtFuture::makeReadyValueFuture(42);
    };

    auto task = coroutine();
    QVERIFY(task.isFinished());
    QCOMPARE(task.result(), 42);
}

void FutureUtilsTest::testAwaitFromOtherThread()
{
    QPromise<QString> promise;
    auto future = promise.future();

    auto coroutine = [](QFuture<QString> future) -> QXmppTask<std::pair<QString, QThread *>> {
        auto result = co_await future;
        co_return std::pair{result, QThread::currentThread()};
    };

    auto task = coroutine(future);
    QVERIFY(!task.isFinished());

    std::unique_ptr<QThread> thread(QThread::create([promise = std::move(promise)]() mutable {
        promise.start();
        promise.addResult(u"result"_s);
        promise.finish();
    }));
    thread->start();
    thread->wait();

    waitFor(task);
    auto [result, resumingThread] = task.result();
    QCOMPARE(result, u"result"_s);
    QCOMPARE(resumingThread, QThread::currentThread());
}

void FutureUtilsTest::testAwaitVoid()
{
    QPromise<void> promise;

    auto coroutine = [](QFuture<void> future) -> QXmppTask<void> {
        co_await future;
    };

    auto task = coroutine(promise.future());
    QVERIFY(!task.isFinished());

    promise.start();
    promise.finish();

    waitFor(task);
}

void FutureUtilsTest::testAwaitCanceled()
{
    bool destroyed = false;
    bool resumed = false;

    auto coroutine = [](QFuture<int> future, bool &destroyed, bool &resumed) -> QXmppTask<void> {
        DestructionGuard guard{destroyed};
        co_await future;
        resumed = true;
    };

    // canceled before awaiting
    {
        QPromise<int> promise;
        promise.start();
        promise.future().cancel();
        promise.finish();

        auto task = coroutine(promise.future(), destroyed, resumed);
        QVERIFY(destroyed);
        QVERIFY(!resumed);
        QVERIFY(!task.isFinished());
    }

    destroyed = false;

    // canceled while awaiting
    {
        QPromise<int> promise;
        promise.start();

        auto task = coroutine(promise.future(), destroyed, resumed);
        QVERIFY(!destroyed);

        promise.future().cancel();
        promise.finish();

        QTRY_VERIFY(destroyed);
        QVERIFY(!resumed);
        QVERIFY(!task.isFinished());
    }
}

void FutureUtilsTest::testAwaitContextDestroyed()
{
    bool destroyed = false;
    bool resumed = false;

    auto coroutine = [](QFuture<int> future, QObject *context, bool &destroyed, bool &resumed) -> QXmppTask<void> {
        DestructionGuard guard{destroyed};
        co_await withContext(future, context);
        resumed = true;
    };

    QPromise<int> promise;
    promise.start();
    auto context = std::make_unique<QObject>();

    auto task = coroutine(promise.future(), context.get(), destroyed, resumed);
    QVERIFY(!destroyed);

    context.reset();
    QVERIFY(destroyed);

    promise.addResult(1);
    promise.finish();
    QCoreApplication::processEvents();
    QVERIFY(!resumed);
    QVERIFY(!task.isFinished());

    // with context alive
    destroyed = false;
    QPromise<int> promise2;
    promise2.start();
    context = std::make_unique<QObject>();

    task = coroutine(promise2.future(), context.get(), destroyed, resumed);
    promise2.addResult(2);
    promise2.finish();

    waitFor(task);
    QVERIFY(resumed);
    QVERIFY(destroyed);
}

void FutureUtilsTest::testReturnFuture()
{
    auto immediate = []() -> QFuture<int> {
        co_return 1;
    };

    auto future = immediate();
    QVERIFY(future.isFinished());
    QCOMPARE(future.result(), 1);

    QPromise<int> promise;
    promise.start();

    auto awaiting = [](QFuture<int> future) -> QFuture<QString> {
        co_return QString::number(co_await future + 1);
    };

    // chain of coroutines returning futures
    auto outer = [&awaiting](QFuture<int> future) -> QFuture<QString> {
        co_return co_await awaiting(future) + u"!"_s;
    };

    auto result = outer(promise.future());
    QVERIFY(!result.isFinished());

    promise.addResult(41);
    promise.finish();

    QTRY_VERIFY(result.isFinished());
    QVERIFY(!result.isCanceled());
    QCOMPARE(result.result(), u"42!"_s);
}

void FutureUtilsTest::testReturnVoidFuture()
{
    QPromise<void> promise;
    promise.start();
    bool done = false;

    auto coroutine = [](QFuture<void> future, bool &done) -> QFuture<void> {
        co_await future;
        done = true;
    };

    auto future = coroutine(promise.future(), done);
    QVERIFY(!future.isFinished());

    promise.finish();

    QTRY_VERIFY(future.isFinished());
    QVERIFY(!future.isCanceled());
    QVERIFY(done);
}

void FutureUtilsTest::testReturnFutureCanceled()
{
    QPromise<int> promise;
    promise.start();

    auto coroutine = [](QFuture<int> future) -> QFuture<int> {
        co_return co_await future;
    };

    auto future = coroutine(promise.future());
    QVERIFY(!future.isFinished());

    promise.future().cancel();
    promise.finish();

    QTRY_VERIFY(future.isFinished());
    QVERIFY(future.isCanceled());
    QCOMPARE(future.resultCount(), 0);
}

void FutureUtilsTest::testReturnFutureException()
{
    auto coroutine = []() -> QFuture<int> {
        throw std::runtime_error("error");
        co_return 1;
    };

    auto future = coroutine();
    QVERIFY(future.isFinished());
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, future.result());
}

void FutureUtilsTest::testLater()
{
    using namespace std::chrono_literals;

    QObject context;
    auto future = later(10ms, &context);
    QVERIFY(!future.isFinished());

    QTRY_VERIFY(future.isFinished());
    QVERIFY(!future.isCanceled());
}

void FutureUtilsTest::testLaterContextDestroyed()
{
    using namespace std::chrono_literals;

    auto context = std::make_unique<QObject>();
    auto future = later(10ms, context.get());
    context.reset();

    // The promise is destroyed together with the timer, which cancels the future.
    QVERIFY(future.isFinished());
    QVERIFY(future.isCanceled());
}

QTEST_GUILESS_MAIN(FutureUtilsTest)
#include "FutureUtilsTest.moc"
