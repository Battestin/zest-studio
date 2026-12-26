// Exportar sem travar a janela: o áudio é calculado numa thread só dela, e o que precisa da thread da
// interface (abrir e fechar plugins) é feito lá, a pedido.
#pragma once
#include "Project.hpp"
#include <deque>

class RenderJob final : private juce::Thread, private juce::AsyncUpdater, public ExportWork {
public:
    using Task = std::function<juce::Result(ExportWork&)>;
    RenderJob(Task task, std::function<void(juce::Result)> done) : juce::Thread("Exportar"), task_(std::move(task)), done_(std::move(done)) { startThread(); }
    ~RenderJob() override {
        abort();
        cancelPendingUpdate();
        while (isThreadRunning()) { // ela pode estar esperando uma tarefa daqui
            serve();
            juce::Thread::sleep(2);
        }
        serve();
    }
    void abort() { stop = true; }

    void onMain(const std::function<void()>& what) override {
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) return what();
        juce::WaitableEvent ready;
        {
            const juce::ScopedLock lock(lock_);
            asked_.push_back({&what, &ready});
        }
        triggerAsyncUpdate();
        ready.wait();
    }

private:
    struct Ask {
        const std::function<void()>* what;
        juce::WaitableEvent* ready;
    };
    void run() override {
        result_ = task_(*this);
        over_ = true;
        triggerAsyncUpdate();
    }
    void serve() {
        for (;;) {
            Ask next;
            {
                const juce::ScopedLock lock(lock_);
                if (asked_.empty()) return;
                next = asked_.front();
                asked_.pop_front();
            }
            (*next.what)();
            next.ready->signal();
        }
    }
    void handleAsyncUpdate() override {
        serve();
        if (over_ && done_) std::exchange(done_, {})(result_); // pode apagar este objeto
    }

    Task task_;
    std::function<void(juce::Result)> done_;
    juce::CriticalSection lock_;
    std::deque<Ask> asked_;
    std::atomic<bool> over_{false};
    juce::Result result_ = juce::Result::ok();
};
