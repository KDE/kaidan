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

QTEST_GUILESS_MAIN(FutureUtilsTest)
#include "FutureUtilsTest.moc"
