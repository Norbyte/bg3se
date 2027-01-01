BEGIN_NS(lua)

void DeferredLuaDelegateQueue::Flush()
{
    if (queue_.empty()) return;

    OPTICK_D_EVENT(*description_);
    LuaVirtualPin lua(state_.GetExtensionState());

    Array<QueuedCall> cur;
    std::swap(cur, queue_);
    auto prevFlushing = flushing_;
    flushing_ = &cur;

    for (auto& queued : cur) {
        auto call = queued.Call;
        queued.Call = nullptr;
        if (call) {
            call->Call(state_.GetState());
            GameDelete(call);
        }
    }

    flushing_ = prevFlushing;
}

bool DeferredLuaDelegateQueue::Cancel(uint64_t tag)
{
    bool cancelled = Cancel(queue_, tag);
    if (flushing_) {
        cancelled = Cancel(*flushing_, tag) || cancelled;
    }

    return cancelled;
}

bool DeferredLuaDelegateQueue::Cancel(Array<QueuedCall>& calls, uint64_t tag)
{
    bool cancelled{ false };
    for (auto& queued : calls) {
        if (queued.Call && queued.Tag == tag) {
            GameDelete(queued.Call);
            queued.Call = nullptr;
            cancelled = true;
        }
    }

    return cancelled;
}

END_NS()
